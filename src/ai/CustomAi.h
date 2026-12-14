#pragma once
#include <functional>
#include <map>
#include <set>

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;

namespace cao::ai {

class WsClient;

// « IA personnalisée » : serveur d'IA personnel, protocole « VLCAD ↔ IA locale » version 1. Le serveur fait tourner
// le modèle et la boucle d'agent ; VLCAD ouvre la connexion (WebSocket sortant), déclare ses outils à chaque connexion
// et les exécute lui-même. Fonctions pures (adresses, outils, validation) puis client réseau sans interface graphique.

// --- Adresse du serveur (§ 4) ---------------------------------------------------------------------------------------
struct ServerAddress {
    bool ok = false;
    QString error;           // message pour l'utilisateur si !ok
    QUrl base;               // schéma, hôte, port tel que saisi, chemin sans « / » final
    bool unencryptedLocal = false;   // http vers une adresse privée : bandeau « Connexion non chiffrée (réseau local) »
};
ServerAddress parseServerAddress(const QString& text);
bool isPrivateHost(const QString& host);   // 10/8, 172.16/12, 192.168/16, 127/8, localhost, ::1, fc00::/7, fe80::/10
QUrl apiUrl(const QUrl& base, const QString& path);   // B + "/api/v1" + path
QUrl wsUrl(const QUrl& base);                          // B/api/v1/ws, https → wss, http → ws

// --- Outils client (§ 8.1) ------------------------------------------------------------------------------------------
// Déclarations envoyées dans « hello » : outils de AiTools + outils propres à la connexion (notice, sélection, capture,
// import, export). name, description (600 caractères au plus), parameters, effect, requires_confirmation, timeout_s.
QJsonArray customToolDeclarations();
QString deviceLabel();   // « VLCAD – <nom de la machine> », 80 caractères au plus
// Vérifie des arguments contre un schéma (sous-ensemble du § 8.1). Vide si valides, sinon le problème en français.
QString validateArguments(const QJsonObject& schema, const QJsonValue& args, const QString& path = {});
// Délai avant la tentative de reconnexion n (1, 2, 4, 8, 16 puis 30 s, ± 20 %) ; jitter dans [0, 1).
int reconnectDelayMs(int attempt, double jitter);

// --- Client réseau ----------------------------------------------------------------------------------------------------
enum class ConnState { Offline, Connecting, Ready, Reconnecting, Expired };

struct HttpResult {
    int status = 0;             // 0 : serveur injoignable / délai dépassé
    QString error;              // texte de l'erreur réseau ou TLS (affiché tel quel)
    bool tls = false;           // erreur de certificat
    QJsonObject json;
};

class CustomAiClient : public QObject {
    Q_OBJECT
public:
    explicit CustomAiClient(QObject* parent = nullptr);
    ~CustomAiClient() override;

    void setServer(const QUrl& base) { m_base = base; }
    QUrl server() const { return m_base; }
    void setToken(const QString& token) { m_token = token; }
    bool hasToken() const { return !m_token.isEmpty(); }
    void setClientInfo(const QJsonObject& client) { m_client = client; }
    void setTools(const QJsonArray& tools) { m_tools = tools; }
    void setHttpTimeoutMs(int ms) { m_httpTimeout = ms; }

    // HTTP (§ 5, § 4.4). Le rappel reçoit le résultat ; 401 sur une requête authentifiée : sessionExpired().
    void login(const QString& user, const QString& password, std::function<void(const HttpResult&)> done);
    void logout(std::function<void(const HttpResult&)> done);
    void health(std::function<void(const HttpResult&)> done);

    // WebSocket (§ 7, § 10).
    void connectToServer();
    void disconnectFromServer();   // annule le tour en cours, ferme avec 1000, pas de reconnexion
    ConnState state() const { return m_state; }
    int attempt() const { return m_attempt; }
    QJsonObject limits() const { return m_limits; }
    QJsonObject welcomeInfo() const { return m_welcome; }

