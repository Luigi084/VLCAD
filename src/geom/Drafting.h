#pragma once
// Mise en plan cotée (bêta 0.6) : cotes d'encombrement, repères de perçage (« 4 × M6 »), cotes de position des
// trous, axes des trous, et filetages en représentation normalisée ISO 6410 (au lieu des hélices modélisées).
//
// Le plan est la projection des pièces (projectParts) ; les annotations sont ajoutées par-dessus, vue par vue,
// grâce à la place de chaque vue (ViewPlacement). Calques : COTES (cotes, repères, textes), AXES (traits d'axe),
// FILETAGE (traits fins des filets), CACHE (filets cachés), CONTOUR (fin de filetage vue).
//
// Règles retenues (ISO 128, 129-1, 6410-1) :
//  - une cote n'est portée qu'une fois, et seulement du côté d'une vue où il n'y a pas d'autre vue : en 3 ou 6 vues,
//    largeur au-dessus de la plus haute vue de la colonne de la face, hauteur à droite de la vue la plus à droite de
//    la rangée de la face, profondeur à gauche de la vue de dessus ; une vue seule ou chaque pièce côte à côte reçoit
//    largeur (dessous, sinon dessus) et hauteur (à gauche, sinon à droite si une pièce voisine occupe la gauche) ;
//  - un trou est repéré dans la première vue où il apparaît en cercle, de préférence du côté de son entrée ; les trous
//    identiques d'une vue sont regroupés (« 4 × M6 ») sur un seul repère ; leurs centres sont cotés depuis le bord
//    gauche et le bord bas de la vue (cotation en parallèle), du côté libre de la vue (sinon pas de cotes de position) ;
//  - filetage vu de bout : cercle du sommet (trait fort, c'est l'arête dessinée) et trois quarts de cercle fin au fond
//    (d3 pour une vis, D pour un taraudage) ; vu de côté : traits fins au fond du filet sur la longueur filetée et trait
//    fort de fin de filetage ; un taraudage vu de côté est caché (traits interrompus).
#include <string>
#include <vector>
#include <TopoDS_Shape.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include "Dxf.h"
#include "Entity2D.h"
#include "Projection.h"
#include "Thread.h"

