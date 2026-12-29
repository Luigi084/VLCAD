#pragma once
#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace cao::core {

// Plugins d'import : programmes indépendants, téléchargés au choix depuis le dépôt de VLCAD (Outils > Plugins). VLCAD
// lance le programme sur le fichier à ouvrir et lit le maillage qu'il rend. Description complète : docs/PLUGINS.md.

inline constexpr int kPluginApi = 1;
inline const char* kPluginCatalog = "https://github.com/Luigi084/VLCAD/releases/download/plugins/plugins.json";

struct PluginInfo {
    QString id, version, name, description, author, license, homepage;
    QStringList extensions;   // sans point, en minuscules
    // Fichier pour ce système (catalogue seulement ; vide si le plugin n'existe pas pour lui).
    QUrl url;
    qint64 size = 0;
    QByteArray sha256;        // hexadécimal
    QJsonObject json;         // description d'origine, enregistrée à l'installation
};

// « windows-x64 », « linux-x64 », « macos » ; vide si aucun plugin n'est compilé pour ce processeur.
QString pluginPlatform();

// Catalogue du dépôt. Les plugins incomplets ou d'une version de protocole inconnue sont ignorés. trusted : adresse
// dont les fichiers doivent partir (vide : sans contrôle, pour les essais).
bool parsePluginCatalog(const QByteArray& json, const QString& platform, const QString& language, QList<PluginInfo>& out,
                        const QString& trusted, QString* error = nullptr);

// Plugins installés pour l'utilisateur, un dossier chacun.
class PluginStore {
public:
    explicit PluginStore(const QString& dir = QString(), const QString& language = QString());
    static QString defaultDir();

    QList<PluginInfo> installed() const;
    // Plugin installé qui ouvre cette extension ; id vide si aucun.
    PluginInfo forExtension(const QString& extension) const;
    // Vérifie la taille et l'empreinte du programme téléchargé, puis l'installe (ou remplace l'ancien).
    bool install(const PluginInfo& info, const QByteArray& program, QString* error);
    bool remove(const QString& id, QString* error);

    // Lance le plugin (bloquant : à appeler hors du fil de l'interface). mesh : contenu du .vlmesh.
    bool convert(const PluginInfo& plugin, const QString& file, QByteArray& mesh, QString* error) const;

private:
    QString program(const QString& id) const;
    QString m_dir, m_language;
};

} // namespace cao::core
