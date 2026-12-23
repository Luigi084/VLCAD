#pragma once
#include <functional>
#include <map>
#include <set>
#include <vector>

#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QWidget>

#include "ai/AiProtocol.h"
#include "ai/AiTools.h"
#include "ai/CustomAi.h"

class QCheckBox;
class QFrame;
class QLabel;
class QNetworkAccessManager;
class QNetworkReply;
class QPlainTextEdit;
class QPushButton;
class QTextBrowser;
class QTimer;
class QToolButton;
class QUrl;

namespace cao::ui {

// Ce que le panneau demande à la fenêtre principale (IA personnalisée : contexte, sélection, capture de la vue).
struct AiHost {
    std::function<QString()> documentName;      // nom du projet, sans chemin
    std::function<bool()> documentModified;
    std::function<QJsonArray()> selection;      // [{part, name, face?, face_kind?, label}]
    std::function<QImage(int width)> capture;   // vue 3D telle qu'affichée, largeur demandée
    std::function<QString()> activeMode;        // « part_design » ou « sketch »
};

// Panneau « Assistant IA » : conversation avec Claude, ChatGPT, un serveur Ollama ou une IA personnalisée, qui
// construit dans le document au moyen des outils d'AiTools (une demande = un seul Ctrl+Z).
class AiPanel : public QWidget {
    Q_OBJECT
public:
    AiPanel(geom::Document& doc, QWidget* parent = nullptr);
    void setHost(AiHost host) { m_host = std::move(host); }
    void openSettings(const QString& notice = {});
    void focusInput();
    void shutdown();   // fermeture de VLCAD : tour annulé, connexion fermée proprement (1000)

protected:
    bool eventFilter(QObject* o, QEvent* e) override;
    void showEvent(QShowEvent* e) override;

signals:
    void documentChanged();                 // un outil a modifié le document : rafraîchir arbre et vue
    void drawingChanged();                  // un outil a modifié la mise en plan : la montrer (bêta 0.14)
    void busyChanged(bool busy);

private:
    void send();
    void buildPlan();                       // mode « plan d'abord » : construire le plan proposé
    void startRequest(const QString& userText, bool planMode);
    void request();
    void onReply();
    void stop(const QString& why = {});
    void clearConversation();
    void setBusy(bool on);
    void appendUser(const QString& t, const QString& editKey = {});   // editKey : lien « modifier » (IA personnalisée)
    void appendAssistant(const QString& t);
    void appendInfo(const QString& t, const QString& color = QStringLiteral("gray"));
    void appendHtml(const QString& html);
    void updateStatus();
    void updateLayoutForProvider();
    ai::ProviderConfig currentConfig(QString* missing) const;
    bool isCustom() const;

    // --- IA personnalisée ---
    void setupCustomClient();
    void ensureCustomConnected();
    void sendCustom(const QString& text);
    void onCustomEvent(const QJsonObject& m, bool replay);
    void onToolCall(const QJsonObject& call);
    void runTool(const QJsonObject& call);
    void finishTool(const QString& callId, const QString& name, const QJsonObject& result);
    QJsonObject textResult(const ai::AiTools::Result& r) const;
    QJsonObject toolError(const QString& code, const QString& message) const;
    void askConfirmation(const QJsonObject& call);
    void closeConfirmation();
    void cancelTool(const QString& callId);
    QJsonObject documentContext() const;
    QJsonArray selectionJson() const;
    void showFileAvailable(const QJsonObject& m);
    void onAnchor(const QUrl& url);
    void downloadFile(const QString& fileId, std::function<void(const QString& name, const QByteArray& data, const QString& error)> done);
    ai::AiTools::Result importBytes(const QString& name, const QByteArray& data);
    void attachFile();
    void updateAttachments();
    void showHistory();
    void flushTurnNotes();
    void startBubble();
    void writeLog(const QString& line);
    // Révisions 5 à 9 du protocole : modification d'un message, compléments, effacement de la suite.
    void startEdit(const QString& key);
    void cancelEdit();
    void updatePending();
    void truncateFrom(qint64 fromSeq);
    int docEnd() const;

