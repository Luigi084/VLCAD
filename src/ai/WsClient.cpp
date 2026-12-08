#include "WsClient.h"
#include "core/I18n.h"

#include <QCryptographicHash>
#include <QRandomGenerator>
#include <QScopedValueRollback>
#include <QSslError>
#include <QSslSocket>
#include <QStringList>
#include <QtEndian>

namespace cao::ai {
namespace {

constexpr int kText = 0x1, kBinary = 0x2, kContinuation = 0x0, kClose = 0x8, kPing = 0x9, kPong = 0xA;

QByteArray randomBytes(int n) {
    QByteArray b(n, Qt::Uninitialized);
    for (int i = 0; i < n; ++i) b[i] = char(QRandomGenerator::system()->bounded(256));
    return b;
}

} // namespace

WsClient::WsClient(QObject* parent) : QObject(parent) {
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        if (m_state == State::Closing) finish(m_closeCode, m_closeReason);
        else finish(1006, vt("délai dépassé"));
    });
}

WsClient::~WsClient() {
    if (m_sock) {
        m_sock->disconnect(this);
        m_sock->abort();
    }
}

QByteArray WsClient::acceptKey(const QByteArray& key) {
    return QCryptographicHash::hash(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", QCryptographicHash::Sha1).toBase64();
}

QByteArray WsClient::encodeFrame(int opcode, const QByteArray& payload, const QByteArray& maskKey) {
    QByteArray f;
    f.append(char(0x80 | (opcode & 0x0F)));
    const bool masked = maskKey.size() == 4;
    const quint64 n = quint64(payload.size());
    const char m = masked ? char(0x80) : char(0);
    if (n < 126) {
        f.append(char(m | char(n)));
    } else if (n <= 0xFFFF) {
        f.append(char(m | 126));
        f.append(char((n >> 8) & 0xFF));
        f.append(char(n & 0xFF));
    } else {
        f.append(char(m | 127));
        for (int i = 7; i >= 0; --i) f.append(char((n >> (8 * i)) & 0xFF));
    }
    if (masked) {
        f.append(maskKey);
        QByteArray p = payload;
        for (qsizetype i = 0; i < p.size(); ++i) p[i] = char(p[i] ^ maskKey[i % 4]);
        f.append(p);
    } else {
        f.append(payload);
    }
    return f;
}

void WsClient::open(const QUrl& url, const QList<QPair<QByteArray, QByteArray>>& headers, int handshakeTimeoutMs) {
    if (m_sock) {
        m_sock->disconnect(this);
        m_sock->abort();
        m_sock->deleteLater();
    }
    m_url = url;
    m_headers = headers;
    m_buf.clear();
    m_fragments.clear();
    m_fragOpcode = 0;
    m_tlsErrors.clear();
    m_closeCode = 1006;
    m_closeReason.clear();
    m_state = State::Connecting;
    const bool tls = url.scheme() == QStringLiteral("wss");
    if (!tls && url.scheme() != QStringLiteral("ws")) {
        QTimer::singleShot(0, this, [this] { finish(1006, vt("schéma d'adresse non pris en charge")); });
        return;
    }
    if (tls && !QSslSocket::supportsSsl()) {
        QTimer::singleShot(0, this, [this] { finish(1006, vt("TLS indisponible dans cette installation (module réseau de Qt sans TLS)"), 0, true); });
        return;
    }
    m_sock = new QSslSocket(this);
    connect(m_sock, &QSslSocket::readyRead, this, &WsClient::onReadyRead);
    connect(m_sock, &QAbstractSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) { onSocketError(); });
    connect(m_sock, &QAbstractSocket::disconnected, this, [this] {
        drainPending();
        if (m_state != State::Done) finish(m_state == State::Closing ? m_closeCode : 1006, m_state == State::Closing ? m_closeReason : vt("connexion coupée"));
    });
    // Erreurs de certificat : jamais ignorées. On garde le texte de Qt pour l'afficher tel quel.
    connect(m_sock, &QSslSocket::sslErrors, this, [this](const QList<QSslError>& errors) {
        QStringList t;
        for (const QSslError& e : errors) t << e.errorString();
        m_tlsErrors = t.join(QStringLiteral(" ; "));
    });
    const int port = url.port(tls ? 443 : 80);
    m_timer.start(handshakeTimeoutMs);
    if (tls) {
        connect(m_sock, &QSslSocket::encrypted, this, &WsClient::onConnected);
        m_sock->connectToHostEncrypted(url.host(), quint16(port));
    } else {
        connect(m_sock, &QAbstractSocket::connected, this, &WsClient::onConnected);
        m_sock->connectToHost(url.host(), quint16(port));
    }
}

