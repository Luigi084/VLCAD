#include "CustomAi.h"
#include "core/I18n.h"

#include <algorithm>
#include <cmath>

#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QHttpMultiPart>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSslError>
#include <QSysInfo>
#include <QUrlQuery>
#include <QUuid>

#include "AiTools.h"
#include "WsClient.h"

namespace cao::ai {

// ---------------------------------------------------------------------------------------------------------------------
// Adresse du serveur

bool isPrivateHost(const QString& hostIn) {
    QString host = hostIn.trimmed().toLower();
    if (host.startsWith('[') && host.endsWith(']')) host = host.mid(1, host.size() - 2);
    if (host == QStringLiteral("localhost") || host.endsWith(QStringLiteral(".localhost"))) return true;
    QHostAddress a;
    if (!a.setAddress(host)) return false;   // nom d'hôte : on ne sait pas, donc public
    if (a.isLoopback()) return true;
    if (a.protocol() == QAbstractSocket::IPv4Protocol) {
        const quint32 v = a.toIPv4Address();
        return (v >> 24) == 10 || (v >> 20) == ((172u << 4) | 1u) || (v >> 16) == ((192u << 8) | 168u);
    }
    if (a.protocol() == QAbstractSocket::IPv6Protocol) {
        bool ok = false;
        const QHostAddress v4(a.toIPv4Address(&ok));   // ::ffff:192.168.x.y
        if (ok) return isPrivateHost(v4.toString());
        const Q_IPV6ADDR b = a.toIPv6Address();
        return (b[0] & 0xFE) == 0xFC || (b[0] == 0xFE && (b[1] & 0xC0) == 0x80);   // fc00::/7, fe80::/10
    }
    return false;
}

ServerAddress parseServerAddress(const QString& text) {
    ServerAddress r;
    const QString t = text.trimmed();
    if (t.isEmpty()) {
        r.error = vt("Adresse du serveur vide.");
        return r;
    }
    if (!t.contains(QStringLiteral("://"))) {
        r.error = vt("Indiquez le schéma : https://… (ou http://… en réseau local seulement).");
        return r;
    }
    QUrl u(t, QUrl::StrictMode);
    const QString scheme = u.scheme().toLower();
    if (!u.isValid() || u.host().isEmpty()) {
        r.error = vt("Adresse du serveur invalide.");
        return r;
    }
    if (scheme != QStringLiteral("https") && scheme != QStringLiteral("http")) {
        r.error = vt("Schéma « %1 » refusé : https://… (ou http://… en réseau local seulement).").arg(u.scheme());
        return r;
    }
    if (u.hasQuery() || u.hasFragment() || !u.userInfo().isEmpty()) {
        r.error = vt("L'adresse ne doit contenir ni « ? », ni « # », ni identifiant : seulement schéma, hôte, port et chemin.");
        return r;
    }
    if (scheme == QStringLiteral("http") && !isPrivateHost(u.host())) {
        r.error = vt("http:// est refusé vers une adresse publique (%1) : le mot de passe et les échanges passeraient en clair. "
                                 "Utilisez https://.").arg(u.host());
        return r;
    }
    u.setScheme(scheme);
    QString path = u.path();
    while (path.endsWith('/')) path.chop(1);
    u.setPath(path);
    r.ok = true;
    r.base = u;
    r.unencryptedLocal = scheme == QStringLiteral("http");
    return r;
}

QUrl apiUrl(const QUrl& base, const QString& path) {
    QUrl u = base;
    u.setPath(base.path() + QStringLiteral("/api/v1") + path);
    return u;
}

QUrl wsUrl(const QUrl& base) {
    QUrl u = apiUrl(base, QStringLiteral("/ws"));
    u.setScheme(base.scheme() == QStringLiteral("https") ? QStringLiteral("wss") : QStringLiteral("ws"));
    return u;
}

QString deviceLabel() {
    QString host = QSysInfo::machineHostName().trimmed();
    if (host.isEmpty()) host = QStringLiteral("poste");
    return (QStringLiteral("VLCAD – ") + host).left(80);
}

int reconnectDelayMs(int attempt, double jitter) {
    const int n = std::max(1, attempt);
    const double base = n >= 6 ? 30.0 : double(1 << (n - 1));   // 1, 2, 4, 8, 16, puis 30 s
    return int(std::lround(base * 1000.0 * (0.8 + 0.4 * std::clamp(jitter, 0.0, 1.0))));
}

// ---------------------------------------------------------------------------------------------------------------------
// Outils

namespace {

QJsonObject jobj(std::initializer_list<QPair<QString, QJsonValue>> l) {
    QJsonObject o;
    for (const auto& p : l) o.insert(p.first, p.second);
    return o;
}

QJsonObject declaration(const QString& name, const QString& desc, const QJsonObject& parameters, const QString& effect,
                        bool confirm, int timeout) {
    return jobj({{"name", name}, {"description", desc.left(600)}, {"parameters", parameters}, {"effect", effect},
                 {"requires_confirmation", confirm}, {"timeout_s", timeout}});
}

QJsonObject params(const QJsonObject& props, const QStringList& required = {}) {
    QJsonObject o = jobj({{"type", "object"}, {"properties", props}});
    if (!required.isEmpty()) o.insert(QStringLiteral("required"), QJsonArray::fromStringList(required));
    return o;
}

} // namespace

QJsonArray customToolDeclarations() {
    QJsonArray out;
    out.append(declaration(
        QStringLiteral("vlcad_notice"),
        QStringLiteral("Mode d'emploi de VLCAD : repère (Z vers le haut, plans Dessus / Face / Droite), unités, sens des extrusions, "
                       "méthode de construction. À lire une fois au début de chaque conversation, avant toute construction."),
        params({}), QStringLiteral("read"), false, 15));
    for (const QJsonValue& v : AiTools::schemas()) {
        const QJsonObject t = v.toObject();
        const QString name = t.value(QStringLiteral("name")).toString();
        const bool ro = AiTools::isReadOnly(name);
        const bool heavy = name.startsWith(QStringLiteral("create_")) || name == QStringLiteral("fillet_edges") ||
                           name == QStringLiteral("chamfer_edges") || name == QStringLiteral("edit_feature") || name == QStringLiteral("shell") ||
                           name.endsWith(QStringLiteral("_pattern")) || name == QStringLiteral("mirror") ||
                           name == QStringLiteral("set_named_dimensions") || name == QStringLiteral("check_interferences") ||
                           name == QStringLiteral("bill_of_materials") || name.contains(QStringLiteral("drawing"));   // plan : projections
        out.append(declaration(name, t.value(QStringLiteral("description")).toString(), t.value(QStringLiteral("input_schema")).toObject(),
                               ro ? QStringLiteral("read") : QStringLiteral("modify"), false, heavy ? 120 : (ro ? 30 : 60)));
    }
    out.append(declaration(
        QStringLiteral("get_selection"),
        QStringLiteral("Éléments sélectionnés par l'utilisateur dans VLCAD : pièces (numéro, nom) et face cliquée (numéro F, type, "
                       "dimensions). À appeler quand la demande parle de « la pièce sélectionnée », « cette face », « ce trou »."),
        params({}), QStringLiteral("read"), false, 15));
    out.append(declaration(
        QStringLiteral("capture_view"),
        QStringLiteral("Capture PNG de la vue 3D telle que l'utilisateur la voit (1024 px au plus), envoyée au serveur : renvoie son "
                       "file_id. Pour voir la forme générale d'une pièce ; les cotes exactes viennent de describe_part et measure."),
        params({{"width", jobj({{"type", "integer"}, {"minimum", 256}, {"maximum", 1024}, {"description", "Largeur en pixels (défaut 1024)."}})}}),
        QStringLiteral("read"), false, 60));
    out.append(declaration(
        QStringLiteral("import_file"),
        QStringLiteral("Importe dans le document VLCAD un fichier du serveur (STEP, STP, STL, OBJ, 3MF) produit par l'assistant ou envoyé "
                       "par l'utilisateur, à partir de son file_id. Chaque pièce du fichier devient une pièce du document."),
        params({{"file_id", jobj({{"type", "string"}, {"description", "file_id reçu (file.available ou pièce jointe)."}})},
                {"as", jobj({{"type", "string"}, {"enum", QJsonArray{QStringLiteral("new_body")}}, {"description", "new_body : ajoute au document ouvert."}})}},
               {QStringLiteral("file_id")}),
        QStringLiteral("modify"), false, 180));
    out.append(declaration(
        QStringLiteral("export_file"),
        QStringLiteral("Exporte des pièces du document en STEP ou STL vers le serveur (l'utilisateur confirme) et renvoie le file_id, "
                       "pour analyser le fichier ou le transmettre. parts : numéros des pièces (défaut : pièces visibles)."),
        params({{"format", jobj({{"type", "string"}, {"enum", QJsonArray{QStringLiteral("step"), QStringLiteral("stl")}}})},
                {"parts", jobj({{"type", "array"}, {"items", jobj({{"type", "integer"}, {"minimum", 1}})}, {"description", "Numéros des pièces."}})}},
               {QStringLiteral("format")}),
        QStringLiteral("file"), true, 300));
    return out;
}

QString validateArguments(const QJsonObject& schema, const QJsonValue& v, const QString& path) {
    const QString where = path.isEmpty() ? QStringLiteral("arguments") : path;
    const QString type = schema.value(QStringLiteral("type")).toString();
    if (type == QStringLiteral("object")) {
        if (!v.isObject()) return QStringLiteral("%1 : objet JSON attendu.").arg(where);
        const QJsonObject o = v.toObject();
        const QJsonObject props = schema.value(QStringLiteral("properties")).toObject();
        for (const QJsonValue& r : schema.value(QStringLiteral("required")).toArray())
            if (!o.contains(r.toString())) return QStringLiteral("%1 : « %2 » manquant (obligatoire).").arg(where, r.toString());
        const bool closedObj = schema.value(QStringLiteral("additionalProperties")) == QJsonValue(false);
        for (auto it = o.begin(); it != o.end(); ++it) {
            const QString sub = path.isEmpty() ? it.key() : path + '.' + it.key();
            if (!props.contains(it.key())) {
                if (closedObj) return QStringLiteral("%1 : paramètre inconnu. Paramètres possibles : %2.").arg(sub, props.keys().join(QStringLiteral(", ")));
                continue;
            }
            const QString e = validateArguments(props.value(it.key()).toObject(), it.value(), sub);
            if (!e.isEmpty()) return e;
        }
        return {};
    }
    if (type == QStringLiteral("array")) {
        if (!v.isArray()) return QStringLiteral("%1 : tableau attendu.").arg(where);
        const QJsonObject items = schema.value(QStringLiteral("items")).toObject();
        const QJsonArray a = v.toArray();
        for (qsizetype i = 0; i < a.size(); ++i) {
            const QString e = validateArguments(items, a.at(i), QStringLiteral("%1[%2]").arg(where).arg(i));
            if (!e.isEmpty()) return e;
        }
        return {};
    }
    if (type == QStringLiteral("string") && !v.isString()) return QStringLiteral("%1 : texte attendu.").arg(where);
    if (type == QStringLiteral("boolean") && !v.isBool()) return QStringLiteral("%1 : true ou false attendu.").arg(where);
    if (type == QStringLiteral("number") || type == QStringLiteral("integer")) {
        if (!v.isDouble()) return QStringLiteral("%1 : nombre attendu.").arg(where);
        const double d = v.toDouble();
        if (type == QStringLiteral("integer") && d != std::floor(d)) return QStringLiteral("%1 : nombre entier attendu.").arg(where);
        if (schema.contains(QStringLiteral("minimum")) && d < schema.value(QStringLiteral("minimum")).toDouble())
            return QStringLiteral("%1 : au moins %2.").arg(where).arg(schema.value(QStringLiteral("minimum")).toDouble());
        if (schema.contains(QStringLiteral("maximum")) && d > schema.value(QStringLiteral("maximum")).toDouble())
            return QStringLiteral("%1 : au plus %2.").arg(where).arg(schema.value(QStringLiteral("maximum")).toDouble());
    }
    if (schema.contains(QStringLiteral("enum"))) {
        const QJsonArray e = schema.value(QStringLiteral("enum")).toArray();
        if (!e.contains(v)) {
            QStringList allowed;
            for (const QJsonValue& x : e) allowed << (x.isString() ? x.toString() : QString::fromUtf8(QJsonDocument(QJsonArray{x}).toJson(QJsonDocument::Compact)));
            return QStringLiteral("%1 : valeur refusée. Valeurs possibles : %2.").arg(where, allowed.join(QStringLiteral(", ")));
        }
    }
    return {};
}

// ---------------------------------------------------------------------------------------------------------------------
// Client

namespace {
// Horloge monotone : un réglage de l'heure système (synchronisation NTP) ne doit pas faire croire à une connexion perdue.
qint64 nowMs() {
    static QElapsedTimer t = [] { QElapsedTimer e; e.start(); return e; }();
    return t.elapsed();
}
QString newRequestId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
QString compact(const QJsonObject& o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }
} // namespace

CustomAiClient::CustomAiClient(QObject* parent) : QObject(parent) {
    m_net = new QNetworkAccessManager(this);
    m_ws = new WsClient(this);
    connect(m_ws, &WsClient::opened, this, &CustomAiClient::onOpened);
    connect(m_ws, &WsClient::textReceived, this, &CustomAiClient::onText);
    connect(m_ws, &WsClient::pongReceived, this, [this] { m_lastRx = nowMs(); });
    connect(m_ws, &WsClient::closed, this, &CustomAiClient::onClosed);
    m_reconnect.setSingleShot(true);
    connect(&m_reconnect, &QTimer::timeout, this, [this] { if (m_wanted) connectToServer(); });
    connect(&m_ping, &QTimer::timeout, this, [this] {
        const int interval = std::max(1, m_limits.value(QStringLiteral("ping_interval_s")).toInt(20));
        if (nowMs() - m_lastRx > qint64(3) * interval * 1000) {
            emit logLine(QStringLiteral("aucune réponse depuis %1 s : connexion considérée comme perdue").arg(3 * interval));
            m_ws->abort();
            return;
        }
        m_ws->ping();
    });
}

CustomAiClient::~CustomAiClient() {
    m_wanted = false;
    m_ws->disconnect(this);
}

void CustomAiClient::setState(ConnState s, const QString& detail) {
    m_state = s;
    emit stateChanged(s, m_attempt, detail);
}

HttpResult CustomAiClient::resultOf(QNetworkReply* r, const QByteArray& body) {
    HttpResult h;
    h.status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (h.status == 0) {
        const QString tlsText = r->property("vlcadTlsErrors").toString();
        h.tls = !tlsText.isEmpty() || r->error() == QNetworkReply::SslHandshakeFailedError;
        h.error = !tlsText.isEmpty() ? tlsText : r->errorString();
    }
    const QJsonDocument d = QJsonDocument::fromJson(body);
    if (d.isObject()) h.json = d.object();
    return h;
}

QNetworkReply* CustomAiClient::httpRequest(const QString& method, const QString& path, const QByteArray& body, bool auth,
                                           std::function<void(const HttpResult&)> done, bool expireOn401) {
    QNetworkRequest req(apiUrl(m_base, path));
    req.setTransferTimeout(m_httpTimeout);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("VLCAD"));
    if (!body.isEmpty() || method == QStringLiteral("POST")) req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    if (auth) req.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    QNetworkReply* r = m_net->sendCustomRequest(req, method.toUtf8(), body);
    connect(r, &QNetworkReply::sslErrors, r, [r](const QList<QSslError>& errors) {
        QStringList t;
        for (const QSslError& e : errors) t << e.errorString();
        r->setProperty("vlcadTlsErrors", t.join(QStringLiteral(" ; ")));
    });
    connect(r, &QNetworkReply::finished, this, [this, r, method, path, auth, expireOn401, done] {
        r->deleteLater();
        const HttpResult h = resultOf(r, r->readAll());
        emit logLine(QStringLiteral("%1 %2 → %3").arg(method, path, h.status ? QString::number(h.status) : h.error));
        if (auth && expireOn401 && h.status == 401) {
            expire();
            if (done) done(h);
            return;
        }
        if (done) done(h);
    });
    return r;
}