    geom::Document& m_doc;
    ai::AiTools m_tools;
    AiHost m_host;
    QTextBrowser* m_view = nullptr;
    QPlainTextEdit* m_input = nullptr;
    QPushButton* m_send = nullptr;
    QPushButton* m_stop = nullptr;
    QPushButton* m_build = nullptr;
    QLabel* m_status = nullptr;
    QNetworkAccessManager* m_net = nullptr;
    QPointer<QNetworkReply> m_reply;
    std::vector<ai::ChatMessage> m_history;
    ai::ProviderConfig m_cfg;
    bool m_planMode = false;              // « plan d'abord » : outils de lecture seulement, puis « Construire ce plan »
    bool m_busy = false;
    int m_steps = 0;
    long long m_inTokens = 0, m_outTokens = 0, m_cachedTokens = 0;

    ai::CustomAiClient* m_custom = nullptr;
    QLabel* m_banner = nullptr;           // « Connexion non chiffrée (réseau local) »
    QLabel* m_activity = nullptr;         // ligne d'activité (outil en cours, transfert…)
    QLabel* m_attachLabel = nullptr;
    QToolButton* m_attach = nullptr;
    QToolButton* m_historyBtn = nullptr;
    QToolButton* m_clearAttach = nullptr;
    QFrame* m_confirm = nullptr;          // demande d'accord non modale
    QLabel* m_confirmText = nullptr;
    QCheckBox* m_confirmAlways = nullptr;
    QTimer* m_confirmTimer = nullptr;
    QJsonObject m_confirmCall;
    std::vector<QJsonObject> m_confirmQueue;
    std::set<QString> m_alwaysAllowed;    // « Toujours autoriser cet outil pendant cette session »
    std::map<QString, QJsonObject> m_decl;   // déclarations par nom (schéma, effet, confirmation)
    std::map<QString, QPointer<QNetworkReply>> m_asyncCalls;   // outils en cours de transfert (annulables)
    std::map<QString, QString> m_fileSha;    // file_id -> SHA-256 annoncé (file.available)
    std::map<QString, QString> m_fileName;   // file_id -> nom
    QString m_convId, m_turnId, m_pendingText, m_pendingRequest;
    QString m_lastSendRequest, m_ownTurnId;   // tour lancé par ce panneau (user.message déjà affiché)
    QJsonArray m_attachments;             // [{file_id}] pour le prochain message
    QStringList m_attachNames;
    int m_bubbleStart = -1;               // position du texte en cours de réception (assistant.delta)
    QString m_bubbleText;
    QStringList m_turnNotes;              // lignes d'outils et fichiers, affichées sous la réponse du tour
    unsigned long long m_lastAiRev = 0;   // révision du document après la dernière modification de l'IA
    bool m_listWanted = false;
    bool m_sessionExpired = false;        // jeton refusé : « Session expirée » jusqu'à la prochaine connexion
    long long m_promptTokens = 0, m_completionTokens = 0;
    // Révision 7 : modification d'un message envoyé.
    QLabel* m_editBanner = nullptr;
    QString m_editTurnId, m_editRequest, m_editRequestText;
    std::map<QString, QString> m_editText;    // clé du lien « modifier » (t:<tour> ou r:<request_id>) -> texte
    std::map<QString, QString> m_ridTurn;     // clé locale d'un message envoyé -> turn_id (tours lancés par ce panneau)
    QString m_sendKey;                        // clé locale du dernier message envoyé (attend son turn.started)
    int m_sendCount = 0;
    std::map<qint64, int> m_seqPos;           // seq -> position du texte affiché à partir de cet événement
    int m_sendPos = -1;                       // position avant « Vous : » du dernier message envoyé
    // Révision 9 : compléments en attente (clé : request_id puis complement_id), affichés au-dessus de la saisie.
    QLabel* m_pendingLabel = nullptr;
    std::vector<std::pair<QString, QString>> m_pending;
    QString m_turnPrefix;                     // réponse déjà affichée avant un complément lu (même tour)
    std::map<QString, qint64> m_turnSeq;      // turn_id -> premier seq affiché (conversation.truncated sans from_seq)
};

// Réglages : fournisseur, modèle, clé API (coffre du système), adresse et identifiants facultatifs d'Ollama,
// connexion à une IA personnalisée (identifiant et mot de passe : seul le jeton d'appareil est conservé).
bool aiSettingsDialog(QWidget* parent, const QString& notice = {});

} // namespace cao::ui
