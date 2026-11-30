#pragma once
#include <TopoDS_Shape.hxx>

namespace cao::geom {

// Grandeurs d'une pièce utiles au chiffrage. Unités : mm, mm², mm³.
struct PartMetrics {
    bool valid = false;
    bool solid = false;            // au moins un solide (sinon : surface ou maillage)
    double volume = 0;
    double area = 0;
    double dx = 0, dy = 0, dz = 0;   // encombrement exact
    // Pièce de tôle (découpe laser / plasma) : face plane la plus grande, perpendiculaire à la plus petite dimension.
    bool flat = false;
    double thickness = 0;          // plus petite dimension
    double sheetW = 0, sheetH = 0; // deux autres dimensions (format de tôle nécessaire)
    double cutLength = 0;          // longueur de découpe : contour extérieur + trous
    int pierces = 0;               // amorçages : un par contour (extérieur + trous)
};

PartMetrics computeMetrics(const TopoDS_Shape& shape);

} // namespace cao::geom