void CustomAiClient::login(const QString& user, const QString& password, std::function<void(const HttpResult&)> done) {
    const QJsonObject body = jobj({{"user", user}, {"password", password}, {"mode", "device"}, {"device_label", deviceLabel()}});
    httpRequest(QStringLiteral("POST"), QStringLiteral("/auth/login"), QJsonDocument(body).toJson(QJsonDocument::Compact), false,
                [this, done](const HttpResult& h) {
                    if (h.status == 200 && h.json.value(QStringLiteral("token")).isString()) m_token = h.json.value(QStringLiteral("token")).toString();
                    if (done) done(h);
                });
}

void CustomAiClient::logout(std::function<void(const HttpResult&)> done) {
    disconnectFromServer();
    if (m_token.isEmpty()) {
        if (done) done(HttpResult{});
        return;
    }
    // Pas de « session expirée » pour un 401 ici : le jeton est oublié de toute façon.
    httpRequest(QStringLiteral("POST"), QStringLiteral("/auth/logout"), QByteArray("{}"), true, done, false);
    m_token.clear();
}

void CustomAiClient::health(std::function<void(const HttpResult&)> done) {
    httpRequest(QStringLiteral("GET"), QStringLiteral("/health"), {}, true, std::move(done));
}

void CustomAiClient::expire() {
    m_wanted = false;
    m_reconnect.stop();
    m_ping.stop();
    m_token.clear();
    m_ws->abort();
    setState(ConnState::Expired, vt("Session expirée, reconnectez-vous"));
    emit sessionExpired();
}

