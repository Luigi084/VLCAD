// IA personnalisée : adresses, déclarations d'outils, validation, client WebSocket et protocole complet face à un faux
// serveur conforme au document « Protocole de connexion VLCAD ↔ IA locale personnalisée — version 1 » (en processus).
#include <cstdio>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QPointer>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>

#include "ai/CustomAi.h"
#include "ai/WsClient.h"

using namespace cao::ai;

// Machines d'intégration continue (runner Windows surtout) parfois lentes : marge de 15 s au lieu des 5 s par défaut.
// Un test qui passe n'attend pas plus longtemps (QTRY sort dès que la condition est vraie).
#define QTRY_COMPARE_WITH_TIMEOUT_15(a, b) QTRY_COMPARE_WITH_TIMEOUT(a, b, 15000)
#define QTRY_VERIFY_WITH_TIMEOUT_15(c) QTRY_VERIFY_WITH_TIMEOUT(c, 15000)

namespace {

QByteArray serverFrame(int opcode, const QByteArray& payload, bool fin = true) {
    QByteArray f = WsClient::encodeFrame(opcode, payload, {});
    if (!fin) f[0] = char(f[0] & 0x7F);
    return f;
}

// Faux serveur : HTTP (login, logout, health, fichiers) et WebSocket sur /api/v1/ws, sur 127.0.0.1.
class FakeServer : public QObject {
public:
    struct Conn {
        QByteArray buf;
        bool ws = false;
        bool closing = false;   // fermeture envoyée par le serveur, en attente de l'écho du client
        QByteArray authHeader;
    };
    QTcpServer srv;
    QString token = QStringLiteral("ial_jeton_de_test");
    QString password = QStringLiteral("secret");
    bool mutePongs = false;
    bool badSha = false;
    int wsOpened = 0;
    QList<QJsonObject> received;          // messages WebSocket reçus du client
    QList<QByteArray> loginBodies;
    QMap<QString, QByteArray> files;
    QMap<QString, QString> fileNames;
    QPointer<QTcpSocket> last;            // dernière connexion WebSocket
    std::map<QTcpSocket*, Conn> conns;
    std::function<void(QTcpSocket*, const QJsonObject&)> onMessage;

    FakeServer() {
        QVERIFY(srv.listen(QHostAddress::LocalHost, 0));
        connect(&srv, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* s = srv.nextPendingConnection()) {
                conns[s] = Conn{};
                connect(s, &QTcpSocket::readyRead, this, [this, s] { onRead(s); });
                // Effacé seulement à la destruction (différée) : sous Windows, flush() + disconnectFromHost() émettent
                // disconnected tout de suite, pendant que onRead / wsFrames utilisent encore conns[s].
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
                connect(s, &QObject::destroyed, this, [this, s] { conns.erase(s); });
            }
        });
    }
    ~FakeServer() override {
        for (auto& kv : conns) kv.first->disconnect(this);   // les sockets meurent avec srv, après conns
        conns.clear();
    }
    QString base() const { return QStringLiteral("http://127.0.0.1:%1").arg(srv.serverPort()); }

    void send(QTcpSocket* s, const QJsonObject& o, bool fragmented = false) {
        const QByteArray p = QJsonDocument(o).toJson(QJsonDocument::Compact);
        if (!fragmented || p.size() < 4) {
            s->write(serverFrame(1, p));
            return;
        }
        const qsizetype h = p.size() / 2;
        s->write(serverFrame(1, p.left(h), false));
        s->write(serverFrame(9, "keep"));   // ping entre deux fragments (autorisé par la RFC)
        s->write(serverFrame(0, p.mid(h), true));
    }
    // hard = true : connexion coupée net (RST) juste après la trame de fermeture, sans attendre l'écho du client.
    void closeWs(QTcpSocket* s, int code, bool hard = false) {
        QByteArray p;
        p.append(char(code >> 8));
        p.append(char(code & 0xFF));
        s->write(serverFrame(8, p));
        s->flush();
        if (hard) {
            s->waitForBytesWritten(1000);
            s->abort();
            return;
        }
        // Comme un vrai serveur (RFC 6455 § 7.1.1) : la connexion TCP n'est fermée qu'après l'écho du client.
        // Fermer tout de suite, avec un ping du client encore non lu, envoie un RST sous Windows : le client
        // perd alors la trame de fermeture qu'il n'avait pas encore lue (faux échec de fullSession en CI).
        conns[s].closing = true;
        QPointer<QTcpSocket> guard(s);
        QTimer::singleShot(2000, this, [guard] { if (guard) guard->disconnectFromHost(); });   // client muet
    }

