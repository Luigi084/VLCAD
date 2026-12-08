#include "Updater.h"
#include "core/I18n.h"
#include <QRegularExpression>

#include <QApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QTextBrowser>
#include <QVBoxLayout>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QProgressDialog>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

#include "core/Version.h"

namespace cao::ui {
namespace {

QSettings settings() { return QSettings(QStringLiteral("VLCAD"), QStringLiteral("VLCAD")); }

core::Platform currentPlatform() {
#if defined(Q_OS_WIN)
    return core::Platform::Windows;
#elif defined(Q_OS_MACOS)
    return core::Platform::MacOS;
#else
    return core::Platform::Linux;
#endif
}

QUrl releaseUrl() {
    const QByteArray env = qgetenv("VLCAD_UPDATE_URL");
    if (!env.isEmpty()) return QUrl(QString::fromUtf8(env));
    return QUrl(QStringLiteral("https://api.github.com/repos/%1/releases/latest").arg(QLatin1String(core::kRepository)));
}

QNetworkRequest request(const QUrl& url) {
    QNetworkRequest rq(url);
    rq.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("VLCAD/" VLCAD_VERSION_STRING));
    rq.setRawHeader("Accept", "application/vnd.github+json");
    rq.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    rq.setTransferTimeout(30000);
    return rq;
}

QString shortNotes(QString notes) {
    // Notes de version bilingues (publication automatique) : partie française, puis « <!-- english --> » et la
    // partie anglaise. On garde la partie de la langue de l'interface (l'anglais pour les autres langues).
    const QString mark = QStringLiteral("<!-- english -->");
    const int at = notes.indexOf(mark);
    if (at >= 0) {
        const QString fr = notes.left(at);
        QString en = notes.mid(at + mark.size());
        en.replace(QRegularExpression(QStringLiteral("^\\s*---\\s*\\*\\*English\\*\\*\\s*")), QString());
        notes = i18n::currentLanguage() == QLatin1String("fr") ? fr : en;
    }
    notes = notes.trimmed();
    if (notes.size() > 1200) notes = notes.left(1200) + QStringLiteral("\n…");
    return notes;
}

// Libellé lisible (convention VLCAD) : v0.0.14 -> alpha 0.14 ; v0.1.0 -> beta 0.1, v0.1.2 -> beta 0.1.2 ;
// à partir de 1.0 : le numéro tel quel.
QString label(const core::Version& v) {
    if (v.major == 0 && v.minor == 0) return vt("alpha 0.%1").arg(v.patch, 2, 10, QLatin1Char('0'));
    if (v.major == 0) return v.patch == 0 ? vt("beta 0.%1").arg(v.minor) : vt("beta 0.%1.%2").arg(v.minor).arg(v.patch);
    return v.toString();
}

} // namespace

Updater::Updater(QWidget* window, std::function<bool()> beforeQuit)
    : QObject(window), m_window(window), m_beforeQuit(std::move(beforeQuit)), m_net(new QNetworkAccessManager(this)) {}

bool Updater::autoCheckEnabled() { return settings().value(QStringLiteral("update/autoCheck"), true).toBool(); }
void Updater::setAutoCheckEnabled(bool on) { settings().setValue(QStringLiteral("update/autoCheck"), on); }

void Updater::checkAtStartup() {
    // À chaque lancement (une requête légère) : une nouvelle version est proposée dès qu'elle est publiée.
    if (!autoCheckEnabled()) return;
    check(true);
}

void Updater::check(bool silent) {
    if (m_busy) return;
    m_busy = true;
    QNetworkReply* reply = m_net->get(request(releaseUrl()));
    connect(reply, &QNetworkReply::finished, this, [this, reply, silent] {
        reply->deleteLater();
        m_busy = false;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || status != 200) {
            if (!silent) {
                const QString why = status == 404 ? vt("aucune version publiée pour l'instant.")
                                                  : reply->errorString();
                QMessageBox::warning(m_window, vt("Mises à jour"),
                                     vt("Impossible de vérifier les mises à jour : %1").arg(why));
            }
            return;
        }
        settings().setValue(QStringLiteral("update/lastCheck"), QDateTime::currentDateTime());
        onRelease(reply->readAll(), silent);
    });
}

