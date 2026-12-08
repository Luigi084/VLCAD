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
    unsigned id = 0;                    // identifiant stable dans l'esquisse (contraintes) ; 0 = pas encore attribué
};

// Contrainte d'esquisse (géométrique ou cote pilotante). Les entités sont désignées par leur identifiant
// (Entity2D::id), les points par « which » : 0 = départ (ligne a, début d'arc), 1 = arrivée (ligne b, fin d'arc),
// 2 = centre (cercle, arc).
enum class ConstraintType {
    Coincident,     // point (e1, p1) = point (e2, p2)
    Horizontal,     // ligne e1
    Vertical,       // ligne e1
    Parallel,       // lignes e1, e2
    Perpendicular,  // lignes e1, e2
    Equal,          // lignes e1, e2 (longueurs) ou cercles / arcs (rayons)
    Tangent,        // ligne + cercle / arc, ou cercle / arc + cercle / arc
    Concentric,     // cercles / arcs e1, e2
    Fixed,          // entité e1 entière (p1 = -1) ou son point p1
    Midpoint,       // point (e2, p2) au milieu de la ligne e1
    PointOnEntity,  // point (e2, p2) sur la ligne / le cercle / l'arc e1 (prolongements compris)
    Length,         // cote : longueur de la ligne e1 = value
    Radius,         // cote : rayon du cercle / de l'arc e1 = value
    Diameter,       // cote : diamètre du cercle / de l'arc e1 = value
    Angle,          // cote : angle (degrés) de la ligne e1 vers la ligne e2 = value
    Distance,       // cote : distance point (e1, p1) - point (e2, p2) = value
    PointLineDistance, // cote : distance du point (e2, p2) à la ligne e1 = value
    Symmetric          // points (e1, p1) et (e2, p2) symétriques par rapport à la ligne e3 (alpha 0.36)
};

struct SketchConstraint {
    ConstraintType type = ConstraintType::Horizontal;
    unsigned e1 = 0, e2 = 0;
    int p1 = -1, p2 = -1;
    double value = 0;
    std::string expr;   // cote liée à une cote nommée (alpha 0.35), ex. "épaisseur * 2" ; vide sinon
    unsigned e3 = 0;    // Symmetric : ligne d'axe (alpha 0.36) ; 0 sinon
};

// Géométrie de construction (calque « AXE », lu et écrit tel quel en DXF) : dessinée en trait mixte, sert d'axe
// (symétrie, révolution) ou de repère, n'entre ni dans les profils ni dans les chemins de balayage.
constexpr const char* kAxisLayer = "AXE";
inline bool isConstruction(const Entity2D& e) { return e.layer == kAxisLayer; }

// Repère 3D d'une esquisse : origine, normale (sens d'extrusion positif) et axe X local. Y local = normale ^ X.
struct Frame3 {
    double ox = 0, oy = 0, oz = 0;
    double nx = 0, ny = 0, nz = 1;
    double xx = 1, xy = 0, xz = 0;
};

Frame3 frameOf(SketchPlane plane);

struct Drawing {
    std::vector<Entity2D> entities;
    std::vector<SketchConstraint> constraints;   // esquisse seulement (vide pour un DXF, une mise en plan)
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
