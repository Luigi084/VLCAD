#pragma once
// Tôlerie (bêta 0.12) : pièce de tôle d'épaisseur constante faite d'une plaque (profil fermé d'une esquisse, trous
// compris) et de rabats pliés sur des côtés droits du contour extérieur.
//
// Conventions :
//  - la plaque est le profil de l'esquisse, d'épaisseur t vers +normale de l'esquisse (vers -normale si reverse) ;
//  - un rabat part d'un côté droit du contour extérieur : le pli commence au bord de la plaque (la plaque garde les
//    dimensions de l'esquisse), rayon intérieur R, angle de pliage A (90° : rabat d'équerre ; 180° : ourlet) vers
//    le haut (+normale de l'esquisse) ou vers le bas ; « length » est la longueur droite du rabat après le pli ;
//  - développé : longueur à plat d'un pli BA = A · (R + K · t) (A en radians), K = facteur de position de la fibre
//    neutre ; automatique, il suit la DIN 6935 : K = k / 2 avec k = 0,65 + 0,5 · log10(R / t) (k ≤ 1, K = 0,5 au-delà
//    de R / t = 5 ; k = 0,65 en dessous de R / t = 1 pour rester dans le domaine usuel des tables).
// Toute la géométrie est dans le repère de l'esquisse (plan XY, normale Z) ; Feature la place sur son repère.
#include <string>
#include <vector>
#include <TopoDS_Shape.hxx>
#include "Dxf.h"
#include "Entity2D.h"
#include "IoResult.h"

namespace cao::geom {

struct SheetFlange {
    unsigned edgeId = 0;     // identifiant de la ligne d'esquisse (Entity2D::id) ; 0 : désignée par edgeIndex
    int edgeIndex = -1;      // rang de la ligne dans l'esquisse (secours, et esquisses sans identifiants)
    double angle = 90;       // angle de pliage (degrés, 1 à 180)
    double length = 20;      // longueur droite après le pli (mm, 0 : pli seul)
    bool down = false;       // vers -normale de l'esquisse
};

struct SheetMetalSpec {
    double thickness = 2;    // t (mm)
    double radius = 2;       // rayon intérieur de pliage R (mm)
    double kFactor = -1;     // K ; négatif : automatique (DIN 6935)
    bool reverse = false;    // épaisseur vers -normale
    std::vector<SheetFlange> flanges;
};

// Facteur K utilisé : celui de la spécification, sinon DIN 6935.
double sheetK(const SheetMetalSpec& s);
double dinKFactor(double radius, double thickness);
// Longueur développée d'un pli (mm).
double bendAllowance(double angleDeg, double radius, double thickness, double k);

// Côté droit du contour extérieur de la plaque, orienté, avec sa normale extérieure (unitaire).
struct SheetEdge {
    int index = -1;          // rang de la ligne dans l'esquisse
    unsigned id = 0;
    Vec2 a, b, out;
    double length = 0;
};
// Côtés droits (lignes d'esquisse) du contour extérieur, dans l'ordre de l'esquisse. Échec si l'esquisse n'a pas
// exactement un contour extérieur fermé.
IoResult sheetEdges(const Drawing& sketch, std::vector<SheetEdge>& out);
// Côté désigné par un rabat (identifiant, sinon rang), -1 s'il n'existe plus.
int findSheetEdge(const std::vector<SheetEdge>& edges, const SheetFlange& f);

// Vérifie la spécification : épaisseur, rayon, facteur K, angles et longueurs, rabats sur des côtés existants et
// distincts.
IoResult validateSheet(const Drawing& sketch, const SheetMetalSpec& s);

// Solide de la tôle, dans le repère de l'esquisse.
IoResult sheetMetalSolid(const Drawing& sketch, const SheetMetalSpec& s, TopoDS_Shape& out);

// Développé : contour à plat (calque 0 : plaque et rabats dépliés, trous compris), lignes de pliage au milieu de
// chaque zone pliée (calque PLIAGE) avec leur texte (« HAUT 90° R2 »).
struct FlatPattern {
    Drawing drawing;
    std::vector<DxfText> texts;
    Bounds2D bounds;
    int bends = 0;
    bool overlap = false;    // des rabats dépliés se chevauchent (coin rentrant, angle aigu…)
};
inline constexpr const char* kBendLayer = "PLIAGE";
IoResult flatPattern(const Drawing& sketch, const SheetMetalSpec& s, FlatPattern& out, bool decimalComma = false);

} // namespace cao::geom
