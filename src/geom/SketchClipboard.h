#pragma once
#include <vector>
#include "Entity2D.h"

namespace cao::geom {

// Presse-papiers de l'esquisse (Ctrl+C / Ctrl+V).

// Copie des entités d'indices « selection » avec les contraintes qui ne portent QUE sur elles
// (une relation vers une entité non copiée n'aurait plus de sens).
Drawing copyEntities(const Drawing& d, const std::vector<int>& selection);

// Ajoute le contenu du presse-papiers à « target », décalé de (dx, dy) : nouveaux identifiants (pas de collision avec
// l'esquisse), contraintes reportées sur les copies. Renvoie les indices des entités ajoutées.
std::vector<int> pasteEntities(Drawing& target, const Drawing& clip, double dx, double dy);

// Décalage d'un collage (pièces ou esquisse) : la largeur de l'objet plus un écart de 10 % (au moins 5 mm), pour que
// la copie arrive à côté de l'original sans le chevaucher ; n-ième collage : n fois ce pas.
double pasteStep(double width);

} // namespace cao::geom
