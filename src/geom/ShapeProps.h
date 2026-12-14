#pragma once
#include <GProp_GProps.hxx>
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

// Volume (ou aire) et centre de gravité précis (bêta 0.5). L'intégration rapide d'OpenCASCADE se trompe de plusieurs %
// sur les longues faces gauches (filet hélicoïdal : −3 % sur une tige M3 × 50) : dès qu'une face n'est ni plane, ni
// cylindrique, ni conique, ni sphérique, ni torique, ni de révolution ou d'extrusion (B-spline, Bézier, décalée…),
// l'intégration adaptative est employée (erreur relative 1e-4 au plus). Sinon : intégration rapide, juste pour elles.
void volumeProperties(const TopoDS_Shape& shape, GProp_GProps& out);
void surfaceProperties(const TopoDS_Shape& shape, GProp_GProps& out);
bool hasFreeformFaces(const TopoDS_Shape& shape);

} // namespace cao::geom
