#include "PluginDialog.h"

#include <QDialogButtonBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include "core/I18n.h"
#include "core/UpdateInfo.h"
#include "core/Version.h"

namespace cao::ui {
namespace {

QNetworkRequest request(const QUrl& url) {
    QNetworkRequest rq(url);
    rq.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("VLCAD/" VLCAD_VERSION_STRING));
    rq.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    rq.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    rq.setTransferTimeout(60000);
    return rq;
}

bool succeeded(QNetworkReply* r) {
    return r->error() == QNetworkReply::NoError && r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200;
}

} // namespace

PluginDialog::PluginDialog(QWidget* parent) : QDialog(parent), m_net(new QNetworkAccessManager(this)) {
    setWindowTitle(vt("Plugins"));
    resize(640, 420);
    auto* lay = new QVBoxLayout(this);
    auto* intro = new QLabel(vt("Les plugins ajoutent des formats de fichiers à VLCAD. Rien n'est téléchargé sans votre accord."));
    intro->setWordWrap(true);
    lay->addWidget(intro);
    auto* area = new QScrollArea;
    area->setWidgetResizable(true);
    auto* inner = new QWidget;
    m_rows = new QVBoxLayout(inner);
    area->setWidget(inner);
    lay->addWidget(area, 1);
    m_status = new QLabel;
    m_status->setWordWrap(true);
    lay->addWidget(m_status);
    auto* buttons = new QDialogButtonBox;
    buttons->addButton(vt("Fermer"), QDialogButtonBox::RejectRole);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    lay->addWidget(buttons);
    rebuild();
    loadCatalog();
}

void PluginDialog::loadCatalog() {
    const QString test = qEnvironmentVariable("VLCAD_PLUGIN_URL");
    m_status->setText(vt("Lecture du catalogue…"));
    QNetworkReply* reply = m_net->get(request(QUrl(test.isEmpty() ? QString::fromLatin1(core::kPluginCatalog) : test)));
    connect(reply, &QNetworkReply::finished, this, [this, reply, test] {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        QString why = status == 404 ? vt("aucun plugin publié pour l'instant.") : reply->errorString();
        const QString trusted = test.isEmpty() ? QStringLiteral("https://github.com/%1/releases/download/").arg(QLatin1String(core::kRepository)) : QString();
        if (succeeded(reply) && core::parsePluginCatalog(reply->readAll(), core::pluginPlatform(), i18n::currentLanguage(), m_catalog, trusted, &why))
            m_status->clear();
        else
            m_status->setText(vt("Catalogue indisponible : %1").arg(why));
        rebuild();
    });
}

void PluginDialog::rebuild() {
    while (QLayoutItem* it = m_rows->takeAt(0)) {
        if (it->widget()) it->widget()->deleteLater();
        delete it;
    }
    const QList<core::PluginInfo> installed = m_store.installed();
    // Le catalogue, puis les plugins installés qui n'y sont pas (ou plus).
    QList<core::PluginInfo> all = m_catalog;
    for (const core::PluginInfo& p : installed)
        if (std::none_of(all.cbegin(), all.cend(), [&](const core::PluginInfo& c) { return c.id == p.id; })) all << p;
    for (const core::PluginInfo& p : all) {
        const auto mine = std::find_if(installed.cbegin(), installed.cend(), [&](const core::PluginInfo& i) { return i.id == p.id; });
        const bool has = mine != installed.cend();
        const bool newer = has && core::isNewer(core::parseVersion(p.version), core::parseVersion(mine->version));
        auto* row = new QFrame;
        row->setFrameShape(QFrame::StyledPanel);
        auto* h = new QHBoxLayout(row);
        QStringList ext;
        for (const QString& e : p.extensions) ext << QLatin1Char('.') + e;
        for (const auto& e : p.exports) ext << vt("export .%1").arg(e.extension);
        QString state = !has ? vt("non installé") : newer ? vt("installé : %1").arg(mine->version) : vt("installé");
        auto* text = new QLabel(QStringLiteral("<b>%1</b> %2 (%3)<br>%4<br><small>%5 — %6 — %7</small>")
                                    .arg(p.name.toHtmlEscaped(), p.version.toHtmlEscaped(), state.toHtmlEscaped(), p.description.toHtmlEscaped(),
                                         ext.join(QStringLiteral(", ")), p.author.toHtmlEscaped(), p.license.toHtmlEscaped()));
        text->setTextFormat(Qt::RichText);
        text->setWordWrap(true);
        h->addWidget(text, 1);
        auto* col = new QVBoxLayout;
        if (!has || newer) {
            auto* get = new QPushButton(p.url.isEmpty() ? vt("Indisponible") : newer ? vt("Mettre à jour") : vt("Installer"));
            get->setEnabled(!m_busy && !p.url.isEmpty());
            if (p.url.isEmpty()) get->setToolTip(vt("Ce plugin n'existe pas pour ce système."));
            else get->setToolTip(vt("Téléchargement : %1 Mo").arg(QString::number(double(p.size) / 1e6, 'f', 1)));
            connect(get, &QPushButton::clicked, this, [this, p] { download(p); });
            col->addWidget(get);
        }
        if (has) {
            auto* del = new QPushButton(vt("Supprimer"));
            del->setEnabled(!m_busy);
            connect(del, &QPushButton::clicked, this, [this, id = p.id] {
                QString why;
                if (!m_store.remove(id, &why)) QMessageBox::warning(this, vt("Plugins"), why);
                QMetaObject::invokeMethod(this, [this] { rebuild(); }, Qt::QueuedConnection);
            });
            col->addWidget(del);
        }
        col->addStretch(1);
        h->addLayout(col);
        m_rows->addWidget(row);
    }
    m_rows->addStretch(1);
}

void PluginDialog::download(const core::PluginInfo& p) {
    m_busy = true;
    m_status->setText(vt("Téléchargement de « %1 »…").arg(p.name));
    QMetaObject::invokeMethod(this, [this] { rebuild(); }, Qt::QueuedConnection);
    QNetworkReply* reply = m_net->get(request(p.url));
    connect(reply, &QNetworkReply::downloadProgress, this, [this, p, reply](qint64 got, qint64) {
        if (got > p.size) reply->abort();   // plus gros qu'annoncé
        else m_status->setText(vt("Téléchargement de « %1 » : %2 %").arg(p.name).arg(100 * got / p.size));
    });
    connect(reply, &QNetworkReply::finished, this, [this, p, reply] {
        reply->deleteLater();
        m_busy = false;
        QString why = reply->errorString();
        if (succeeded(reply) && m_store.install(p, reply->readAll(), &why)) m_status->setText(vt("« %1 » est installé.").arg(p.name));
        else m_status->setText(vt("Installation impossible : %1").arg(why));
        rebuild();
    });
}

} // namespace cao::ui
