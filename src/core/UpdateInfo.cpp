#include "UpdateInfo.h"
#include "core/I18n.h"

#include <QJsonArray>
#include <QSysInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace cao::core {

int Version::compare(const Version& o) const {
    if (major != o.major) return major < o.major ? -1 : 1;
    if (minor != o.minor) return minor < o.minor ? -1 : 1;
    if (patch != o.patch) return patch < o.patch ? -1 : 1;
    return 0;
}

QString Version::toString() const { return QStringLiteral("%1.%2.%3").arg(major).arg(minor).arg(patch); }

Version parseVersion(const QString& text) {
    static const QRegularExpression re(QStringLiteral("^\\s*[vV]?(\\d+)\\.(\\d+)\\.(\\d+)(?:[-+ ].*)?$"));
    const auto m = re.match(text);
    Version v;
    if (!m.hasMatch()) return v;
    v.major = m.captured(1).toInt();
    v.minor = m.captured(2).toInt();
    v.patch = m.captured(3).toInt();
    return v;
}

int macDmgRank(const QString& name, const QString& macArch) {
    if (!name.endsWith(QStringLiteral(".dmg"), Qt::CaseInsensitive)) return 0;
    if (name.endsWith(QStringLiteral("-macos-universal.dmg"), Qt::CaseInsensitive)) return 3;
    const bool arm = macArch.startsWith(QStringLiteral("arm"));
    if (name.endsWith(QStringLiteral("-macos-arm64.dmg"), Qt::CaseInsensitive)) return arm ? 2 : 0;
    if (name.endsWith(QStringLiteral("-macos-x86_64.dmg"), Qt::CaseInsensitive)) return arm ? 1 : 2;
    return 0;
}

bool parseRelease(const QByteArray& json, Platform platform, ReleaseInfo& out, QString* error, const QString& macArch) {
    auto fail = [&](const QString& m) {
        if (error) *error = m;
        return false;
    };
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (!doc.isObject()) return fail(vt("réponse illisible (%1)").arg(pe.errorString()));
    const QJsonObject o = doc.object();
    if (o.value(QStringLiteral("draft")).toBool()) return fail(vt("version en brouillon"));
    ReleaseInfo r;
    r.tag = o.value(QStringLiteral("tag_name")).toString();
    r.version = parseVersion(r.tag);
    if (!r.version.valid()) return fail(vt("numéro de version illisible : « %1 »").arg(r.tag));
    r.title = o.value(QStringLiteral("name")).toString(r.tag);
    r.notes = o.value(QStringLiteral("body")).toString();
    r.pageUrl = o.value(QStringLiteral("html_url")).toString();
    const QString arch = macArch.isEmpty() ? QSysInfo::currentCpuArchitecture() : macArch;
    int bestRank = 0;
    for (const QJsonValue& a : o.value(QStringLiteral("assets")).toArray()) {
        const QJsonObject ao = a.toObject();
        const QString name = ao.value(QStringLiteral("name")).toString();
        if (platform == Platform::MacOS) {   // la meilleure image disque pour ce Mac
            const int rank = macDmgRank(name, arch);
            if (rank > bestRank) {
                bestRank = rank;
                r.assetName = name;
                r.assetUrl = ao.value(QStringLiteral("browser_download_url")).toString();
                r.assetSize = static_cast<qint64>(ao.value(QStringLiteral("size")).toDouble());
            }
            continue;
        }
        bool match = false;
        switch (platform) {
        case Platform::Windows:
            match = name.startsWith(QStringLiteral("VLCAD-Setup-"), Qt::CaseInsensitive) && name.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive);
            break;
        case Platform::Linux: match = name.endsWith(QStringLiteral("-x86_64.AppImage")); break;
        case Platform::MacOS: break;
        }
        if (!match) continue;
        r.assetName = name;
        r.assetUrl = ao.value(QStringLiteral("browser_download_url")).toString();
        r.assetSize = static_cast<qint64>(ao.value(QStringLiteral("size")).toDouble());
        break;
    }
    out = r;
    return true;
}

} // namespace cao::core
