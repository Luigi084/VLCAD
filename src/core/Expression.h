#pragma once
#include <optional>

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace cao::core {

// Calcul saisi dans un champ de valeur : « 200 mm - 50 mm », « (120 - 2 × 4) / 2 », « 1,5 cm + 3 ».
// Opérations + − × ÷ (aussi * / x), parenthèses, décimales avec virgule ou point, espaces libres.
// lengthUnits : unités mm, cm, m (résultat en mm, nombre sans unité = mm) ; sinon seul « ° » est admis (angles).
// Rend la valeur, ou rien avec le problème en français dans *error.
std::optional<double> evaluateExpression(const QString& text, bool lengthUnits, QString* error = nullptr);

// Cotes nommées (alpha 0.35) : valeurs par nom, clé en minuscules (« Épaisseur » et « épaisseur » sont la même).
using Variables = QHash<QString, double>;
// Même calcul, où un nom (lettres, chiffres, _ ; commence par une lettre) vaut la cote nommée correspondante :
// « épaisseur * 2 », « (largeur - 2 × paroi) / 2 ». used : noms rencontrés (minuscules), même si le calcul échoue.
std::optional<double> evaluateExpression(const QString& text, bool lengthUnits, QString* error, const Variables* vars,
                                         QStringList* used = nullptr);
// Vrai si le texte cite au moins une cote nommée (un nom qui n'est pas une unité).
bool usesVariables(const QString& text);

// Nom acceptable pour une cote nommée : lettre au début, puis lettres, chiffres ou _ ; ni unité (mm, cm, m, deg) ni « x ».
bool isValidVariableName(const QString& name, QString* why = nullptr);

struct NamedExpression {
    QString name;
    QString expression;
};
// Calcule toutes les cotes nommées (chacune peut citer les autres, dans n'importe quel ordre). Faux avec la raison
// (nom invalide ou en double, cote inconnue, boucle « a = b, b = a », calcul impossible) dans *error.
bool resolveVariables(const QList<NamedExpression>& list, Variables& out, QString* error = nullptr);

// Vrai si le texte est un calcul (opération, parenthèse ou unité) plutôt qu'un simple nombre.
bool looksLikeExpression(const QString& text);

} // namespace cao::core
