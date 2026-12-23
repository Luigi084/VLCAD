#include "AiPanel.h"
#include "core/I18n.h"

#include <algorithm>
#include <cmath>
#include <map>

#include <QApplication>
#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QTextBlockFormat>
#include <QTextBrowser>
#include <QTextCharFormat>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <TopoDS_Compound.hxx>
#include <BRep_Builder.hxx>

#include "ai/SecretStore.h"
#include "core/Version.h"
#include "geom/MeshIO.h"
#include "geom/ShapeIO.h"
#include "geom/ShapeProps.h"

namespace cao::ui {
namespace {

using ai::Provider;

QString provKey(Provider p) {
    switch (p) {
    case Provider::Anthropic: return QStringLiteral("anthropic");
    case Provider::OpenAI: return QStringLiteral("openai");
    case Provider::Ollama: return QStringLiteral("ollama");
    case Provider::Custom: return QStringLiteral("custom");
    }
    return {};
}
QString defaultModel(Provider p) { return p == Provider::Anthropic ? QStringLiteral("claude-sonnet-5-5") : QString(); }

// « 192.168.1.20 » -> « http://192.168.1.20:11434 » ; adresse complète inchangée.
QString normalizeOllamaUrl(QString u) {
    u = u.trimmed();
    if (u.isEmpty()) return ai::defaultBaseUrl(Provider::Ollama);
    if (!u.contains(QStringLiteral("://"))) u = QStringLiteral("http://") + u;
    QUrl url(u);
    if (url.port() < 0 && url.path().isEmpty() && url.scheme() == QStringLiteral("http")) url.setPort(11434);
    QString s = url.toString();
    while (s.endsWith('/')) s.chop(1);
    return s;
}

// Envoie une requête et attend la réponse (dialogue des réglages : liste des modèles).
QByteArray syncRequest(const ai::HttpRequest& hr, int& status, QString& netError, int timeoutMs = 20000) {
    QNetworkAccessManager net;
    QNetworkRequest req(hr.url);
    for (const auto& h : hr.headers) req.setRawHeader(h.first, h.second);
    req.setTransferTimeout(timeoutMs);
    QNetworkReply* reply = hr.body.isEmpty() ? net.get(req) : net.post(req, hr.body);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();
    if (status == 0) netError = reply->errorString();
    reply->deleteLater();
    return body;
}

QString esc(const QString& t) { return t.toHtmlEscaped().replace('\n', QStringLiteral("<br>")); }

// --- IA personnalisée : réglages et jeton d'appareil -----------------------------------------------------------------
const char* kTokenKey = "ai_token_custom";

QString customUrlSetting() { return QSettings().value(QStringLiteral("ai/url/custom")).toString(); }

// Jeton d'appareil, seulement s'il a été délivré par le serveur actuellement réglé.
QString customToken() {
    QSettings st;
    const ai::ServerAddress a = ai::parseServerAddress(st.value(QStringLiteral("ai/url/custom")).toString());
    if (!a.ok || st.value(QStringLiteral("ai/custom/tokenServer")).toString() != a.base.toString()) return {};
    return ai::loadSecret(QString::fromLatin1(kTokenKey));
}

void forgetCustomToken() {
    ai::deleteSecret(QString::fromLatin1(kTokenKey));
    QSettings().remove(QStringLiteral("ai/custom/tokenServer"));
}

// Appel HTTP synchrone d'un client temporaire (dialogue des réglages).
template <typename F>
ai::HttpResult waitFor(F start) {
    ai::HttpResult res;
    QEventLoop loop;
    bool done = false;
    start([&](const ai::HttpResult& h) {
        res = h;
        done = true;
        loop.quit();
    });
    if (!done) loop.exec();
    return res;
}

QString healthMessage(const ai::HttpResult& h, bool* expired = nullptr) {
    if (expired) *expired = false;
    if (h.status == 200) {
        if (!h.json.value(QStringLiteral("protocol")).toArray().contains(1)) return vt("Version de protocole incompatible : mettez VLCAD à jour");
        QString t = vt("Connecté en tant que %1 — modèle %2").arg(h.json.value(QStringLiteral("user")).toString(), h.json.value(QStringLiteral("model")).toString());
        if (h.json.value(QStringLiteral("llm")).toString() != QStringLiteral("ok")) t += vt(" — Modèle en cours de chargement");
        return t;
    }
    if (h.status == 401) {
        if (expired) *expired = true;
        return vt("Session expirée, reconnectez-vous");
    }
    if (h.status == 0) return h.tls ? h.error : vt("Serveur injoignable à cette adresse");
    return vt("Réponse inattendue du serveur (HTTP %1)").arg(h.status);
}

QString humanSize(double bytes) {
    if (bytes < 1024) return QStringLiteral("%1 o").arg(qint64(bytes));
    if (bytes < 1048576) return vt("%1 Kio").arg(bytes / 1024.0, 0, 'f', 0);
    return vt("%1 Mio").arg(bytes / 1048576.0, 0, 'f', 1);
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------

bool aiSettingsDialog(QWidget* parent, const QString& notice) {
    QSettings st;
    struct Values { QString model, url, key, user, password; };
    std::map<int, Values> vals;
    for (int i = 0; i < ai::kProviderCount; ++i) {
        const Provider p = Provider(i);
        Values v;
        v.model = st.value(QStringLiteral("ai/model/") + provKey(p), defaultModel(p)).toString();
        v.url = st.value(QStringLiteral("ai/url/") + provKey(p), p == Provider::Ollama ? ai::defaultBaseUrl(p) : QString()).toString();
        v.user = st.value(QStringLiteral("ai/user/") + provKey(p)).toString();
        if (p != Provider::Custom) {   // IA personnalisée : ni clé ni mot de passe conservés (jeton d'appareil seulement)
            v.key = ai::loadSecret(QStringLiteral("ai_key_") + provKey(p));
            v.password = ai::loadSecret(QStringLiteral("ai_password_") + provKey(p));
        }
        vals[i] = v;
    }
    QDialog dlg(parent);
    dlg.setWindowTitle(vt("Réglages de l'assistant IA"));
    dlg.setMinimumWidth(580);
    auto* form = new QFormLayout(&dlg);
    auto* provider = new QComboBox(&dlg);
    for (int i = 0; i < ai::kProviderCount; ++i) provider->addItem(ai::providerName(Provider(i)));
    form->addRow(vt("Fournisseur"), provider);
    auto* help = new QLabel(&dlg);
    help->setWordWrap(true);
    help->setOpenExternalLinks(true);
    help->setStyleSheet(QStringLiteral("color: gray;"));
    form->addRow(help);
    auto* url = new QLineEdit(&dlg);
    form->addRow(vt("Adresse du serveur"), url);
    auto* key = new QLineEdit(&dlg);
    key->setEchoMode(QLineEdit::Password);
    form->addRow(vt("Clé API"), key);
    auto* user = new QLineEdit(&dlg);
    form->addRow(vt("Identifiant (facultatif)"), user);
    auto* password = new QLineEdit(&dlg);
    password->setEchoMode(QLineEdit::Password);
    form->addRow(vt("Mot de passe (facultatif)"), password);
    // IA personnalisée : connexion par identifiant et mot de passe (§ 5), test de connexion (§ 4.4). Un seul bloc
    // (boutons, état, journal) affiché ou masqué d'une pièce.
    auto* customBox = new QWidget(&dlg);
    auto* customLay = new QVBoxLayout(customBox);
    customLay->setContentsMargins(0, 0, 0, 0);
    auto* loginLay = new QHBoxLayout;
    auto* loginBtn = new QPushButton(vt("Se connecter"), customBox);
    auto* logoutBtn = new QPushButton(vt("Se déconnecter"), customBox);
    auto* testBtn = new QPushButton(vt("Tester la connexion"), customBox);
    loginLay->addWidget(loginBtn);
    loginLay->addWidget(logoutBtn);
    loginLay->addWidget(testBtn);
    loginLay->addStretch(1);
    customLay->addLayout(loginLay);
    auto* loginState = new QLabel(customBox);
    loginState->setWordWrap(true);
    loginState->setTextInteractionFlags(Qt::TextSelectableByMouse);
    loginState->setMinimumHeight(loginState->fontMetrics().height() * 2 + 4);   // deux lignes, même avant le premier message
    customLay->addWidget(loginState);
    auto* logBox = new QCheckBox(vt("Journal de l'assistant (diagnostic : messages échangés, sans jeton ni contenu des fichiers)"), customBox);
    logBox->setChecked(st.value(QStringLiteral("ai/custom/log"), false).toBool());
    customLay->addWidget(logBox);
    form->addRow(QString(), customBox);

    auto* modelRow = new QWidget(&dlg);
    auto* modelLay = new QHBoxLayout(modelRow);
    modelLay->setContentsMargins(0, 0, 0, 0);
    auto* model = new QComboBox(modelRow);
    model->setEditable(true);
    model->setMinimumWidth(300);
    auto* list = new QPushButton(vt("Lister les modèles"), modelRow);
    modelLay->addWidget(model, 1);
    modelLay->addWidget(list);
    form->addRow(vt("Modèle"), modelRow);
    auto* ctx = new QSpinBox(&dlg);
    ctx->setRange(4096, 262144);
    ctx->setSingleStep(4096);
    ctx->setValue(st.value(QStringLiteral("ai/contextTokens"), 16384).toInt());
    ctx->setSuffix(vt(" tokens"));
    ctx->setToolTip(vt("Taille du contexte demandée à Ollama (num_ctx). Trop petite : la notice et les échanges sont tronqués."));
    form->addRow(vt("Contexte (Ollama)"), ctx);
    auto* steps = new QSpinBox(&dlg);
    steps->setRange(5, 200);
    steps->setValue(st.value(QStringLiteral("ai/maxSteps"), 40).toInt());
    steps->setToolTip(vt("Nombre maximal d'échanges avec l'IA pour une demande (garde-fou contre une boucle)."));
    form->addRow(vt("Étapes au plus par demande"), steps);
    auto* plan = new QCheckBox(vt("Proposer un plan avant de construire (bouton « Construire ce plan »)"), &dlg);
    plan->setChecked(st.value(QStringLiteral("ai/planFirst"), false).toBool());
    form->addRow(QString(), plan);
    auto* store = new QLabel(&dlg);
    store->setWordWrap(true);
    store->setStyleSheet(QStringLiteral("color: gray;"));
    form->addRow(store);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    auto setLoginState = [&](const QString& t, bool error) {
        loginState->setText(t);
        loginState->setStyleSheet(error ? QStringLiteral("color: #e06060;") : QStringLiteral("color: #4caf50;"));
    };
    auto refreshLogin = [&] {
        const bool has = !customToken().isEmpty();
        logoutBtn->setEnabled(has);
        testBtn->setEnabled(has);
        if (loginState->text().isEmpty() || !has)
            setLoginState(has ? vt("Connecté (jeton d'appareil enregistré). « Tester la connexion » pour vérifier.")
                              : vt("Non connecté : identifiant et mot de passe, puis « Se connecter »."), !has);
    };

    int shown = -1;
    auto save = [&] {
        if (shown < 0) return;
        Values& v = vals[shown];
        v.model = model->currentText().trimmed();
        v.url = url->text().trimmed();
        v.key = key->text().trimmed();
        v.user = user->text().trimmed();
        v.password = password->text();
    };
    auto load = [&](int i) {
        save();
        shown = i;
        const Provider p = Provider(i);
        const Values& v = vals[i];
        const bool ollama = p == Provider::Ollama, custom = p == Provider::Custom;
        form->setRowVisible(url, ollama || custom);
        form->setRowVisible(key, !custom);
        form->setRowVisible(user, ollama || custom);
        form->setRowVisible(password, ollama || custom);
        form->setRowVisible(ctx, ollama);
        form->setRowVisible(modelRow, !custom);
        form->setRowVisible(steps, !custom);
        form->setRowVisible(plan, !custom);
        form->setRowVisible(customBox, custom);
        form->labelForField(key)->setProperty("text", ollama ? vt("Jeton (facultatif)") : vt("Clé API"));
        form->labelForField(user)->setProperty("text", custom ? vt("Identifiant") : vt("Identifiant (facultatif)"));
        form->labelForField(password)->setProperty("text", custom ? vt("Mot de passe") : vt("Mot de passe (facultatif)"));
        url->setText(v.url);
        url->setPlaceholderText(custom ? QStringLiteral("https://ia.mondomaine.fr   (ou http://192.168.1.106:8000 en réseau local)")
                                       : QStringLiteral("http://192.168.1.20:11434"));
        key->setText(v.key);
        user->setText(v.user);
        password->setText(v.password);
        model->clear();
        if (!v.model.isEmpty()) model->addItem(v.model);
        model->setCurrentText(v.model);
        if (auto* le = model->lineEdit()) le->setPlaceholderText(ollama ? vt("ex. qwen3:8b — « Lister les modèles »") : vt("« Lister les modèles »"));
        store->setText(custom ? vt("Le mot de passe n'est jamais conservé : le serveur délivre un jeton propre à ce poste, rangé dans : %1.").arg(ai::secretBackendName())
                              : vt("Clés et mots de passe rangés dans : %1.").arg(ai::secretBackendName()));
        switch (p) {
        case Provider::Anthropic:
            help->setText(vt("Clé API à créer sur <a href=\"https://console.anthropic.com/settings/keys\">console.anthropic.com</a> "
                                         "(facturée à l'usage, distincte d'un abonnement Claude.ai)."));
            break;
        case Provider::OpenAI:
            help->setText(vt("Clé API à créer sur <a href=\"https://platform.openai.com/api-keys\">platform.openai.com</a> "
                                         "(facturée à l'usage, distincte d'un abonnement ChatGPT)."));
            break;
        case Provider::Ollama:
            help->setText(vt("Adresse IP et port du serveur Ollama (11434 par défaut). Ollama n'a pas d'identifiant : jeton ou "
                                         "identifiant seulement s'il est derrière un proxy. Sur le serveur, OLLAMA_HOST=0.0.0.0 pour accepter "
                                         "les autres machines du réseau. Choisissez un modèle qui appelle des outils (Qwen3, Qwen3.6, gpt-oss…)."));
            break;
        case Provider::Custom:
            help->setText(vt("Votre serveur d'IA personnel (protocole « VLCAD ↔ IA locale » v1), utilisable depuis Internet. "
                                         "https:// obligatoire hors réseau local ; http:// seulement vers une adresse privée (192.168…, 10…). "
                                         "Le modèle, la recherche web et les fichiers sont gérés par le serveur ; VLCAD exécute ses propres outils."));
            refreshLogin();
            break;
        }
        if (!notice.isEmpty() && custom) setLoginState(notice, true);
        // Lignes masquées / affichées : la mise en page doit être recalculée avant d'ajuster la taille du dialogue.
        form->invalidate();
        form->activate();
        dlg.adjustSize();
        QTimer::singleShot(0, &dlg, [&dlg] { dlg.adjustSize(); });
    };
    QObject::connect(provider, &QComboBox::currentIndexChanged, &dlg, load);
    QObject::connect(list, &QPushButton::clicked, &dlg, [&] {
        save();
        const Values& v = vals[shown];
        ai::ProviderConfig cfg;
        cfg.provider = Provider(shown);
        cfg.baseUrl = cfg.provider == Provider::Ollama ? normalizeOllamaUrl(v.url) : QString();
        cfg.apiKey = v.key;
        cfg.user = v.user;
        cfg.password = v.password;
        if (cfg.provider != Provider::Ollama && cfg.apiKey.isEmpty()) {
            QMessageBox::information(&dlg, dlg.windowTitle(), vt("Saisissez d'abord la clé API."));
            return;
        }
        QApplication::setOverrideCursor(Qt::WaitCursor);
        int status = 0;
        QString netErr, err;
        const QByteArray body = syncRequest(ai::buildModelsRequest(cfg), status, netErr);
        QApplication::restoreOverrideCursor();
        if (status == 0) {
            QMessageBox::warning(&dlg, dlg.windowTitle(), vt("Serveur injoignable : %1").arg(netErr));
            return;
        }
        const QStringList models = ai::parseModels(cfg.provider, status, body, &err);
        if (models.isEmpty()) {
            QMessageBox::warning(&dlg, dlg.windowTitle(), err);
            return;
        }
        const QString cur = model->currentText();
        model->clear();
        model->addItems(models);
        model->setCurrentText(models.contains(cur) ? cur : models.first());
        model->showPopup();
    });
    QObject::connect(loginBtn, &QPushButton::clicked, &dlg, [&] {
        const ai::ServerAddress addr = ai::parseServerAddress(url->text());
        if (!addr.ok) { setLoginState(addr.error, true); return; }
        if (user->text().trimmed().isEmpty() || password->text().isEmpty()) {
            setLoginState(vt("Saisissez l'identifiant et le mot de passe."), true);
            return;
        }
        ai::CustomAiClient cli;
        cli.setServer(addr.base);
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const QString u = user->text().trimmed(), pw = password->text();
        const ai::HttpResult h = waitFor([&](auto cb) { cli.login(u, pw, cb); });
        QApplication::restoreOverrideCursor();
        password->clear();   // oublié dans tous les cas
        if (h.status == 200 && h.json.value(QStringLiteral("token")).isString()) {
            QString e;
            if (!ai::storeSecret(QString::fromLatin1(kTokenKey), h.json.value(QStringLiteral("token")).toString(), &e)) {
                setLoginState(vt("Connecté, mais jeton impossible à enregistrer : %1").arg(e), true);
                return;
            }
            QSettings s2;
            s2.setValue(QStringLiteral("ai/url/custom"), addr.base.toString());
            s2.setValue(QStringLiteral("ai/user/custom"), u);
            s2.setValue(QStringLiteral("ai/custom/tokenServer"), addr.base.toString());
            url->setText(addr.base.toString());
            setLoginState(vt("Connecté en tant que %1%2.").arg(h.json.value(QStringLiteral("user")).toString(u),
                                                                       addr.unencryptedLocal ? vt(" (connexion non chiffrée, réseau local)") : QString()), false);
        } else if (h.status == 401) {
            setLoginState(vt("Identifiant ou mot de passe incorrect"), true);
        } else if (h.status == 429) {
            const int minutes = std::max(1, int(std::ceil(h.json.value(QStringLiteral("retry_after_s")).toDouble(60) / 60.0)));
            setLoginState((minutes > 1 ? vt("Trop d'essais, réessayez dans %1 minutes") : vt("Trop d'essais, réessayez dans %1 minute")).arg(minutes), true);
        } else if (h.status == 400) {
            setLoginState(vt("Requête refusée par le serveur (HTTP 400) : erreur de VLCAD à signaler."), true);
        } else if (h.status == 0) {
            setLoginState(h.tls ? h.error : vt("Serveur injoignable à cette adresse"), true);
        } else {
            setLoginState(vt("Réponse inattendue du serveur (HTTP %1)").arg(h.status), true);
        }
        logoutBtn->setEnabled(!customToken().isEmpty());
        testBtn->setEnabled(!customToken().isEmpty());
    });
    QObject::connect(logoutBtn, &QPushButton::clicked, &dlg, [&] {
        const QString token = customToken();
        const ai::ServerAddress addr = ai::parseServerAddress(customUrlSetting());
        if (!token.isEmpty() && addr.ok) {
            ai::CustomAiClient cli;
            cli.setServer(addr.base);
            cli.setToken(token);
            cli.setHttpTimeoutMs(5000);
            QApplication::setOverrideCursor(Qt::WaitCursor);
            waitFor([&](auto cb) { cli.logout(cb); });   // injoignable : jeton supprimé quand même
            QApplication::restoreOverrideCursor();
        }
        forgetCustomToken();
        setLoginState(vt("Déconnecté : ce poste n'a plus de jeton."), true);
        logoutBtn->setEnabled(false);
        testBtn->setEnabled(false);
    });
    QObject::connect(testBtn, &QPushButton::clicked, &dlg, [&] {
        const ai::ServerAddress addr = ai::parseServerAddress(customUrlSetting());
        const QString token = customToken();
        if (!addr.ok || token.isEmpty()) { refreshLogin(); return; }
        ai::CustomAiClient cli;
        cli.setServer(addr.base);
        cli.setToken(token);
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const ai::HttpResult h = waitFor([&](auto cb) { cli.health(cb); });
        QApplication::restoreOverrideCursor();
        bool expired = false;
        const QString msg = healthMessage(h, &expired);
        if (expired) forgetCustomToken();
        setLoginState(msg, h.status != 200 || !h.json.value(QStringLiteral("protocol")).toArray().contains(1));
        logoutBtn->setEnabled(!customToken().isEmpty());
        testBtn->setEnabled(!customToken().isEmpty());
    });
    provider->setCurrentIndex(notice.isEmpty() ? std::clamp(st.value(QStringLiteral("ai/provider"), 0).toInt(), 0, ai::kProviderCount - 1)
                                               : int(Provider::Custom));
    load(provider->currentIndex());
    if (dlg.exec() != QDialog::Accepted) return false;
    save();
    st.setValue(QStringLiteral("ai/provider"), provider->currentIndex());
    st.setValue(QStringLiteral("ai/contextTokens"), ctx->value());
    st.setValue(QStringLiteral("ai/maxSteps"), steps->value());
    st.setValue(QStringLiteral("ai/planFirst"), plan->isChecked());
    st.setValue(QStringLiteral("ai/custom/log"), logBox->isChecked());
    QString errors;
    for (int i = 0; i < ai::kProviderCount; ++i) {
        const Provider p = Provider(i);
        const Values& v = vals[i];
        if (p == Provider::Custom) {
            // Adresse modifiée sans nouvelle connexion : l'ancien jeton ne vaut plus (customToken le refusera).
            const ai::ServerAddress a = ai::parseServerAddress(v.url);
            st.setValue(QStringLiteral("ai/url/custom"), a.ok ? a.base.toString() : v.url);
            st.setValue(QStringLiteral("ai/user/custom"), v.user);
            continue;
        }
        st.setValue(QStringLiteral("ai/model/") + provKey(p), v.model);
        if (p == Provider::Ollama) {
            st.setValue(QStringLiteral("ai/url/") + provKey(p), normalizeOllamaUrl(v.url));
            st.setValue(QStringLiteral("ai/user/") + provKey(p), v.user);
        }
        QString e;
        if (!ai::storeSecret(QStringLiteral("ai_key_") + provKey(p), v.key, &e)) errors += e + '\n';
        if (!ai::storeSecret(QStringLiteral("ai_password_") + provKey(p), v.password, &e)) errors += e + '\n';
    }
    if (!errors.isEmpty()) QMessageBox::warning(parent, dlg.windowTitle(), vt("Enregistrement des secrets impossible :\n%1").arg(errors));
    return true;
}

// ---------------------------------------------------------------------------------------------------------------

AiPanel::AiPanel(geom::Document& doc, QWidget* parent) : QWidget(parent), m_doc(doc), m_tools(doc) {
    m_net = new QNetworkAccessManager(this);
    setMinimumWidth(340);
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(4, 4, 4, 4);
    auto* top = new QHBoxLayout;
    m_status = new QLabel(this);
    m_status->setStyleSheet(QStringLiteral("color: gray;"));
    m_status->setWordWrap(true);
    m_status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);   // ne pas élargir le panneau
    auto* settings = new QToolButton(this);
    settings->setText(vt("Réglages…"));
    connect(settings, &QToolButton::clicked, this, [this] { openSettings(); });
    auto* clear = new QToolButton(this);
    clear->setText(vt("Nouvelle conversation"));
    connect(clear, &QToolButton::clicked, this, [this] { clearConversation(); });
    m_historyBtn = new QToolButton(this);
    m_historyBtn->setText(vt("Historique…"));
    m_historyBtn->setToolTip(vt("Conversations enregistrées sur le serveur"));
    connect(m_historyBtn, &QToolButton::clicked, this, [this] { showHistory(); });
    top->addStretch(1);
    top->addWidget(m_historyBtn);
    top->addWidget(clear);
    top->addWidget(settings);
    lay->addLayout(top);
    lay->addWidget(m_status);   // fournisseur, modèle, tokens : sur toute la largeur
    m_banner = new QLabel(vt("⚠ Connexion non chiffrée (réseau local)"), this);
    m_banner->setStyleSheet(QStringLiteral("background: #6b4e16; color: #ffe0a0; padding: 3px;"));
    m_banner->setVisible(false);
    lay->addWidget(m_banner);
    m_view = new QTextBrowser(this);
    m_view->setOpenLinks(false);
    connect(m_view, &QTextBrowser::anchorClicked, this, &AiPanel::onAnchor);
    lay->addWidget(m_view, 1);
    m_activity = new QLabel(this);
    m_activity->setStyleSheet(QStringLiteral("color: #e8a33d; font-size: small;"));
    m_activity->setWordWrap(true);
    m_activity->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_activity->setVisible(false);
    lay->addWidget(m_activity);
    // Demande d'accord (outil requires_confirmation) : dans le panneau, sans boîte bloquante.
    m_confirm = new QFrame(this);
    m_confirm->setFrameShape(QFrame::StyledPanel);
    m_confirm->setStyleSheet(QStringLiteral("QFrame { border: 1px solid #e8a33d; border-radius: 4px; }"));
    auto* cl = new QVBoxLayout(m_confirm);
    m_confirmText = new QLabel(m_confirm);
    m_confirmText->setWordWrap(true);
    m_confirmText->setStyleSheet(QStringLiteral("border: none;"));
    m_confirmText->setMinimumWidth(1);   // texte replié à la largeur du panneau, hauteur suivant le texte
    m_confirmAlways = new QCheckBox(vt("Toujours autoriser cet outil pendant cette session"), m_confirm);
    m_confirmAlways->setStyleSheet(QStringLiteral("border: none;"));
    auto* cbRow = new QHBoxLayout;
    auto* allow = new QPushButton(vt("Autoriser"), m_confirm);
    auto* deny = new QPushButton(vt("Refuser"), m_confirm);
    cbRow->addStretch(1);
    cbRow->addWidget(deny);
    cbRow->addWidget(allow);
    cl->addWidget(m_confirmText);
    cl->addWidget(m_confirmAlways);
    cl->addLayout(cbRow);
    m_confirm->setVisible(false);
    lay->addWidget(m_confirm);
    m_confirmTimer = new QTimer(this);
    m_confirmTimer->setSingleShot(true);
    connect(allow, &QPushButton::clicked, this, [this] {
        const QJsonObject call = m_confirmCall;
        if (m_confirmAlways->isChecked()) m_alwaysAllowed.insert(call.value(QStringLiteral("name")).toString());
        closeConfirmation();
        runTool(call);
    });
    connect(deny, &QPushButton::clicked, this, [this] {
        const QJsonObject call = m_confirmCall;
        closeConfirmation();
        finishTool(call.value(QStringLiteral("call_id")).toString(), call.value(QStringLiteral("name")).toString(),
                   toolError(QStringLiteral("user_denied"), vt("L'utilisateur a refusé l'action.")));
    });
    connect(m_confirmTimer, &QTimer::timeout, this, [this] {
        const QJsonObject call = m_confirmCall;
        closeConfirmation();
        finishTool(call.value(QStringLiteral("call_id")).toString(), call.value(QStringLiteral("name")).toString(),
                   toolError(QStringLiteral("timeout"), vt("L'utilisateur n'a pas répondu dans le délai.")));
    });
    // Message en cours de modification (révision 7) et compléments en attente (révision 9).
    m_editBanner = new QLabel(this);
    m_editBanner->setWordWrap(true);
    m_editBanner->setStyleSheet(QStringLiteral("background: #2f4a6b; color: #d8e8ff; padding: 3px;"));
    m_editBanner->setVisible(false);
    connect(m_editBanner, &QLabel::linkActivated, this, [this] { cancelEdit(); });
    lay->addWidget(m_editBanner);
    m_pendingLabel = new QLabel(this);
    m_pendingLabel->setWordWrap(true);
    m_pendingLabel->setStyleSheet(QStringLiteral("color: #8fb8e8; font-size: small; font-style: italic;"));
    m_pendingLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_pendingLabel->setVisible(false);
    lay->addWidget(m_pendingLabel);
    m_build = new QPushButton(vt("Construire ce plan"), this);
    m_build->setVisible(false);
    connect(m_build, &QPushButton::clicked, this, [this] { buildPlan(); });
    lay->addWidget(m_build);
    m_input = new QPlainTextEdit(this);
    m_input->setPlaceholderText(vt("Votre demande… (Ctrl+Entrée pour envoyer)\nex. « Platine 120 × 80 × 8 avec 4 trous Ø 6,5 à 10 mm des bords et congés R5 »"));
    m_input->setMaximumHeight(110);
    m_input->installEventFilter(this);
    lay->addWidget(m_input);
    auto* attachRow = new QHBoxLayout;
    m_attachLabel = new QLabel(this);
    m_attachLabel->setStyleSheet(QStringLiteral("color: gray; font-size: small;"));
    m_attachLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_clearAttach = new QToolButton(this);
    m_clearAttach->setText(QStringLiteral("×"));
    m_clearAttach->setToolTip(vt("Retirer les pièces jointes"));
    connect(m_clearAttach, &QToolButton::clicked, this, [this] {
        m_attachments = {};
        m_attachNames.clear();
        updateAttachments();
    });
    attachRow->addWidget(m_attachLabel, 1);
    attachRow->addWidget(m_clearAttach);
    lay->addLayout(attachRow);
    auto* row = new QHBoxLayout;
    m_attach = new QToolButton(this);
    m_attach->setText(vt("Joindre…"));
    m_attach->setToolTip(vt("Envoyer un fichier au serveur avec la prochaine demande (STEP, image, PDF…)"));
    connect(m_attach, &QToolButton::clicked, this, [this] { attachFile(); });
    m_send = new QPushButton(vt("Envoyer"), this);
    m_stop = new QPushButton(vt("Arrêter"), this);
    m_stop->setEnabled(false);
    connect(m_send, &QPushButton::clicked, this, [this] { send(); });
    connect(m_stop, &QPushButton::clicked, this, [this] { stop(vt("Arrêté.")); });
    row->addWidget(m_attach);
    row->addStretch(1);
    row->addWidget(m_stop);
    row->addWidget(m_send);
    lay->addLayout(row);
    appendInfo(vt("Décrivez la pièce ou la modification voulue. L'assistant voit les pièces du document (dimensions, faces, "
                              "arêtes, historique) et construit dans VLCAD ; Ctrl+Z annule toute sa dernière demande."));
    setupCustomClient();
    updateAttachments();
    updateLayoutForProvider();
    updateStatus();
}

bool AiPanel::isCustom() const {
    return QSettings().value(QStringLiteral("ai/provider"), 0).toInt() == int(Provider::Custom);
}

void AiPanel::focusInput() { m_input->setFocus(); }

void AiPanel::openSettings(const QString& notice) {
    if (aiSettingsDialog(this, notice)) {
        // Adresse, jeton ou fournisseur changés : nouvelle connexion avec les nouveaux réglages.
        if (m_custom) m_custom->disconnectFromServer();
        setupCustomClient();
        updateLayoutForProvider();
        if (isCustom() && isVisible()) ensureCustomConnected();
        updateStatus();
    }
}

void AiPanel::updateLayoutForProvider() {
    const bool custom = isCustom();
    m_historyBtn->setVisible(custom);
    m_attach->setVisible(custom);
    m_activity->setVisible(custom && !m_activity->text().isEmpty());
    const ai::ServerAddress a = ai::parseServerAddress(customUrlSetting());
    m_banner->setVisible(custom && a.ok && a.unencryptedLocal);
    updateAttachments();
}

void AiPanel::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    if (isCustom()) ensureCustomConnected();
}

ai::ProviderConfig AiPanel::currentConfig(QString* missing) const {
    QSettings st;
    ai::ProviderConfig c;
    c.provider = Provider(std::clamp(st.value(QStringLiteral("ai/provider"), 0).toInt(), 0, ai::kProviderCount - 1));
    const QString k = provKey(c.provider);
    if (c.provider == Provider::Custom) {
        if (missing) missing->clear();
        return c;
    }
    c.model = st.value(QStringLiteral("ai/model/") + k, defaultModel(c.provider)).toString();
    c.apiKey = ai::loadSecret(QStringLiteral("ai_key_") + k);
    if (c.provider == Provider::Ollama) {
        c.baseUrl = st.value(QStringLiteral("ai/url/") + k, ai::defaultBaseUrl(c.provider)).toString();
        c.user = st.value(QStringLiteral("ai/user/") + k).toString();
        c.password = ai::loadSecret(QStringLiteral("ai_password_") + k);
        c.contextTokens = st.value(QStringLiteral("ai/contextTokens"), 16384).toInt();
    }
    if (missing) {
        missing->clear();
        if (c.model.isEmpty()) *missing = vt("aucun modèle choisi");
        else if (c.provider != Provider::Ollama && c.apiKey.isEmpty()) *missing = vt("clé API manquante");
    }
    return c;
}

void AiPanel::updateStatus() {
    if (isCustom()) {
        QString t = vt("IA personnalisée — ");
        switch (m_custom->state()) {
        case ai::ConnState::Ready: {
            const QJsonObject w = m_custom->welcomeInfo();
            QString who = w.value(QStringLiteral("display_name")).toString();   // révision 8 ; sinon l'identifiant
            if (who.trimmed().isEmpty()) who = w.value(QStringLiteral("user")).toString();
            t += vt("Connecté (%1, modèle %2)").arg(who,
                                                              w.value(QStringLiteral("server")).toObject().value(QStringLiteral("model")).toString());
            break;
        }
        case ai::ConnState::Connecting: t += vt("Connexion…"); break;
        case ai::ConnState::Reconnecting: t += vt("Reconnexion… (tentative %1)").arg(std::max(1, m_custom->attempt())); break;
        case ai::ConnState::Offline: t += vt("Hors ligne"); break;
        case ai::ConnState::Expired:
            t += m_sessionExpired ? vt("Session expirée (Réglages… > Se connecter)") : vt("Non connecté (Réglages… > Se connecter)");
            break;
        }
        if (m_promptTokens + m_completionTokens > 0)
            t += vt("\nTokens : %1 lus, %2 écrits").arg(m_promptTokens).arg(m_completionTokens);
        m_status->setText(t);
        return;
    }
    QString missing;
    const ai::ProviderConfig c = currentConfig(&missing);
    QString t = QStringLiteral("%1 — %2").arg(ai::providerName(c.provider), c.model.isEmpty() ? QStringLiteral("?") : c.model);
    if (!missing.isEmpty()) t += vt(" (%1 : Réglages…)").arg(missing);
    if (m_inTokens + m_outTokens > 0)
        t += m_cachedTokens > 0 ? vt("\nTokens : %1 lus (dont %2 en cache), %3 écrits").arg(m_inTokens).arg(m_cachedTokens).arg(m_outTokens)
                                : vt("\nTokens : %1 lus, %2 écrits").arg(m_inTokens).arg(m_outTokens);
    m_status->setText(t);
}

bool AiPanel::eventFilter(QObject* o, QEvent* e) {
    if (o == m_input && e->type() == QEvent::KeyPress) {
        auto* k = static_cast<QKeyEvent*>(e);
        if ((k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) && (k->modifiers() & Qt::ControlModifier)) {
            send();
            return true;
        }
        if (k->key() == Qt::Key_Escape && !m_editTurnId.isEmpty()) {   // abandon de la modification d'un message
            cancelEdit();
            m_input->clear();
            return true;
        }
    }
    return QWidget::eventFilter(o, e);
}

void AiPanel::appendHtml(const QString& html) {
    // Pendant la réception d'une réponse, les lignes annexes attendent la fin du tour (la bulle reste d'un seul tenant).
    if (m_bubbleStart >= 0) {
        m_turnNotes << html;
        return;
    }
    m_view->append(html);
    m_view->verticalScrollBar()->setValue(m_view->verticalScrollBar()->maximum());
}

void AiPanel::appendUser(const QString& t, const QString& editKey) {
    QString link;
    if (!editKey.isEmpty()) {   // révision 7 : le message peut être modifié (le serveur efface la suite)
        m_editText[editKey] = t;
        link = QStringLiteral(" <a href=\"vlcad-edit:%1\" style=\"color:gray; font-size:small\">%2</a>")
                   .arg(editKey.toHtmlEscaped(), vt("modifier"));
    }
    QString html = vt("<p style=\"margin-top:10px\"><b style=\"color:#4a9eff\">Vous :</b> %1</p>").arg(esc(t));
    const qsizetype close = html.lastIndexOf(QStringLiteral("</p>"));
    html.insert(close < 0 ? html.size() : close, link);   // lien sur la même ligne que le message
    appendHtml(html);
}

int AiPanel::docEnd() const { return std::max(0, m_view->document()->characterCount() - 1); }

void AiPanel::startEdit(const QString& key) {
    if (!isCustom()) return;
    if (m_busy) {
        appendInfo(vt("Un tour est en cours : attendez la fin de la réponse (ou « Arrêter ») pour modifier un message."),
                   QStringLiteral("#e06060"));
        return;
    }
    QString turn;
    if (key.startsWith(QStringLiteral("t:"))) turn = key.mid(2);
    else if (const auto it = m_ridTurn.find(key.mid(2)); it != m_ridTurn.end()) turn = it->second;
    if (turn.isEmpty()) {
        appendInfo(vt("Ce message n'a pas encore de tour sur le serveur : il ne peut pas être modifié."), QStringLiteral("#e06060"));
        return;
    }
    m_editTurnId = turn;
    m_input->setPlainText(m_editText[key]);
    m_input->setFocus();
    m_editBanner->setText(vt("Modification d'un message envoyé : « Envoyer » le remplace et efface toute la suite de la "
                             "conversation (réponses et modifications suivantes). <a href=\"cancel\">Annuler</a>"));
    m_editBanner->setVisible(true);
}

void AiPanel::cancelEdit() {
    m_editTurnId.clear();
    m_editBanner->setVisible(false);
}

void AiPanel::updatePending() {
    QStringList lines;
    for (const auto& p : m_pending) lines << vt("Complément en attente : « %1 »").arg(p.second.simplified().left(200));
    m_pendingLabel->setText(lines.join(QLatin1Char('\n')));
    m_pendingLabel->setVisible(!lines.isEmpty());
}

void AiPanel::truncateFrom(qint64 fromSeq) {
    // Révision 7 : tout ce qui vient d'événements de seq ≥ fromSeq disparaît de l'affichage.
    const auto it = m_seqPos.lower_bound(fromSeq);
    if (it == m_seqPos.end()) return;
    QTextCursor c(m_view->document());
    c.setPosition(std::min(it->second, docEnd()));
    c.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
    c.removeSelectedText();
    m_seqPos.erase(it, m_seqPos.end());
    m_bubbleStart = -1;
    m_turnNotes.clear();
    m_turnPrefix.clear();
}

void AiPanel::appendAssistant(const QString& t) {
    if (t.trimmed().isEmpty()) return;
    m_view->append(vt("<b style=\"color:#e8a33d\">Assistant :</b>"));
    QTextCursor c = m_view->textCursor();
    c.movePosition(QTextCursor::End);
    c.insertBlock();
    c.insertMarkdown(t);
    m_view->verticalScrollBar()->setValue(m_view->verticalScrollBar()->maximum());
}

void AiPanel::appendInfo(const QString& t, const QString& color) {
    appendHtml(QStringLiteral("<span style=\"color:%1; font-size:small\">%2</span>").arg(color, esc(t)));
}

void AiPanel::setBusy(bool on) {
    m_busy = on;
    // IA personnalisée (révision 9) : pendant un tour, « Compléter » remet une précision à l'assistant sans l'arrêter.
    const bool complement = on && isCustom();
    m_send->setEnabled(!on || complement);
    m_send->setText(complement ? vt("Compléter") : vt("Envoyer"));
    m_send->setToolTip(complement ? vt("Ajouter une précision ou corriger la direction prise : l'assistant la lit à son étape "
                                       "suivante, sans arrêter la réponse")
                                  : QString());
    m_stop->setEnabled(on);
    if (on) m_build->setVisible(false);
    emit busyChanged(on);
}

void AiPanel::clearConversation() {
    if (isCustom()) {
        if (m_busy) {
            appendInfo(vt("Un tour est en cours : « Arrêter » d'abord."), QStringLiteral("#e06060"));
            return;
        }
        if (!m_convId.isEmpty()) m_custom->forgetConversation(m_convId);
        m_convId.clear();
        m_bubbleStart = -1;
        m_turnNotes.clear();
        m_view->clear();
        m_seqPos.clear();
        m_turnSeq.clear();
        m_pending.clear();
        updatePending();
        cancelEdit();
        appendInfo(vt("Nouvelle conversation (créée sur le serveur au premier message)."));
        return;
    }
    if (m_busy) stop();
    m_history.clear();
    m_view->clear();
    m_build->setVisible(false);
    m_inTokens = m_outTokens = m_cachedTokens = 0;
    appendInfo(vt("Nouvelle conversation."));
    updateStatus();
}

void AiPanel::send() {
    if (m_busy && !isCustom()) return;
    const QString text = m_input->toPlainText().trimmed();
    if (text.isEmpty()) return;
    if (isCustom()) {
        if (m_busy) {   // révision 9 : complément pendant le tour
            if (m_convId.isEmpty() || m_custom->state() != ai::ConnState::Ready) {
                appendInfo(vt("Complément impossible pour l'instant (conversation pas encore ouverte ou connexion coupée)."),
                           QStringLiteral("#e06060"));
                return;
            }
            QString rid;
            if (!m_custom->sendComplement(m_convId, text, &rid)) return;
            m_input->clear();
            m_pending.push_back({rid, text});
            updatePending();
            return;
        }
        if (m_custom->state() != ai::ConnState::Ready) {
            appendInfo(vt("Pas connecté au serveur : la demande n'est pas envoyée (elle reste dans la zone de saisie)."), QStringLiteral("#e06060"));
            if (m_custom->state() == ai::ConnState::Expired) openSettings(customToken().isEmpty() ? QString() : vt("Session expirée, reconnectez-vous"));
            else ensureCustomConnected();
            return;
        }
        if (!m_editTurnId.isEmpty() && !m_convId.isEmpty()) {   // révision 7 : message modifié
            QString rid;
            if (!m_custom->editMessage(m_convId, m_editTurnId, text, &rid)) return;
            m_editRequest = rid;
            m_editRequestText = text;
            m_input->clear();
            cancelEdit();
            setBusy(true);
            m_activity->setText(vt("Message modifié envoyé…"));
            m_activity->setVisible(true);
            return;   // le serveur efface la suite puis renvoie le message (user.message)
        }
        m_input->clear();
        m_sendPos = docEnd();
        m_sendKey = QString::number(++m_sendCount);
        appendUser(text, QStringLiteral("r:") + m_sendKey);   // « modifier » utilisable dès que le tour a démarré
        if (m_convId.isEmpty()) {
            m_pendingText = text;
            m_pendingRequest = m_custom->createConversation(text.simplified().left(60));
            setBusy(true);
            return;
        }
        sendCustom(text);
        return;
    }
    QString missing;
    m_cfg = currentConfig(&missing);
    if (!missing.isEmpty()) {
        appendInfo(vt("Impossible d'envoyer : %1. Ouvrez les réglages.").arg(missing), QStringLiteral("#e06060"));
        openSettings();
        return;
    }
    m_input->clear();
    appendUser(text);
    const bool planFirst = QSettings().value(QStringLiteral("ai/planFirst"), false).toBool();
    startRequest(text, planFirst);
}

void AiPanel::buildPlan() {
    if (m_busy) return;
    QString missing;
    m_cfg = currentConfig(&missing);
    if (!missing.isEmpty()) return;
    appendUser(vt("Construis ce plan."));
    startRequest(vt("Le plan me convient : construis-le maintenant avec les outils."), false);
}

void AiPanel::startRequest(const QString& userText, bool planMode) {
    m_planMode = planMode;
    m_tools.beginRequest();
    m_steps = 0;
    // L'IA voit toujours l'état actuel du document, même modifié à la main entre deux demandes.
    ai::ChatMessage m;
    m.text = vt("État actuel du document :\n%1\n\nDemande :\n%2").arg(m_tools.documentSummary(), userText);
    if (planMode)
        m.text += vt("\n\n(Mode plan : tu peux lire le modèle (describe_part, plane_info, measure…) mais ne construis rien. Réponds par "
                                 "un plan numéroté — pièces, plans, esquisses avec cotes, opérations ; l'utilisateur le validera.)");
    m_history.push_back(m);
    setBusy(true);
    request();
}

void AiPanel::request() {
    const ai::HttpRequest hr = ai::buildChatRequest(m_cfg, ai::aiNotice(), m_history, ai::AiTools::schemas());
    QNetworkRequest req(hr.url);
    for (const auto& h : hr.headers) req.setRawHeader(h.first, h.second);
    req.setTransferTimeout(m_cfg.provider == Provider::Ollama ? 600000 : 300000);   // modèle local : peut être lent
    m_reply = m_net->post(req, hr.body);
    connect(m_reply, &QNetworkReply::finished, this, &AiPanel::onReply);
    if (m_steps == 0) appendInfo(vt("… l'assistant réfléchit"));
}

void AiPanel::onReply() {
    QNetworkReply* reply = qobject_cast<QNetworkReply*>(sender());
    if (!reply) return;
    reply->deleteLater();
    if (reply != m_reply) return;   // réponse d'une demande arrêtée
    m_reply = nullptr;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();
    if (status == 0) {
        stop(vt("Serveur injoignable : %1").arg(reply->errorString()));
        return;
    }
    const ai::ChatReply r = ai::parseChatReply(m_cfg.provider, status, body);
    if (!r.ok) {
        stop(vt("Erreur : %1").arg(r.error));
        return;
    }
    m_inTokens += r.inputTokens;
    m_outTokens += r.outputTokens;
    m_cachedTokens += r.cachedTokens;
    ai::ChatMessage a;
    a.role = ai::ChatMessage::Role::Assistant;
    a.text = r.text;
    a.calls = r.calls;
    m_history.push_back(a);
    appendAssistant(r.text);
    updateStatus();
    if (r.calls.empty()) {
        setBusy(false);
        if (m_planMode) m_build->setVisible(true);
        return;
    }
    bool changed = false, drawing = false;
    for (const ai::ToolCall& c : r.calls) {
        const ai::AiTools::Result res = m_planMode && !ai::AiTools::isReadOnly(c.name)
            ? ai::AiTools::Result{vt("ERREUR : mode plan, rien n'est construit avant la validation de l'utilisateur. Propose le plan."), false, false}
            : m_tools.run(c.name, c.args);
        changed = changed || res.changed;
        drawing = drawing || res.drawing;
        ai::ChatMessage t;
        t.role = ai::ChatMessage::Role::Tool;
        t.toolCallId = c.id;
        t.toolName = c.name;
        // Résultat très long (grosse pièce importée) : tronqué pour ménager le contexte.
        t.text = res.text.size() > 16000 ? res.text.left(16000) + vt("\n… (tronqué : utilisez max ou detail pour cibler)") : res.text;
        t.toolError = !res.ok;
        m_history.push_back(t);
        appendInfo(QStringLiteral("⚙ %1 — %2").arg(c.name, res.text.section('\n', 0, 0).left(160)), res.ok ? QStringLiteral("gray") : QStringLiteral("#e06060"));
    }
    if (changed) emit documentChanged();
    if (drawing) emit drawingChanged();
    const int maxSteps = QSettings().value(QStringLiteral("ai/maxSteps"), 40).toInt();
    if (++m_steps >= maxSteps) {
        stop(vt("Arrêt : %1 étapes atteintes (réglable dans Réglages…).").arg(maxSteps));
        return;
    }
    request();
}

void AiPanel::stop(const QString& why) {
    if (isCustom()) {
        if (!m_turnId.isEmpty() && !m_convId.isEmpty() && m_custom->state() == ai::ConnState::Ready) {
            m_custom->cancelTurn(m_convId, m_turnId);   // le serveur répond par turn.finished « cancelled »
            m_activity->setText(vt("Arrêt demandé…"));
            m_activity->setVisible(true);
            const QString turn = m_turnId;
            QTimer::singleShot(15000, this, [this, turn] {
                if (m_busy && m_turnId == turn) {
                    appendInfo(vt("Le serveur n'a pas confirmé l'arrêt."), QStringLiteral("#e06060"));
                    setBusy(false);
                }
            });
            return;
        }
        m_pendingText.clear();
        m_pendingRequest.clear();
        if (!why.isEmpty()) appendInfo(why, QStringLiteral("#e06060"));
        setBusy(false);
        return;
    }
    if (m_reply) {
        QNetworkReply* r = m_reply;
        m_reply = nullptr;
        r->abort();
    }
    // Conversation cohérente : un appel d'outil sans résultat serait refusé au message suivant.
    if (!m_history.empty() && m_history.back().role == ai::ChatMessage::Role::Assistant && !m_history.back().calls.empty())
        m_history.back().calls.clear();
    while (!m_history.empty() && m_history.back().role == ai::ChatMessage::Role::User) m_history.pop_back();
    if (!why.isEmpty()) appendInfo(why, QStringLiteral("#e06060"));
    setBusy(false);
    updateStatus();
}

// ---------------------------------------------------------------------------------------------------------------
// IA personnalisée

void AiPanel::setupCustomClient() {
    if (!m_custom) {
        m_custom = new ai::CustomAiClient(this);
        connect(m_custom, &ai::CustomAiClient::stateChanged, this, [this](ai::ConnState s, int, const QString& detail) {
            if (s == ai::ConnState::Ready) m_sessionExpired = false;
            updateStatus();
            if (s == ai::ConnState::Reconnecting && m_busy) {
                m_activity->setText(vt("Connexion perdue : reconnexion (le tour continue sur le serveur)…"));
                m_activity->setVisible(true);
            }
            if (s == ai::ConnState::Offline && !detail.isEmpty()) appendInfo(vt("Hors ligne : %1").arg(detail), QStringLiteral("#e06060"));
        });
        connect(m_custom, &ai::CustomAiClient::welcomed, this, [this](const QJsonObject& w) {
            for (const QJsonValue& r : w.value(QStringLiteral("tools_rejected")).toArray())
                appendInfo(vt("Outil refusé par le serveur : %1 (%2)").arg(r.toObject().value(QStringLiteral("name")).toString(),
                                                                                    r.toObject().value(QStringLiteral("reason")).toString()), QStringLiteral("#e06060"));
            updateStatus();
        });
        connect(m_custom, &ai::CustomAiClient::conversationReady, this, [this](const QJsonObject& m) {
            const QString id = m.value(QStringLiteral("conversation_id")).toString();
            if (!m_pendingRequest.isEmpty() && m.value(QStringLiteral("request_id")).toString() == m_pendingRequest) {
                m_pendingRequest.clear();
                m_convId = id;
                const QString text = m_pendingText;
                m_pendingText.clear();
                sendCustom(text);
                return;
            }
            if (id == m_convId) setBusy(m.value(QStringLiteral("turn_in_progress")).toBool());
        });
        connect(m_custom, &ai::CustomAiClient::conversationList, this, [this](const QJsonArray& list) {
            if (!m_listWanted) return;
            m_listWanted = false;
            QMenu menu(this);
            if (list.isEmpty()) menu.addAction(vt("(aucune conversation)"))->setEnabled(false);
            for (const QJsonValue& v : list) {
                const QJsonObject c = v.toObject();
                const QDateTime when = QDateTime::fromString(c.value(QStringLiteral("updated_at")).toString(), Qt::ISODate).toLocalTime();
                QString label = c.value(QStringLiteral("title")).toString();
                if (label.isEmpty()) label = vt("(sans titre)");
                if (when.isValid()) label += QStringLiteral("  —  ") + QLocale().toString(when, QLocale::ShortFormat);
                const QString client = c.value(QStringLiteral("client")).toString();
                if (!client.isEmpty() && client != QStringLiteral("VLCAD")) label += QStringLiteral("  (%1)").arg(client);
                QAction* a = menu.addAction(label);
                const QString id = c.value(QStringLiteral("conversation_id")).toString();
                const QString title = c.value(QStringLiteral("title")).toString();
                connect(a, &QAction::triggered, this, [this, id, title] {
                    if (m_busy) {
                        appendInfo(vt("Un tour est en cours : « Arrêter » d'abord."), QStringLiteral("#e06060"));
                        return;
                    }
                    if (!m_convId.isEmpty() && m_convId != id) m_custom->forgetConversation(m_convId);
                    m_convId = id;
                    m_bubbleStart = -1;
                    m_turnNotes.clear();
                    m_view->clear();
                    m_seqPos.clear();
                    m_turnSeq.clear();
                    m_pending.clear();
                    updatePending();
                    cancelEdit();
                    appendInfo(vt("Conversation « %1 » reprise depuis le serveur.").arg(title));
                    m_custom->resumeConversation(id, 0);   // tout l'historique est rejoué
                });
            }
            menu.exec(m_historyBtn->mapToGlobal(QPoint(0, m_historyBtn->height())));
        });
        connect(m_custom, &ai::CustomAiClient::conversationEvent, this, &AiPanel::onCustomEvent);
        connect(m_custom, &ai::CustomAiClient::toolCall, this, &AiPanel::onToolCall);
        connect(m_custom, &ai::CustomAiClient::serverError, this, [this](const QJsonObject& e) {
            const QString code = e.value(QStringLiteral("code")).toString();
            QString msg = e.value(QStringLiteral("message")).toString();
            if (code == QStringLiteral("turn_in_progress")) msg = vt("Un tour est déjà en cours dans cette conversation.");
            else if (code == QStringLiteral("unknown_conversation")) {
                if (!m_convId.isEmpty()) m_custom->forgetConversation(m_convId);
                m_convId.clear();
                msg = vt("Conversation inconnue du serveur : renvoyez la demande (une nouvelle conversation sera créée).");
            } else if (e.contains(QStringLiteral("retry_after_s"))) {
                msg += vt(" (réessayez dans %1 s)").arg(e.value(QStringLiteral("retry_after_s")).toInt());
            }
            const QString rid = e.value(QStringLiteral("request_id")).toString();
            if (!rid.isEmpty() && rid == m_editRequest) {   // révision 7 : modification refusée
                if (code == QStringLiteral("not_found")) msg = vt("ce message ne peut plus être modifié (trop ancien ou inconnu du serveur).");
                else if (code == QStringLiteral("turn_in_progress")) msg = vt("un tour est en cours : « Arrêter » d'abord.");
                else if (code == QStringLiteral("bad_request")) msg = vt("le message modifié est vide.");
                appendInfo(vt("Modification refusée : %1").arg(msg.isEmpty() ? code : msg), QStringLiteral("#e06060"));
                if (m_input->toPlainText().trimmed().isEmpty()) m_input->setPlainText(m_editRequestText);
                m_editRequest.clear();
                if (m_turnId.isEmpty()) {
                    setBusy(false);
                    m_activity->setVisible(false);
                }
                return;
            }
            const auto pend = std::find_if(m_pending.begin(), m_pending.end(), [&](const auto& p) { return p.first == rid; });
            if (!rid.isEmpty() && pend != m_pending.end()) {   // révision 9 : complément refusé, texte rendu à la saisie
                appendInfo(vt("Complément refusé : %1").arg(msg.isEmpty() ? code : msg), QStringLiteral("#e06060"));
                if (m_input->toPlainText().trimmed().isEmpty()) m_input->setPlainText(pend->second);
                m_pending.erase(pend);
                updatePending();
                return;
            }
            appendInfo(vt("Serveur : %1").arg(msg.isEmpty() ? code : msg), QStringLiteral("#e06060"));
            if (m_busy && m_turnId.isEmpty() && (rid.isEmpty() || rid == m_pendingRequest || code != QStringLiteral("turn_in_progress"))) {
                m_pendingRequest.clear();
                m_pendingText.clear();
                setBusy(false);
            }
        });
        connect(m_custom, &ai::CustomAiClient::sessionExpired, this, [this] {
            m_sessionExpired = true;
            forgetCustomToken();
            updateStatus();
            appendInfo(vt("Session expirée, reconnectez-vous."), QStringLiteral("#e06060"));
            if (m_busy) setBusy(false);
            closeConfirmation();
            QTimer::singleShot(0, this, [this] { openSettings(vt("Session expirée, reconnectez-vous")); });
        });
        connect(m_custom, &ai::CustomAiClient::protocolMismatch, this, [this] {
            appendInfo(vt("Version de protocole incompatible : mettez VLCAD à jour."), QStringLiteral("#e06060"));
        });
        connect(m_custom, &ai::CustomAiClient::tlsFailure, this, [this](const QString& err) {
            appendInfo(vt("Certificat du serveur refusé, connexion annulée : %1").arg(err), QStringLiteral("#e06060"));
        });
        connect(m_custom, &ai::CustomAiClient::logLine, this, &AiPanel::writeLog);
        const QJsonArray decls = ai::customToolDeclarations();
        for (const QJsonValue& v : decls) m_decl[v.toObject().value(QStringLiteral("name")).toString()] = v.toObject();
        m_custom->setTools(decls);
        m_custom->setClientInfo(QJsonObject{{"name", "VLCAD"}, {"version", QStringLiteral(VLCAD_VERSION_STRING)},
                                            {"os", QSysInfo::prettyProductName()}, {"locale", "fr-FR"}});
    }
    const ai::ServerAddress a = ai::parseServerAddress(customUrlSetting());
    const QString token = customToken();
    if (a.ok && (m_custom->server() != a.base)) {
        m_custom->disconnectFromServer();
        m_custom->setServer(a.base);
    }
    m_custom->setToken(token);
}

void AiPanel::ensureCustomConnected() {
    if (!isCustom()) return;
    setupCustomClient();
    const ai::ServerAddress a = ai::parseServerAddress(customUrlSetting());
    if (!a.ok) {
        updateStatus();
        return;
    }
    const ai::ConnState s = m_custom->state();
    if (s == ai::ConnState::Ready || s == ai::ConnState::Connecting || s == ai::ConnState::Reconnecting) return;
    if (customToken().isEmpty()) {
        updateStatus();
        return;
    }
    m_custom->connectToServer();
}

void AiPanel::shutdown() {
    if (!m_custom || m_custom->state() == ai::ConnState::Offline || m_custom->state() == ai::ConnState::Expired) return;
    if (!m_turnId.isEmpty() && !m_convId.isEmpty()) m_custom->cancelTurn(m_convId, m_turnId);
    // Fermeture propre (code 1000) : quelques centaines de millisecondes au plus pour que les trames partent.
    QEventLoop loop;
    QTimer::singleShot(800, &loop, &QEventLoop::quit);
    connect(m_custom, &ai::CustomAiClient::stateChanged, &loop, [&loop](ai::ConnState s) { if (s == ai::ConnState::Offline) loop.quit(); });
    QTimer::singleShot(50, m_custom, [this] { m_custom->disconnectFromServer(); });
    loop.exec();
}

void AiPanel::sendCustom(const QString& text) {
    QString rid;
    const bool sent = m_custom->sendMessage(m_convId, text, documentContext(), m_attachments, &rid);
    if (sent) m_lastSendRequest = rid;
    else {
        appendInfo(vt("Envoi impossible (connexion fermée) : renvoyez la demande une fois reconnecté."), QStringLiteral("#e06060"));
        setBusy(false);
        return;
    }
    m_attachments = {};
    m_attachNames.clear();
    updateAttachments();
    setBusy(true);
    m_activity->setText(vt("Demande envoyée…"));
    m_activity->setVisible(true);
}

void AiPanel::startBubble() {
    m_view->append(vt("<b style=\"color:#e8a33d\">Assistant :</b>"));
    QTextCursor c = m_view->textCursor();
    c.movePosition(QTextCursor::End);
    c.insertBlock(QTextBlockFormat(), QTextCharFormat());
    m_bubbleStart = c.position();
    m_bubbleText.clear();
}

void AiPanel::flushTurnNotes() {
    m_bubbleStart = -1;
    const QStringList notes = m_turnNotes;
    m_turnNotes.clear();
    for (const QString& h : notes) appendHtml(h);
}

void AiPanel::onCustomEvent(const QJsonObject& m, bool replay) {
    const QString type = m.value(QStringLiteral("type")).toString();
    if (m.value(QStringLiteral("conversation_id")).toString() != m_convId && type != QStringLiteral("tool.cancel")) return;
    auto activity = [this](const QString& t) {
        m_activity->setText(t);
        m_activity->setVisible(!t.isEmpty());
    };
    // Révision 7 : position du texte affiché à partir de chaque événement numéroté (conversation.truncated).
    const qint64 seq = m.value(QStringLiteral("seq")).toInteger(-1);
    const QString evTurn = m.value(QStringLiteral("turn_id")).toString();
    const QString evRid = m.value(QStringLiteral("request_id")).toString();
    if (seq >= 0 && type != QStringLiteral("conversation.truncated")) {
        // Notre propre message est affiché dès l'envoi : son tour commence avant « Vous : ».
        const bool ownStart = type == QStringLiteral("turn.started") && !replay && !evRid.isEmpty() &&
                              evRid == m_lastSendRequest && m_sendPos >= 0;
        m_seqPos.emplace(seq, ownStart ? std::min(m_sendPos, docEnd()) : docEnd());
        if (!evTurn.isEmpty()) m_turnSeq.emplace(evTurn, seq);
    }
    if (type == QStringLiteral("turn.started")) {
        m_turnId = evTurn;
        m_bubbleStart = -1;
        m_turnNotes.clear();
        m_turnPrefix.clear();
        setBusy(true);
        activity(vt("L'assistant réfléchit…"));
        // Tour lancé par ce panneau (request_id de notre message.send) : son user.message est déjà affiché.
        m_ownTurnId = (!replay && evRid == m_lastSendRequest) ? m_turnId : QString();
        if (!m_ownTurnId.isEmpty()) {
            if (!m_sendKey.isEmpty()) m_ridTurn[m_sendKey] = m_turnId;   // lien « modifier » de notre message -> tour
            m_sendKey.clear();
            m_sendPos = -1;
        }
        if (!evRid.isEmpty() && evRid == m_editRequest) m_editRequest.clear();   // le message modifié est relancé
        if (!replay) {
            m_tools.beginRequest();   // un seul Ctrl+Z pour tout le tour
            m_lastAiRev = m_doc.revision();
        }
    } else if (type == QStringLiteral("user.message")) {
        // Révision 4 : question de l'utilisateur, rejouée par conversation.resume (historique). En direct, ignorée pour
        // notre propre tour (déjà affichée à l'envoi) ; affichée si elle vient d'ailleurs (autre appareil, interface web).
        // Révision 5 : request_id présent si le tour vient d'un message.send ; le nôtre est reconnu par l'un ou l'autre.
        const QString text = m.value(QStringLiteral("text")).toString();
        const QString rid = m.value(QStringLiteral("request_id")).toString();
        const bool ours = !replay && ((!m_ownTurnId.isEmpty() && m.value(QStringLiteral("turn_id")).toString() == m_ownTurnId) ||
                                      (!rid.isEmpty() && rid == m_lastSendRequest));
        if (!text.trimmed().isEmpty() && !ours) appendUser(text, evTurn.isEmpty() ? QString() : QStringLiteral("t:") + evTurn);
    } else if (type == QStringLiteral("turn.queued")) {
        // Révisions 5 et 6 : le modèle sert un autre utilisateur, ou l'administrateur change de modèle.
        const int ahead = m.value(QStringLiteral("ahead")).toInt();
        if (m.value(QStringLiteral("reason")).toString() == QStringLiteral("model_switch"))
            activity(vt("En attente : changement de modèle en cours sur le serveur…"));
        else if (ahead <= 0)
            activity(vt("En attente : votre demande passe juste après celle en cours…"));
        else
            activity(vt("En attente : %1 demande(s) avant la vôtre…").arg(ahead));
    } else if (type == QStringLiteral("turn.dequeued")) {
        activity(vt("L'assistant réfléchit…"));
    } else if (type == QStringLiteral("conversation.truncated")) {
        // Révision 7 : un message a été modifié ; ce tour et la suite disparaissent.
        const QJsonValue fs = m.value(QStringLiteral("from_seq"));
        qint64 from = fs.isDouble() ? fs.toInteger() : -1;
        if (from < 0) {
            const auto it = m_turnSeq.find(m.value(QStringLiteral("from_turn_id")).toString());
            if (it != m_turnSeq.end()) from = it->second;
        }
        if (from >= 0) {
            truncateFrom(from);
            for (auto it = m_turnSeq.begin(); it != m_turnSeq.end();) it = it->second >= from ? m_turnSeq.erase(it) : std::next(it);
        }
    } else if (type == QStringLiteral("user.complement")) {
        // Révision 9 : complément reçu (queued), lu par le modèle (read) ou abandonné (dropped).
        const QString id = m.value(QStringLiteral("id")).toString();
        const QString text = m.value(QStringLiteral("text")).toString();
        const QString st = m.value(QStringLiteral("state")).toString();
        auto it = std::find_if(m_pending.begin(), m_pending.end(), [&](const auto& p) { return p.first == id; });
        if (st == QStringLiteral("queued")) {
            if (it == m_pending.end()) m_pending.push_back({id, text});
        } else {
            if (it != m_pending.end()) m_pending.erase(it);
            if (st == QStringLiteral("read")) {
                // La réponse déjà reçue reste au-dessus ; la suite du tour s'affiche sous le complément.
                if (m_bubbleStart >= 0) m_turnPrefix += m_bubbleText;
                flushTurnNotes();
                appendHtml(vt("<p style=\"margin-top:10px\"><b style=\"color:#4a9eff\">Vous (complément) :</b> %1</p>").arg(esc(text)));
            } else if (st == QStringLiteral("dropped")) {
                appendInfo(vt("Complément non lu (le tour s'est arrêté avant) : « %1 »").arg(esc(text)));
            }
        }
        updatePending();
    } else if (type == QStringLiteral("message.complement.result")) {
        const QString mode = m.value(QStringLiteral("mode")).toString();
        auto it = std::find_if(m_pending.begin(), m_pending.end(), [&](const auto& p) { return p.first == evRid; });
        if (it != m_pending.end()) {
            if (mode == QStringLiteral("complement")) {
                const QString cid = m.value(QStringLiteral("complement_id")).toString();
                // user.complement « queued » a pu arriver avant la réponse : pas de doublon.
                if (std::any_of(m_pending.begin(), m_pending.end(), [&](const auto& p) { return p.first == cid; })) m_pending.erase(it);
                else it->first = cid;
            } else {
                // suite : demande suivante, tour : nouveau tour ; le serveur renvoie le texte (user.message).
                m_pending.erase(it);
                if (mode == QStringLiteral("suite")) appendInfo(vt("Le tour se terminait : votre complément sera traité comme la demande suivante."));
            }
            updatePending();
        }
    } else if (type == QStringLiteral("assistant.thinking")) {
        const int tokens = m.value(QStringLiteral("tokens")).toInt();
        if (m.value(QStringLiteral("state")).toString() == QStringLiteral("cut")) activity(vt("Réflexion trop longue : le serveur relance le modèle…"));
        else activity(vt("Réflexion… (%1 tokens)").arg(QLocale().toString(tokens)));
    } else if (type == QStringLiteral("assistant.delta")) {
        if (m_bubbleStart < 0) startBubble();
        QTextCursor c = m_view->textCursor();
        c.movePosition(QTextCursor::End);
        const QString t = m.value(QStringLiteral("text")).toString();
        c.insertText(t, QTextCharFormat());   // texte normal (pas le gras orange de l'en-tête « Assistant : »)
        m_bubbleText += t;
        m_view->verticalScrollBar()->setValue(m_view->verticalScrollBar()->maximum());
        activity(vt("Réponse en cours…"));
    } else if (type == QStringLiteral("activity")) {
        const QString st = m.value(QStringLiteral("state")).toString();
        QString label = m.value(QStringLiteral("label")).toString();
        if (label.isEmpty()) label = m.value(QStringLiteral("tool")).toString();
        if (st == QStringLiteral("started")) activity(label + QStringLiteral("…"));
        else if (st == QStringLiteral("failed")) {
            activity(label + vt(" : échec"));
            appendInfo(vt("✗ %1 : échec").arg(label), QStringLiteral("#e06060"));
        } else activity(label + QStringLiteral(" ✓"));
    } else if (type == QStringLiteral("assistant.message")) {
        QString text = m.value(QStringLiteral("text")).toString();
        // Complément lu en cours de tour : la partie déjà affichée au-dessus du complément n'est pas répétée.
        if (!m_turnPrefix.isEmpty()) {
            if (text.startsWith(m_turnPrefix)) text = text.mid(m_turnPrefix.size()).trimmed();
            else if (m_turnPrefix.trimmed() == text.trimmed()) text.clear();
            if (text.isEmpty() && m_bubbleStart < 0) return;
        }
        if (m_bubbleStart < 0) startBubble();
        QTextCursor c = m_view->textCursor();
        c.setPosition(m_bubbleStart);
        c.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
        c.removeSelectedText();
        c.insertMarkdown(text);
        m_bubbleText = text;
        m_view->verticalScrollBar()->setValue(m_view->verticalScrollBar()->maximum());
    } else if (type == QStringLiteral("file.available")) {
        showFileAvailable(m);
    } else if (type == QStringLiteral("tool.cancel")) {
        if (!replay) cancelTool(m.value(QStringLiteral("call_id")).toString());
    } else if (type == QStringLiteral("turn.finished")) {
        const QString reason = m.value(QStringLiteral("stop_reason")).toString();
        const QJsonObject usage = m.value(QStringLiteral("usage")).toObject();
        if (!replay) {   // tokens de cette session seulement (pas ceux d'un historique rejoué)
            m_promptTokens += usage.value(QStringLiteral("prompt_tokens")).toInteger();
            m_completionTokens += usage.value(QStringLiteral("completion_tokens")).toInteger();
        }
        flushTurnNotes();
        QString warn;
        if (reason == QStringLiteral("cancelled")) warn = vt("Interrompu");
        else if (reason == QStringLiteral("max_steps")) warn = vt("L'assistant s'est arrêté : trop d'étapes");
        else if (reason == QStringLiteral("loop_detected")) warn = vt("L'assistant tournait en boucle et a été arrêté");
        else if (reason == QStringLiteral("reasoning_limit")) warn = vt("L'assistant n'a pas abouti : reformulez");
        else if (reason == QStringLiteral("error")) {
            warn = vt("Erreur du serveur");
            const QJsonValue e = m.value(QStringLiteral("error"));
            const QString em = e.isObject() ? e.toObject().value(QStringLiteral("message")).toString() : e.toString();
            if (!em.isEmpty()) warn += QStringLiteral(" : ") + em;
        } else if (reason != QStringLiteral("completed") && !reason.isEmpty()) warn = vt("Tour terminé : %1").arg(reason);
        if (!warn.isEmpty()) appendInfo(warn, QStringLiteral("#e06060"));
        m_turnId.clear();
        m_turnPrefix.clear();
        activity({});
        setBusy(false);
        updateStatus();
    } else {
        writeLog(vt("événement ignoré : %1").arg(type));
    }
}

QJsonObject AiPanel::toolError(const QString& code, const QString& message) const {
    return QJsonObject{{"ok", false}, {"error", QJsonObject{{"code", code}, {"message", message}}}};
}

QJsonObject AiPanel::textResult(const ai::AiTools::Result& r) const {
    if (r.ok) return QJsonObject{{"ok", true}, {"content", QJsonObject{{"text", r.text}}}, {"summary", r.text.section('\n', 0, 0).left(160)}};
    QString msg = r.text;
    if (msg.startsWith(QStringLiteral("ERREUR : "))) msg = msg.mid(9);
    QString code = QStringLiteral("invalid_arguments");
    if (msg.contains(QStringLiteral("OpenCASCADE")) || msg.contains(QStringLiteral("échec"), Qt::CaseInsensitive) ||
        msg.contains(QStringLiteral("impossible"), Qt::CaseInsensitive))
        code = QStringLiteral("geometry_error");
    else if (msg.contains(QStringLiteral("inexistant"), Qt::CaseInsensitive) || msg.contains(QStringLiteral("introuvable"), Qt::CaseInsensitive) ||
             msg.contains(QStringLiteral("inconnu"), Qt::CaseInsensitive))
        code = QStringLiteral("invalid_reference");
    return toolError(code, msg);
}

void AiPanel::finishTool(const QString& callId, const QString& name, const QJsonObject& result) {
    m_custom->sendToolResult(callId, result);
    const bool ok = result.value(QStringLiteral("ok")).toBool();
    const QString line = ok ? result.value(QStringLiteral("summary")).toString()
                            : result.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString().section('\n', 0, 0).left(160);
    appendInfo(QStringLiteral("⚙ %1 — %2").arg(name, line), ok ? QStringLiteral("gray") : QStringLiteral("#e06060"));
}

void AiPanel::onToolCall(const QJsonObject& call) {
    const QString callId = call.value(QStringLiteral("call_id")).toString();
    const QString name = call.value(QStringLiteral("name")).toString();
    const auto it = m_decl.find(name);
    if (it == m_decl.end()) {
        QStringList names;
        for (const auto& kv : m_decl) names << kv.first;
        finishTool(callId, name, toolError(QStringLiteral("unknown_tool"),
                                           vt("Outil « %1 » inconnu de cette version de VLCAD. Outils disponibles : %2.").arg(name, names.join(QStringLiteral(", ")))));
        return;
    }
    const QJsonValue args = call.contains(QStringLiteral("arguments")) ? call.value(QStringLiteral("arguments")) : QJsonValue(QJsonObject{});
    const QString err = ai::validateArguments(it->second.value(QStringLiteral("parameters")).toObject(), args);
    if (!err.isEmpty()) {
        finishTool(callId, name, toolError(QStringLiteral("invalid_arguments"), err));
        return;
    }
    if (it->second.value(QStringLiteral("requires_confirmation")).toBool() && !m_alwaysAllowed.count(name)) {
        askConfirmation(call);
        return;
    }
    runTool(call);
}

void AiPanel::askConfirmation(const QJsonObject& call) {
    if (!m_confirmCall.isEmpty()) {
        m_confirmQueue.push_back(call);
        return;
    }
    m_confirmCall = call;
    const QString name = call.value(QStringLiteral("name")).toString();
    const QJsonObject args = call.value(QStringLiteral("arguments")).toObject();
    QString what;
    if (name == QStringLiteral("export_file")) {
        QStringList parts;
        for (const QJsonValue& p : args.value(QStringLiteral("parts")).toArray()) parts << QString::number(p.toInt());
        what = vt("<b>Envoyer au serveur un export %1</b> %2").arg(args.value(QStringLiteral("format")).toString().toUpper(),
                                                                            parts.isEmpty() ? vt("des pièces visibles") : vt("des pièces %1").arg(parts.join(QStringLiteral(", "))));
    } else {
        what = QStringLiteral("<b>%1</b>").arg(name.toHtmlEscaped());
    }
    QString detail;
    for (auto a = args.begin(); a != args.end(); ++a) {
        const QString v = a.value().isString() ? a.value().toString()
                                               : QString::fromUtf8(QJsonDocument(QJsonArray{a.value()}).toJson(QJsonDocument::Compact)).mid(1).chopped(1);
        detail += QStringLiteral("<br>&nbsp;&nbsp;%1 : %2").arg(a.key().toHtmlEscaped(), v.toHtmlEscaped().left(200));
    }
    m_confirmText->setText(vt("L'assistant demande votre accord :<br>%1%2").arg(what, detail));
    m_confirmAlways->setChecked(false);
    // Hauteur selon le texte replié à la largeur du panneau (la mise en page ne la calcule pas seule).
    const int textWidth = std::max(120, width() - 40);
    m_confirmText->setMinimumHeight(m_confirmText->heightForWidth(textWidth) + m_confirmText->fontMetrics().lineSpacing());
    m_confirm->setVisible(true);
    const int deadline = call.value(QStringLiteral("deadline_s")).toInt(m_decl[name].value(QStringLiteral("timeout_s")).toInt(120));
    m_confirmTimer->start(std::max(5, deadline - 2) * 1000);   // réponse avant l'échéance du serveur
    m_activity->setText(vt("En attente de votre accord…"));
    m_activity->setVisible(true);
}

void AiPanel::closeConfirmation() {
    m_confirmTimer->stop();
    m_confirmCall = {};
    m_confirm->setVisible(false);
    if (!m_confirmQueue.empty()) {
        const QJsonObject next = m_confirmQueue.front();
        m_confirmQueue.erase(m_confirmQueue.begin());
        QTimer::singleShot(0, this, [this, next] { askConfirmation(next); });
    }
}

void AiPanel::cancelTool(const QString& callId) {
    const QJsonObject cancelled = toolError(QStringLiteral("cancelled"), vt("Appel annulé."));
    if (m_confirmCall.value(QStringLiteral("call_id")).toString() == callId) {
        const QString name = m_confirmCall.value(QStringLiteral("name")).toString();
        closeConfirmation();
        finishTool(callId, name, cancelled);
        return;
    }
    for (auto it = m_confirmQueue.begin(); it != m_confirmQueue.end(); ++it)
        if (it->value(QStringLiteral("call_id")).toString() == callId) {
            const QString name = it->value(QStringLiteral("name")).toString();
            m_confirmQueue.erase(it);
            finishTool(callId, name, cancelled);
            return;
        }
    const auto a = m_asyncCalls.find(callId);
    if (a != m_asyncCalls.end()) {   // transfert en cours : interrompu, rien n'a encore été modifié
        QPointer<QNetworkReply> r = a->second;
        m_asyncCalls.erase(a);
        if (r) r->abort();
        finishTool(callId, vt("(transfert)"), cancelled);
        m_activity->setText({});
        m_activity->setVisible(false);
    }
}

void AiPanel::runTool(const QJsonObject& call) {
    const QString callId = call.value(QStringLiteral("call_id")).toString();
    const QString name = call.value(QStringLiteral("name")).toString();
    const QJsonObject args = call.value(QStringLiteral("arguments")).toObject();
    try {
        if (name == QStringLiteral("vlcad_notice")) {
            finishTool(callId, name, QJsonObject{{"ok", true}, {"content", QJsonObject{{"text", ai::aiNotice()}}}, {"summary", vt("Notice de VLCAD lue")}});
            return;
        }
        if (name == QStringLiteral("get_selection")) {
            const QJsonArray sel = selectionJson();
            finishTool(callId, name, QJsonObject{{"ok", true}, {"content", QJsonObject{{"selection", sel}}},
                                                 {"summary", vt("%1 élément(s) sélectionné(s)").arg(sel.size())}});
            return;
        }
        if (name == QStringLiteral("capture_view")) {
            const int width = std::clamp(args.value(QStringLiteral("width")).toInt(1024), 256, 1024);
            QImage img = m_host.capture ? m_host.capture(width) : QImage();
            if (img.isNull()) {
                finishTool(callId, name, toolError(QStringLiteral("not_supported"), vt("Vue 3D indisponible (esquisse ouverte ou vue non prête). Utilise describe_part.")));
                return;
            }
            if (std::max(img.width(), img.height()) > 1024) img = img.scaled(1024, 1024, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            QByteArray png;
            QBuffer buf(&png);
            buf.open(QIODevice::WriteOnly);
            img.save(&buf, "PNG");
            const int w = img.width(), h = img.height();
            m_activity->setText(vt("Envoi de la capture de la vue…"));
            m_activity->setVisible(true);
            QNetworkReply* r = m_custom->upload(QStringLiteral("vue-vlcad.png"), png, m_convId, [this, callId, name, w, h](const ai::HttpResult& res) {
                if (!m_asyncCalls.erase(callId)) return;   // annulé entre-temps
                m_activity->setVisible(false);
                if (res.status == 201)
                    finishTool(callId, name, QJsonObject{{"ok", true}, {"content", QJsonObject{{"file_id", res.json.value(QStringLiteral("file_id"))}, {"width", w}, {"height", h}, {"format", "png"}}},
                                                         {"summary", vt("Capture de la vue envoyée (%1 × %2)").arg(w).arg(h)}});
                else finishTool(callId, name, toolError(QStringLiteral("io_error"), vt("Envoi de la capture impossible : %1").arg(res.error.isEmpty() ? vt("HTTP %1").arg(res.status) : res.error)));
            });
            m_asyncCalls[callId] = r;
            return;
        }
        if (name == QStringLiteral("import_file")) {
            const QString fileId = args.value(QStringLiteral("file_id")).toString();
            m_activity->setText(vt("Téléchargement du fichier…"));
            m_activity->setVisible(true);
            QNetworkReply* r = m_custom->download(fileId, m_fileSha[fileId],
                [this, callId, name, fileId](const ai::HttpResult& res, const QString& fname, const QByteArray& data) {
                    if (!m_asyncCalls.erase(callId)) return;
                    m_activity->setVisible(false);
                    if (data.isEmpty() && res.status != 200) {
                        finishTool(callId, name, toolError(res.status == 404 ? QStringLiteral("invalid_reference") : QStringLiteral("io_error"),
                                                           res.status == 404 ? vt("Aucun fichier « %1 » sur le serveur.").arg(fileId)
                                                                             : vt("Téléchargement impossible : %1").arg(res.error)));
                        return;
                    }
                    const QString n = fname.isEmpty() ? m_fileName[fileId] : fname;
                    if (m_doc.revision() != m_lastAiRev) m_tools.beginRequest();
                    const ai::AiTools::Result ir = importBytes(n, data);
                    m_lastAiRev = m_doc.revision();
                    if (ir.changed) emit documentChanged();
                    if (!ir.ok) {
                        QString msg = ir.text;
                        if (msg.startsWith(QStringLiteral("ERREUR : "))) msg = msg.mid(9);
                        finishTool(callId, name, toolError(msg.contains(QStringLiteral("format")) ? QStringLiteral("not_supported") : QStringLiteral("io_error"), msg));
                        return;
                    }
                    QJsonObject result = textResult(ir);
                    QJsonObject content = result.value(QStringLiteral("content")).toObject();
                    content.insert(QStringLiteral("imported"), n);
                    content.insert(QStringLiteral("as"), QStringLiteral("new_body"));
                    result.insert(QStringLiteral("content"), content);
                    finishTool(callId, name, result);
                },
                [this](qint64 a, qint64 b) {
                    if (b > 0) m_activity->setText(vt("Téléchargement du fichier : %1 % (%2)").arg(int(100.0 * double(a) / double(b))).arg(humanSize(double(b))));
                });
            m_asyncCalls[callId] = r;
            return;
        }
        if (name == QStringLiteral("export_file")) {
            const QString format = args.value(QStringLiteral("format")).toString();
            std::vector<int> parts;
            for (const QJsonValue& p : args.value(QStringLiteral("parts")).toArray()) {
                const int i = p.toInt() - 1;
                if (i < 0 || i >= m_doc.count()) {
                    finishTool(callId, name, toolError(QStringLiteral("invalid_reference"),
                                                       vt("Pièce %1 inexistante : le document contient %2 pièce(s).").arg(p.toInt()).arg(m_doc.count())));
                    return;
                }
                parts.push_back(i);
            }
            if (parts.empty())
                for (int i = 0; i < m_doc.count(); ++i)
                    if (m_doc.part(i).visible) parts.push_back(i);
            if (parts.empty()) {
                finishTool(callId, name, toolError(QStringLiteral("no_document"), vt("Aucune pièce à exporter : le document est vide.")));
                return;
            }
            QTemporaryDir tmp;
            QString base = m_host.documentName ? QFileInfo(m_host.documentName()).completeBaseName() : QString();
            if (base.isEmpty()) base = QStringLiteral("vlcad");
            const QString fileName = base + (format == QStringLiteral("stl") ? QStringLiteral(".stl") : QStringLiteral(".step"));
            const QString path = tmp.filePath(fileName);
            geom::IoResult w;
            m_activity->setText(vt("Export %1…").arg(format.toUpper()));
            m_activity->setVisible(true);
            QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
            if (format == QStringLiteral("stl")) {
                BRep_Builder b;
                TopoDS_Compound comp;
                b.MakeCompound(comp);
                for (int i : parts) b.Add(comp, m_doc.part(i).shape);
                w = geom::writeStl(path.toStdString(), comp);
            } else {
                w = geom::writeStepParts(path.toStdString(), m_doc.namedShapes(parts));
            }
            QFile f(path);
            if (!w.ok || !f.open(QIODevice::ReadOnly)) {
                m_activity->setVisible(false);
                finishTool(callId, name, toolError(QStringLiteral("io_error"), vt("Export impossible : %1").arg(QString::fromStdString(w.message))));
                return;
            }
            const QByteArray data = f.readAll();
            const double maxUp = m_custom->limits().value(QStringLiteral("max_upload_bytes")).toDouble(524288000);
            if (double(data.size()) > maxUp) {
                m_activity->setVisible(false);
                finishTool(callId, name, toolError(QStringLiteral("io_error"), vt("Fichier de %1, au-delà de la limite du serveur (%2).").arg(humanSize(double(data.size())), humanSize(maxUp))));
                return;
            }
            const int count = int(parts.size());
            QNetworkReply* r = m_custom->upload(fileName, data, m_convId,
                [this, callId, name, fileName, count](const ai::HttpResult& res) {
                    if (!m_asyncCalls.erase(callId)) return;
                    m_activity->setVisible(false);
                    if (res.status == 201)
                        finishTool(callId, name, QJsonObject{{"ok", true},
                                                             {"content", QJsonObject{{"file_id", res.json.value(QStringLiteral("file_id"))}, {"name", fileName},
                                                                                     {"size", res.json.value(QStringLiteral("size"))}, {"parts", count}}},
                                                             {"summary", vt("%1 envoyé au serveur (%2 pièce(s))").arg(fileName).arg(count)}});
                    else finishTool(callId, name, toolError(QStringLiteral("io_error"), vt("Envoi impossible : %1").arg(res.error.isEmpty() ? vt("HTTP %1").arg(res.status) : res.error)));
                },
                [this](qint64 a, qint64 b) {
                    if (b > 0) m_activity->setText(vt("Envoi de l'export : %1 %").arg(int(100.0 * double(a) / double(b))));
                });
            m_asyncCalls[callId] = r;
            return;
        }
        // Outils de construction et de lecture (AiTools). Modification de l'utilisateur pendant le tour : nouveau point
        // d'annulation au prochain outil qui modifie (§ 8.4).
        const bool modifies = !ai::AiTools::isReadOnly(name);
        if (modifies && m_doc.revision() != m_lastAiRev) m_tools.beginRequest();
        m_activity->setText(vt("Exécution de %1…").arg(name));
        m_activity->setVisible(true);
        const ai::AiTools::Result res = m_tools.run(name, args);
        if (modifies) m_lastAiRev = m_doc.revision();
        if (res.changed) emit documentChanged();
        if (res.drawing) emit drawingChanged();
        finishTool(callId, name, textResult(res));
    } catch (const std::exception& e) {
        finishTool(callId, name, toolError(QStringLiteral("internal_error"), vt("Erreur interne de VLCAD : %1").arg(QString::fromUtf8(e.what()))));
    } catch (...) {
        finishTool(callId, name, toolError(QStringLiteral("internal_error"), vt("Erreur interne de VLCAD.")));
    }
}

ai::AiTools::Result AiPanel::importBytes(const QString& nameIn, const QByteArray& data) {
    QString name = QFileInfo(nameIn).fileName();   // jamais de chemin venant du serveur
    if (name.isEmpty()) name = QStringLiteral("fichier");
    const QString ext = QFileInfo(name).suffix().toLower();
    static const QStringList ok = {QStringLiteral("step"), QStringLiteral("stp"), QStringLiteral("stl"), QStringLiteral("obj"), QStringLiteral("3mf")};
    if (!ok.contains(ext))
        return {vt("ERREUR : format « .%1 » non importable (STEP, STP, STL, OBJ, 3MF).").arg(ext), false, false};
    QTemporaryDir tmp;
    const QString path = tmp.filePath(QStringLiteral("import.") + ext);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size()) return {vt("ERREUR : écriture du fichier temporaire impossible."), false, false};
    f.close();
    std::vector<geom::NamedShape> parts;
    geom::IoResult r;
    if (ext == QStringLiteral("obj")) r = geom::readObjParts(path.toStdString(), parts);
    else if (ext == QStringLiteral("3mf")) r = geom::read3mfParts(path.toStdString(), parts);
    else r = geom::readFileParts(path.toStdString(), parts);
    if (!r.ok) return {vt("ERREUR : lecture de « %1 » impossible : %2").arg(name, QString::fromStdString(r.message)), false, false};
    for (geom::NamedShape& p : parts)
        if (p.name.empty() || p.name == "import") p.name = QFileInfo(name).completeBaseName().toStdString();
    return m_tools.importParts(parts, name);
}

QJsonArray AiPanel::selectionJson() const {
    return m_host.selection ? m_host.selection() : QJsonArray{};
}

QJsonObject AiPanel::documentContext() const {
    QJsonObject doc;
    doc.insert(QStringLiteral("name"), m_host.documentName ? m_host.documentName() : vt("sans titre"));
    doc.insert(QStringLiteral("modified"), m_host.documentModified ? m_host.documentModified() : false);
    doc.insert(QStringLiteral("units"), QStringLiteral("mm"));
    doc.insert(QStringLiteral("kind"), m_doc.count() > 1 ? QStringLiteral("assembly") : QStringLiteral("part"));
    doc.insert(QStringLiteral("solids"), m_doc.count());
    int features = 0;
    bool box = false;
    double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
    QString material;
    bool sameMaterial = true;
    for (int i = 0; i < m_doc.count(); ++i) {
        const geom::Part& p = m_doc.part(i);
        features += int(p.history.size());
        const QString mat = QString::fromStdString(p.material);
        if (i == 0) material = mat;
        else if (mat != material) sameMaterial = false;
        if (!p.visible) continue;
        const geom::ShapeProps pr = geom::computeProps(p.shape);
        if (!pr.hasBox) continue;
        if (!box) { x0 = pr.xmin; y0 = pr.ymin; z0 = pr.zmin; x1 = pr.xmax; y1 = pr.ymax; z1 = pr.zmax; box = true; }
        else { x0 = std::min(x0, pr.xmin); y0 = std::min(y0, pr.ymin); z0 = std::min(z0, pr.zmin); x1 = std::max(x1, pr.xmax); y1 = std::max(y1, pr.ymax); z1 = std::max(z1, pr.zmax); }
    }
    doc.insert(QStringLiteral("features"), features);
    auto r3 = [](double v) { return std::round(v * 1000.0) / 1000.0; };
    if (box) doc.insert(QStringLiteral("bbox_mm"), QJsonArray{r3(x1 - x0), r3(y1 - y0), r3(z1 - z0)});
    if (sameMaterial && !material.isEmpty()) doc.insert(QStringLiteral("material"), material);
    QJsonObject ctx;
    ctx.insert(QStringLiteral("document"), doc);
    QJsonArray sel = selectionJson();
    while (sel.size() > 20) sel.removeLast();
    ctx.insert(QStringLiteral("selection"), sel);
    ctx.insert(QStringLiteral("active_mode"), m_host.activeMode ? m_host.activeMode() : QStringLiteral("part_design"));
    ctx.insert(QStringLiteral("app"), QJsonObject{{"name", "VLCAD"}, {"version", QStringLiteral(VLCAD_VERSION_STRING)}});
    // Résumé lisible des pièces (numéros, cotes, historique) : l'IA « voit » le modèle sans appeler d'outil.
    // Le tout tient dans 8 Kio (§ 7.5) : résumé raccourci au besoin, détails par describe_document / describe_part.
    QString summary = m_tools.documentSummary();
    for (int i = 0; i < 12; ++i) {
        QJsonObject c = ctx;
        c.insert(QStringLiteral("summary"), summary);
        if (QJsonDocument(c).toJson(QJsonDocument::Compact).size() <= 8192) return c;
        summary = summary.left(summary.size() * 3 / 4) + vt("\n… (suite : describe_document)");
    }
    return ctx;
}

void AiPanel::showFileAvailable(const QJsonObject& m) {
    const QString id = m.value(QStringLiteral("file_id")).toString();
    const QString name = QFileInfo(m.value(QStringLiteral("name")).toString()).fileName();
    m_fileSha[id] = m.value(QStringLiteral("sha256")).toString();
    m_fileName[id] = name;
    const QString ext = QFileInfo(name).suffix().toLower();
    const bool importable = QStringList{QStringLiteral("step"), QStringLiteral("stp"), QStringLiteral("stl"), QStringLiteral("obj"), QStringLiteral("3mf")}.contains(ext);
    QString html = vt("<span style=\"font-size:small\">📄 <b>%1</b> (%2) — <a href=\"vlcadfile:save:%3\">Enregistrer sous…</a>")
                       .arg(name.toHtmlEscaped(), humanSize(m.value(QStringLiteral("size")).toDouble()), QString::fromUtf8(QUrl::toPercentEncoding(id)));
    if (importable) html += vt(" · <a href=\"vlcadfile:import:%1\">Importer dans le document</a>").arg(QString::fromUtf8(QUrl::toPercentEncoding(id)));
    html += QStringLiteral("</span>");
    appendHtml(html);
}

void AiPanel::downloadFile(const QString& fileId, std::function<void(const QString&, const QByteArray&, const QString&)> done) {
    m_activity->setText(vt("Téléchargement…"));
    m_activity->setVisible(true);
    m_custom->download(fileId, m_fileSha[fileId],
        [this, fileId, done](const ai::HttpResult& res, const QString& name, const QByteArray& data) {
            m_activity->setVisible(false);
            if (data.isEmpty() && res.status != 200) done({}, {}, res.error.isEmpty() ? vt("HTTP %1").arg(res.status) : res.error);
            else done(name.isEmpty() ? m_fileName[fileId] : name, data, {});
        },
        [this](qint64 a, qint64 b) {
            if (b > 0) m_activity->setText(vt("Téléchargement : %1 % (%2)").arg(int(100.0 * double(a) / double(b))).arg(humanSize(double(b))));
        });
}

void AiPanel::onAnchor(const QUrl& url) {
    if (url.scheme() == QStringLiteral("vlcad-edit")) {
        startEdit(url.path());
        return;
    }
    if (url.scheme() != QStringLiteral("vlcadfile")) {
        if (url.scheme() == QStringLiteral("http") || url.scheme() == QStringLiteral("https")) QDesktopServices::openUrl(url);
        return;
    }
    const QString action = url.path().section(':', 0, 0);
    const QString id = QUrl::fromPercentEncoding(url.path().section(':', 1).toUtf8());
    if (m_custom->state() != ai::ConnState::Ready && !m_custom->hasToken()) {
        appendInfo(vt("Non connecté au serveur."), QStringLiteral("#e06060"));
        return;
    }
    downloadFile(id, [this, action](const QString& name, const QByteArray& data, const QString& err) {
        if (!err.isEmpty()) {
            appendInfo(vt("Téléchargement impossible : %1").arg(err), QStringLiteral("#e06060"));
            return;
        }
        if (action == QStringLiteral("save")) {
            const QString dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
            const QString path = QFileDialog::getSaveFileName(this, vt("Enregistrer le fichier de l'assistant"), QDir(dir).filePath(name));
            if (path.isEmpty()) return;
            QFile f(path);
            if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size()) {
                appendInfo(vt("Écriture impossible : %1").arg(f.errorString()), QStringLiteral("#e06060"));
                return;
            }
            appendInfo(vt("Enregistré : %1 (SHA-256 vérifié)").arg(QFileInfo(path).fileName()));
        } else {
            m_tools.beginRequest();   // import décidé par l'utilisateur : son propre Ctrl+Z
            const ai::AiTools::Result r = importBytes(name, data);
            if (r.changed) emit documentChanged();
            appendInfo(r.ok ? r.text.section('\n', 0, 1).simplified() : r.text, r.ok ? QStringLiteral("gray") : QStringLiteral("#e06060"));
        }
    });
}

