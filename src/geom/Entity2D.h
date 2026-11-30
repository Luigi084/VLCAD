#pragma once
#include <string>
#include <vector>

namespace cao::geom {

struct Vec2 {
    double x = 0, y = 0;
};

enum class EntityKind { Line, Circle, Arc, Polyline };

// Plans de base des esquisses. XY = dessus, XZ = face (extrusion vers -Y), YZ = droite (extrusion vers +X).
enum class SketchPlane { XY, XZ, YZ };

// Entité 2D unique, commune au dessin DXF, aux esquisses et aux mises en plan. Unité : mm.
struct Entity2D {
    EntityKind kind = EntityKind::Line;
    std::string layer = "0";
    Vec2 a, b;                          // Line : a -> b
    Vec2 center;                        // Circle, Arc
    double radius = 0;
    double startDeg = 0, endDeg = 360;  // Arc : sens anti-horaire de startDeg à endDeg
    std::vector<Vec2> points;           // Polyline
    std::vector<double> bulges;         // Polyline : bulge du segment partant du sommet i (même taille que points)
    bool closed = false;                // Polyline
};

// Repère 3D d'une esquisse : origine, normale (sens d'extrusion positif) et axe X local. Y local = normale ^ X.
struct Frame3 {
    double ox = 0, oy = 0, oz = 0;
    double nx = 0, ny = 0, nz = 1;
    double xx = 1, xy = 0, xz = 0;
};

Frame3 frameOf(SketchPlane plane);

struct Drawing {
    std::vector<Entity2D> entities;
};

struct Bounds2D {
    bool valid = false;
    double xmin = 0, ymin = 0, xmax = 0, ymax = 0;
};

double normalizeDeg(double deg);                 // ramène dans [0, 360)
Vec2 arcPoint(const Entity2D& arcOrCircle, double deg);
Bounds2D boundsOf(const Drawing& d);             // polylignes : sommets uniquement
void translate(Drawing& d, double dx, double dy);

} // namespace cao::geom