void CustomAiClient::connectToServer() {
    if (m_token.isEmpty()) {
        setState(ConnState::Expired, vt("Non connecté : identifiant et mot de passe dans les réglages"));
        return;
    }
    m_wanted = true;
    m_reconnect.stop();
    m_welcomedFlag = false;
    setState(m_attempt > 0 ? ConnState::Reconnecting : ConnState::Connecting);
    m_ws->setMaxMessageBytes(std::max(65536, m_limits.value(QStringLiteral("max_frame_bytes")).toInt(1 << 20)));
    m_ws->open(wsUrl(m_base), {{"Authorization", "Bearer " + m_token.toUtf8()}}, 10000);
}

void CustomAiClient::disconnectFromServer() {
    m_wanted = false;
    m_reconnect.stop();
    m_ping.stop();
    m_attempt = 0;
    if (m_ws->isOpen()) m_ws->close(1000);
    else m_ws->abort();
    if (m_state != ConnState::Expired) setState(ConnState::Offline);
}

void CustomAiClient::onOpened() {
    m_lastRx = nowMs();
    QJsonObject hello = jobj({{"type", "hello"}, {"protocol", QJsonArray{1}}, {"client", m_client}, {"tools", m_tools}});
    m_ws->sendText(compact(hello));
    emit logLine(QStringLiteral("→ hello (%1 outils)").arg(m_tools.size()));
    m_ping.start(std::max(1, m_limits.value(QStringLiteral("ping_interval_s")).toInt(20)) * 1000);
}

