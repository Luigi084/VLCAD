#pragma once
#include <vector>

#include <QString>

#include "core/Expression.h"
#include "geom/Feature.h"

namespace cao::project {

// Cotes nommées (alpha 0.35) : « épaisseur = 10 », puis « distance de l'extrusion = épaisseur * 2 ». Les expressions
// sont gardées dans le document (geom::NamedValue, Feature::exprs, SketchConstraint::expr) ; ce module les calcule
// (core::Expression) et écrit les valeurs dans les fonctions avant le recalcul de la géométrie.

// Calcule toutes les cotes nommées (value mise à jour) et rend la table nom -> valeur. Faux avec la raison.
bool recomputeVariables(std::vector<geom::NamedValue>& vars, core::Variables& table, QString* error = nullptr);

// Écrit dans l'historique les valeurs des paramètres et des cotes d'esquisse liés à des cotes nommées, puis résout
// les esquisses concernées. changed : vrai si une valeur a changé. Faux avec la raison, préfixée du nom de la
// fonction (« « Extrusion 2 » : cote nommée « jeu » inconnue »).
bool applyExpressions(std::vector<geom::Feature>& history, const core::Variables& table, bool* changed = nullptr,
                      QString* error = nullptr);

// Fonctions de l'historique qui citent la cote nommée « name » (minuscules ou non) : noms des fonctions.
QStringList featuresUsing(const std::vector<geom::Feature>& history, const QString& name);

} // namespace cao::project