void AiPanel::attachFile() {
    if (m_custom->state() != ai::ConnState::Ready) {
        appendInfo(vt("Pas connecté au serveur : pièce jointe impossible."), QStringLiteral("#e06060"));
        return;
    }
    const QString path = QFileDialog::getOpenFileName(this, vt("Joindre un fichier pour l'assistant"));
    if (path.isEmpty()) return;
    QFile f(path);
    const double maxUp = m_custom->limits().value(QStringLiteral("max_upload_bytes")).toDouble(524288000);
    if (double(f.size()) > maxUp) {
        appendInfo(vt("Fichier trop volumineux (%1, limite %2).").arg(humanSize(double(f.size())), humanSize(maxUp)), QStringLiteral("#e06060"));
        return;
    }
    if (!f.open(QIODevice::ReadOnly)) {
        appendInfo(vt("Lecture impossible : %1").arg(f.errorString()), QStringLiteral("#e06060"));
        return;
    }
    const QByteArray data = f.readAll();
    const QString name = QFileInfo(path).fileName();   // seul le nom part, jamais le chemin
    m_send->setEnabled(false);
    m_attach->setEnabled(false);
    m_activity->setText(vt("Envoi de %1…").arg(name));
    m_activity->setVisible(true);
    m_custom->upload(name, data, m_convId,
        [this, name](const ai::HttpResult& res) {
            m_attach->setEnabled(true);
            m_send->setEnabled(!m_busy);
            m_activity->setVisible(false);
            if (res.status != 201) {
                appendInfo(vt("Envoi de %1 impossible : %2").arg(name, res.error.isEmpty() ? vt("HTTP %1").arg(res.status) : res.error), QStringLiteral("#e06060"));
                return;
            }
            m_attachments.append(QJsonObject{{"file_id", res.json.value(QStringLiteral("file_id"))}});
            m_attachNames << QStringLiteral("%1 (%2)").arg(name, humanSize(res.json.value(QStringLiteral("size")).toDouble()));
            updateAttachments();
        },
        [this, name](qint64 a, qint64 b) {
            if (b > 0) m_activity->setText(vt("Envoi de %1 : %2 % (%3)").arg(name).arg(int(100.0 * double(a) / double(b))).arg(humanSize(double(b))));
        });
}