bool CustomAiClient::sendJson(const QJsonObject& o) {
    if (!m_ws->isOpen() || !m_welcomedFlag) return false;
    const QString text = compact(o);
    const int maxFrame = m_limits.value(QStringLiteral("max_frame_bytes")).toInt(1 << 20);
    if (text.toUtf8().size() > maxFrame) {
        emit logLine(QStringLiteral("message %1 trop grand (%2 octets) : non envoyé").arg(o.value(QStringLiteral("type")).toString()).arg(text.toUtf8().size()));
        return false;
    }
    emit logLine(QStringLiteral("→ %1").arg(text.left(2000)));
    return m_ws->sendText(text);
}

void CustomAiClient::onText(const QString& text) {
    m_lastRx = nowMs();
    QJsonParseError pe;
    const QJsonDocument d = QJsonDocument::fromJson(text.toUtf8(), &pe);
    if (!d.isObject()) {
        emit logLine(QStringLiteral("← message JSON invalide ignoré : %1").arg(pe.errorString()));
        return;
    }
    const QJsonObject m = d.object();
    const QString type = m.value(QStringLiteral("type")).toString();
    if (type != QStringLiteral("assistant.delta")) emit logLine(QStringLiteral("← %1").arg(text.left(2000)));
    if (type == QStringLiteral("welcome")) {
        if (m.value(QStringLiteral("protocol")).toInt() != 1) {
            emit logLine(QStringLiteral("version de protocole %1 non prise en charge").arg(m.value(QStringLiteral("protocol")).toInt()));
            m_wanted = false;
            m_ws->close(1000);
            setState(ConnState::Offline, vt("Version de protocole incompatible : mettez VLCAD à jour"));
            emit protocolMismatch();
            return;
        }
        m_welcome = m;
        m_limits = m.value(QStringLiteral("limits")).toObject();
        m_welcomedFlag = true;
        m_attempt = 0;
        m_ws->setMaxMessageBytes(std::max(65536, m_limits.value(QStringLiteral("max_frame_bytes")).toInt(1 << 20)));
        m_ping.start(std::max(1, m_limits.value(QStringLiteral("ping_interval_s")).toInt(20)) * 1000);
        for (const QJsonValue& r : m.value(QStringLiteral("tools_rejected")).toArray())
            emit logLine(QStringLiteral("outil refusé par le serveur : %1 (%2)").arg(r.toObject().value(QStringLiteral("name")).toString(),
                                                                                  r.toObject().value(QStringLiteral("reason")).toString()));
        setState(ConnState::Ready);
        emit welcomed(m);
        // Reprise de chaque conversation ouverte, sans perte ni doublon (§ 10.2).
        const std::set<QString> open = m_open;
        for (const QString& id : open) resumeConversation(id, lastSeq(id));
        return;
    }
    if (type == QStringLiteral("conversation.ready")) {
        const QString id = m.value(QStringLiteral("conversation_id")).toString();
        m_open.insert(id);
        m_replayUpTo[id] = qint64(m.value(QStringLiteral("last_seq")).toDouble());
        if (!m_seq.count(id)) m_seq[id] = 0;
        emit conversationReady(m);
        return;
    }
    if (type == QStringLiteral("conversation.list.result")) {
        emit conversationList(m.value(QStringLiteral("conversations")).toArray());
        return;
    }
    if (type == QStringLiteral("error")) {
        emit serverError(m);
        return;
    }
    const QString conv = m.value(QStringLiteral("conversation_id")).toString();
    bool replay = false;
    if (!conv.isEmpty() && m.contains(QStringLiteral("seq"))) {
        const qint64 seq = qint64(m.value(QStringLiteral("seq")).toDouble());
        qint64& last = m_seq[conv];
        if (seq <= last) return;   // déjà traité (rejeu après reprise)
        last = seq;
        const auto it = m_replayUpTo.find(conv);
        replay = it != m_replayUpTo.end() && seq <= it->second;
    }
    if (type == QStringLiteral("tool.call")) {
        if (replay) {   // appel rejoué : jamais exécuté (le serveur l'a déjà compté comme échoué)
            emit logLine(QStringLiteral("appel d'outil rejoué ignoré : %1").arg(m.value(QStringLiteral("call_id")).toString()));
            return;
        }
        emit toolCall(m);
        return;
    }
    if (conv.isEmpty() && type != QStringLiteral("tool.cancel")) {
        emit logLine(QStringLiteral("type de message inconnu ignoré : %1").arg(type));
        return;
    }
    emit conversationEvent(m, replay);
}

