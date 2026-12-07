#pragma once
#include <QHash>
#include <QString>
#include <QTranslator>

#include <array>

namespace cao::ui {

// Traduction des textes standard de Qt (boutons OK / Annuler / Enregistrer…, boîte de dialogue de fichiers et de
// couleurs de Qt) en français, allemand, espagnol et italien. Les fichiers de traduction officiels de Qt ne sont pas
// toujours installés (vcpkg, AppImage) : cette petite table suffit pour les boîtes de dialogue utilisées par VLCAD.
// Anglais ou texte inconnu : texte d'origine de Qt.
class QtBaseTranslator : public QTranslator {
public:
    explicit QtBaseTranslator(const QString& lang, QObject* parent = nullptr) : QTranslator(parent) {
        const QStringList order = {QStringLiteral("fr"), QStringLiteral("de"), QStringLiteral("es"), QStringLiteral("it")};
        m_col = int(order.indexOf(lang));
    }
    bool isEmpty() const override { return m_col < 0; }
    QString translate(const char* context, const char* source, const char* = nullptr, int = -1) const override {
        if (m_col < 0 || !context || !source) return {};
        using Row = std::array<const char16_t*, 4>;
        static const QHash<QString, Row> buttons = {
        {QStringLiteral("OK"), {u"OK", u"OK", u"Aceptar", u"OK"}},
        {QStringLiteral("Save"), {u"Enregistrer", u"Speichern", u"Guardar", u"Salva"}},
        {QStringLiteral("Save All"), {u"Tout enregistrer", u"Alle speichern", u"Guardar todo", u"Salva tutto"}},
        {QStringLiteral("Open"), {u"Ouvrir", u"Öffnen", u"Abrir", u"Apri"}},
        {QStringLiteral("&Yes"), {u"&Oui", u"&Ja", u"&Sí", u"&Sì"}},
        {QStringLiteral("Yes to &All"), {u"Oui pour &tout", u"Ja für &alle", u"Sí a &todo", u"Sì a &tutto"}},
        {QStringLiteral("&No"), {u"&Non", u"&Nein", u"&No", u"&No"}},
        {QStringLiteral("N&o to All"), {u"N&on pour tout", u"N&ein für alle", u"N&o a todo", u"N&o a tutto"}},
        {QStringLiteral("Abort"), {u"Abandonner", u"Abbrechen", u"Anular", u"Interrompi"}},
        {QStringLiteral("Retry"), {u"Réessayer", u"Wiederholen", u"Reintentar", u"Riprova"}},
        {QStringLiteral("Ignore"), {u"Ignorer", u"Ignorieren", u"Ignorar", u"Ignora"}},
        {QStringLiteral("Close"), {u"Fermer", u"Schließen", u"Cerrar", u"Chiudi"}},
        {QStringLiteral("Cancel"), {u"Annuler", u"Abbrechen", u"Cancelar", u"Annulla"}},
        {QStringLiteral("Discard"), {u"Ne pas enregistrer", u"Verwerfen", u"Descartar", u"Scarta"}},
        {QStringLiteral("Don't Save"), {u"Ne pas enregistrer", u"Nicht speichern", u"No guardar", u"Non salvare"}},
        {QStringLiteral("Close without Saving"), {u"Fermer sans enregistrer", u"Schließen ohne Speichern", u"Cerrar sin guardar", u"Chiudi senza salvare"}},
        {QStringLiteral("Help"), {u"Aide", u"Hilfe", u"Ayuda", u"Aiuto"}},
        {QStringLiteral("Apply"), {u"Appliquer", u"Anwenden", u"Aplicar", u"Applica"}},
        {QStringLiteral("Reset"), {u"Réinitialiser", u"Zurücksetzen", u"Restablecer", u"Reimposta"}},
        {QStringLiteral("Restore Defaults"), {u"Valeurs par défaut", u"Standardwerte", u"Valores predeterminados", u"Valori predefiniti"}},
        {QStringLiteral("Show Details..."), {u"Afficher les détails…", u"Details einblenden…", u"Mostrar detalles…", u"Mostra dettagli…"}},
        {QStringLiteral("Hide Details..."), {u"Masquer les détails…", u"Details ausblenden…", u"Ocultar detalles…", u"Nascondi dettagli…"}},
        };
        static const QHash<QString, Row> files = {
        {QStringLiteral("Look in:"), {u"Regarder dans :", u"Suchen in:", u"Buscar en:", u"Cerca in:"}},
        {QStringLiteral("File &name:"), {u"&Nom du fichier :", u"Datei&name:", u"&Nombre de archivo:", u"&Nome file:"}},
        {QStringLiteral("Files of type:"), {u"Type de fichier :", u"Dateityp:", u"Tipo de archivo:", u"Tipo file:"}},
        {QStringLiteral("&Open"), {u"&Ouvrir", u"Ö&ffnen", u"&Abrir", u"&Apri"}},
        {QStringLiteral("&Save"), {u"&Enregistrer", u"&Speichern", u"&Guardar", u"&Salva"}},
        {QStringLiteral("&Choose"), {u"&Choisir", u"&Auswählen", u"&Elegir", u"S&cegli"}},
        {QStringLiteral("Cancel"), {u"Annuler", u"Abbrechen", u"Cancelar", u"Annulla"}},
        {QStringLiteral("Computer"), {u"Ordinateur", u"Computer", u"Equipo", u"Computer"}},
        {QStringLiteral("Name"), {u"Nom", u"Name", u"Nombre", u"Nome"}},
        {QStringLiteral("Size"), {u"Taille", u"Größe", u"Tamaño", u"Dimensione"}},
        {QStringLiteral("Type"), {u"Type", u"Typ", u"Tipo", u"Tipo"}},
        {QStringLiteral("Date Modified"), {u"Modifié le", u"Geändert am", u"Fecha de modificación", u"Data modifica"}},
        {QStringLiteral("Folder"), {u"Dossier", u"Ordner", u"Carpeta", u"Cartella"}},
        {QStringLiteral("Back"), {u"Précédent", u"Zurück", u"Atrás", u"Indietro"}},
        {QStringLiteral("Forward"), {u"Suivant", u"Vor", u"Adelante", u"Avanti"}},
        {QStringLiteral("Parent Directory"), {u"Dossier parent", u"Übergeordneter Ordner", u"Carpeta superior", u"Cartella superiore"}},
        {QStringLiteral("Create New Folder"), {u"Nouveau dossier", u"Neuer Ordner", u"Nueva carpeta", u"Nuova cartella"}},
        {QStringLiteral("List View"), {u"Liste", u"Liste", u"Lista", u"Elenco"}},
        {QStringLiteral("Detail View"), {u"Détails", u"Details", u"Detalles", u"Dettagli"}},
        {QStringLiteral("%1 already exists.\nDo you want to replace it?"), {u"%1 existe déjà.\nVoulez-vous le remplacer ?", u"%1 existiert bereits.\nMöchten Sie die Datei ersetzen?", u"%1 ya existe.\n¿Desea reemplazarlo?", u"%1 esiste già.\nSostituirlo?"}},
        };
        static const QHash<QString, Row> colors = {
        {QStringLiteral("Hu&e:"), {u"&Teinte :", u"&Farbton:", u"&Matiz:", u"&Tonalità:"}},
        {QStringLiteral("&Sat:"), {u"&Saturation :", u"&Sättigung:", u"&Saturación:", u"&Saturazione:"}},
        {QStringLiteral("&Val:"), {u"&Luminosité :", u"&Helligkeit:", u"&Valor:", u"&Luminosità:"}},
        {QStringLiteral("&Red:"), {u"&Rouge :", u"&Rot:", u"&Rojo:", u"&Rosso:"}},
        {QStringLiteral("&Green:"), {u"&Vert :", u"&Grün:", u"&Verde:", u"&Verde:"}},
        {QStringLiteral("Bl&ue:"), {u"&Bleu :", u"&Blau:", u"&Azul:", u"&Blu:"}},
        {QStringLiteral("A&lpha channel:"), {u"&Opacité :", u"&Deckkraft:", u"&Opacidad:", u"&Opacità:"}},
        {QStringLiteral("&HTML:"), {u"&HTML :", u"&HTML:", u"&HTML:", u"&HTML:"}},
        {QStringLiteral("&Basic colors"), {u"Couleurs de &base", u"&Grundfarben", u"Colores &básicos", u"Colori di &base"}},
        {QStringLiteral("&Custom colors"), {u"Couleurs &personnalisées", u"&Eigene Farben", u"Colores &personalizados", u"Colori &personalizzati"}},
        {QStringLiteral("&Add to Custom Colors"), {u"&Ajouter aux couleurs personnalisées", u"Zu eigenen Farben &hinzufügen", u"&Añadir a colores personalizados", u"&Aggiungi ai colori personalizzati"}},
        {QStringLiteral("&Pick Screen Color"), {u"&Prendre une couleur à l'écran", u"Bildschirmfarbe &wählen", u"&Tomar color de la pantalla", u"&Preleva colore dallo schermo"}},
        {QStringLiteral("Select Color"), {u"Choisir une couleur", u"Farbe auswählen", u"Elegir color", u"Scegli colore"}},
        {QStringLiteral("Cursor at %1, %2\nPress ESC to cancel"), {u"Curseur en %1, %2\nÉchap pour annuler", u"Cursor bei %1, %2\nEsc zum Abbrechen", u"Cursor en %1, %2\nEsc para cancelar", u"Cursore in %1, %2\nEsc per annullare"}},
        };
        const QString ctx = QString::fromLatin1(context);
        const QString src = QString::fromUtf8(source);
        const QHash<QString, Row>* table = nullptr;
        if (ctx == QLatin1String("QPlatformTheme") || ctx == QLatin1String("QDialogButtonBox") || ctx == QLatin1String("QMessageBox"))
            table = &buttons;
        else if (ctx == QLatin1String("QFileDialog") || ctx == QLatin1String("QFileSystemModel"))
            table = &files;
        else if (ctx == QLatin1String("QColorDialog"))
            table = &colors;
        if (!table) return {};
        const auto it = table->constFind(src);
        return it == table->constEnd() ? QString() : QString::fromUtf16((*it)[size_t(m_col)]);
    }

private:
    int m_col = -1;
};

} // namespace cao::ui