void AiPanel::updateAttachments() {
    const bool any = isCustom() && !m_attachNames.isEmpty();
    m_attachLabel->setText(any ? QStringLiteral("📎 ") + m_attachNames.join(QStringLiteral(", ")) : QString());
    m_attachLabel->setVisible(any);
    m_clearAttach->setVisible(any);
}

void AiPanel::showHistory() {
    if (m_custom->state() != ai::ConnState::Ready) {
        appendInfo(vt("Pas connecté au serveur."), QStringLiteral("#e06060"));
        return;
    }
    m_listWanted = true;
    m_custom->listConversations(50);
}

void AiPanel::writeLog(const QString& line) {
    if (!QSettings().value(QStringLiteral("ai/custom/log"), false).toBool()) return;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString path = QDir(dir).filePath(QStringLiteral("assistant.log"));
    if (QFileInfo(path).size() > 2 * 1024 * 1024) {
        QFile::remove(path + QStringLiteral(".1"));
        QFile::rename(path, path + QStringLiteral(".1"));
    }
    QFile f(path);
    if (f.open(QIODevice::Append | QIODevice::Text))
        f.write((QDateTime::currentDateTime().toString(Qt::ISODateWithMs) + QLatin1Char(' ') + line + QLatin1Char('\n')).toUtf8());
}

} // namespace cao::ui