namespace cao::geom {

struct Feature;

// Trou à repérer.
struct DraftHole {
    gp_Pnt start;               // centre de l'entrée, sur l'axe
    gp_Dir dir;                 // sens de perçage (vers la matière)
    double diameter = 0;        // Ø de la paroi
    double depth = 0;           // longueur de la partie cylindrique
    bool through = false;
    std::string label;          // « M6 », « M8 × 1, prof. 9 », « Ø6.6 », « Ø6.6, lamage Ø11 × 6 »…
    gp_Pnt axisFrom;            // trait d'axe vu de côté : tous les cylindres du même axe (lamage, fraisure compris)
    double axisLength = 0;
};

// Filetage ou taraudage à représenter (ISO 6410).
struct DraftThread {
    gp_Pnt start;               // centre de l'entrée du filet, sur l'axe
    gp_Dir dir;                 // sens d'avance du filet
    ThreadSpec spec;            // diamètre, pas, longueur, intérieur
    double length = 0;          // longueur filetée dessinée (sans le pas de dépassement d'un trou débouchant)
    std::string label;          // repère d'un filetage extérieur (« M8 ») ; vide : pas de repère
};

struct DraftPart {
    std::vector<DraftHole> holes;
    std::vector<DraftThread> threads;
};

struct DraftOptions {
    bool overall = true;        // cotes d'encombrement
    bool holes = true;          // repères de perçage et axes
    bool positions = true;      // cotes de position des centres des trous
    bool threads = true;        // représentation des filets
    bool hiddenLines = true;    // filets cachés (taraudages vus de côté)
    bool decimalComma = false;  // « 6,6 » au lieu de « 6.6 »
    double textHeight = 3.5;    // ISO 3098 : 3,5 mm
    double paperScale = 1;      // mm du modèle par mm du papier (plan à 1:2 -> 2) : tailles papier (textes, flèches, écarts)
};

// Trous (faces cylindriques concaves de la forme) et filets (historique) d'une pièce. Les désignations viennent de
// l'historique (perçages normalisés, filetages) ; un trou retrouvé sur un axe de l'historique en prend le libellé,
// et un trou de même Ø et même profondeur qu'un perçage de l'historique aussi (copies d'une répétition).
DraftPart draftInfo(const TopoDS_Shape& shape, const std::vector<Feature>& history, bool decimalComma = false);

// Forme à dessiner : l'historique rejoué sans les filets modélisés (fonctions Filetage ignorées, perçages taraudés
// non modélisés), pour les dessiner selon ISO 6410. Faux si l'historique n'en a pas ou si le recalcul échoue.
bool drawingShape(const std::vector<Feature>& history, TopoDS_Shape& out);

// Cotes, repères, axes et filets ajoutés au plan. views : places renvoyées par projectParts ; parts : une entrée
// par pièce de la liste projetée (même indices que ViewPlacement::part).
void annotateDrawing(const std::vector<ViewPlacement>& views, ProjLayout layout, const std::vector<DraftPart>& parts,
                     const DraftOptions& opt, Drawing& lines, std::vector<DxfText>& texts);

// Cotes manuelles (bêta 0.11), mêmes règles de dessin (ISO 129) ; u : unités du dessin par mm papier.
// Cote linéaire mesurée selon la direction unitaire d (horizontale (1, 0), verticale (0, 1) ou alignée) entre p1 et
// p2 ; ligne de cote passant par « at ». Texte au milieu, au-dessus (à gauche d'une ligne verticale).
// Écarts superposés à droite du texte (bêta 0.12, ISO 14405-1) : « +0,1 » au-dessus, « -0,05 » au-dessous, en petit.
struct DimTolText {
    std::string upper, lower;
};
void drawLinearDim(Drawing& lines, std::vector<DxfText>& texts, double u, double textHeight, Vec2 p1, Vec2 p2, Vec2 d,
                   Vec2 at, const std::string& label, const DimTolText& tol = {});
// Cote de diamètre (ligne qui traverse le cercle, flèches sur le cercle) ou de rayon (du centre au cercle), prolongée
// jusqu'au texte posé en « at », avec épaulement.
void drawCircleDim(Drawing& lines, std::vector<DxfText>& texts, double u, double textHeight, Vec2 c, double r, Vec2 at,
                   const std::string& label, bool diameter, const DimTolText& tol = {});
// Cote d'angle (bêta 0.12) : des quatre secteurs formés par les droites apex-p1 et apex-p2, celui qui contient « at »
// (angle ou supplément, comme dans les logiciels de CAO) ; arc de cote passant par « at », lignes d'attache au besoin,
// texte horizontal à l'extérieur du milieu de l'arc.
void drawAngleDim(Drawing& lines, std::vector<DxfText>& texts, double u, double textHeight, Vec2 apex, Vec2 p1, Vec2 p2,
                  Vec2 at, const std::string& label, const DimTolText& tol = {});
// Angle (degrés, 0 à 180) entre les demi-droites apex -> p1 et apex -> p2.
double angleBetween(Vec2 apex, Vec2 p1, Vec2 p2);
// Angle (degrés) du secteur choisi par « at » parmi les quatre formés par les droites apex-p1 et apex-p2 ; s1 et s2
// reçoivent +1 ou -1 selon que le côté retenu est la demi-droite vers p1 (p2) ou son prolongement au-delà du sommet.
double angleSectorAt(Vec2 apex, Vec2 p1, Vec2 p2, Vec2 at, int* s1 = nullptr, int* s2 = nullptr);
// Ligne de repère (chanfrein, bulle, note) : de « target » (flèche, ou point si dot) à « at », épaulement vers le texte ;
// texte posé au-dessus de l'épaulement (vide : rien).
void drawLeaderText(Drawing& lines, std::vector<DxfText>& texts, double u, double textHeight, Vec2 target, Vec2 at,
                    const std::string& label, bool dot);

// Texte d'une cote : 2 décimales au plus, zéros inutiles retirés (« 60 », « 6.6 », « 12.25 »).
std::string dimText(double v, bool decimalComma);

constexpr const char* kDimLayer = "COTES";
constexpr const char* kCenterLayer = "AXES";
constexpr const char* kThreadLayer = "FILETAGE";

} // namespace cao::geom
