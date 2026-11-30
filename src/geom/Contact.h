#pragma once
#include <limits>
#include <vector>
#include <TopoDS_Shape.hxx>
#include <gp_Dir.hxx>

namespace cao::geom {

// Déplacement d'une pièce le long d'une direction jusqu'au premier contact avec d'autres pièces (assemblage).
//
// Calcul sur les maillages (triangles) des pièces : rayons tirés depuis les sommets et milieux d'arêtes de la
// pièce mobile vers les triangles des obstacles, et inversement. Exact pour des faces planes ; sur une face
// courbe, l'écart est celui du maillage (flèche d'environ 0,05 % de la taille de la pièce, au plus 0,05 mm).
// Fonctionne aussi pour les STL / OBJ / 3MF (déjà maillés). Les pièces déjà imbriquées au départ ne sont pas
// détectées comme telles (le résultat n'a alors pas de sens).
struct ContactResult {
    bool hit = false;                                         // un obstacle est rencontré
    double distance = std::numeric_limits<double>::infinity(); // course possible avant contact (mm, >= 0)
    int obstacle = -1;                                        // indice dans la liste des obstacles
    int triangles = 0;                                        // triangles examinés (diagnostic)
};

ContactResult contactAlong(const TopoDS_Shape& moving, const std::vector<TopoDS_Shape>& obstacles, const gp_Dir& dir);

} // namespace cao::geom
