#pragma once
#include <array>
#include <vector>
#include <TopoDS_Shape.hxx>
#include <gp_Pnt.hxx>
#include "IoResult.h"

namespace cao::geom {

// Carte de courbure (alpha 0.36) : maillage d'affichage des faces et, en chaque nœud, la plus forte courbure
// principale |k| (1/mm, soit 1 / plus petit rayon local). Plan : 0. Les nœuds ne sont pas partagés entre faces
// (arêtes vives conservées) ; triangles orientés vers l'extérieur de la matière.
struct CurvatureMesh {
    std::vector<gp_Pnt> nodes;
    std::vector<std::array<int, 3>> triangles;   // indices dans nodes (à partir de 0)
    std::vector<double> curvature;               // par nœud ; négatif : inconnue (face maillée, STL)
    int meshFaces = 0;                           // faces sans surface exacte (maillage importé)
};

// Maille la forme si besoin (précision de la vue 3D) puis évalue la courbure en chaque nœud.
IoResult curvatureMesh(const TopoDS_Shape& shape, CurvatureMesh& out);

// Échelle de couleur : 0 pour R ≥ 1000 mm (et plan), 3 pour R ≤ 1 mm, logarithmique entre les deux
// (1 : R 100 mm, 2 : R 10 mm).
double curvatureScale(double curvature);
constexpr double kCurvatureScaleMax = 3.0;

} // namespace cao::geom
