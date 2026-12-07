#pragma once
#include <optional>

#include <QString>

namespace cao::core {

// Calcul saisi dans un champ de valeur : « 200 mm - 50 mm », « (120 - 2 × 4) / 2 », « 1,5 cm + 3 ».
// Opérations + − × ÷ (aussi * / x), parenthèses, décimales avec virgule ou point, espaces libres.
// lengthUnits : unités mm, cm, m (résultat en mm, nombre sans unité = mm) ; sinon seul « ° » est admis (angles).
// Rend la valeur, ou rien avec le problème en français dans *error.
std::optional<double> evaluateExpression(const QString& text, bool lengthUnits, QString* error = nullptr);

// Vrai si le texte est un calcul (opération, parenthèse ou unité) plutôt qu'un simple nombre.
bool looksLikeExpression(const QString& text);

} // namespace cao::core