void CustomAiClient::onClosed(int code, const QString& reason, int httpStatus, bool tls) {
    m_ping.stop();
    m_welcomedFlag = false;
    emit logLine(QStringLiteral("connexion fermée : code %1%2%3").arg(code).arg(httpStatus ? QStringLiteral(", HTTP %1").arg(httpStatus) : QString(),
                                                                             reason.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(reason)));
    if (m_state == ConnState::Expired) return;
    if (tls) {
        m_wanted = false;
        setState(ConnState::Offline, reason);
        emit tlsFailure(reason);
        return;
    }
    if (httpStatus == 401 || code == 4001) {
        expire();
        return;
    }
    if (code == 4002) {
        m_wanted = false;
        setState(ConnState::Offline, vt("Version de protocole incompatible : mettez VLCAD à jour"));
        emit protocolMismatch();
        return;
    }
    if (!m_wanted || code == 1000) {
        m_wanted = false;
        setState(ConnState::Offline, code == 1000 ? QString() : reason);
        return;
    }
    scheduleReconnect(reason);
}

void CustomAiClient::scheduleReconnect(const QString& why) {
    ++m_attempt;
    const int ms = reconnectDelayMs(m_attempt, QRandomGenerator::global()->generateDouble());
    setState(ConnState::Reconnecting, why);
    m_reconnect.start(ms);
}

