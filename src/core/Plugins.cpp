#include "Plugins.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTemporaryDir>

#include "core/I18n.h"
#include "core/UpdateInfo.h"

namespace cao::core {
namespace {

// Texte par langue : celle de l'interface, sinon anglais, sinon français.
QString localized(const QJsonValue& v, const QString& language) {
    const QJsonObject o = v.toObject();
    for (const QString& l : {language, QStringLiteral("en"), QStringLiteral("fr")})
        if (const QString s = o.value(l).toString(); !s.isEmpty()) return s;
    return {};
}

bool parsePlugin(const QJsonObject& o, const QString& language, PluginInfo& p) {
    static const QRegularExpression idRe(QStringLiteral("^[a-z0-9][a-z0-9-]{0,40}$"));   // sert de nom de dossier
    static const QRegularExpression extRe(QStringLiteral("^[a-z0-9]{1,12}$"));
    p.id = o.value(QStringLiteral("id")).toString();
    p.version = o.value(QStringLiteral("version")).toString();
    p.name = localized(o.value(QStringLiteral("name")), language);
    p.description = localized(o.value(QStringLiteral("description")), language);
    p.author = o.value(QStringLiteral("author")).toString();
    p.license = o.value(QStringLiteral("license")).toString();
    p.homepage = o.value(QStringLiteral("homepage")).toString();
    for (const QJsonValue& e : o.value(QStringLiteral("extensions")).toArray())
        if (const QString s = e.toString().toLower(); extRe.match(s).hasMatch()) p.extensions << s;
    const int api = o.value(QStringLiteral("api")).toInt();
    if (api >= 2)
        for (const QJsonValue& e : o.value(QStringLiteral("exports")).toArray()) {
            const PluginInfo::Export x{e.toObject().value(QStringLiteral("extension")).toString().toLower(),
                                       localized(e.toObject().value(QStringLiteral("name")), language)};
            if (extRe.match(x.extension).hasMatch() && !x.name.isEmpty()) p.exports << x;
        }
    p.names = api >= 2 && o.value(QStringLiteral("names")).toBool(false);
    p.json = o;
    return idRe.match(p.id).hasMatch() && parseVersion(p.version).valid() && !p.name.isEmpty() &&
           (p.names || !(p.extensions.isEmpty() && p.exports.isEmpty())) && api >= 1 && api <= kPluginApi;
}

} // namespace

QString pluginPlatform() {
#if defined(Q_OS_WIN)
    return QStringLiteral("windows-x64");   // aussi sur Windows ARM, par émulation
#elif defined(Q_OS_MACOS)
    return QStringLiteral("macos");
#else
    return QSysInfo::currentCpuArchitecture() == QLatin1String("x86_64") ? QStringLiteral("linux-x64") : QString();
#endif
}

bool parsePluginCatalog(const QByteArray& json, const QString& platform, const QString& language, QList<PluginInfo>& out,
                        const QString& trusted, QString* error) {
    out.clear();
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (!doc.isObject() || !doc.object().value(QStringLiteral("plugins")).isArray()) {
        if (error) *error = doc.isNull() ? pe.errorString() : vt("catalogue de plugins invalide");
        return false;
    }
    static const QRegularExpression shaRe(QStringLiteral("^[0-9a-f]{64}$"));
    for (const QJsonValue& v : doc.object().value(QStringLiteral("plugins")).toArray()) {
        PluginInfo p;
        if (!parsePlugin(v.toObject(), language, p)) continue;
        const QJsonObject f = p.json.value(QStringLiteral("files")).toObject().value(platform).toObject();
        const QString url = f.value(QStringLiteral("url")).toString(), sha = f.value(QStringLiteral("sha256")).toString().toLower();
        const auto size = qint64(f.value(QStringLiteral("size")).toDouble());
        if (!platform.isEmpty() && url.startsWith(trusted) && !url.contains(QStringLiteral("..")) && shaRe.match(sha).hasMatch() && size > 0) {
            p.url = QUrl(url);
            p.sha256 = sha.toLatin1();
            p.size = size;
        }
        out << p;
    }
    return true;
}

PluginStore::PluginStore(const QString& dir, const QString& language)
    : m_dir(dir.isEmpty() ? defaultDir() : dir), m_language(language.isEmpty() ? i18n::currentLanguage() : language) {}

QString PluginStore::defaultDir() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/VLCAD/plugins");
}