private:
    static void reply(QTcpSocket* s, int status, const QByteArray& body, const QList<QByteArray>& extra = {}) {
        QByteArray r = "HTTP/1.1 " + QByteArray::number(status) + " X\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n";
        for (const QByteArray& h : extra) r += h + "\r\n";
        r += "\r\n" + body;
        s->write(r);
        s->disconnectFromHost();
    }

    void onRead(QTcpSocket* s) {
        Conn& c = conns[s];
        c.buf += s->readAll();
        if (c.ws) {
            wsFrames(s, c);
            return;
        }
        const qsizetype end = c.buf.indexOf("\r\n\r\n");
        if (end < 0) return;
        const QByteArray head = c.buf.left(end);
        QMap<QByteArray, QByteArray> h;
        const QList<QByteArray> lines = head.split('\n');
        for (int i = 1; i < lines.size(); ++i) {
            const qsizetype k = lines[i].indexOf(':');
            if (k > 0) h[lines[i].left(k).trimmed().toLower()] = lines[i].mid(k + 1).trimmed();
        }
        const qsizetype len = h.value("content-length").toLongLong();
        if (c.buf.size() < end + 4 + len) return;
        const QByteArray body = c.buf.mid(end + 4, len);
        c.buf.clear();
        const QList<QByteArray> rl = lines[0].trimmed().split(' ');
        const QByteArray method = rl.value(0), path = rl.value(1);
        const bool authOk = h.value("authorization") == "Bearer " + token.toUtf8();
        if (path == "/api/v1/ws") {
            if (!authOk) { reply(s, 401, "{\"error\":\"unauthorized\"}"); return; }
            const QByteArray accept = WsClient::acceptKey(h.value("sec-websocket-key"));
            s->write("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + accept + "\r\n\r\n");
            c.ws = true;
            c.authHeader = h.value("authorization");
            last = s;
            ++wsOpened;
            return;
        }
        if (path == "/api/v1/auth/login" && method == "POST") {
            loginBodies << body;
            const QJsonObject o = QJsonDocument::fromJson(body).object();
            if (o.value("password").toString() == password && o.value("mode").toString() == "device")
                reply(s, 200, QJsonDocument(QJsonObject{{"token", token}, {"user", o.value("user")}}).toJson(QJsonDocument::Compact));
            else reply(s, 401, "{\"error\":\"invalid_credentials\"}");
            return;
        }
        if (!authOk) { reply(s, 401, "{\"error\":\"unauthorized\"}"); return; }
        if (path == "/api/v1/health") {
            reply(s, 200, "{\"status\":\"ok\",\"protocol\":[1],\"server\":\"IA locale\",\"model\":\"qwen-test\",\"llm\":\"ok\",\"user\":\"luigi\"}");
            return;
        }
        if (path == "/api/v1/auth/logout") { token = QStringLiteral("revoked"); reply(s, 200, "{}"); return; }
        if (path == "/api/v1/files" && method == "POST") {
            const QByteArray ct = h.value("content-type");
            const QByteArray boundary = "--" + ct.mid(ct.indexOf("boundary=") + 9).replace("\"", "");
            const qsizetype fp = body.indexOf("name=\"file\"");
            const qsizetype nameAt = body.indexOf("filename=\"", fp) + 10;
            const QString name = QString::fromUtf8(body.mid(nameAt, body.indexOf('"', nameAt) - nameAt));
            const qsizetype start = body.indexOf("\r\n\r\n", fp) + 4;
            const QByteArray data = body.mid(start, body.indexOf("\r\n" + boundary, start) - start);
            const QString id = QStringLiteral("f_%1").arg(files.size() + 1);
            files[id] = data;
            fileNames[id] = name;
            const QString sha = QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
            reply(s, 201, QJsonDocument(QJsonObject{{"file_id", id}, {"name", name}, {"size", data.size()}, {"sha256", sha}}).toJson(QJsonDocument::Compact));
            return;
        }
        if (path.startsWith("/api/v1/files/")) {
            const QString id = QString::fromUtf8(path.mid(14));
            if (!files.contains(id)) { reply(s, 404, "{}"); return; }
            QByteArray sha = QCryptographicHash::hash(files[id], QCryptographicHash::Sha256).toHex();
            if (badSha) sha[0] = sha[0] == 'a' ? 'b' : 'a';
            reply(s, 200, files[id], {"Content-Disposition: attachment; filename=\"" + fileNames[id].toUtf8() + "\"", "X-Content-SHA256: " + sha});
            return;
        }
        reply(s, 404, "{}");
    }

    void wsFrames(QTcpSocket* s, Conn& c) {
        while (c.buf.size() >= 2) {
            const int op = quint8(c.buf[0]) & 0x0F;
            const bool masked = quint8(c.buf[1]) & 0x80;
            quint64 len = quint8(c.buf[1]) & 0x7F;
            qsizetype pos = 2;
            if (len == 126) { if (c.buf.size() < 4) return; len = (quint8(c.buf[2]) << 8) | quint8(c.buf[3]); pos = 4; }
            else if (len == 127) { if (c.buf.size() < 10) return; len = 0; for (int i = 0; i < 8; ++i) len = (len << 8) | quint8(c.buf[2 + i]); pos = 10; }
            QVERIFY2(masked, "le client doit masquer ses trames");
            if (c.buf.size() < pos + 4 + qsizetype(len)) return;
            const QByteArray key = c.buf.mid(pos, 4);
            QByteArray p = c.buf.mid(pos + 4, qsizetype(len));
            for (qsizetype i = 0; i < p.size(); ++i) p[i] = char(p[i] ^ key[i % 4]);
            c.buf.remove(0, pos + 4 + qsizetype(len));
            if (op == 8) {
                if (!c.closing) s->write(serverFrame(8, p.left(2)));   // fermeture demandée par le client : écho
                s->disconnectFromHost();
                return;
            }
            if (c.closing) continue;   // après notre trame de fermeture : on lit encore, sans répondre
            if (op == 9) { if (!mutePongs) s->write(serverFrame(10, p)); continue; }
            if (op == 1) {
                const QJsonObject o = QJsonDocument::fromJson(p).object();
                received << o;
                if (onMessage) onMessage(s, o);
            }
        }
    }
};

QJsonObject welcome(int ping = 20) {
    return QJsonObject{{"type", "welcome"}, {"protocol", 1}, {"session_id", "s_1"}, {"user", "luigi"},
                       {"server", QJsonObject{{"name", "IA locale"}, {"model", "qwen-test"}}},
                       {"limits", QJsonObject{{"max_frame_bytes", 1048576}, {"max_upload_bytes", 524288000}, {"max_tool_result_bytes", 2000},
                                              {"default_tool_timeout_s", 60}, {"ping_interval_s", ping}}},
                       {"tools_accepted", QJsonArray{}}, {"tools_rejected", QJsonArray{}}};
}