QString CustomAiClient::createConversation(const QString& title) {
    const QString id = newRequestId();
    return sendJson(jobj({{"type", "conversation.create"}, {"request_id", id}, {"title", title.left(120)}})) ? id : QString();
}

QString CustomAiClient::resumeConversation(const QString& conversationId, qint64 afterSeq) {
    const QString id = newRequestId();
    m_seq[conversationId] = afterSeq;   // rejeu complet si 0 (affichage de l'historique)
    m_open.insert(conversationId);
    return sendJson(jobj({{"type", "conversation.resume"}, {"request_id", id}, {"conversation_id", conversationId}, {"after_seq", double(afterSeq)}}))
               ? id : QString();
}

QString CustomAiClient::listConversations(int limit) {
    const QString id = newRequestId();
    return sendJson(jobj({{"type", "conversation.list"}, {"request_id", id}, {"limit", limit}})) ? id : QString();
}

void CustomAiClient::forgetConversation(const QString& conversationId) {
    m_open.erase(conversationId);
}

qint64 CustomAiClient::lastSeq(const QString& conversationId) const {
    const auto it = m_seq.find(conversationId);
    return it == m_seq.end() ? 0 : it->second;
}

bool CustomAiClient::sendMessage(const QString& conversationId, const QString& text, const QJsonObject& context,
                                 const QJsonArray& attachments, QString* requestId) {
    const QString id = newRequestId();
    QJsonObject m = jobj({{"type", "message.send"}, {"request_id", id}, {"conversation_id", conversationId}, {"text", text}, {"context", context}});
    if (!attachments.isEmpty()) m.insert(QStringLiteral("attachments"), attachments);
    if (requestId) *requestId = id;
    return sendJson(m);
}