QString PluginStore::program(const QString& id) const {
    QString p = m_dir + QLatin1Char('/') + id + QStringLiteral("/vlcad-plugin-") + id;
#if defined(Q_OS_WIN)
    p += QStringLiteral(".exe");
#endif
    return p;
}

QList<PluginInfo> PluginStore::installed() const {
    QList<PluginInfo> list;
    for (const QString& d : QDir(m_dir).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        QFile f(m_dir + QLatin1Char('/') + d + QStringLiteral("/plugin.json"));
        if (!f.open(QIODevice::ReadOnly)) continue;
        PluginInfo p;
        if (parsePlugin(QJsonDocument::fromJson(f.readAll()).object(), m_language, p) && p.id == d && QFileInfo::exists(program(d))) list << p;
    }
    return list;
}

PluginInfo PluginStore::forExtension(const QString& extension) const {
    for (const PluginInfo& p : installed())
        if (p.extensions.contains(extension.toLower())) return p;
    return {};
}

bool PluginStore::install(const PluginInfo& info, const QByteArray& program_, QString* error) {
    auto fail = [&](const QString& m) { if (error) *error = m; return false; };
    if (program_.size() != info.size || QCryptographicHash::hash(program_, QCryptographicHash::Sha256).toHex() != info.sha256)
        return fail(vt("Le fichier téléchargé est incomplet ou modifié : il n'a pas été installé."));
    if (QString why; QFileInfo::exists(m_dir + QLatin1Char('/') + info.id) && !remove(info.id, &why)) return fail(why);
    const QString exe = program(info.id), dir = QFileInfo(exe).path();
    // Description écrite en dernier : sans elle, une installation interrompue est ignorée.
    QFile e(exe), j(dir + QStringLiteral("/plugin.json"));
    const QByteArray json = QJsonDocument(info.json).toJson();
    const bool ok = QDir().mkpath(dir) && e.open(QIODevice::WriteOnly) && e.write(program_) == program_.size() && e.flush() &&
                    e.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    e.close();
    if (!ok || !j.open(QIODevice::WriteOnly) || j.write(json) != json.size()) {
        j.close();
        QDir(dir).removeRecursively();
        return fail(vt("Impossible d'écrire dans le dossier des plugins : %1").arg(QDir::toNativeSeparators(m_dir)));
    }
    return true;
}

bool PluginStore::remove(const QString& id, QString* error) {
    const QString dir = QFileInfo(program(id)).path();
    QFile::remove(dir + QStringLiteral("/plugin.json"));
    if (QDir(dir).removeRecursively()) return true;
    if (error) *error = vt("Impossible de supprimer le plugin (en cours d'utilisation ?) : %1").arg(QDir::toNativeSeparators(dir));
    return false;
}

bool PluginStore::run(const PluginInfo& plugin, const QStringList& arguments, QString* error) const {
    auto fail = [&](const QString& m) { if (error) *error = m; return false; };
    QProcess p;
    // Les bibliothèques de l'AppImage ne concernent pas les plugins.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.remove(QStringLiteral("LD_LIBRARY_PATH"));
    p.setProcessEnvironment(env);
    p.setStandardOutputFile(QProcess::nullDevice());
    p.start(program(plugin.id), arguments);
    if (!p.waitForStarted(30000)) return fail(vt("Impossible de lancer le plugin « %1 » : %2").arg(plugin.name, p.errorString()));
    if (!p.waitForFinished(600000)) {
        p.kill();
        p.waitForFinished(5000);
        return fail(vt("Le plugin « %1 » ne répond pas.").arg(plugin.name));
    }
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        const QString why = QString::fromUtf8(p.readAllStandardError()).trimmed().left(2000);
        return fail(p.exitStatus() == QProcess::NormalExit && !why.isEmpty() ? why
                                                                           : vt("Le plugin « %1 » s'est arrêté sur une erreur.").arg(plugin.name));
    }
    return true;
}

