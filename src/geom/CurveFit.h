#pragma once
#include <vector>
#include "Entity2D.h"

namespace cao::geom {

// Reconstruit des entités exactes à partir d'une suite de points (ex. arêtes discrétisées d'un maillage) :
// segments alignés -> LINE, points sur un même cercle -> ARC ou CIRCLE, le reste -> polyligne.
// tight   : écart admis pour les points intérieurs (ils sont sur la vraie courbe), mm.
// loose   : écart admis aux extrémités (points de coupure visible / caché, sur une corde du maillage), mm.
std::vector<Entity2D> fitPolyline(const std::vector<Vec2>& points, bool closed, double tight, double loose,
                                  const std::string& layer);

// Assemble des segments en vrac (bout à bout, tolérance tol) en suites de points ordonnées.
struct PointChain {
    std::vector<Vec2> points;
    bool closed = false;
};
std::vector<PointChain> chainSegments(const std::vector<std::pair<Vec2, Vec2>>& segments, double tol);

} // namespace cao::geom