bool CustomAiClient::editMessage(const QString& conversationId, const QString& turnId, const QString& text, QString* requestId) {
    const QString id = newRequestId();
    if (requestId) *requestId = id;
    return sendJson(jobj({{"type", "message.edit"}, {"request_id", id}, {"conversation_id", conversationId}, {"turn_id", turnId}, {"text", text}}));
}

bool CustomAiClient::sendComplement(const QString& conversationId, const QString& text, QString* requestId) {
    const QString id = newRequestId();
    if (requestId) *requestId = id;
    return sendJson(jobj({{"type", "message.complement"}, {"request_id", id}, {"conversation_id", conversationId}, {"text", text}}));
}

void CustomAiClient::cancelTurn(const QString& conversationId, const QString& turnId) {
    sendJson(jobj({{"type", "turn.cancel"}, {"request_id", newRequestId()}, {"conversation_id", conversationId}, {"turn_id", turnId}}));
}

QJsonObject CustomAiClient::fitToolResult(const QJsonObject& result) const {
    const int maxBytes = m_limits.value(QStringLiteral("max_tool_result_bytes")).toInt(65536);
    QJsonObject r = result;
    QJsonObject content = r.value(QStringLiteral("content")).toObject();
    if (QJsonDocument(content).toJson(QJsonDocument::Compact).size() <= maxBytes) return r;
    QString text = content.value(QStringLiteral("text")).toString();
    if (text.isEmpty()) text = QString::fromUtf8(QJsonDocument(content).toJson(QJsonDocument::Compact));
    // Marge pour l'échappement JSON et le champ « truncated » ; texte coupé jusqu'à tenir.
    int keep = std::max(0, maxBytes / 2);
    QJsonObject cut;
    for (int i = 0; i < 20; ++i) {
        cut = jobj({{"text", text.left(keep) + QStringLiteral("\n… (tronqué : demandez une partie plus précise)")}, {"truncated", true}});
        if (QJsonDocument(cut).toJson(QJsonDocument::Compact).size() <= maxBytes) break;
        keep = keep * 3 / 4;
    }
    r.insert(QStringLiteral("content"), cut);
    return r;
}

void CustomAiClient::sendToolResult(const QString& callId, const QJsonObject& result) {
    QJsonObject m = fitToolResult(result);
    m.insert(QStringLiteral("type"), QStringLiteral("tool.result"));
    m.insert(QStringLiteral("call_id"), callId);
    if (!sendJson(m)) emit logLine(QStringLiteral("résultat de %1 non envoyé (connexion fermée)").arg(callId));
}