    QString createConversation(const QString& title);
    QString resumeConversation(const QString& conversationId, qint64 afterSeq);
    QString listConversations(int limit = 50);
    void forgetConversation(const QString& conversationId);   // ne plus la reprendre après reconnexion
    qint64 lastSeq(const QString& conversationId) const;
    // Faux si non connecté. request_id rendu dans *requestId.
    bool sendMessage(const QString& conversationId, const QString& text, const QJsonObject& context,
                     const QJsonArray& attachments, QString* requestId = nullptr);
    void cancelTurn(const QString& conversationId, const QString& turnId);
    // Révision 7 : remplacer le texte d'un message déjà envoyé (tour turnId) ; le serveur efface ce tour et la suite
    // (conversation.truncated) puis relance un tour. Faux si non connecté.
    bool editMessage(const QString& conversationId, const QString& turnId, const QString& text, QString* requestId = nullptr);
    // Révision 9 : compléter la demande pendant que l'assistant travaille (message.complement.result, user.complement).
    bool sendComplement(const QString& conversationId, const QString& text, QString* requestId = nullptr);
    // Exactement un résultat par appel. Résultat après coup (appel annulé, coupure) : envoyé quand même, le serveur l'ignore.
    void sendToolResult(const QString& callId, const QJsonObject& result);

    // Fichiers (§ 9).
    QNetworkReply* upload(const QString& fileName, const QByteArray& data, const QString& conversationId,
                          std::function<void(const HttpResult&)> done, std::function<void(qint64, qint64)> progress = {});
    // Téléchargement avec vérification du SHA-256 (en-tête X-Content-SHA256, ou expectedSha256 s'il est donné).
    QNetworkReply* download(const QString& fileId, const QString& expectedSha256,
                            std::function<void(const HttpResult&, const QString& name, const QByteArray& data)> done,
                            std::function<void(qint64, qint64)> progress = {});

    // Résultat d'outil réduit à la limite du serveur (max_tool_result_bytes) : contenu tronqué proprement.
    QJsonObject fitToolResult(const QJsonObject& result) const;

signals:
    void stateChanged(cao::ai::ConnState state, int attempt, const QString& detail);
    void welcomed(const QJsonObject& welcome);
    void conversationReady(const QJsonObject& msg);
    void conversationList(const QJsonArray& conversations);
    // Événement de conversation (turn.started, user.message, turn.queued, turn.dequeued, assistant.thinking,
    // assistant.delta, activity, assistant.message, file.available, turn.finished, tool.cancel, conversation.truncated,
    // user.complement, message.complement.result) dans l'ordre, sans doublon. replay : rejoué après une reprise.
    void conversationEvent(const QJsonObject& msg, bool replay);
    void toolCall(const QJsonObject& call);   // à exécuter (reçu en direct, jamais rejoué)
    void serverError(const QJsonObject& msg);
    void sessionExpired();                    // jeton refusé : le supprimer, ne pas reconnecter
    void protocolMismatch();                  // 4002 ou version absente de health
    void tlsFailure(const QString& error);    // erreur de certificat : pas de connexion, pas de reconnexion
    void logLine(const QString& line);        // journal « assistant » (jamais le jeton ni le contenu des fichiers)

private:
    void onOpened();
    void onText(const QString& text);
    void onClosed(int code, const QString& reason, int httpStatus, bool tls);
    void setState(ConnState s, const QString& detail = {});
    void scheduleReconnect(const QString& why);
    bool sendJson(const QJsonObject& o);
    void expire();
    QNetworkReply* httpRequest(const QString& method, const QString& path, const QByteArray& body, bool auth,
                               std::function<void(const HttpResult&)> done, bool expireOn401 = true);
    static HttpResult resultOf(QNetworkReply* r, const QByteArray& body);

    QNetworkAccessManager* m_net = nullptr;
    WsClient* m_ws = nullptr;
    QUrl m_base;
    QString m_token;
    QJsonObject m_client;
    QJsonArray m_tools;
    QJsonObject m_limits, m_welcome;
    ConnState m_state = ConnState::Offline;
    int m_attempt = 0;
    bool m_wanted = false;      // l'utilisateur veut être connecté (reconnexion automatique)
    bool m_welcomedFlag = false;
    int m_httpTimeout = 10000;
    QTimer m_reconnect, m_ping;
    qint64 m_lastRx = 0;        // instant (ms, horloge monotone) du dernier message ou pong reçu
    std::map<QString, qint64> m_seq;          // dernier seq traité par conversation
    std::map<QString, qint64> m_replayUpTo;   // seq <= cette valeur : rejoué (tool.call ignorés)
    std::set<QString> m_open;                 // conversations à reprendre après reconnexion
};

} // namespace cao::ai
