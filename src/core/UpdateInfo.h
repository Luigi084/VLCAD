#pragma once
#include <QByteArray>
#include <QString>

namespace cao::core {

// Mises à jour publiées sur GitHub (Releases du dépôt public). Sans réseau : analyse et comparaison seulement.
// Convention : étiquette git « v<MAJEUR>.<MINEUR>.<CORRECTIF> » = version CMake (ex. v0.0.14 = alpha 0.14).

inline const char* kRepository = "Luigi084/VLCAD";
inline const char* kWebsite = "https://vlcad.crea-dictive.fr";

enum class Platform { Windows, Linux, MacOS };

struct Version {
    int major = -1, minor = 0, patch = 0;
    bool valid() const { return major >= 0; }
    int compare(const Version& o) const;   // <0, 0, >0
    QString toString() const;
};

// « v0.0.14 », « 0.0.14 », « v0.0.14-alpha » -> 0.0.14 ; invalide sinon.
Version parseVersion(const QString& text);

struct ReleaseInfo {
    Version version;
    QString tag;
    QString title;
    QString notes;          // texte de la version (markdown)
    QString pageUrl;        // page web de la version
    QString assetName;      // fichier pour cette plateforme (vide si absent)
    QString assetUrl;
    qint64 assetSize = 0;
};

// Analyse la réponse de l'API GitHub « releases/latest ». Faux (et message) si illisible.
// macArch : architecture du Mac (« arm64 » ou « x86_64 ») ; vide : celle de la machine (QSysInfo).
bool parseRelease(const QByteArray& json, Platform platform, ReleaseInfo& out, QString* error = nullptr,
                  const QString& macArch = QString());
// Préférence d'une image disque macOS pour un Mac « macArch » (0 : inutilisable) : universelle (3), même
// architecture (2), Intel sur Apple Silicon par Rosetta 2 (1). Bêta 0.13 : une version peut ne porter qu'une
// image d'une seule architecture quand les Mac Apple Silicon de GitHub sont indisponibles.
int macDmgRank(const QString& assetName, const QString& macArch);

// Vrai si « remote » est plus récente que « local ».
inline bool isNewer(const Version& remote, const Version& local) { return remote.valid() && remote.compare(local) > 0; }

} // namespace cao::core
