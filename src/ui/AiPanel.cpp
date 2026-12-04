#include "AiPanel.h"

#include <map>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QSpinBox>
#include <QTextBrowser>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include "ai/SecretStore.h"

namespace cao::ui {
namespace {

using ai::Provider;

QString provKey(Provider p) {
    switch (p) {
    case Provider::Anthropic: return QStringLiteral("anthropic");
    case Provider::OpenAI: return QStringLiteral("openai");
    case Provider::Ollama: return QStringLiteral("ollama");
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

} // namespace

// ---------------------------------------------------------------------------------------------------------------

bool aiSettingsDialog(QWidget* parent) {
    QSettings st;
    struct Values { QString model, url, key, user, password; };
    std::map<int, Values> vals;
    for (int i = 0; i < 3; ++i) {
        const Provider p = Provider(i);
        Values v;
        v.model = st.value(QStringLiteral("ai/model/") + provKey(p), defaultModel(p)).toString();
        v.url = st.value(QStringLiteral("ai/url/") + provKey(p), p == Provider::Ollama ? ai::defaultBaseUrl(p) : QString()).toString();
        v.key = ai::loadSecret(QStringLiteral("ai_key_") + provKey(p));
        v.user = st.value(QStringLiteral("ai/user/") + provKey(p)).toString();
        v.password = ai::loadSecret(QStringLiteral("ai_password_") + provKey(p));
        vals[i] = v;
    }
    QDialog dlg(parent);
    dlg.setWindowTitle(QStringLiteral("Réglages de l'assistant IA"));
    dlg.setMinimumWidth(560);
    auto* form = new QFormLayout(&dlg);
    auto* provider = new QComboBox(&dlg);
    for (int i = 0; i < 3; ++i) provider->addItem(ai::providerName(Provider(i)));
    form->addRow(QStringLiteral("Fournisseur"), provider);
    auto* help = new QLabel(&dlg);
    help->setWordWrap(true);
    help->setOpenExternalLinks(true);
    help->setStyleSheet(QStringLiteral("color: gray;"));
    form->addRow(help);
    auto* url = new QLineEdit(&dlg);
    form->addRow(QStringLiteral("Adresse du serveur"), url);
    auto* key = new QLineEdit(&dlg);
    key->setEchoMode(QLineEdit::Password);
    form->addRow(QStringLiteral("Clé API"), key);
    auto* user = new QLineEdit(&dlg);
    form->addRow(QStringLiteral("Identifiant (facultatif)"), user);
    auto* password = new QLineEdit(&dlg);
    password->setEchoMode(QLineEdit::Password);
    form->addRow(QStringLiteral("Mot de passe (facultatif)"), password);
    auto* modelRow = new QHBoxLayout;
    auto* model = new QComboBox(&dlg);
    model->setEditable(true);
    model->setMinimumWidth(300);
    auto* list = new QPushButton(QStringLiteral("Lister les modèles"), &dlg);
    modelRow->addWidget(model, 1);
    modelRow->addWidget(list);
    form->addRow(QStringLiteral("Modèle"), modelRow);
    auto* ctx = new QSpinBox(&dlg);
    ctx->setRange(4096, 262144);
    ctx->setSingleStep(4096);
    ctx->setValue(st.value(QStringLiteral("ai/contextTokens"), 16384).toInt());
    ctx->setSuffix(QStringLiteral(" tokens"));
    ctx->setToolTip(QStringLiteral("Taille du contexte demandée à Ollama (num_ctx). Trop petite : la notice et les échanges sont tronqués."));
    form->addRow(QStringLiteral("Contexte (Ollama)"), ctx);
    auto* steps = new QSpinBox(&dlg);
    steps->setRange(5, 200);
    steps->setValue(st.value(QStringLiteral("ai/maxSteps"), 40).toInt());
    steps->setToolTip(QStringLiteral("Nombre maximal d'échanges avec l'IA pour une demande (garde-fou contre une boucle)."));
    form->addRow(QStringLiteral("Étapes au plus par demande"), steps);
    auto* plan = new QCheckBox(QStringLiteral("Proposer un plan avant de construire (bouton « Construire ce plan »)"), &dlg);
    plan->setChecked(st.value(QStringLiteral("ai/planFirst"), false).toBool());
    form->addRow(QString(), plan);
    auto* store = new QLabel(QStringLiteral("Clés et mots de passe rangés dans : %1.").arg(ai::secretBackendName()), &dlg);
    store->setWordWrap(true);
    store->setStyleSheet(QStringLiteral("color: gray;"));
    form->addRow(store);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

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
        const bool ollama = p == Provider::Ollama;
        form->setRowVisible(url, ollama);
        form->setRowVisible(user, ollama);
        form->setRowVisible(password, ollama);
        form->setRowVisible(ctx, ollama);
        form->labelForField(key)->setProperty("text", ollama ? QStringLiteral("Jeton (facultatif)") : QStringLiteral("Clé API"));
        url->setText(v.url);
        url->setPlaceholderText(QStringLiteral("http://192.168.1.20:11434"));
        key->setText(v.key);
        user->setText(v.user);
        password->setText(v.password);
        model->clear();
        if (!v.model.isEmpty()) model->addItem(v.model);
        model->setCurrentText(v.model);
        if (auto* le = model->lineEdit()) le->setPlaceholderText(ollama ? QStringLiteral("ex. qwen3:8b — « Lister les modèles »") : QStringLiteral("« Lister les modèles »"));
        switch (p) {
        case Provider::Anthropic:
            help->setText(QStringLiteral("Clé API à créer sur <a href=\"https://console.anthropic.com/settings/keys\">console.anthropic.com</a> "
                                         "(facturée à l'usage, distincte d'un abonnement Claude.ai)."));
            break;
        case Provider::OpenAI:
            help->setText(QStringLiteral("Clé API à créer sur <a href=\"https://platform.openai.com/api-keys\">platform.openai.com</a> "
                                         "(facturée à l'usage, distincte d'un abonnement ChatGPT)."));
            break;
        case Provider::Ollama:
            help->setText(QStringLiteral("Adresse IP et port du serveur Ollama (11434 par défaut). Ollama n'a pas d'identifiant : jeton ou "
                                         "identifiant seulement s'il est derrière un proxy. Sur le serveur, OLLAMA_HOST=0.0.0.0 pour accepter "
                                         "les autres machines du réseau. Choisissez un modèle qui appelle des outils (Qwen3, Qwen3.6, gpt-oss…)."));
            break;
        }
        dlg.adjustSize();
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
            QMessageBox::information(&dlg, dlg.windowTitle(), QStringLiteral("Saisissez d'abord la clé API."));
            return;
        }
        QApplication::setOverrideCursor(Qt::WaitCursor);
        int status = 0;
        QString netErr, err;
        const QByteArray body = syncRequest(ai::buildModelsRequest(cfg), status, netErr);
        QApplication::restoreOverrideCursor();
        if (status == 0) {
            QMessageBox::warning(&dlg, dlg.windowTitle(), QStringLiteral("Serveur injoignable : %1").arg(netErr));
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
    provider->setCurrentIndex(st.value(QStringLiteral("ai/provider"), 0).toInt());
    load(provider->currentIndex());
    if (dlg.exec() != QDialog::Accepted) return false;
    save();
    st.setValue(QStringLiteral("ai/provider"), provider->currentIndex());
    st.setValue(QStringLiteral("ai/contextTokens"), ctx->value());
    st.setValue(QStringLiteral("ai/maxSteps"), steps->value());
    st.setValue(QStringLiteral("ai/planFirst"), plan->isChecked());
    QString errors;
    for (int i = 0; i < 3; ++i) {
        const Provider p = Provider(i);
        const Values& v = vals[i];
        st.setValue(QStringLiteral("ai/model/") + provKey(p), v.model);
        if (p == Provider::Ollama) {
            st.setValue(QStringLiteral("ai/url/") + provKey(p), normalizeOllamaUrl(v.url));
            st.setValue(QStringLiteral("ai/user/") + provKey(p), v.user);
        }
        QString e;
        if (!ai::storeSecret(QStringLiteral("ai_key_") + provKey(p), v.key, &e)) errors += e + '\n';
        if (!ai::storeSecret(QStringLiteral("ai_password_") + provKey(p), v.password, &e)) errors += e + '\n';
    }
    if (!errors.isEmpty()) QMessageBox::warning(parent, dlg.windowTitle(), QStringLiteral("Enregistrement des secrets impossible :\n%1").arg(errors));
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
    settings->setText(QStringLiteral("Réglages…"));
    connect(settings, &QToolButton::clicked, this, [this] { openSettings(); });
    auto* clear = new QToolButton(this);
    clear->setText(QStringLiteral("Nouvelle conversation"));
    connect(clear, &QToolButton::clicked, this, [this] { clearConversation(); });
    top->addStretch(1);
    top->addWidget(clear);
    top->addWidget(settings);
    lay->addLayout(top);
    lay->addWidget(m_status);   // fournisseur, modèle, tokens : sur toute la largeur
    m_view = new QTextBrowser(this);
    m_view->setOpenExternalLinks(true);
    lay->addWidget(m_view, 1);
    m_build = new QPushButton(QStringLiteral("Construire ce plan"), this);
    m_build->setVisible(false);
    connect(m_build, &QPushButton::clicked, this, [this] { buildPlan(); });
    lay->addWidget(m_build);
    m_input = new QPlainTextEdit(this);
    m_input->setPlaceholderText(QStringLiteral("Votre demande… (Ctrl+Entrée pour envoyer)\nex. « Platine 120 × 80 × 8 avec 4 trous Ø 6,5 à 10 mm des bords et congés R5 »"));
    m_input->setMaximumHeight(110);
    m_input->installEventFilter(this);
    lay->addWidget(m_input);
    auto* row = new QHBoxLayout;
    m_send = new QPushButton(QStringLiteral("Envoyer"), this);
    m_stop = new QPushButton(QStringLiteral("Arrêter"), this);
    m_stop->setEnabled(false);
    connect(m_send, &QPushButton::clicked, this, [this] { send(); });
    connect(m_stop, &QPushButton::clicked, this, [this] { stop(QStringLiteral("Arrêté.")); });
    row->addStretch(1);
    row->addWidget(m_stop);
    row->addWidget(m_send);
    lay->addLayout(row);
    appendInfo(QStringLiteral("Décrivez la pièce ou la modification voulue. L'assistant voit les pièces du document (dimensions, faces, "
                              "arêtes, historique) et construit dans VLCAD ; Ctrl+Z annule toute sa dernière demande."));
    updateStatus();
}

void AiPanel::focusInput() { m_input->setFocus(); }

void AiPanel::openSettings() {
    if (aiSettingsDialog(this)) updateStatus();
}

ai::ProviderConfig AiPanel::currentConfig(QString* missing) const {
    QSettings st;
    ai::ProviderConfig c;
    c.provider = Provider(std::clamp(st.value(QStringLiteral("ai/provider"), 0).toInt(), 0, 2));
    const QString k = provKey(c.provider);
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
        if (c.model.isEmpty()) *missing = QStringLiteral("aucun modèle choisi");
        else if (c.provider != Provider::Ollama && c.apiKey.isEmpty()) *missing = QStringLiteral("clé API manquante");
    }
    return c;
}

void AiPanel::updateStatus() {
    QString missing;
    const ai::ProviderConfig c = currentConfig(&missing);
    QString t = QStringLiteral("%1 — %2").arg(ai::providerName(c.provider), c.model.isEmpty() ? QStringLiteral("?") : c.model);
    if (!missing.isEmpty()) t += QStringLiteral(" (%1 : Réglages…)").arg(missing);
    if (m_inTokens + m_outTokens > 0)
        t += m_cachedTokens > 0 ? QStringLiteral("\nTokens : %1 lus (dont %2 en cache), %3 écrits").arg(m_inTokens).arg(m_cachedTokens).arg(m_outTokens)
                                : QStringLiteral("\nTokens : %1 lus, %2 écrits").arg(m_inTokens).arg(m_outTokens);
    m_status->setText(t);
}

bool AiPanel::eventFilter(QObject* o, QEvent* e) {
    if (o == m_input && e->type() == QEvent::KeyPress) {
        auto* k = static_cast<QKeyEvent*>(e);
        if ((k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) && (k->modifiers() & Qt::ControlModifier)) {
            send();
            return true;
        }
    }
    return QWidget::eventFilter(o, e);
}

void AiPanel::appendUser(const QString& t) {
    m_view->append(QStringLiteral("<p style=\"margin-top:10px\"><b style=\"color:#4a9eff\">Vous :</b> %1</p>").arg(esc(t)));
}

void AiPanel::appendAssistant(const QString& t) {
    if (t.trimmed().isEmpty()) return;
    m_view->append(QStringLiteral("<b style=\"color:#e8a33d\">Assistant :</b>"));
    QTextCursor c = m_view->textCursor();
    c.movePosition(QTextCursor::End);
    c.insertBlock();
    c.insertMarkdown(t);
    m_view->verticalScrollBar()->setValue(m_view->verticalScrollBar()->maximum());
}

void AiPanel::appendInfo(const QString& t, const QString& color) {
    m_view->append(QStringLiteral("<span style=\"color:%1; font-size:small\">%2</span>").arg(color, esc(t)));
    m_view->verticalScrollBar()->setValue(m_view->verticalScrollBar()->maximum());
}

void AiPanel::setBusy(bool on) {
    m_busy = on;
    m_send->setEnabled(!on);
    m_stop->setEnabled(on);
    if (on) m_build->setVisible(false);
    emit busyChanged(on);
}

void AiPanel::clearConversation() {
    if (m_busy) stop();
    m_history.clear();
    m_view->clear();
    m_build->setVisible(false);
    m_inTokens = m_outTokens = m_cachedTokens = 0;
    appendInfo(QStringLiteral("Nouvelle conversation."));
    updateStatus();
}

void AiPanel::send() {
    if (m_busy) return;
    const QString text = m_input->toPlainText().trimmed();
    if (text.isEmpty()) return;
    QString missing;
    m_cfg = currentConfig(&missing);
    if (!missing.isEmpty()) {
        appendInfo(QStringLiteral("Impossible d'envoyer : %1. Ouvrez les réglages.").arg(missing), QStringLiteral("#e06060"));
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
    appendUser(QStringLiteral("Construis ce plan."));
    startRequest(QStringLiteral("Le plan me convient : construis-le maintenant avec les outils."), false);
}

void AiPanel::startRequest(const QString& userText, bool planMode) {
    m_planMode = planMode;
    m_tools.beginRequest();
    m_steps = 0;
    // L'IA voit toujours l'état actuel du document, même modifié à la main entre deux demandes.
    ai::ChatMessage m;
    m.text = QStringLiteral("État actuel du document :\n%1\n\nDemande :\n%2").arg(m_tools.documentSummary(), userText);
    if (planMode)
        m.text += QStringLiteral("\n\n(Mode plan : tu peux lire le modèle (describe_part, plane_info, measure…) mais ne construis rien. Réponds par "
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
    if (m_steps == 0) appendInfo(QStringLiteral("… l'assistant réfléchit"));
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
        stop(QStringLiteral("Serveur injoignable : %1").arg(reply->errorString()));
        return;
    }
    const ai::ChatReply r = ai::parseChatReply(m_cfg.provider, status, body);
    if (!r.ok) {
        stop(QStringLiteral("Erreur : %1").arg(r.error));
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
    bool changed = false;
    for (const ai::ToolCall& c : r.calls) {
        const ai::AiTools::Result res = m_planMode && !ai::AiTools::isReadOnly(c.name)
            ? ai::AiTools::Result{QStringLiteral("ERREUR : mode plan, rien n'est construit avant la validation de l'utilisateur. Propose le plan."), false, false}
            : m_tools.run(c.name, c.args);
        changed = changed || res.changed;
        ai::ChatMessage t;
        t.role = ai::ChatMessage::Role::Tool;
        t.toolCallId = c.id;
        t.toolName = c.name;
        // Résultat très long (grosse pièce importée) : tronqué pour ménager le contexte.
        t.text = res.text.size() > 16000 ? res.text.left(16000) + QStringLiteral("\n… (tronqué : utilisez max ou detail pour cibler)") : res.text;
        t.toolError = !res.ok;
        m_history.push_back(t);
        appendInfo(QStringLiteral("⚙ %1 — %2").arg(c.name, res.text.section('\n', 0, 0).left(160)), res.ok ? QStringLiteral("gray") : QStringLiteral("#e06060"));
    }
    if (changed) emit documentChanged();
    const int maxSteps = QSettings().value(QStringLiteral("ai/maxSteps"), 40).toInt();
    if (++m_steps >= maxSteps) {
        stop(QStringLiteral("Arrêt : %1 étapes atteintes (réglable dans Réglages…).").arg(maxSteps));
        return;
    }
    request();
}

void AiPanel::stop(const QString& why) {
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

} // namespace cao::ui
