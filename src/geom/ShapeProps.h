#pragma once
#include <TopoDS_Shape.hxx>

namespace cao::geom {

// Proprietes geometriques en unites du modele (mm).
struct ShapeProps {
    bool hasBox = false;
    double xmin = 0, ymin = 0, zmin = 0, xmax = 0, ymax = 0, zmax = 0;
    int solidCount = 0;
    bool hasVolume = false;
    double volume = 0;            // mm3, uniquement pour les solides
    double cx = 0, cy = 0, cz = 0; // centre de gravite
    bool hasArea = false;
    double area = 0;              // mm2
};

ShapeProps computeProps(const TopoDS_Shape& shape);

} // namespace cao::geom
