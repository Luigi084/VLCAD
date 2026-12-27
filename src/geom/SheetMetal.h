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
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <gp_Dir.hxx>
#include <gp_Trsf.hxx>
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
    double radius = -1;      // bêta 0.13 : rayon intérieur propre à ce pli (négatif : celui de la tôle) — 0 : ourlet
                             // écrasé avec un angle de 180°
    // bêta 0.14 : rabat sur une partie du côté, en retrait de « offsetStart » mm de son début et de « offsetEnd » mm de
    // sa fin (sens de la ligne d'esquisse) ; un retrait appelle un dégagement de pliage (SheetMetalSpec::bendRelief).
    double offsetStart = 0, offsetEnd = 0;
    // bêta 0.15 : rabats sur le rabat, pliés l'un après l'autre au bout de la paroi précédente (retour en U ou en C,
    // marche en Z…). « down » de chacun : vers la face « haut » de la tôle portée par la paroi précédente (false : même
    // côté que le premier pli vers le haut, profil en U / C) ou vers l'autre face (true, profil en Z).
    struct Next {
        double angle = 90, length = 10;
        double radius = -1;   // négatif : rayon de la tôle
        bool down = false;
    };
    std::vector<Next> next;
};

// Dégagements (bêta 0.14), retirés de la plaque : identiques dans la tôle pliée et dans le développé.
//  - de pliage, au bout d'un rabat en retrait : entaille de largeur w (côté du retrait) et de profondeur d dans la
//    plaque à partir du bord, rectangulaire ou à fond rond (oblong) ; sans dégagement, le pli déchirerait la tôle ;
//  - d'angle, au sommet de la plaque où deux rabats se rejoignent : trou rond (Ø) ou carré (côté) centré sur le
//    sommet ; les deux rabats commencent au bord du dégagement.
enum class BendRelief { None = 0, Rectangular = 1, Obround = 2 };
enum class CornerRelief { None = 0, Round = 1, Square = 2 };
// Bêta 0.16 : longueur d'un rabat mesurée depuis la fin du pli (droite seule), ou jusqu'à l'arête vive extérieure ou
// intérieure (point d'intersection des faces prolongées, « virtual sharp »). Pour un pli de plus de 90°, l'arête vive
// partirait à l'infini : la longueur est alors mesurée jusqu'à la tangente au pli parallèle à la paroi précédente
// (R + t extérieure, R intérieure).
enum class FlangeLength { Tangent = 0, OuterSharp = 1, InnerSharp = 2 };

struct SheetMetalSpec {
    double thickness = 2;    // t (mm)
    double radius = 2;       // rayon intérieur de pliage R (mm)
    double kFactor = -1;     // K ; négatif : automatique (DIN 6935)
    bool reverse = false;    // épaisseur vers -normale
    std::vector<SheetFlange> flanges;
    // bêta 0.14
    BendRelief bendRelief = BendRelief::Rectangular;
    double reliefWidth = 0;  // largeur d'un dégagement de pliage (0 : automatique, l'épaisseur t)
    double reliefDepth = 0;  // profondeur (0 : automatique, R + t)
    CornerRelief cornerRelief = CornerRelief::None;
    double cornerSize = 0;   // Ø du trou ou côté du carré d'angle (0 : automatique, 2 (R + t))
    // bêta 0.16
    FlangeLength lengthRef = FlangeLength::Tangent;
    // Facteur K selon le matériau : trois valeurs selon le rapport R / t du pli (R ≤ t, t < R ≤ 3 t, R > 3 t), prises dans
    // la table du matériau « kMaterial » au moment du réglage (la pièce se reconstruit pareil partout).
    bool kByMaterial = false;
    double kTable[3] = {0.38, 0.43, 0.50};
    std::string kMaterial;
};

// Table des facteurs K par matériau (bêta 0.16) : une ligne par famille de la bibliothèque (« Aciers », « Aluminiums »…)
// ou par matériau précis (« Inox 304 »), trois valeurs selon R / t. Valeurs par défaut : celles, courantes, du pliage
// en l'air (tableau des guides de tôlerie : matériaux tendres, mi-durs, durs), à ajuster à la presse de l'atelier.
struct KFactorRow {
    std::string name;
    double k[3] = {0.38, 0.43, 0.50};
};
std::vector<KFactorRow> defaultKTable();
// Ligne de la table pour un matériau : son nom exact, sinon sa famille dans la bibliothèque ; -1 si aucune.
int matchKRow(const std::vector<KFactorRow>& table, const std::string& material);

// Recul d'un pli (mm) : ce qu'il faut ôter d'une longueur mesurée selon « ref » pour avoir la longueur droite.
double flangeSetback(FlangeLength ref, double angleDeg, double radius, double thickness);
// K d'un pli de rayon « radius » selon les réglages de la tôle (imposé, table du matériau ou DIN 6935).
double sheetKAt(const SheetMetalSpec& s, double radius);