QNetworkReply* CustomAiClient::upload(const QString& fileName, const QByteArray& data, const QString& conversationId,
                                      std::function<void(const HttpResult&)> done, std::function<void(qint64, qint64)> progress) {
    auto* multi = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    QHttpPart file;
    QString safe = fileName;
    safe.replace('"', '_').replace('\\', '_').replace('\r', ' ').replace('\n', ' ');
    file.setHeader(QNetworkRequest::ContentDispositionHeader,
                   QStringLiteral("form-data; name=\"file\"; filename=\"%1\"").arg(safe));
    file.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/octet-stream"));
    file.setBody(data);
    multi->append(file);
    if (!conversationId.isEmpty()) {
        QHttpPart conv;
        conv.setHeader(QNetworkRequest::ContentDispositionHeader, QStringLiteral("form-data; name=\"conversation_id\""));
        conv.setBody(conversationId.toUtf8());
        multi->append(conv);
    }
    QNetworkRequest req(apiUrl(m_base, QStringLiteral("/files")));
    req.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    req.setTransferTimeout(std::max(m_httpTimeout, 60000));   // délai sans aucun transfert, pas durée totale
    QNetworkReply* r = m_net->post(req, multi);
    multi->setParent(r);
    if (progress) connect(r, &QNetworkReply::uploadProgress, this, [progress](qint64 a, qint64 b) { progress(a, b); });
    connect(r, &QNetworkReply::sslErrors, r, [r](const QList<QSslError>& errors) {
        QStringList t;
        for (const QSslError& e : errors) t << e.errorString();
        r->setProperty("vlcadTlsErrors", t.join(QStringLiteral(" ; ")));
    });
    const qint64 size = data.size();
    connect(r, &QNetworkReply::finished, this, [this, r, done, size] {
        r->deleteLater();
        HttpResult h = resultOf(r, r->readAll());
        emit logLine(QStringLiteral("POST /files (%1 octets) → %2").arg(size).arg(h.status ? QString::number(h.status) : h.error));
        if (h.status == 401) expire();
        if (h.status == 413) h.error = vt("fichier trop volumineux pour le serveur (limite %1 Mo)")
                                            .arg(m_limits.value(QStringLiteral("max_upload_bytes")).toDouble(524288000) / 1048576.0, 0, 'f', 0);
        if (done) done(h);
    });
    return r;
}

QNetworkReply* CustomAiClient::download(const QString& fileId, const QString& expectedSha256,
                                        std::function<void(const HttpResult&, const QString&, const QByteArray&)> done,
                                        std::function<void(qint64, qint64)> progress) {
    QNetworkRequest req(apiUrl(m_base, QStringLiteral("/files/") + QString::fromUtf8(QUrl::toPercentEncoding(fileId))));
    req.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    req.setTransferTimeout(std::max(m_httpTimeout, 60000));
    QNetworkReply* r = m_net->get(req);
    if (progress) connect(r, &QNetworkReply::downloadProgress, this, [progress](qint64 a, qint64 b) { progress(a, b); });
    connect(r, &QNetworkReply::sslErrors, r, [r](const QList<QSslError>& errors) {
        QStringList t;
        for (const QSslError& e : errors) t << e.errorString();
        r->setProperty("vlcadTlsErrors", t.join(QStringLiteral(" ; ")));
    });
    connect(r, &QNetworkReply::finished, this, [this, r, fileId, expectedSha256, done] {
        r->deleteLater();
        const QByteArray data = r->readAll();
        HttpResult h = resultOf(r, data);
        h.json = {};
        emit logLine(QStringLiteral("GET /files/%1 → %2").arg(fileId, h.status ? QString::number(h.status) : h.error));
        if (h.status == 401) expire();
        QString name;
        const QString disp = QString::fromUtf8(r->rawHeader("Content-Disposition"));
        static const QRegularExpression star(QStringLiteral("filename\\*\\s*=\\s*UTF-8''([^;]+)"), QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression plain(QStringLiteral("filename\\s*=\\s*\"?([^\";]+)\"?"), QRegularExpression::CaseInsensitiveOption);
        if (const auto m = star.match(disp); m.hasMatch()) name = QUrl::fromPercentEncoding(m.captured(1).trimmed().toUtf8());
        else if (const auto m2 = plain.match(disp); m2.hasMatch()) name = m2.captured(1).trimmed();
        name = name.section('/', -1).section('\\', -1);   // jamais de chemin venant du serveur
        if (h.status != 200) {
            if (h.error.isEmpty()) h.error = vt("téléchargement refusé (HTTP %1)").arg(h.status);
            if (done) done(h, name, {});
            return;
        }
        const QString sha = QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
        const QString header = QString::fromLatin1(r->rawHeader("X-Content-SHA256")).trimmed().toLower();
        const QString expected = expectedSha256.trimmed().toLower();
        if ((!header.isEmpty() && header != sha) || (!expected.isEmpty() && expected != sha)) {
            h.error = vt("SHA-256 différent de celui annoncé : fichier refusé (transfert corrompu ?)");
            h.status = 0;
            if (done) done(h, name, {});
            return;
        }
        if (header.isEmpty() && expected.isEmpty()) emit logLine(QStringLiteral("aucun SHA-256 annoncé pour %1 : non vérifié").arg(fileId));
        if (done) done(h, name, data);
    });
    return r;
}

} // namespace cao::ai