void Updater::onRelease(const QByteArray& data, bool silent) {
    core::ReleaseInfo r;
    QString err;
    if (!core::parseRelease(data, currentPlatform(), r, &err)) {
        if (!silent) QMessageBox::warning(m_window, vt("Mises à jour"), vt("Réponse du serveur illisible : %1").arg(err));
        return;
    }
    const core::Version local = core::parseVersion(QStringLiteral(VLCAD_VERSION_STRING));
    if (!core::isNewer(r.version, local)) {
        if (!silent)
            QMessageBox::information(m_window, vt("Mises à jour"),
                                     vt("VLCAD est à jour (version %1).").arg(QStringLiteral(VLCAD_VERSION_LABEL)));
        return;
    }
    if (silent && settings().value(QStringLiteral("update/skipped")).toString() == r.tag) return;

    const bool skipped = settings().value(QStringLiteral("update/skipped")).toString() == r.tag;
    QDialog dlg(m_window);
    dlg.setWindowTitle(vt("Mise à jour disponible"));
    dlg.setMinimumWidth(520);
    auto* lay = new QVBoxLayout(&dlg);
    auto* head = new QLabel(vt("<b>VLCAD %1</b> est disponible.<br>Vous avez la version %2.")
                                .arg(label(r.version), QStringLiteral(VLCAD_VERSION_LABEL)));
    lay->addWidget(head);
    if (!r.notes.isEmpty()) {
        lay->addWidget(new QLabel(vt("Nouveautés :")));
        auto* notes = new QTextBrowser;
        notes->setOpenExternalLinks(true);
        notes->setMarkdown(shortNotes(r.notes));
        notes->setMinimumHeight(220);
        lay->addWidget(notes, 1);
    }
    lay->addWidget(new QLabel(r.assetUrl.isEmpty()
                                  ? vt("Ouvrir la page de téléchargement ?")
                                  : vt("Installer maintenant ? VLCAD sera fermé puis relancé "
                                                   "(enregistrement proposé si besoin).")));
    auto* skip = new QCheckBox(vt("Sauter cette version (ne plus la proposer au démarrage)"));
    skip->setChecked(skipped);
    lay->addWidget(skip);
    auto* buttons = new QDialogButtonBox;
    QPushButton* yes = buttons->addButton(r.assetUrl.isEmpty() ? vt("Ouvrir la page") : vt("Installer"),
                                          QDialogButtonBox::AcceptRole);
    QPushButton* later = buttons->addButton(vt("Plus tard"), QDialogButtonBox::RejectRole);
    yes->setDefault(true);
    // Case cochée : « Installer » n'a plus de sens, seul « Fermer » reste.
    connect(skip, &QCheckBox::toggled, &dlg, [yes, later](bool on) {
        yes->setEnabled(!on);
        later->setText(on ? vt("Fermer") : vt("Plus tard"));
    });
    yes->setEnabled(!skipped);
    if (skipped) later->setText(vt("Fermer"));
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    lay->addWidget(buttons);
    const bool accepted = dlg.exec() == QDialog::Accepted;
    if (skip->isChecked()) settings().setValue(QStringLiteral("update/skipped"), r.tag);
    else if (skipped) settings().remove(QStringLiteral("update/skipped"));
    if (!accepted || skip->isChecked()) return;
    install(r);
}

