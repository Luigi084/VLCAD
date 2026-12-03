#pragma once
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QString>

namespace cao::ui {

// Derniers dossiers utilisés, mémorisés d'une session à l'autre : un pour ouvrir / importer, un pour enregistrer /
// exporter. Au premier lancement (ou si le dossier n'existe plus) : le dossier Documents (sinon le dossier personnel).
enum class DirKind { Open, Save };

inline QString lastDir(DirKind kind) {
    const QString key = kind == DirKind::Open ? QStringLiteral("dirs/open") : QStringLiteral("dirs/save");
    const QString d = QSettings().value(key).toString();
    if (!d.isEmpty() && QDir(d).exists()) return d;
    const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return QDir(docs).exists() ? docs : QDir::homePath();
}

// Mémorise le dossier du fichier choisi (rien si le chemin est vide).
inline void rememberDir(DirKind kind, const QString& filePath) {
    if (filePath.isEmpty()) return;
    const QString key = kind == DirKind::Open ? QStringLiteral("dirs/open") : QStringLiteral("dirs/save");
    QSettings().setValue(key, QFileInfo(filePath).absolutePath());
}

// Chemin proposé dans le dernier dossier (nom de fichier par défaut d'un dialogue d'enregistrement).
inline QString inLastDir(DirKind kind, const QString& fileName) {
    return QDir(lastDir(kind)).filePath(fileName);
}

} // namespace cao::ui
