#pragma once
#include <QByteArray>
#include <QList>
#include <QObject>
#include <QPair>
#include <QString>
#include <QTimer>
#include <QUrl>

class QSslSocket;

namespace cao::ai {

// Client WebSocket minimal (RFC 6455) sur QSslSocket, sans dépendance à Qt WebSockets : trames texte, ping / pong,
// fermeture avec code, messages fragmentés reçus. ws:// en clair, wss:// en TLS avec vérification du certificat
// toujours active (une erreur de certificat ferme la connexion avec le texte de l'erreur Qt).
// Les en-têtes passés à open() vont dans la poignée de main HTTP (ex. Authorization), jamais dans l'URL.
class WsClient : public QObject {
    Q_OBJECT
public:
    explicit WsClient(QObject* parent = nullptr);
    ~WsClient() override;

    void open(const QUrl& url, const QList<QPair<QByteArray, QByteArray>>& headers = {}, int handshakeTimeoutMs = 10000);
    bool isOpen() const { return m_state == State::Open; }
    bool sendText(const QString& text);          // faux si la connexion n'est pas ouverte
    void ping(const QByteArray& payload = {});
    void close(int code = 1000, const QString& reason = {});   // fermeture propre (attend la réponse du serveur, 3 s au plus)
    void abort();                                 // coupure immédiate, closed(1006) émis
    void setMaxMessageBytes(qint64 n) { m_maxMessage = n; }

    // Trame d'envoi (masquée si maskKey non vide) : exposé pour les tests.
    static QByteArray encodeFrame(int opcode, const QByteArray& payload, const QByteArray& maskKey);
    static QByteArray acceptKey(const QByteArray& key);

signals:
    void opened();
    void textReceived(const QString& text);
    void pongReceived();
    // Fin de la connexion, émis une seule fois : code WebSocket (1006 si coupure anormale), raison ou texte de l'erreur,
    // statut HTTP si la poignée de main a été refusée (ex. 401), tls vrai pour une erreur de certificat.
    void closed(int code, const QString& reason, int httpStatus, bool tls);

private:
    enum class State { Idle, Connecting, Handshake, Open, Closing, Done };
    void onConnected();
    void onReadyRead();
    void onSocketError();
    void drainPending();   // traite les données reçues avant une erreur ou une déconnexion
    void processFrames();
    void handleFrame(int opcode, bool fin, const QByteArray& payload);
    void sendFrame(int opcode, const QByteArray& payload);
    void finish(int code, const QString& reason, int httpStatus = 0, bool tls = false);

    QSslSocket* m_sock = nullptr;
    State m_state = State::Idle;
    QUrl m_url;
    QList<QPair<QByteArray, QByteArray>> m_headers;
    QByteArray m_key;
    QByteArray m_buf;
    bool m_reading = false;   // dans onReadyRead (évite une lecture imbriquée)
    QByteArray m_fragments;
    int m_fragOpcode = 0;
    qint64 m_maxMessage = 1 << 20;
    QString m_tlsErrors;
    QTimer m_timer;   // poignée de main, puis attente de la réponse à une fermeture
    int m_closeCode = 1006;
    QString m_closeReason;
};

} // namespace cao::ai
