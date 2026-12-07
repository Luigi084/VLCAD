#pragma once
#include <QHash>
#include <QString>
#include <QStringList>
#include <QTranslator>

// Langues de l'interface. Les textes sont écrits en français dans les sources et marqués vt("…") ; les autres
// langues viennent de catalogues JSON (texte français → traduction) embarqués dans l'exécutable
// (src/resources/i18n/<code>.json). Texte absent d'un catalogue : affiché en français.
// tools/i18n/i18n.py extrait les textes marqués et vérifie les catalogues (CTest : test_i18n_catalogs).

// Texte de l'interface, dans la langue choisie.
QString vt(const char* fr);
// Marque un texte à traduire plus tard (tableaux de libellés) : vt(texte) au moment de l'affichage.
#define VT_NOOP(s) s

namespace cao::i18n {

// Codes des langues proposées, français (langue des sources) en premier : fr, en, de, es, it.
QStringList supportedLanguages();
// Nom de la langue dans cette langue : « Français », « English », « Deutsch »…
QString nativeName(const QString& code);
// Langue du système si elle est proposée, sinon l'anglais.
QString systemLanguage();
// Réglage « ui/language » (choisi dans VLCAD ou par l'installateur Windows) ; vide ou inconnu : langue du système.
QString chosenLanguage();
void setChosenLanguage(const QString& code);   // prise en compte au prochain démarrage
// Langue de l'interface en cours (fixée par install()).
QString currentLanguage();

// Catalogue JSON : objet { "texte français": "traduction", … } ; clés commençant par « @ » ignorées (notes).
QHash<QString, QString> parseCatalog(const QByteArray& json, QString* error = nullptr);

class CatalogTranslator : public QTranslator {
public:
    explicit CatalogTranslator(QHash<QString, QString> map, QObject* parent = nullptr)
        : QTranslator(parent), m_map(std::move(map)) {}
    bool isEmpty() const override { return m_map.isEmpty(); }
    QString translate(const char* context, const char* source, const char* disambiguation = nullptr, int n = -1) const override;
    int size() const { return int(m_map.size()); }

private:
    QHash<QString, QString> m_map;
};

// Installe la langue : catalogue « :/i18n/<code>.json » (sauf pour le français). Renvoie false si le catalogue
// manque ou est invalide (l'interface reste alors en français). Appelé une fois, avant la création des fenêtres.
bool install(const QString& code);

} // namespace cao::i18n