void Updater::install(const core::ReleaseInfo& r) {
    // Compilation locale (pas d'AppImage) ou fichier absent : la page de la version suffit.
    const bool appImage = currentPlatform() == core::Platform::Linux && !qEnvironmentVariableIsEmpty("APPIMAGE");
    if (r.assetUrl.isEmpty() || (currentPlatform() == core::Platform::Linux && !appImage)) {
        QDesktopServices::openUrl(QUrl(r.pageUrl.isEmpty() ? QString::fromLatin1(core::kWebsite) : r.pageUrl));
        return;
    }
    QString target;
    if (appImage) {
        const QFileInfo cur(QString::fromLocal8Bit(qgetenv("APPIMAGE")));
        target = cur.dir().filePath(r.assetName);
        if (!QFileInfo(cur.absolutePath()).isWritable()) {
            QMessageBox::warning(m_window, vt("Mise à jour"),
                vt("Le dossier de VLCAD (%1) n'est pas modifiable : téléchargez la nouvelle version depuis la page qui va s'ouvrir.")
                    .arg(QDir::toNativeSeparators(cur.absolutePath())));
            QDesktopServices::openUrl(QUrl(r.pageUrl));
            return;
        }
    } else if (currentPlatform() == core::Platform::MacOS) {
        // macOS : l'image disque va dans Téléchargements (l'utilisateur la retrouve et peut la supprimer ensuite).
        QString dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        if (dir.isEmpty() || !QFileInfo(dir).isWritable()) dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
        target = QDir(dir).filePath(r.assetName);
    } else {
        target = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(r.assetName);
    }

    auto* progress = new QProgressDialog(vt("Téléchargement de VLCAD %1…").arg(label(r.version)),
                                         vt("Annuler"), 0, 100, m_window);
    progress->setWindowTitle(vt("Mise à jour"));
    progress->setWindowModality(Qt::WindowModal);
    progress->setMinimumDuration(0);
    progress->setValue(0);
    auto* file = new QSaveFile(target + QStringLiteral(".part"), progress);
    if (!file->open(QIODevice::WriteOnly)) {
        QMessageBox::warning(m_window, vt("Mise à jour"),
                             vt("Impossible d'écrire %1 : %2").arg(QDir::toNativeSeparators(target), file->errorString()));
        progress->deleteLater();
        return;
    }
    QNetworkRequest rq = request(QUrl(r.assetUrl));
    rq.setRawHeader("Accept", "application/octet-stream");
    rq.setTransferTimeout(120000);
    QNetworkReply* reply = m_net->get(rq);
    connect(reply, &QNetworkReply::readyRead, file, [reply, file] { file->write(reply->readAll()); });
    connect(reply, &QNetworkReply::downloadProgress, progress, [progress, r](qint64 got, qint64 total) {
        if (total <= 0) total = r.assetSize;
        if (total > 0) progress->setValue(static_cast<int>(100 * got / total));
    });
    connect(progress, &QProgressDialog::canceled, reply, &QNetworkReply::abort);
    connect(reply, &QNetworkReply::finished, this, [this, reply, file, progress, r, target] {
        reply->deleteLater();
        file->write(reply->readAll());
        const bool ok = reply->error() == QNetworkReply::NoError &&
                        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200;
        const qint64 size = file->size();
        if (!ok || (r.assetSize > 0 && size != r.assetSize)) {
            file->cancelWriting();
            const bool canceled = reply->error() == QNetworkReply::OperationCanceledError;
            progress->deleteLater();
            if (!canceled)
                QMessageBox::warning(m_window, vt("Mise à jour"),
                    vt("Téléchargement incomplet (%1). Rien n'a été modifié.")
                        .arg(ok ? vt("%1 octets reçus sur %2").arg(size).arg(r.assetSize) : reply->errorString()));
            return;
        }
        // QSaveFile écrit dans un fichier temporaire puis le renomme : le fichier final n'existe qu'une fois complet.
        if (!file->commit()) {
            progress->deleteLater();
            QMessageBox::warning(m_window, vt("Mise à jour"), vt("Enregistrement du téléchargement impossible."));
            return;
        }
        progress->deleteLater();
        QFile::remove(target);
        if (!QFile::rename(target + QStringLiteral(".part"), target)) {
            QMessageBox::warning(m_window, vt("Mise à jour"),
                                 vt("Impossible de renommer le fichier téléchargé en %1.").arg(QDir::toNativeSeparators(target)));
            return;
        }
        finishDownload(r, target);
    });
}

void Updater::finishDownload(const core::ReleaseInfo& r, const QString& file) {
    if (m_beforeQuit && !m_beforeQuit()) {
        QMessageBox::information(m_window, vt("Mise à jour"),
            vt("Installation reportée. Le fichier est prêt : %1").arg(QDir::toNativeSeparators(file)));
        return;
    }
    if (currentPlatform() == core::Platform::MacOS) {
        // Le Finder monte l'image disque et l'affiche ; l'utilisateur glisse VLCAD dans Applications (remplacer).
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(file))) {
            QMessageBox::warning(m_window, vt("Mise à jour"),
                vt("Nouvelle version téléchargée : %1\nOuvrez-la depuis le Finder.").arg(file));
            return;
        }
        QMessageBox::information(m_window, vt("Mise à jour"),
            vt("L'image disque de VLCAD %1 est ouverte dans le Finder.\n\n"
                           "VLCAD va se fermer : glissez la nouvelle application VLCAD sur le dossier Applications "
                           "(choisissez « Remplacer »), puis relancez-la.").arg(label(r.version)));
        QApplication::quit();
        return;
    }
    if (currentPlatform() == core::Platform::Windows) {
        // ShellExecute (via openUrl) : Windows affiche la demande d'autorisation de l'installateur.
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(file))) {
            QMessageBox::warning(m_window, vt("Mise à jour"),
                vt("Impossible de lancer l'installateur : %1").arg(QDir::toNativeSeparators(file)));
            return;
        }
    } else {
        QFile::setPermissions(file, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner |
                                        QFileDevice::ReadGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::ExeOther);
        const QString old = QString::fromLocal8Bit(qgetenv("APPIMAGE"));
        if (!QProcess::startDetached(file, {})) {
            QMessageBox::warning(m_window, vt("Mise à jour"),
                vt("Nouvelle version téléchargée mais impossible de la lancer : %1").arg(file));
            return;
        }
        if (!old.isEmpty() && QFileInfo(old).absoluteFilePath() != QFileInfo(file).absoluteFilePath()) QFile::remove(old);
    }
    Q_UNUSED(r);
    QApplication::quit();
}

} // namespace cao::ui