QJsonObject ev(const QString& type, qint64 seq, QJsonObject extra = {}) {
    extra.insert("type", type);
    extra.insert("seq", double(seq));
    extra.insert("conversation_id", "c_1");
    extra.insert("turn_id", "t_1");
    return extra;
}

int countType(const QList<QJsonObject>& l, const QString& t) {
    int n = 0;
    for (const auto& o : l) n += o.value("type").toString() == t;
    return n;
}

} // namespace

class TestCustomAi : public QObject {
    Q_OBJECT
private slots:
    void addressRules() {
        auto a = parseServerAddress("https://ia.mondomaine.fr");
        QVERIFY(a.ok && !a.unencryptedLocal && a.base.toString() == "https://ia.mondomaine.fr");
        a = parseServerAddress("https://mondomaine.fr:8443");
        QVERIFY(a.ok && a.base.port() == 8443);
        QCOMPARE(wsUrl(a.base).toString(), QString("wss://mondomaine.fr:8443/api/v1/ws"));
        a = parseServerAddress("  https://mondomaine.fr/ia/  ");
        QVERIFY(a.ok);
        QCOMPARE(apiUrl(a.base, "/auth/login").toString(), QString("https://mondomaine.fr/ia/api/v1/auth/login"));
        a = parseServerAddress("https://mondomaine.fr:8443/ia");
        QCOMPARE(wsUrl(a.base).toString(), QString("wss://mondomaine.fr:8443/ia/api/v1/ws"));   // exemple du § 4.2
        a = parseServerAddress("https://mondomaine.fr:443");
        QVERIFY(a.ok && a.base.port() == 443);   // port saisi conservé
        a = parseServerAddress("http://192.168.1.106:8000");
        QVERIFY(a.ok && a.unencryptedLocal);
        QCOMPARE(wsUrl(a.base).toString(), QString("ws://192.168.1.106:8000/api/v1/ws"));
        QVERIFY(!parseServerAddress("http://mondomaine.fr").ok);       // http vers l'extérieur refusé
        QVERIFY(!parseServerAddress("http://8.8.8.8:8000").ok);
        QVERIFY(!parseServerAddress("ftp://192.168.1.2").ok);
        QVERIFY(!parseServerAddress("192.168.1.2:8000").ok);          // schéma obligatoire
        QVERIFY(!parseServerAddress("").ok);
        QVERIFY(!parseServerAddress("https://x.fr/?token=1").ok);
        QVERIFY(isPrivateHost("10.1.2.3") && isPrivateHost("172.16.0.1") && isPrivateHost("172.31.255.1") && isPrivateHost("192.168.0.9"));
        QVERIFY(!isPrivateHost("172.15.0.1") && !isPrivateHost("172.32.0.1") && !isPrivateHost("192.169.0.1") && !isPrivateHost("11.0.0.1"));
        QVERIFY(isPrivateHost("localhost") && isPrivateHost("127.0.0.1") && isPrivateHost("::1") && isPrivateHost("fd12::1") && isPrivateHost("[fe80::1]"));
        QVERIFY(!isPrivateHost("ia.mondomaine.fr") && !isPrivateHost("2001:db8::1"));
        QVERIFY(deviceLabel().startsWith(QString::fromUtf8("VLCAD – ")) && deviceLabel().size() <= 80);
    }

    void declarationsValid() {
        const QJsonArray tools = customToolDeclarations();
        QCOMPARE(tools.size(), 38);   // nombre annoncé dans docs/IA_PERSONNALISEE.md (bêta 0.14 : 7 outils de mise en plan)
        const QRegularExpression re("^[a-z][a-z0-9_]{1,47}$");
        const QStringList reserved = {"bash", "python", "web_search", "fetch_url", "generate_image", "read_file", "write_file", "list_files"};
        QSet<QString> names;
        for (const QJsonValue& v : tools) {
            const QJsonObject t = v.toObject();
            const QString n = t.value("name").toString();
            QVERIFY2(re.match(n).hasMatch() && !reserved.contains(n) && !names.contains(n), qPrintable(n));
            names.insert(n);
            const QString d = t.value("description").toString();
            QVERIFY2(!d.isEmpty() && d.size() <= 600, qPrintable(n));
            QVERIFY(QStringList({"read", "modify", "file"}).contains(t.value("effect").toString()));
            QVERIFY(t.value("timeout_s").toInt() >= 1 && t.value("timeout_s").toInt() <= 600);
            QCOMPARE(t.value("parameters").toObject().value("type").toString(), QString("object"));
            QVERIFY(t.value("requires_confirmation").isBool());
        }
        for (const char* n : {"vlcad_notice", "describe_document", "create_extrusion", "get_selection", "capture_view", "import_file", "export_file"})
            QVERIFY2(names.contains(n), n);
        for (const QJsonValue& v : tools)
            if (v.toObject().value("name") == "export_file") QVERIFY(v.toObject().value("requires_confirmation").toBool());
            else if (v.toObject().value("name") == "describe_part") QCOMPARE(v.toObject().value("effect").toString(), QString("read"));
            else if (v.toObject().value("name") == "fillet_edges") QCOMPARE(v.toObject().value("effect").toString(), QString("modify"));
        // Message de taille raisonnable (le hello doit tenir dans une trame de 1 Mio).
        QVERIFY(QJsonDocument(tools).toJson(QJsonDocument::Compact).size() < 100000);
    }

