#pragma once
#include <optional>
#include <string>
#include <vector>
#include "Entity2D.h"
#include "IoResult.h"

namespace cao::geom {

// Contraintes d'esquisse : identifiants, solveur et outils de pose.
//
// Solveur : les paramètres des lignes (a, b), cercles (centre, rayon) et arcs (centre, rayon, angles) sont
// les inconnues ; chaque contrainte donne une ou deux équations. Résolution de Gauss-Newton « au plus près »
// (pas de norme minimale, amorti) : la géométrie bouge le moins possible pour satisfaire les contraintes.
// Les extrémités confondues dans le dessin restent confondues (coïncidences implicites), comme le reste
// de l'esquisse le fait déjà quand on modifie une cote. Les polylignes ne bougent pas.

// Donne un identifiant unique aux entités qui n'en ont pas (ou en double), puis retire les contraintes qui
// désignent des entités disparues ou d'un type inadapté.
void ensureIds(Drawing& d);
const Entity2D* entityById(const Drawing& d, unsigned id);
int indexOfId(const Drawing& d, unsigned id);

// Point d'une entité : 0 départ, 1 arrivée, 2 centre. Vide si le point n'existe pas pour ce type.
std::optional<Vec2> entityPoint(const Entity2D& e, int which);

struct SolveResult {
    bool ok = false;
    int unknowns = 0;
    int equations = 0;
    int dof = 0;              // degrés de liberté restants (0 = esquisse entièrement contrainte)
    int redundant = 0;        // équations redondantes (contraintes en double, compatibles)
    double residual = 0;      // écart restant (mm)
    std::string message;
    std::vector<size_t> conflicting;   // contraintes en conflit (indices dans d.constraints)
};

// Résout l'esquisse en place. extra : contraintes temporaires (ex. garder fixe ce que l'utilisateur vient de
// modifier). En cas d'échec, d n'est pas modifié et conflicting désigne les contraintes incompatibles.
SolveResult solveSketch(Drawing& d, const std::vector<SketchConstraint>& extra = {});

// Valeur actuelle mesurée d'une cote (longueur, rayon, angle…), pour la proposer à la création.
std::optional<double> measuredValue(const Drawing& d, const SketchConstraint& c);

// Pose une contrainte sur les entités sélectionnées (indices) : vérifie les types, choisit les points les plus
// proches pour une coïncidence ou un milieu, prend la valeur actuelle pour une cote (value = NaN) ou la valeur
// donnée, ajoute la contrainte puis résout. Si la résolution échoue, d n'est pas modifié.
IoResult addConstraint(Drawing& d, ConstraintType type, const std::vector<size_t>& selection,
                       double value, SolveResult* solve = nullptr);

// Supprime les contraintes qui portent sur au moins une des entités (indices). Renvoie le nombre supprimé.
size_t removeConstraintsOf(Drawing& d, const std::vector<size_t>& selection);

// Libellé court (« Horizontale », « Ø 10.00 »…) et symbole d'affichage (« H », « ∥ »…).
std::string constraintName(ConstraintType t);
std::string constraintSymbol(const SketchConstraint& c);
bool isDimension(ConstraintType t);

// Après une modification directe d'une entité (dialogue « Modifier »), la cote pilotante correspondante prend
// la nouvelle valeur au lieu de s'y opposer.
void syncDimensionsOf(Drawing& d, unsigned id);
// Après une opération qui raccourcit ou allonge des entités (congé, chanfrein…) : les cotes qui étaient
// satisfaites avant et dont la mesure a changé prennent la nouvelle valeur.
void syncChangedDimensions(const Drawing& before, Drawing& after);

} // namespace cao::geom