bool PluginStore::convert(const PluginInfo& plugin, const QString& file, QByteArray& mesh, QString* error) const {
    QTemporaryDir tmp;
    const QString out = tmp.filePath(QStringLiteral("import.vlmesh"));
    if (!run(plugin, {QStringLiteral("import"), QDir::toNativeSeparators(file), QDir::toNativeSeparators(out), m_language}, error)) return false;
    QFile f(out);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = vt("Le plugin « %1 » s'est arrêté sur une erreur.").arg(plugin.name);
        return false;
    }
    mesh = f.readAll();
    return true;
}

bool PluginStore::exportTo(const PluginInfo& plugin, const QByteArray& mesh, const QString& file, QString* error) const {
    auto fail = [&](const QString& m) { if (error) *error = m; return false; };
    QTemporaryDir tmp;
    const QString in = tmp.filePath(QStringLiteral("export.vlmesh")), out = tmp.filePath(QStringLiteral("export.") + QFileInfo(file).suffix());
    QFile f(in);
    if (!f.open(QIODevice::WriteOnly) || f.write(mesh) != mesh.size() || !f.flush())
        return fail(vt("Impossible d'écrire le fichier : %1").arg(QDir::toNativeSeparators(in)));
    f.close();
    if (!run(plugin, {QStringLiteral("export"), QDir::toNativeSeparators(in), QDir::toNativeSeparators(out), m_language}, error)) return false;
    // Remplacement en une fois : un disque plein ou un fichier ouvert ailleurs laisse l'ancien intact.
    QFile result(out);
    QSaveFile target(file);
    if (!result.open(QIODevice::ReadOnly)) return fail(vt("Le plugin « %1 » s'est arrêté sur une erreur.").arg(plugin.name));
    const QByteArray data = result.readAll();
    if (!target.open(QIODevice::WriteOnly) || target.write(data) != data.size() || !target.commit())
        return fail(vt("Impossible d'écrire le fichier : %1").arg(QDir::toNativeSeparators(file)));
    return true;
}

PluginInfo PluginStore::forNames() const {
    for (const PluginInfo& p : installed()) if (p.names) return p;
    return {};
}

bool PluginStore::translateNames(const PluginInfo& plugin, const QStringList& names, QStringList& out, QString* error) const {
    out.clear();
    auto fail = [&](const QString& m) { if (error) *error = m; return false; };
    QTemporaryDir tmp;
    const QString in = tmp.filePath(QStringLiteral("names.txt")), result = tmp.filePath(QStringLiteral("translated.txt"));
    QByteArray text;
    for (const QString& n : names) {   // un nom par ligne
        QString line = n;
        line.replace(QLatin1Char('\n'), QLatin1Char(' ')).replace(QLatin1Char('\r'), QLatin1Char(' '));
        text += line.toUtf8() + '\n';
    }
    QFile f(in);
    if (!f.open(QIODevice::WriteOnly) || f.write(text) != text.size() || !f.flush())
        return fail(vt("Impossible d'écrire le fichier : %1").arg(QDir::toNativeSeparators(in)));
    f.close();
    if (!run(plugin, {QStringLiteral("names"), QDir::toNativeSeparators(in), QDir::toNativeSeparators(result), m_language}, error)) return false;
    QFile r(result);
    if (r.open(QIODevice::ReadOnly)) out = QString::fromUtf8(r.readAll()).split(QLatin1Char('\n'));
    if (!out.isEmpty()) out.removeLast();   // après la dernière fin de ligne
    if (out.size() != names.size()) {
        out.clear();
        return fail(vt("Le plugin « %1 » s'est arrêté sur une erreur.").arg(plugin.name));
    }
    for (qsizetype i = 0; i < out.size(); ++i) {
        out[i] = out[i].trimmed();
        if (out[i].isEmpty()) out[i] = names[i];
    }
    return true;
}

} // namespace cao::core