    void argumentValidation() {
        QJsonObject schema;
        for (const QJsonValue& v : customToolDeclarations())
            if (v.toObject().value("name") == "fillet_edges") schema = v.toObject().value("parameters").toObject();
        QVERIFY(validateArguments(schema, QJsonObject{{"part", 1}, {"edges", QJsonArray{1, 2}}, {"radius", 2.5}}).isEmpty());
        QVERIFY(validateArguments(schema, QJsonObject{{"part", 1}, {"edges", QJsonArray{1}}}).contains("radius"));
        QVERIFY(validateArguments(schema, QJsonObject{{"part", 1.5}, {"edges", QJsonArray{1}}, {"radius", 1}}).contains("entier"));
        QVERIFY(validateArguments(schema, QJsonObject{{"part", 1}, {"edges", QJsonArray{"E1"}}, {"radius", 1}}).contains("edges[0]"));
        QVERIFY(validateArguments(schema, QJsonArray{}).contains("objet"));
        for (const QJsonValue& v : customToolDeclarations())
            if (v.toObject().value("name") == "create_extrusion") schema = v.toObject().value("parameters").toObject();
        // « plane » sans type : chaîne ou objet acceptés.
        QVERIFY(validateArguments(schema, QJsonObject{{"plane", "Dessus"}, {"profiles", QJsonArray{}}, {"end", QJsonObject{}}}).isEmpty());
        QVERIFY(validateArguments(schema, QJsonObject{{"plane", QJsonObject{{"part", 1}, {"face", 3}}}, {"profiles", QJsonArray{}}, {"end", QJsonObject{}}}).isEmpty());
        QVERIFY(validateArguments(schema, QJsonObject{{"plane", "Dessus"}, {"profiles", QJsonArray{}}, {"end", QJsonObject{}}, {"operation", "percer"}}).contains("new"));
        for (const QJsonValue& v : customToolDeclarations())
            if (v.toObject().value("name") == "capture_view") schema = v.toObject().value("parameters").toObject();
        QVERIFY(validateArguments(schema, QJsonObject{{"width", 4000}}).contains("1024"));
        const QJsonObject closedSchema{{"type", "object"}, {"properties", QJsonObject{{"a", QJsonObject{{"type", "string"}}}}}, {"additionalProperties", false}};
        QVERIFY(validateArguments(closedSchema, QJsonObject{{"b", 1}}).contains("inconnu"));
    }

    void reconnectDelays() {
        const int expected[] = {1000, 2000, 4000, 8000, 16000, 30000, 30000, 30000};
        for (int i = 0; i < 8; ++i) {
            QCOMPARE(reconnectDelayMs(i + 1, 0.5), expected[i]);
            QCOMPARE(reconnectDelayMs(i + 1, 0.0), int(expected[i] * 0.8));
            QCOMPARE(reconnectDelayMs(i + 1, 1.0), int(expected[i] * 1.2));
        }
    }

    void frameEncoding() {
        QCOMPARE(WsClient::acceptKey("dGhlIHNhbXBsZSBub25jZQ=="), QByteArray("s3pPLMBiTxaQ9kYGzzhZRbK+xOo="));   // RFC 6455 § 1.3
        for (int n : {0, 10, 125, 126, 300, 65535, 65536, 70000}) {
            const QByteArray payload(n, 'x');
            const QByteArray f = WsClient::encodeFrame(1, payload, "abcd");
            const int header = n < 126 ? 2 : (n <= 65535 ? 4 : 10);
            QCOMPARE(f.size(), header + 4 + n);
            QVERIFY(quint8(f[1]) & 0x80);
        }
    }