void WsClient::onConnected() {
    m_state = State::Handshake;
    m_key = randomBytes(16).toBase64();
    const bool tls = m_url.scheme() == QStringLiteral("wss");
    QString host = m_url.host(QUrl::FullyEncoded);
    if (host.contains(':')) host = QLatin1Char('[') + host + QLatin1Char(']');
    if (m_url.port() > 0 && m_url.port() != (tls ? 443 : 80)) host += QLatin1Char(':') + QString::number(m_url.port());
    QByteArray path = m_url.path(QUrl::FullyEncoded).toUtf8();
    if (path.isEmpty()) path = "/";
    if (m_url.hasQuery()) path += '?' + m_url.query(QUrl::FullyEncoded).toUtf8();
    QByteArray req = "GET " + path + " HTTP/1.1\r\n";
    req += "Host: " + host.toUtf8() + "\r\n";
    req += "Upgrade: websocket\r\nConnection: Upgrade\r\n";
    req += "Sec-WebSocket-Key: " + m_key + "\r\nSec-WebSocket-Version: 13\r\n";
    req += "User-Agent: VLCAD\r\n";
    for (const auto& h : m_headers) req += h.first + ": " + h.second + "\r\n";
    req += "\r\n";
    m_sock->write(req);
}

void WsClient::onReadyRead() {
    if (!m_sock) return;
    const QScopedValueRollback<bool> reading(m_reading, true);
    m_buf += m_sock->readAll();
    if (m_state == State::Handshake) {
        const qsizetype end = m_buf.indexOf("\r\n\r\n");
        if (end < 0) {
            if (m_buf.size() > 65536) finish(1006, vt("réponse du serveur illisible"));
            return;
        }
        const QByteArray head = m_buf.left(end);
        m_buf.remove(0, end + 4);
        const QList<QByteArray> lines = head.split('\n');
        const QList<QByteArray> status = lines.value(0).trimmed().split(' ');
        const int code = status.value(1).toInt();
        QByteArray accept, upgrade;
        for (int i = 1; i < lines.size(); ++i) {
            const qsizetype c = lines[i].indexOf(':');
            if (c <= 0) continue;
            const QByteArray name = lines[i].left(c).trimmed().toLower();
            const QByteArray value = lines[i].mid(c + 1).trimmed();
            if (name == "sec-websocket-accept") accept = value;
            else if (name == "upgrade") upgrade = value.toLower();
        }
        if (code != 101) {
            finish(1006, vt("le serveur a refusé la connexion (HTTP %1)").arg(code), code);
            return;
        }
        if (accept != acceptKey(m_key) || upgrade != "websocket") {
            finish(1006, vt("réponse WebSocket du serveur invalide"));
            return;
        }
        m_timer.stop();
        m_state = State::Open;
        emit opened();
        if (m_state != State::Open && m_state != State::Closing) return;   // fermé pendant le signal
    }
    if (m_state == State::Open || m_state == State::Closing) processFrames();
}

void WsClient::processFrames() {
    while (m_state == State::Open || m_state == State::Closing) {
        if (m_buf.size() < 2) return;
        const auto b0 = quint8(m_buf[0]), b1 = quint8(m_buf[1]);
        const bool fin = b0 & 0x80;
        const int opcode = b0 & 0x0F;
        const bool masked = b1 & 0x80;
        quint64 len = b1 & 0x7F;
        qsizetype pos = 2;
        if (len == 126) {
            if (m_buf.size() < 4) return;
            len = (quint64(quint8(m_buf[2])) << 8) | quint8(m_buf[3]);
            pos = 4;
        } else if (len == 127) {
            if (m_buf.size() < 10) return;
            len = 0;
            for (int i = 0; i < 8; ++i) len = (len << 8) | quint8(m_buf[2 + i]);
            pos = 10;
        }
        if (len > quint64(m_maxMessage) + 16) {
            close(1009, vt("message trop grand"));
            m_buf.clear();
            return;
        }
        const qsizetype need = pos + (masked ? 4 : 0) + qsizetype(len);
        if (m_buf.size() < need) return;
        QByteArray payload = m_buf.mid(pos + (masked ? 4 : 0), qsizetype(len));
        if (masked) {
            const QByteArray k = m_buf.mid(pos, 4);
            for (qsizetype i = 0; i < payload.size(); ++i) payload[i] = char(payload[i] ^ k[i % 4]);
        }
        m_buf.remove(0, need);
        handleFrame(opcode, fin, payload);
    }
}

