#pragma once
#include <QHash>
#include <QString>
#include <QTranslator>

namespace cao::ui {

// Traduction française des textes standard de Qt (boutons OK / Annuler / Enregistrer…, boîte de dialogue de
// fichiers Qt). Les fichiers de traduction officiels de Qt ne sont pas toujours installés (vcpkg, AppImage) :
// cette petite table suffit pour les boîtes de dialogue utilisées par VLCAD. Texte inconnu : anglais d'origine.
class FrenchTranslator : public QTranslator {
public:
    using QTranslator::QTranslator;
    bool isEmpty() const override { return false; }
    QString translate(const char* context, const char* source, const char* = nullptr, int = -1) const override {
        static const QHash<QString, QString> buttons = {
            {QStringLiteral("OK"), QStringLiteral("OK")},
            {QStringLiteral("Save"), QStringLiteral("Enregistrer")},
            {QStringLiteral("Save All"), QStringLiteral("Tout enregistrer")},
            {QStringLiteral("Open"), QStringLiteral("Ouvrir")},
            {QStringLiteral("&Yes"), QStringLiteral("&Oui")},
            {QStringLiteral("Yes to &All"), QStringLiteral("Oui pour &tout")},
            {QStringLiteral("&No"), QStringLiteral("&Non")},
            {QStringLiteral("N&o to All"), QStringLiteral("N&on pour tout")},
            {QStringLiteral("Abort"), QStringLiteral("Abandonner")},
            {QStringLiteral("Retry"), QStringLiteral("Réessayer")},
            {QStringLiteral("Ignore"), QStringLiteral("Ignorer")},
            {QStringLiteral("Close"), QStringLiteral("Fermer")},
            {QStringLiteral("Cancel"), QStringLiteral("Annuler")},
            {QStringLiteral("Discard"), QStringLiteral("Ne pas enregistrer")},
            {QStringLiteral("Don't Save"), QStringLiteral("Ne pas enregistrer")},
            {QStringLiteral("Close without Saving"), QStringLiteral("Fermer sans enregistrer")},
            {QStringLiteral("Help"), QStringLiteral("Aide")},
            {QStringLiteral("Apply"), QStringLiteral("Appliquer")},
            {QStringLiteral("Reset"), QStringLiteral("Réinitialiser")},
            {QStringLiteral("Restore Defaults"), QStringLiteral("Valeurs par défaut")},
            {QStringLiteral("Show Details..."), QStringLiteral("Afficher les détails…")},
            {QStringLiteral("Hide Details..."), QStringLiteral("Masquer les détails…")},
        };
        static const QHash<QString, QString> files = {
            {QStringLiteral("Look in:"), QStringLiteral("Regarder dans :")},
            {QStringLiteral("File &name:"), QStringLiteral("&Nom du fichier :")},
            {QStringLiteral("Files of type:"), QStringLiteral("Type de fichier :")},
            {QStringLiteral("&Open"), QStringLiteral("&Ouvrir")},
            {QStringLiteral("&Save"), QStringLiteral("&Enregistrer")},
            {QStringLiteral("&Choose"), QStringLiteral("&Choisir")},
            {QStringLiteral("Cancel"), QStringLiteral("Annuler")},
            {QStringLiteral("Computer"), QStringLiteral("Ordinateur")},
            {QStringLiteral("Name"), QStringLiteral("Nom")},
            {QStringLiteral("Size"), QStringLiteral("Taille")},
            {QStringLiteral("Type"), QStringLiteral("Type")},
            {QStringLiteral("Date Modified"), QStringLiteral("Modifié le")},
            {QStringLiteral("Folder"), QStringLiteral("Dossier")},
            {QStringLiteral("Back"), QStringLiteral("Précédent")},
            {QStringLiteral("Forward"), QStringLiteral("Suivant")},
            {QStringLiteral("Parent Directory"), QStringLiteral("Dossier parent")},
            {QStringLiteral("Create New Folder"), QStringLiteral("Nouveau dossier")},
            {QStringLiteral("List View"), QStringLiteral("Liste")},
            {QStringLiteral("Detail View"), QStringLiteral("Détails")},
            {QStringLiteral("%1 already exists.\nDo you want to replace it?"),
             QStringLiteral("%1 existe déjà.\nVoulez-vous le remplacer ?")},
        };
        static const QHash<QString, QString> colors = {
            {QStringLiteral("Hu&e:"), QStringLiteral("&Teinte :")},
            {QStringLiteral("&Sat:"), QStringLiteral("&Saturation :")},
            {QStringLiteral("&Val:"), QStringLiteral("&Luminosité :")},
            {QStringLiteral("&Red:"), QStringLiteral("&Rouge :")},
            {QStringLiteral("&Green:"), QStringLiteral("&Vert :")},
            {QStringLiteral("Bl&ue:"), QStringLiteral("&Bleu :")},
            {QStringLiteral("A&lpha channel:"), QStringLiteral("&Opacité :")},
            {QStringLiteral("&HTML:"), QStringLiteral("&HTML :")},
            {QStringLiteral("&Basic colors"), QStringLiteral("Couleurs de &base")},
            {QStringLiteral("&Custom colors"), QStringLiteral("Couleurs &personnalisées")},
            {QStringLiteral("&Add to Custom Colors"), QStringLiteral("&Ajouter aux couleurs personnalisées")},
            {QStringLiteral("&Pick Screen Color"), QStringLiteral("&Prendre une couleur à l'écran")},
            {QStringLiteral("Select Color"), QStringLiteral("Choisir une couleur")},
            {QStringLiteral("Cursor at %1, %2\nPress ESC to cancel"), QStringLiteral("Curseur en %1, %2\nÉchap pour annuler")},
        };
        const QString ctx = QString::fromLatin1(context);
        const QString src = QString::fromUtf8(source);
        if (ctx == QLatin1String("QPlatformTheme") || ctx == QLatin1String("QDialogButtonBox") || ctx == QLatin1String("QMessageBox"))
            return buttons.value(src);
        if (ctx == QLatin1String("QFileDialog") || ctx == QLatin1String("QFileSystemModel"))
            return files.value(src);
        if (ctx == QLatin1String("QColorDialog")) return colors.value(src);
        return {};
    }
};

} // namespace cao::ui