// Dimensions effectives des dégagements (automatiques comprises).
double reliefWidthOf(const SheetMetalSpec& s);
double reliefDepthOf(const SheetMetalSpec& s);
double cornerSizeOf(const SheetMetalSpec& s);
// La tôle utilise-t-elle des réglages de la bêta 0.14 (rabat en retrait, dégagement d'angle, dimensions imposées) ?
bool usesSheetBeta14(const SheetMetalSpec& s);
// … de la bêta 0.15 (rabats sur un rabat) ?
bool usesSheetBeta15(const SheetMetalSpec& s);
// … de la bêta 0.16 (longueur à l'arête vive, facteur K selon le matériau) ?
bool usesSheetBeta16(const SheetMetalSpec& s);
// Plis d'un rabat dans l'ordre : le rabat lui-même puis ses rabats suivants (chacun vu comme un rabat : angle, longueur,
// rayon, sens).
std::vector<SheetFlange> flangeChain(const SheetFlange& f);

// Facteur K utilisé : celui de la spécification, sinon DIN 6935.
double sheetK(const SheetMetalSpec& s);
double dinKFactor(double radius, double thickness);
// Longueur développée d'un pli (mm).
double bendAllowance(double angleDeg, double radius, double thickness, double k);
// Rayon intérieur d'un pli : le sien, sinon celui de la tôle ; facteur K du pli (automatique : selon son rayon).
double flangeRadius(const SheetMetalSpec& s, const SheetFlange& f);
double flangeK(const SheetMetalSpec& s, const SheetFlange& f);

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
// distincts, retraits qui laissent une longueur de rabat, dégagements positifs.
IoResult validateSheet(const Drawing& sketch, const SheetMetalSpec& s);

// Solide de la tôle, dans le repère de l'esquisse.
IoResult sheetMetalSolid(const Drawing& sketch, const SheetMetalSpec& s, TopoDS_Shape& out);

// Partie pliée d'un côté (bêta 0.14) : du début a au bout b du rabat, retraits et dégagements d'angle déduits.
struct FlangeSpan {
    Vec2 a, b;
    double from = 0, to = 0;      // positions de a et b le long du côté (depuis son début)
    double cornerStart = 0, cornerEnd = 0;   // part due à un dégagement d'angle (0 : aucun à ce bout)
};
FlangeSpan flangeSpan(const std::vector<SheetEdge>& edges, const SheetMetalSpec& s, int flange);
// Plaque (face plane, repère de l'esquisse) privée de ses dégagements. Échec si un dégagement la coupe en deux.
IoResult relievedPlate(const Drawing& sketch, const SheetMetalSpec& s, TopoDS_Face& out);

// Zones planes de la tôle (bêta 0.13) : la plaque (flange = -1) et la paroi droite de chaque rabat. « unfold » envoie
// un point du repère de l'esquisse (tôle pliée) sur le développé (x, y ; z = position dans l'épaisseur) ; « normal »
// est la direction de l'épaisseur de la zone, tôle pliée. inZone : le point du développé est dans la zone (paroi
// droite seulement pour un rabat, la zone pliée n'en fait pas partie ; plaque : hors des dégagements). Rabat en
// retrait (bêta 0.14) : a est le début de la partie pliée, length sa longueur.
struct SheetZone {
    int flange = -1;
    gp_Trsf unfold;
    gp_Dir normal;
    double surface = 0;      // cote (axe normal) de la face supérieure de la zone, pour choisir la plus proche
    Vec2 a, e, o;            // rabat : origine du côté, direction du côté, direction extérieure (développé)
    double length = 0, from = 0, to = 0;   // rabat : longueur du côté, paroi entre from et to le long de o
    TopoDS_Face plate;       // plaque : sa face (dégagements retirés, bêta 0.14)
};
std::vector<SheetZone> sheetZones(const Drawing& sketch, const SheetMetalSpec& s);
bool inZone(const Drawing& sketch, const SheetZone& z, Vec2 flat);

// Développé : contour à plat (calque 0 : plaque et rabats dépliés, trous compris), lignes de pliage au milieu de
// chaque zone pliée (calque PLIAGE) avec leur texte (« HAUT 90° R2 »). « cuts » : contours fermés à enlever, en
// coordonnées du développé (perçages et enlèvements faits après la tôle, voir partFlatPattern).
struct FlatPattern {
    Drawing drawing;
    std::vector<DxfText> texts;
    Bounds2D bounds;
    int bends = 0;
    bool overlap = false;    // des rabats dépliés se chevauchent (coin rentrant, angle aigu…)
    int pieces = 1;          // morceaux séparés du développé (plus de 1 : une découpe coupe la tôle en deux)
};
inline constexpr const char* kBendLayer = "PLIAGE";
IoResult flatPattern(const Drawing& sketch, const SheetMetalSpec& s, FlatPattern& out, bool decimalComma = false,
                     const Drawing* cuts = nullptr);

} // namespace cao::geom