    void fullSession() {
        FakeServer fs;
        CustomAiClient c;
        c.setServer(parseServerAddress(fs.base()).base);
        c.setClientInfo(QJsonObject{{"name", "VLCAD"}, {"version", "0.0.31"}});
        c.setTools(customToolDeclarations());
        // Mauvais mot de passe, puis le bon : jeton d'appareil reçu, mot de passe jamais conservé.
        HttpResult got;
        bool done = false;
        c.login("luigi", "faux", [&](const HttpResult& h) { got = h; done = true; });
        QTRY_VERIFY_WITH_TIMEOUT_15(done);
        QCOMPARE(got.status, 401);
        QVERIFY(!c.hasToken());
        done = false;
        c.login("luigi", "secret", [&](const HttpResult& h) { got = h; done = true; });
        QTRY_VERIFY_WITH_TIMEOUT_15(done);
        QCOMPARE(got.status, 200);
        QVERIFY(c.hasToken());
        const QJsonObject lb = QJsonDocument::fromJson(fs.loginBodies.last()).object();
        QVERIFY(lb.value("device_label").toString().startsWith(QString::fromUtf8("VLCAD – ")) && lb.value("mode") == "device");
        done = false;
        c.health([&](const HttpResult& h) { got = h; done = true; });
        QTRY_VERIFY_WITH_TIMEOUT_15(done);
        QVERIFY(got.status == 200 && got.json.value("protocol").toArray().contains(1) && got.json.value("user") == "luigi");

        fs.onMessage = [&](QTcpSocket* s, const QJsonObject& m) {
            const QString t = m.value("type").toString();
            if (t == "hello") fs.send(s, welcome());
            else if (t == "conversation.create")
                fs.send(s, QJsonObject{{"type", "conversation.ready"}, {"request_id", m.value("request_id")}, {"conversation_id", "c_1"},
                                       {"title", m.value("title")}, {"last_seq", 0}, {"turn_in_progress", false}});
            else if (t == "message.send") {
                fs.send(s, ev("turn.started", 1, {{"request_id", m.value("request_id")}}));
                fs.send(s, ev("assistant.delta", 2, {{"text", "Je regarde "}}), true);   // trame fragmentée
                fs.send(s, ev("tool.call", 3, {{"call_id", "call_1"}, {"name", "describe_document"}, {"arguments", QJsonObject{}}, {"deadline_s", 30}}));
            } else if (t == "tool.result") {
                fs.send(s, ev("activity", 4, {{"tool", "describe_document"}, {"label", "Lecture"}, {"state", "finished"}}));
                fs.send(s, ev("assistant.message", 5, {{"text", "Document **vide**."}}));
                fs.send(s, ev("turn.finished", 6, {{"stop_reason", "completed"}, {"usage", QJsonObject{{"prompt_tokens", 10}}}}));
            }
        };
        QSignalSpy ready(&c, &CustomAiClient::welcomed);
        QSignalSpy events(&c, &CustomAiClient::conversationEvent);
        QSignalSpy calls(&c, &CustomAiClient::toolCall);
        QSignalSpy convs(&c, &CustomAiClient::conversationReady);
        connect(&c, &CustomAiClient::toolCall, &c, [&](const QJsonObject& call) {
            c.sendToolResult(call.value("call_id").toString(), QJsonObject{{"ok", true}, {"content", QJsonObject{{"text", QString(5000, 'z')}}}, {"summary", "lu"}});
        });
        c.connectToServer();
        QTRY_COMPARE_WITH_TIMEOUT_15(ready.count(), 1);
        QCOMPARE(c.state(), ConnState::Ready);
        // hello : premier message, protocole [1], outils, jeton dans l'en-tête (jamais dans l'URL).
        QCOMPARE(fs.received.first().value("type").toString(), QString("hello"));
        QCOMPARE(fs.received.first().value("protocol").toArray(), QJsonArray{1});
        QVERIFY(fs.received.first().value("tools").toArray().size() >= 20);
        QCOMPARE(fs.conns[fs.last.data()].authHeader, QByteArray("Bearer ial_jeton_de_test"));
        QVERIFY(!c.createConversation("Support moteur").isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT_15(convs.count(), 1);
        QString rid;
        QVERIFY(c.sendMessage("c_1", "Que contient le document ?", QJsonObject{{"document", QJsonValue::Null}}, {}, &rid));
        QTRY_COMPARE_WITH_TIMEOUT_15(events.count(), 5);
        QCOMPARE(calls.count(), 1);
        const QStringList order = {"turn.started", "assistant.delta", "activity", "assistant.message", "turn.finished"};
        for (int i = 0; i < 5; ++i) QCOMPARE(events.at(i).at(0).toJsonObject().value("type").toString(), order[i]);
        QCOMPARE(events.at(1).at(0).toJsonObject().value("text").toString(), QString("Je regarde "));
        const QJsonObject res = fs.received.at(fs.received.size() - 1);
        QCOMPARE(res.value("type").toString(), QString("tool.result"));
        QCOMPARE(res.value("call_id").toString(), QString("call_1"));
        // max_tool_result_bytes = 2000 dans welcome : contenu tronqué pour tenir.
        QVERIFY(QJsonDocument(res.value("content").toObject()).toJson(QJsonDocument::Compact).size() <= 2000);
        QVERIFY(res.value("content").toObject().value("truncated").toBool());
        QCOMPARE(fs.received.at(fs.received.size() - 2).value("request_id").toString(), rid);
        QCOMPARE(c.lastSeq("c_1"), qint64(6));

        // Coupure brutale : reconnexion automatique, hello complet, reprise après le seq 6. Le serveur rejoue 5, 6, 7
        // (5 et 6 déjà traités : ignorés ; 7 = tool.call rejoué : jamais exécuté), puis 8 en direct est exécuté.
        fs.onMessage = [&](QTcpSocket* s, const QJsonObject& m) {
            const QString t = m.value("type").toString();
            if (t == "hello") fs.send(s, welcome());
            else if (t == "conversation.resume") {
                QCOMPARE(m.value("after_seq").toInt(), 6);
                fs.send(s, QJsonObject{{"type", "conversation.ready"}, {"request_id", m.value("request_id")}, {"conversation_id", "c_1"},
                                       {"last_seq", 7}, {"turn_in_progress", true}});
                fs.send(s, ev("assistant.message", 5, {{"text", "doublon"}}));
                fs.send(s, ev("turn.finished", 6, {{"stop_reason", "completed"}}));
                fs.send(s, ev("tool.call", 7, {{"call_id", "call_rejoue"}, {"name", "describe_document"}, {"arguments", QJsonObject{}}}));
                fs.send(s, ev("tool.call", 8, {{"call_id", "call_direct"}, {"name", "describe_document"}, {"arguments", QJsonObject{}}}));
            }
        };
        const int helloBefore = countType(fs.received, "hello");
        QSignalSpy states(&c, &CustomAiClient::stateChanged);
        fs.last->abort();
        QTRY_VERIFY_WITH_TIMEOUT(c.state() == ConnState::Reconnecting, 8000);
        QTRY_COMPARE_WITH_TIMEOUT(countType(fs.received, "hello"), helloBefore + 1, 15000);
        QTRY_COMPARE_WITH_TIMEOUT(calls.count(), 2, 10000);
        QCOMPARE(calls.at(1).at(0).toJsonObject().value("call_id").toString(), QString("call_direct"));
        QCOMPARE(events.count(), 5);   // aucun doublon
        QCOMPARE(c.lastSeq("c_1"), qint64(8));
        QVERIFY(c.state() == ConnState::Ready && c.attempt() == 0);

        // Jeton révoqué : fermeture 4001, session expirée, aucune reconnexion.
        QSignalSpy expired(&c, &CustomAiClient::sessionExpired);
        const int opened = fs.wsOpened;
        fs.closeWs(fs.last, 4001);
        QTRY_COMPARE_WITH_TIMEOUT_15(expired.count(), 1);
        QCOMPARE(c.state(), ConnState::Expired);
        QVERIFY(!c.hasToken());
        QTest::qWait(2500);
        QCOMPARE(fs.wsOpened, opened);
    }

    void handshakeRefusedAndProtocol() {
        FakeServer fs;
        CustomAiClient c;
        c.setServer(parseServerAddress(fs.base()).base);
        c.setToken("ial_mauvais");
        QSignalSpy expired(&c, &CustomAiClient::sessionExpired);
        c.connectToServer();
        QTRY_COMPARE_WITH_TIMEOUT_15(expired.count(), 1);   // 401 à la poignée de main = jeton refusé
        QCOMPARE(c.state(), ConnState::Expired);
        // Version refusée par le serveur (4002) : pas de reconnexion.
        c.setToken(fs.token);
        QSignalSpy mismatch(&c, &CustomAiClient::protocolMismatch);
        fs.onMessage = [&](QTcpSocket* s, const QJsonObject& m) { if (m.value("type") == "hello") fs.closeWs(s, 4002); };
        c.connectToServer();
        QTRY_COMPARE_WITH_TIMEOUT_15(mismatch.count(), 1);
        QCOMPARE(c.state(), ConnState::Offline);
        // Fermeture 1001 (serveur en cours d'arrêt) : reconnexion ; JSON invalide et type inconnu ignorés sans coupure.
        int hellos = 0;
        fs.onMessage = [&](QTcpSocket* s, const QJsonObject& m) {
            if (m.value("type") != "hello") return;
            fs.send(s, welcome());
            s->write(serverFrame(1, "{pas du json"));
            fs.send(s, QJsonObject{{"type", "nouveau.type"}, {"x", 1}});
            if (++hellos == 1) fs.closeWs(s, 1001);
        };
        c.connectToServer();
        QTRY_COMPARE_WITH_TIMEOUT(hellos, 2, 15000);
        QTRY_COMPARE_WITH_TIMEOUT_15(c.state(), ConnState::Ready);
        // Déconnexion volontaire : fermeture 1000, état hors ligne, pas de reconnexion.
        c.disconnectFromServer();
        QCOMPARE(c.state(), ConnState::Offline);
        QTest::qWait(1500);
        QCOMPARE(hellos, 2);
    }

    // § 6.1 (révision 3) : seq croissants mais avec des trous ; au rejeu, fragments fusionnés et assistant.thinking supprimés.
    void seqGapsAndMergedReplay() {
        FakeServer fs;
        CustomAiClient c;
        c.setServer(parseServerAddress(fs.base()).base);
        c.setToken(fs.token);
        int hellos = 0;
        fs.onMessage = [&](QTcpSocket* s, const QJsonObject& m) {
            const QString t = m.value("type").toString();
            if (t == "hello") { ++hellos; fs.send(s, welcome()); }
            else if (t == "conversation.create") {
                fs.send(s, QJsonObject{{"type", "conversation.ready"}, {"request_id", m.value("request_id")}, {"conversation_id", "c_1"}, {"last_seq", 0}, {"turn_in_progress", false}});
            } else if (t == "message.send") {
                fs.send(s, ev("turn.started", 3));
                fs.send(s, ev("user.message", 4, {{"text", "salut"}}));   // révision 4
                fs.send(s, ev("assistant.thinking", 6, {{"tokens", 100}, {"state", "running"}}));
                fs.send(s, ev("assistant.delta", 10, {{"text", "Bon"}}));
                s->flush();
                s->disconnectFromHost();   // coupure au milieu du tour (sans trame de fermeture : connexion perdue)
            } else if (t == "conversation.resume") {
                QCOMPARE(m.value("after_seq").toInt(), 10);
                // Tour terminé pendant la coupure : le serveur a fusionné les fragments (seq 12) et supprimé thinking.
                fs.send(s, QJsonObject{{"type", "conversation.ready"}, {"request_id", m.value("request_id")}, {"conversation_id", "c_1"}, {"last_seq", 20}, {"turn_in_progress", false}});
                fs.send(s, ev("turn.started", 3));
                fs.send(s, ev("assistant.delta", 12, {{"text", "Bonjour tout le monde"}}));
                fs.send(s, ev("assistant.message", 19, {{"text", "Bonjour tout le monde."}}));
                fs.send(s, ev("turn.finished", 20, {{"stop_reason", "completed"}}));
            }
        };
        QSignalSpy events(&c, &CustomAiClient::conversationEvent);
        c.connectToServer();
        QTRY_COMPARE_WITH_TIMEOUT_15(c.state(), ConnState::Ready);
        c.createConversation("t");
        QTRY_COMPARE_WITH_TIMEOUT_15(c.lastSeq("c_1"), qint64(0));
        QTest::qWait(100);
        QVERIFY(c.sendMessage("c_1", "salut", {}, {}));
        QTRY_COMPARE_WITH_TIMEOUT(events.count(), 7, 15000);   // 3, 4, 6, 10 en direct ; 12, 19, 20 rejoués (3 ignoré)
        QStringList types;
        for (const auto& e : events) types << e.at(0).toJsonObject().value("type").toString();
        QCOMPARE(types, QStringList({"turn.started", "user.message", "assistant.thinking", "assistant.delta", "assistant.delta", "assistant.message", "turn.finished"}));
        QVERIFY(!events.at(1).at(1).toBool() && events.at(4).at(1).toBool() && events.at(6).at(1).toBool());   // direct / rejoués
        QCOMPARE(c.lastSeq("c_1"), qint64(20));
        QCOMPARE(hellos, 2);
    }

    void editAndComplement() {   // révisions 5 à 9 : file d'attente, modification d'un message, compléments
        FakeServer fs;
        CustomAiClient c;
        c.setServer(parseServerAddress(fs.base()).base);
        c.setToken(fs.token);
        QList<QJsonObject> received;
        fs.onMessage = [&](QTcpSocket* s, const QJsonObject& m) {
            const QString t = m.value("type").toString();
            received << m;
            if (t == "hello") {
                QJsonObject w = welcome();
                w.insert("display_name", "Luigi Laplace");   // révision 8
                fs.send(s, w);
            } else if (t == "conversation.create") {
                fs.send(s, QJsonObject{{"type", "conversation.ready"}, {"request_id", m.value("request_id")}, {"conversation_id", "c_1"}, {"last_seq", 0}, {"turn_in_progress", false}});
            } else if (t == "message.send") {
                fs.send(s, ev("turn.started", 1, {{"request_id", m.value("request_id")}}));
                fs.send(s, ev("user.message", 2, {{"text", "trou Ø8"}, {"request_id", m.value("request_id")}}));
                fs.send(s, ev("turn.queued", 3, {{"ahead", 2}, {"reason", "busy"}}));
                fs.send(s, ev("turn.dequeued", 4));
            } else if (t == "message.complement") {
                fs.send(s, QJsonObject{{"type", "message.complement.result"}, {"request_id", m.value("request_id")}, {"conversation_id", "c_1"},
                                       {"mode", "complement"}, {"complement_id", "k_1"}});
                fs.send(s, ev("user.complement", 5, {{"id", "k_1"}, {"text", m.value("text")}, {"state", "queued"}}));
                fs.send(s, ev("user.complement", 6, {{"id", "k_1"}, {"text", m.value("text")}, {"state", "read"}}));
                fs.send(s, ev("assistant.message", 7, {{"text", "Fait."}}));
                fs.send(s, ev("turn.finished", 8, {{"stop_reason", "completed"}}));
            } else if (t == "message.edit") {
                if (m.value("turn_id").toString() != "t_1") {
                    fs.send(s, QJsonObject{{"type", "error"}, {"request_id", m.value("request_id")}, {"code", "not_found"}, {"message", "?"}, {"fatal", false}});
                    return;
                }
                fs.send(s, QJsonObject{{"type", "conversation.truncated"}, {"seq", 9}, {"conversation_id", "c_1"}, {"from_seq", QJsonValue()}, {"from_turn_id", "t_1"}});
                QJsonObject st = ev("turn.started", 10, {{"request_id", m.value("request_id")}});
                st.insert("turn_id", "t_2");
                fs.send(s, st);
                QJsonObject um = ev("user.message", 11, {{"text", m.value("text")}, {"request_id", m.value("request_id")}});
                um.insert("turn_id", "t_2");
                fs.send(s, um);
            }
        };
        QSignalSpy events(&c, &CustomAiClient::conversationEvent);
        QSignalSpy errors(&c, &CustomAiClient::serverError);
        c.connectToServer();
        QTRY_COMPARE_WITH_TIMEOUT_15(c.state(), ConnState::Ready);
        QCOMPARE(c.welcomeInfo().value("display_name").toString(), QString("Luigi Laplace"));
        c.createConversation("t");
        QTRY_COMPARE_WITH_TIMEOUT_15(c.lastSeq("c_1"), qint64(0));
        QTest::qWait(100);
        QVERIFY(c.sendMessage("c_1", "trou Ø8", {}, {}));
        QTRY_COMPARE_WITH_TIMEOUT(events.count(), 4, 15000);
        QCOMPARE(events.at(2).at(0).toJsonObject().value("ahead").toInt(), 2);
        QString crid;
        QVERIFY(c.sendComplement("c_1", "plutôt Ø10", &crid));
        QTRY_COMPARE_WITH_TIMEOUT(events.count(), 9, 15000);   // résultat (sans seq) puis 5, 6, 7, 8
        const QJsonObject res = events.at(4).at(0).toJsonObject();
        QCOMPARE(res.value("type").toString(), QString("message.complement.result"));
        QCOMPARE(res.value("request_id").toString(), crid);
        QCOMPARE(res.value("mode").toString(), QString("complement"));
        QCOMPARE(events.at(6).at(0).toJsonObject().value("state").toString(), QString("read"));
        const QJsonObject sentC = received.at(received.size() - 1);
        QCOMPARE(sentC.value("type").toString(), QString("message.complement"));
        QCOMPARE(sentC.value("text").toString(), QString("plutôt Ø10"));
        QCOMPARE(sentC.value("conversation_id").toString(), QString("c_1"));
        // Modification refusée (tour inconnu) : erreur rattachée à la requête.
        QString erid;
        QVERIFY(c.editMessage("c_1", "t_9", "x", &erid));
        QTRY_COMPARE_WITH_TIMEOUT(errors.count(), 1, 15000);
        QCOMPARE(errors.at(0).at(0).toJsonObject().value("code").toString(), QString("not_found"));
        QCOMPARE(errors.at(0).at(0).toJsonObject().value("request_id").toString(), erid);
        // Modification acceptée : effacement (from_seq null) puis nouveau tour portant le request_id de l'édition.
        QVERIFY(c.editMessage("c_1", "t_1", "trou Ø12", &erid));
        QTRY_COMPARE_WITH_TIMEOUT(events.count(), 12, 15000);
        const QJsonObject sentE = received.at(received.size() - 1);
        QCOMPARE(sentE.value("type").toString(), QString("message.edit"));
        QCOMPARE(sentE.value("turn_id").toString(), QString("t_1"));
        QCOMPARE(sentE.value("text").toString(), QString("trou Ø12"));
        const QJsonObject tr = events.at(9).at(0).toJsonObject();
        QCOMPARE(tr.value("type").toString(), QString("conversation.truncated"));
        QVERIFY(tr.value("from_seq").isNull());
        QCOMPARE(tr.value("from_turn_id").toString(), QString("t_1"));
        QCOMPARE(events.at(10).at(0).toJsonObject().value("request_id").toString(), erid);
        QCOMPARE(events.at(11).at(0).toJsonObject().value("text").toString(), QString("trou Ø12"));
        QCOMPARE(c.lastSeq("c_1"), qint64(11));
    }

    void keepAlive() {
        FakeServer fs;
        CustomAiClient c;
        c.setServer(parseServerAddress(fs.base()).base);
        c.setToken(fs.token);
        int hellos = 0;
        fs.onMessage = [&](QTcpSocket* s, const QJsonObject& m) { if (m.value("type") == "hello") { ++hellos; fs.send(s, welcome(1)); } };
        c.connectToServer();
        QTRY_COMPARE_WITH_TIMEOUT_15(c.state(), ConnState::Ready);
        QTest::qWait(2500);   // pings toutes les secondes, pongs reçus : connexion conservée
        QCOMPARE(hellos, 1);
        QCOMPARE(c.state(), ConnState::Ready);
        fs.mutePongs = true;  // plus rien ne revient : perdue après 3 intervalles, puis reconnexion
        QTRY_VERIFY_WITH_TIMEOUT(hellos == 2, 20000);
    }

    // Jeton révoqué (4001) suivi d'une coupure immédiate : la fermeture 4001 doit primer sur l'erreur d'écriture
    // de l'écho (sinon : reconnexion au lieu de « session expirée »). Échec vu sous Windows et macOS arm64 (0.33).
    void revokedThenReset() {
        FakeServer fs;
        CustomAiClient c;
        c.setServer(parseServerAddress(fs.base()).base);
        c.setToken(fs.token);
        int hellos = 0;
        fs.onMessage = [&](QTcpSocket* s, const QJsonObject& m) { if (m.value("type") == "hello") { ++hellos; fs.send(s, welcome()); } };
        c.connectToServer();
        QTRY_COMPARE_WITH_TIMEOUT_15(c.state(), ConnState::Ready);
        QSignalSpy expired(&c, &CustomAiClient::sessionExpired);
        fs.closeWs(fs.last, 4001, true);
        QTRY_COMPARE_WITH_TIMEOUT_15(expired.count(), 1);
        QCOMPARE(c.state(), ConnState::Expired);
        QTest::qWait(2500);
        QCOMPARE(hellos, 1);   // aucune reconnexion
    }

    void files() {
        FakeServer fs;
        CustomAiClient c;
        c.setServer(parseServerAddress(fs.base()).base);
        c.setToken(fs.token);
        const QByteArray data = QByteArray("ISO-10303-21;\n") + QByteArray(300000, 'a');
        HttpResult up;
        bool done = false;
        qint64 lastProgress = 0;
        c.upload(QString::fromUtf8("équerre.step"), data, "c_1", [&](const HttpResult& h) { up = h; done = true; },
                 [&](qint64 a, qint64) { lastProgress = std::max(lastProgress, a); });
        QTRY_VERIFY_WITH_TIMEOUT_15(done);
        QCOMPARE(up.status, 201);
        const QString id = up.json.value("file_id").toString();
        QCOMPARE(fs.files[id], data);
        QVERIFY(lastProgress >= data.size());   // progression jusqu au bout, enveloppe multipart comprise (puis 0 / 0 final de Qt)
        HttpResult dl;
        QString name;
        QByteArray back;
        done = false;
        c.download(id, {}, [&](const HttpResult& h, const QString& n, const QByteArray& d) { dl = h; name = n; back = d; done = true; });
        QTRY_VERIFY_WITH_TIMEOUT_15(done);
        QVERIFY(dl.status == 200 && back == data && name == QString::fromUtf8("équerre.step"));
        // SHA-256 annoncé faux : refusé.
        fs.badSha = true;
        done = false;
        c.download(id, {}, [&](const HttpResult& h, const QString&, const QByteArray& d) { dl = h; back = d; done = true; });
        QTRY_VERIFY_WITH_TIMEOUT_15(done);
        QVERIFY(back.isEmpty() && dl.error.contains("SHA-256"));
        // SHA attendu (file.available) différent : refusé aussi.
        fs.badSha = false;
        done = false;
        c.download(id, QString(64, '0'), [&](const HttpResult& h, const QString&, const QByteArray& d) { dl = h; back = d; done = true; });
        QTRY_VERIFY_WITH_TIMEOUT_15(done);
        QVERIFY(back.isEmpty());
        // Jeton refusé sur une requête HTTP : session expirée.
        QSignalSpy expired(&c, &CustomAiClient::sessionExpired);
        fs.token = "ial_autre";
        done = false;
        c.health([&](const HttpResult&) { done = true; });
        QTRY_VERIFY_WITH_TIMEOUT_15(done);
        QCOMPARE(expired.count(), 1);
    }
};

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);   // sortie visible même si le test plante (journal CI)
    QCoreApplication app(argc, argv);
    TestCustomAi t;
    return QTest::qExec(&t, argc, argv);
}
#include "test_customai.moc"
