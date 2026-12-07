#pragma once
#include <optional>
#include <string>
#include <vector>
#include <gp_Pnt.hxx>
#include <TopoDS_Shape.hxx>

namespace cao::geom {

enum class MeasureKind {
    Info,          // texte seul (type d'entité…)
    Length,        // mm
    Distance,      // mm (distance minimale)
    Diameter,      // mm
    Radius,        // mm
    Angle,         // degrés
    Area,          // mm²
    Volume,        // mm³
    Coordinate,    // mm
    Curvature      // rayon de courbure, mm
};

struct MeasureItem {
    std::string label;
    double value = 0;
    MeasureKind kind = MeasureKind::Info;
    std::string text;   // pour MeasureKind::Info
};

// Cote à afficher dans la vue 3D pour illustrer la mesure principale.
struct MeasureAnnotation {
    enum class Type { None, Length, Diameter, Angle } type = Type::None;
    gp_Pnt p1, p2;       // Length : extrémités ; Diameter : centre et point du cercle ; Angle : points sur chaque côté
    gp_Pnt center;       // Angle : sommet ; Diameter : centre
    gp_Dir normal;       // Diameter : axe du cercle ; Angle : normale du plan de l'angle
    double value = 0;
};

struct MeasureResult {
    std::string title;                    // ex. « Arête circulaire », « Distance entre 2 éléments »
    std::vector<MeasureItem> items;
    MeasureAnnotation annotation;
    const MeasureItem* find(MeasureKind kind) const;
};

// Mesure d'un élément : sommet, arête (longueur, rayon, angle d'arc), face (aire, diamètre, courbure),
// solide (volume). pick : point cliqué, utilisé pour la courbure locale des surfaces quelconques.
MeasureResult measureOne(const TopoDS_Shape& s, const std::optional<gp_Pnt>& pick = std::nullopt);

// Mesure entre deux éléments : distance minimale (et composantes), angle entre droites / plans,
// entraxe entre deux cercles ou cylindres.
// Avec un maillage (STL, OBJ, 3MF, sans géométrie exacte) : distance entre les points cliqués pickA / pickB.
MeasureResult measureTwo(const TopoDS_Shape& a, const TopoDS_Shape& b, const std::optional<gp_Pnt>& pickA = std::nullopt,
                         const std::optional<gp_Pnt>& pickB = std::nullopt);

// Distance entre deux points choisis (sommets ou points cliqués sur les faces et arêtes) : distance en mm et en cm,
// écarts ΔX ΔY ΔZ, coordonnées des deux points ; cote dans la vue entre les deux points.
MeasureResult measurePoints(const gp_Pnt& a, const gp_Pnt& b, const std::string& kindA = "point", const std::string& kindB = "point");

// Mise en forme d'une valeur avec son unité (« 12.500 mm », « Ø 10.000 mm », « 90.000 ° »…).
std::string formatValue(const MeasureItem& item);

} // namespace cao::geom