void WsClient::handleFrame(int opcode, bool fin, const QByteArray& payload) {
    switch (opcode) {
    case kPing:
        sendFrame(kPong, payload);
        return;
    case kPong:
        emit pongReceived();
        return;
    case kClose: {
        int code = 1005;
        QString reason;
        if (payload.size() >= 2) {
            code = (quint8(payload[0]) << 8) | quint8(payload[1]);
            reason = QString::fromUtf8(payload.mid(2));
        }
        // Code et motif retenus AVANT l'écho : si l'écriture de l'écho échoue (serveur déjà parti, fréquent sous
        // Windows et macOS), l'erreur de socket termine avec ce code et non avec 1006 « connexion coupée ».
        const bool echoBack = m_state == State::Open;
        m_closeCode = code;
        m_closeReason = reason;
        m_state = State::Closing;
        if (echoBack) {   // fermeture demandée par le serveur : on répond avec le même code
            QByteArray echo;
            echo.append(char((code >> 8) & 0xFF));
            echo.append(char(code & 0xFF));
            if (code != 1005) sendFrame(kClose, echo);
            if (m_sock) m_sock->flush();   // l'écriture peut avoir échoué et déjà tout fermé (m_sock nul)
        }
        finish(code, reason);
        return;
    }
    case kText:
    case kBinary:
        if (m_fragOpcode != 0) {
            close(1002, vt("trame inattendue"));
            return;
        }
        if (fin) {
            if (opcode == kText) emit textReceived(QString::fromUtf8(payload));
            return;   // trames binaires : non utilisées par le protocole, ignorées
        }
        m_fragOpcode = opcode;
        m_fragments = payload;
        return;
    case kContinuation:
        if (m_fragOpcode == 0) {
            close(1002, vt("suite de message inattendue"));
            return;
        }
        m_fragments += payload;
        if (m_fragments.size() > m_maxMessage) {
            close(1009, vt("message trop grand"));
            return;
        }
        if (fin) {
            const QByteArray all = m_fragments;
            const int op = m_fragOpcode;
            m_fragments.clear();
            m_fragOpcode = 0;
            if (op == kText) emit textReceived(QString::fromUtf8(all));
        }
        return;
    default:
        close(1002, vt("type de trame inconnu"));
    }
}

void WsClient::sendFrame(int opcode, const QByteArray& payload) {
    if (!m_sock || m_sock->state() != QAbstractSocket::ConnectedState) return;
    m_sock->write(encodeFrame(opcode, payload, randomBytes(4)));   // le client masque toujours (RFC 6455 § 5.3)
}

bool WsClient::sendText(const QString& text) {
    if (m_state != State::Open) return false;
    sendFrame(kText, text.toUtf8());
    return true;
}

void WsClient::ping(const QByteArray& payload) {
    if (m_state == State::Open) sendFrame(kPing, payload.left(125));
}

void WsClient::close(int code, const QString& reason) {
    if (m_state == State::Open) {
        QByteArray p;
        p.append(char((code >> 8) & 0xFF));
        p.append(char(code & 0xFF));
        p.append(reason.toUtf8().left(120));
        m_state = State::Closing;   // avant l'envoi : une erreur d'écriture termine alors avec ce code
        m_closeCode = code;
        m_closeReason = reason;
        sendFrame(kClose, p);
        if (m_state == State::Done) return;   // écriture impossible : connexion déjà terminée (closed émis une fois)
        m_timer.start(3000);
        return;
    }
    if (m_state == State::Connecting || m_state == State::Handshake) finish(code, reason);
}

void WsClient::abort() {
    if (m_state != State::Done && m_state != State::Idle) finish(1006, vt("connexion interrompue"));
}

// Données déjà reçues mais pas encore lues (la trame de fermeture du serveur, par exemple) : traitées avant de
// conclure à une coupure. Sous Windows, l'erreur « hôte distant fermé » peut arriver avant le signal readyRead.
void WsClient::drainPending() {
    if (m_reading) return;   // déjà en lecture (erreur émise pendant l'envoi d'une réponse) : la boucle en cours poursuit
    if (m_sock && m_sock->bytesAvailable() > 0 && (m_state == State::Handshake || m_state == State::Open || m_state == State::Closing))
        onReadyRead();
}

void WsClient::onSocketError() {
    if (m_state == State::Done) return;
    const QAbstractSocket::SocketError err = m_sock->error();
    drainPending();
    if (m_state == State::Done) return;
    if (m_state == State::Closing) {   // fermeture déjà engagée : le code de fermeture prime sur l'erreur de socket
        finish(m_closeCode, m_closeReason);
        return;
    }
    const bool tls = !m_tlsErrors.isEmpty() || m_sock->error() == QAbstractSocket::SslHandshakeFailedError;
    finish(1006, !m_tlsErrors.isEmpty() ? m_tlsErrors : m_sock->errorString(), 0, tls);
}

void WsClient::finish(int code, const QString& reason, int httpStatus, bool tls) {
    if (m_state == State::Done) return;
    m_state = State::Done;
    m_timer.stop();
    if (m_sock) {
        m_sock->disconnect(this);
        m_sock->abort();
        m_sock->deleteLater();
        m_sock = nullptr;
    }
    emit closed(code, reason, httpStatus, tls);
}

} // namespace cao::ai
