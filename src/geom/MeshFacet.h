#pragma once
#include <vector>
#include <TopoDS_Shape.hxx>
#include "ShapeIO.h"

namespace cao::geom {

// Maillages importés -> vraies faces planes, une par triangle, reliées par leurs arêtes : seule façon de les mettre
// dans un STEP que tous les logiciels ouvrent. tolerance (mm) : réduit d'abord le nombre de triangles en s'écartant au
// plus d'environ cette distance (0 : tous gardés). Les bords libres ne bougent pas, pour ne pas ouvrir de fentes entre
// pièces voisines. Maillage entièrement fermé : solides ; sinon surfaces.
// Remplace les pièces en maillage de parts ; exemplaires d'une même géométrie toujours partagés.
void facetMeshes(std::vector<NamedShape>& parts, double tolerance);

// Triangles des maillages importés (géométries partagées comptées une fois), après réduction à chaque tolérance.
std::vector<size_t> facetCounts(const std::vector<NamedShape>& parts, const std::vector<double>& tolerances);

// Tolérance choisie d'office : 0 jusqu'à 20 000 triangles, sinon entre 1/4000e et 1/500e de l'encombrement de
// l'ensemble, la plus fine qui ne dépasse pas 80 000 triangles.
double facetTolerance(const std::vector<NamedShape>& parts);
constexpr size_t kFacetLimit = 20000;

} // namespace cao::geom
