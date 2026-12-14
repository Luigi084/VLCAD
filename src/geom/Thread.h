#pragma once
// Filetages et taraudages métriques ISO modélisés (bêta 0.5) : le filet est une vraie géométrie hélicoïdale, pas
// une représentation cosmétique.
//
// Profil : profil de base ISO 68-1 (angle 60°, H = 0,866 025 P), sans tolérance ni arrondi :
//  - taraudage : creux du filet entre D1 = D − 1,082 532 P (sommet plat de largeur P/4) et D (fond plat P/8) ;
//  - filetage : creux entre d (sommet plat P/8) et d3 = d − 1,226 869 P (ISO 724), fond plat à d3 au lieu du
//    fond arrondi de rayon P/6 (écart de matière inférieur à 0,4 % de P²).
// Une vis et un taraudage de même désignation se touchent donc sur les flancs, sans jeu ni interférence.
// Le filet s'arrête net à la longueur demandée (pas de filet incomplet de sortie).
#include <string>
#include <vector>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include "IoResult.h"

namespace cao::geom {

// Une désignation normalisée : diamètre nominal et pas.
struct ThreadSize {
    double d;        // diamètre nominal (mm)
    double pitch;    // pas (mm)
    bool coarse;     // pas gros
};

// Désignations proposées : choix 1 et 2 de l'ISO 262 (vis, boulons, écrous), pas gros et fins, de M1,6 à M30,
// plus les pas fins de l'ISO 261 M3 × 0,35, M4 × 0,5, M5 × 0,5 et M6 × 0,75.
const std::vector<ThreadSize>& threadSizes();
// Pas gros ISO 261 du diamètre d (0 si d n'est pas dans la table).
double coarsePitch(double d);
// Désignation : « M8 » (pas gros) ou « M8 × 1 » ; pas et diamètre non normalisés acceptés (« M7,5 × 0,8 »).
// decimalComma : virgule décimale (affichage français).
std::string threadDesignation(double d, double pitch, bool decimalComma = false);

struct ThreadSpec {
    double diameter = 6;     // diamètre nominal d = D (mm)
    double pitch = 1;        // pas (mm)
    double length = 12;      // longueur filetée depuis l'extrémité de départ (mm)
    bool internal = false;   // taraudage (dans un trou) ; sinon filetage (sur un arbre)
    bool leftHand = false;   // filet à gauche
};

// Diamètres du profil de base.
double threadMinorInternal(double d, double pitch);   // D1
double threadMinorExternal(double d, double pitch);   // d3
double threadPitchDiameter(double d, double pitch);   // d2 = D2 = d − 0,649 519 P

// Contrôle : pas de 0,2 à 6 mm et au plus d / 4, diamètre de 1 à 200 mm, longueur d'au moins un pas, au plus 1 000 pas.
IoResult validateThread(const ThreadSpec& spec);

// Outil d'enlèvement (le creux du filet), axe Z, extrémité de départ en z = 0 et matière en z < 0 :
// le filet commence un pas au-dessus de z = 0 (entrée complète) et finit en z = −length.
// Le volume enlevé à l'intérieur de la matière vient de l'outil seul : pour un taraudage, le trou doit déjà être
// percé (Ø ≥ D1) ; l'outil commence un peu à l'intérieur de D1 et s'arrête à D. Pour un filetage, l'arbre doit avoir
// le Ø nominal ; l'outil va de d3 à un peu au-delà de d.
// contactDiameter (bêta 0.6) : Ø de la face cylindrique de la pièce (perçage, arbre) s'il convient (checkThreadFits) :
// le fond (taraudage) ou le sommet (filetage) de l'outil est alors posé sur la même surface analytique, ce qui évite
// au booléen de calculer les hélices d'intersection (2 à 3 fois plus rapide). 0 : outil débordant de 5 % du pas.
IoResult threadTool(const ThreadSpec& spec, TopoDS_Shape& out, double contactDiameter = 0);
// Ø de la face cylindrique de la pièce, coaxiale à l'axe (start, dir), qui convient au filetage (le plus proche du
// foret usuel ou du Ø nominal) ; 0 s'il n'y en a pas.
double coaxialCylinderDiameter(const TopoDS_Shape& part, const gp_Pnt& start, const gp_Dir& dir, const ThreadSpec& spec);

// Filet hélicoïdal à section trapézoïdale dans un plan axial : largeur wIn au rayon rIn, wOut au rayon rOut,
// centré sur l'hélice z = z0 + pitch · t / 2π (t de 0 à 2π · turns, filet à droite), extrémités planes.
// Volume exact : turns · 2π · aire · rayon du centre de gravité de la section. analytic : bit 1, fond sur la surface
// cylindrique analytique de rayon rIn ; bit 2, sommet sur celle de rayon rOut (sinon surfaces réglées).
// Spires construites en parallèle.
IoResult helicalRidge(double rIn, double wIn, double rOut, double wOut, double pitch, double z0, double turns,
                      TopoDS_Shape& out, int analytic = 0);

// Le filetage convient-il au cylindre existant de diamètre faceDiameter ? Le filet doit garder au moins la moitié de
// sa hauteur (le perçage usuel d − P et l'arbre au Ø nominal en sont loin) :
//  - taraudage : perçage entre D1 − 0,05 P (l'outil y arrive) et d − 0,5 P ;
//  - filetage : arbre entre d − 0,5 P et d + 0,1 P (l'outil va jusqu'à d + 0,05 P au rayon).
IoResult checkThreadFits(const ThreadSpec& spec, double faceDiameter);
// Désignation de la table la plus probable pour un cylindre : filetage, d le plus proche du Ø de l'arbre (pas gros) ;
// taraudage, foret d − P le plus proche du Ø du trou (pas gros préféré à écart égal). Faux si rien ne convient
// (checkThreadFits).
bool suggestThread(double faceDiameter, bool internal, double& d, double& pitch);

// Position d'un filetage sur une face cylindrique (trou ou arbre) d'une pièce.
struct ThreadPlacement {
    bool internal = false;   // trou
    double faceDiameter = 0;
    gp_Pnt start;            // centre de l'extrémité de départ, sur l'axe
    gp_Dir dir;              // de l'extrémité de départ vers l'autre (le filet avance dans ce sens)
    double available = 0;    // longueur du cylindre
    bool farOpen = false;    // l'autre extrémité débouche (trou débouchant, ou arbre libre aux deux bouts)
};
// Extrémité de départ : l'extrémité débouchante du trou, ou l'extrémité libre de l'arbre ; si les deux le sont,
// la plus haute (Z, puis Y, puis X). otherEnd : partir de l'autre extrémité.
IoResult threadPlacement(const TopoDS_Shape& part, const TopoDS_Face& face, bool otherEnd, ThreadPlacement& out);

// Volume de matière enlevé par threadTool dans la couronne de rayons [rFrom, rTo], sur une hauteur h entièrement
// filetée (formule exacte, pour les tests et le contrôle).
double threadToolVolume(const ThreadSpec& spec, double rFrom, double rTo, double h);

} // namespace cao::geom
