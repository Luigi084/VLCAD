#pragma once
#include <vector>

#include <QPointer>
#include <QWidget>

#include "ai/AiProtocol.h"
#include "ai/AiTools.h"

class QLabel;
class QNetworkAccessManager;
class QNetworkReply;
class QPlainTextEdit;
class QPushButton;
class QTextBrowser;

namespace cao::ui {

// Panneau « Assistant IA » : conversation avec Claude, ChatGPT ou un serveur Ollama, qui construit dans le document
// au moyen des outils d'AiTools (une demande = un seul Ctrl+Z).
class AiPanel : public QWidget {
    Q_OBJECT
public:
    AiPanel(geom::Document& doc, QWidget* parent = nullptr);
    void openSettings();
    void focusInput();

protected:
    bool eventFilter(QObject* o, QEvent* e) override;

signals:
    void documentChanged();                 // un outil a modifié le document : rafraîchir arbre et vue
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
    void appendUser(const QString& t);
    void appendAssistant(const QString& t);
    void appendInfo(const QString& t, const QString& color = QStringLiteral("gray"));
    void updateStatus();
    ai::ProviderConfig currentConfig(QString* missing) const;

    geom::Document& m_doc;
    ai::AiTools m_tools;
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
};

// Réglages : fournisseur, modèle, clé API (coffre du système), adresse et identifiants facultatifs d'Ollama.
bool aiSettingsDialog(QWidget* parent);

} // namespace cao::ui
