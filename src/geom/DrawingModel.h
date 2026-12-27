#pragma once
// Mise en plan éditable (bêta 0.11) : un plan enregistré dans le projet, fait de feuilles, de vues et de cotes
// manuelles. Les vues sont recalculées depuis le modèle (elles suivent les pièces) ; les cotes manuelles sont
// accrochées à des points 3D des pièces (sommets, centres de cercles) et suivent la pièce quand elle change.
//
// Vues :
//  - standard : projection des pièces dans une des 6 directions (Projection.h), avec cotation automatique au choix ;
//  - coupe (ISO 128-40) : trait de coupe horizontal ou vertical dans une vue mère ; la matière côté observateur est
//    retirée, la section est hachurée à 45° (une orientation / un pas par pièce), trait de coupe et flèches dessinés
//    sur la vue mère, « COUPE A-A » sous la vue ;
//  - détail : cercle d'une vue mère agrandi (2:1, 5:1…), cercle et lettre sur la vue mère, « DÉTAIL B (2:1) ».
//
// Coordonnées : une vue est calculée dans son repère (mm du modèle, Projection.h) puis posée sur la feuille
// (mm papier, origine en bas à gauche) : papier = centre de la vue + (point - centre des arêtes) × échelle.
// Le plan composé est en mm papier ; DXF : ramené en vraie grandeur (÷ échelle de la feuille).
#include <atomic>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <TopoDS_Shape.hxx>
#include <gp_Pnt.hxx>
#include "Bom.h"
#include "Drafting.h"
#include "Dxf.h"
#include "Entity2D.h"
#include "Feature.h"
#include "IoResult.h"
#include "Projection.h"
#include "Sheet.h"

namespace cao::geom {

enum class DViewKind { Standard, Section, Detail, Auxiliary, Flat };   // Flat : développé d'une tôle (bêta 0.13)

struct DView {
    DViewKind kind = DViewKind::Standard;
    ProjView view = ProjView::Front;   // standard : direction ; coupe : direction résultante (recalculée)
    std::vector<std::string> parts;    // standard : pièces montrées (noms) ; vide : toutes les pièces visibles
    int parent = -1;                   // coupe, détail : vue mère (indice dans la feuille)
    bool horizontal = true;            // coupe : trait de coupe horizontal dans la vue mère (sinon vertical)
    double cut = 0;                    // coupe : position du trait, coordonnée de la vue mère (v si horizontal, u sinon)
    bool flip = false;                 // coupe : regarder de l'autre côté du trait
    Vec2 center;                       // détail : centre du cercle (coordonnées de la vue mère)
    double radius = 10;                // détail : rayon du cercle (mm du modèle)
    double magnify = 2;                // détail : agrandissement par rapport à la feuille
    std::string label;                 // coupe, détail : lettre (« A »)
    double x = 0, y = 0;               // centre de la vue sur la feuille (mm papier)
    bool autoDims = false;             // standard : cotation automatique (Drafting.h)
    bool hiddenLines = false;          // arêtes cachées
    // Bêta 0.12
    int align = -1;                    // rappel de projection : vue alignée sur cette vue (indice plus petit)
    bool alignX = true;                // même abscisse que la vue d'alignement (colonne), sinon même ordonnée (rangée)
    std::vector<Vec2> path;            // coupe brisée / demi-coupe : trait de coupe en plusieurs segments (repère de la
                                       // vue mère), alternativement dans le sens principal (horizontal si « horizontal »)
                                       // et perpendiculaires ; vide : un trait droit à « cut »
    Vec2 auxA, auxB;                   // vue auxiliaire : arête de la vue mère ; la vue regarde perpendiculairement à
                                       // elle, dans le plan de la vue mère (côté retourné si « flip »)
    // Bêta 0.15 : coupe oblique (trait droit incliné, sans « path ») : angle du trait en degrés dans le repère de la vue
    // mère (0 : trait horizontal ou vertical selon « horizontal ») et un point du trait (« center »).
    double angle = 0;
};

// Point d'accroche d'une cote : sommet ou centre de cercle d'une pièce, en 3D (repère du document). rel : position
// relative dans la boîte englobante de la pièce (0 à 1 par axe), pour retrouver le point quand la pièce change.
struct DAnchor {
    std::string part;
    int kind = 0;                      // 0 : sommet ; 1 : centre de cercle / d'arc ; 2 : milieu d'une arête droite (0.13)
    double p[3] = {0, 0, 0};
    double rel[3] = {0, 0, 0};
    double radius = 0;                 // centre de cercle : rayon
};

// Parallel (bêta 0.15) : distance entre deux arêtes droites parallèles dans la vue (a, b : milieux d'arête), mesurée
// perpendiculairement à elles.
// EdgePoint (bêta 0.16) : distance d'un point (b) à une arête droite (a : milieu d'arête), perpendiculairement à elle.
enum class DDimKind { Horizontal, Vertical, Aligned, Diameter, Radius, Angle, Chamfer, Parallel, EdgePoint };

// Tolérance d'une cote (bêta 0.12, ISO 14405-1 / ISO 286) : aucune, symétrique (±upper), écarts (upper, lower,
// superposés), ajustement (« H7 », « g6 »), cotes limites (max et min superposées).
struct DTolerance {
    int kind = 0;                      // 0 aucune, 1 symétrique, 2 écarts, 3 ajustement, 4 limites
    double upper = 0, lower = 0;
    std::string fit;
};

struct DDim {
    DDimKind kind = DDimKind::Horizontal;
    int view = 0;                      // indice de la vue dans la feuille
    DAnchor a, b;                      // diamètre, rayon : a seulement (centre du cercle) ; angle : a sommet, b et c
    DAnchor c;                         // un point de chaque côté ; chanfrein : a et b, extrémités de l'arête
    double px = 0, py = 0;             // ligne de cote / texte : point en mm papier, relatif au centre de la vue
    std::string text;                  // texte imposé ; « <> » y est remplacé par la valeur ; vide : la valeur
    DTolerance tol;                    // bêta 0.12
};

// Annotation (bêta 0.12) : texte libre, bulle de repère de nomenclature (numéro de la pièce dans la nomenclature),
// symbole d'état de surface (ISO 1302 / ISO 21920-1). Ligne de repère facultative vers un point d'une pièce.
// Bêta 0.13 : Gdt = cadre de tolérance géométrique ISO 1101, Datum = référence spécifiée (lettre dans un carré, triangle
// noirci sur la surface), Weld = symbole de soudure ISO 2553 (ligne de repère, ligne de référence, symbole élémentaire).
enum class DNoteKind { Text, Balloon, Surface, Gdt, Datum, Weld };

struct DNote {
    DNoteKind kind = DNoteKind::Text;
    int view = -1;                     // vue de rattachement (la note la suit) ; -1 : feuille
    bool leader = false;               // ligne de repère vers « anchor » (toujours pour une bulle)
    DAnchor anchor;
    double px = 0, py = 0;             // position (mm papier), relative au centre de la vue, sinon à la feuille
    std::string text;                  // texte ; état de surface : exigence (« Ra 1,6 ») ; bulle : numéro imposé
    double height = 3.5;               // hauteur du texte (mm papier)
    bool removal = true;               // état de surface : enlèvement de matière exigé (symbole fermé)
    // bêta 0.13
    std::string symbol;                // tolérance géométrique : caractéristique (gdtSymbols) ; soudure : weldSymbols
    std::string datums;                // tolérance géométrique : références « A », « A|B », « A-B|C »
    std::string extra;                 // soudure : longueur / nombre × longueur, à droite du symbole
    bool diameter = false;             // tolérance géométrique : zone cylindrique (Ø devant la valeur)
    char modifier = 0;                 // tolérance géométrique : 'M' (maximum de matière), 'L' (minimum), 0 : aucun
    bool otherSide = false;            // soudure : symbole au-dessus de la ligne de référence (autre côté)
    bool allAround = false;            // soudure : sur tout le pourtour (cercle à la jonction)
    bool fieldWeld = false;            // soudure : faite sur chantier (drapeau)
};

// Caractéristiques de tolérance géométrique (ISO 1101), dans l'ordre des listes de choix : clé enregistrée et nom
// affiché ; références autorisées (forme : aucune).
struct GdtSymbol { const char* key; const char* name; bool datums; };
const std::vector<GdtSymbol>& gdtSymbols();
// Symboles élémentaires de soudure (ISO 2553).
struct WeldSymbol { const char* key; const char* name; };
const std::vector<WeldSymbol>& weldSymbols();

struct DSheet {
    int paper = 2;                     // Sheet.h : 0 A4 vertical … 5 A0
    double scale = 1;                  // échelle ISO 5455 (mm papier par mm du modèle)
    TitleBlock title;
    bool bom = false;                  // nomenclature au-dessus du cartouche
    bool bomMoved = false;             // bêta 0.13 : nomenclature déplacée, coin bas droit en (bomX, bomY) mm papier
    // Bêta 0.16 : feuille de nomenclature — tableau sous le bord haut du cadre, à droite, en-tête en haut, sur plusieurs
    // colonnes (de droite à gauche) s'il est trop long ; « bom », « bomMoved » sont alors sans effet.
    bool bomSheet = false;
    double bomX = 0, bomY = 0;
    std::vector<DView> views;
    std::vector<DDim> dims;
    std::vector<DNote> notes;          // bêta 0.12
};

struct DrawingModel {
    std::vector<DSheet> sheets;
    bool empty() const { return sheets.empty(); }
};

// Pièce à dessiner : forme (repère du document), historique (filetages ISO 6410, repères de perçage).
struct DrawPart {
    std::string name;
    TopoDS_Shape shape;
    std::vector<Feature> history;
};

struct ComposeOptions {
    bool decimalComma = false;
    bool exact = true;                 // projection exacte (sinon rapide, sur maillage)
    std::vector<BomLine> bom;          // nomenclature (si la feuille la demande)
    std::vector<std::string> bomHeaders;
    std::map<std::string, int> partItems;   // bulles : repère de nomenclature de chaque pièce (par nom)
    const std::atomic_bool* cancel = nullptr;
    int threads = 0;
};

// Point accrochable d'une vue (mm papier) et son ancre.
struct DSnap {
    Vec2 at;
    int view = -1;
    DAnchor anchor;
    Vec2 e0, e1;                       // milieu d'arête droite : extrémités de l'arête sur la feuille (bêta 0.15)
};

struct DViewBox {
    bool ok = false;
    std::string message;               // vue impossible (aucune pièce, coupe hors de la matière…)
    Bounds2D rect;                     // emprise sur la feuille (mm papier)
    Vec2 origin;                       // point (0, 0) du repère de la vue sur la feuille (mm papier)
    double k = 1;                      // mm papier par mm du repère de la vue (détail : repère déjà agrandi)
};

struct DDimBox {
    Bounds2D rect;                     // emprise de la cote (mm papier)
    bool dangling = false;             // point d'accroche introuvable : cote « en l'air », non dessinée
    double value = 0;                  // valeur mesurée (mm du modèle)
};

struct ComposedSheet {
    IoResult status{true, {}};
    Drawing drawing;                   // mm papier
    std::vector<DxfText> texts;
    std::vector<DViewBox> views;       // une par vue de la feuille
    std::vector<DDimBox> dims;         // une par cote de la feuille
    std::vector<DDimBox> notes;        // une par annotation (dangling : point de repère introuvable)
    std::vector<DSnap> snaps;
    int dangling = 0;
    Bounds2D bom;                      // bêta 0.13 : place de la nomenclature (mm papier), si elle est dessinée
    int bomColumns = 0;                // bêta 0.16 : feuille de nomenclature, nombre de colonnes du tableau
    int bomOverflow = 0;               // lignes de nomenclature qui ne tiennent pas sur la feuille (non dessinées)
    bool bomTooTall = false;           // nomenclature au-dessus du cartouche plus haute que le cadre
};

// Vues déjà calculées (projections, coupes, points d'accroche), réutilisées tant que les pièces et les réglages de la
// vue ne changent pas. Un cache ne doit servir qu'à un calcul à la fois.
class DrawingCache {
public:
    struct Entry;
    std::map<std::string, std::shared_ptr<const Entry>> views;
    std::map<const void*, std::pair<TopoDS_Shape, TopoDS_Shape>> plain;   // pièce -> forme sans filets modélisés
    void clear() { views.clear(); plain.clear(); }
};

// Compose une feuille. Les ancres des cotes retrouvées par leur position relative sont mises à jour dans « sheet »
// (la cote suit la pièce). La coupe recalcule aussi la direction de sa vue (DView::view).
ComposedSheet composeSheet(DSheet& sheet, const std::vector<DrawPart>& parts, const ComposeOptions& opt,
                           DrawingCache& cache);

// Vrai si toutes les vues de la feuille sont déjà dans le cache (composition immédiate, sans projection).
bool isCached(const DSheet& sheet, const std::vector<DrawPart>& parts, const ComposeOptions& opt, const DrawingCache& cache);

// Direction de la vue de coupe tracée dans la vue mère « parent » (trait horizontal ou vertical, côté retenu).
ProjView sectionDirection(ProjView parent, bool horizontal, bool flip);

// Valeur affichée d'une cote : texte imposé (« <> » remplacé par la valeur) ou valeur, avec Ø / R / °, tolérance
// symétrique ou ajustement à la suite ; cotes limites : vide (les limites sont dans dimTolerance).
std::string dimLabel(const DDim& d, double value, bool decimalComma);
// Écarts ou limites superposés d'une cote (vides si aucune).
DimTolText dimTolerance(const DDim& d, double value, bool decimalComma);
// Chanfrein vu dans une vue : longueur horizontale dx et hauteur dy (mm du modèle) -> « 2 × 45° ».
std::string chamferLabel(double dx, double dy, bool decimalComma);
// Repère de vue projetée (méthode européenne) : vue posée du côté (dx, dy) de sa vue mère (repère papier).
ProjView projectedDirection(ProjView parent, double dx, double dy);

// Lettre suivante libre pour une coupe ou un détail (A, B… Z, puis AA…), sur toutes les feuilles.
std::string nextViewLabel(const DrawingModel& m);
// La mise en plan utilise-t-elle des éléments de la bêta 0.12 (annotations, cotes d'angle et de chanfrein,
// tolérances, vues auxiliaires, coupes brisées) qu'une version antérieure perdrait ?
bool usesDrawingAnnotations(const DrawingModel& m);
// … des éléments de la bêta 0.13 (tolérances géométriques, références, soudures, accroches au milieu d'une arête,
// développé, nomenclature déplacée) ?
bool usesDrawingBeta13(const DrawingModel& m);
// … des éléments de la bêta 0.15 (cotes entre arêtes parallèles, coupes obliques) ?
bool usesDrawingBeta15(const DrawingModel& m);
// … de la bêta 0.16 (feuille de nomenclature, cote arête-point) ?
bool usesDrawingBeta16(const DrawingModel& m);

// Plan d'une feuille en vraie grandeur (DXF) : mm papier ÷ échelle.
void scaleDrawing(Drawing& d, std::vector<DxfText>& texts, double k);

// Feuille par défaut pour des pièces : 3 vues (face, dessus sous la face, gauche à droite), format et échelle
// choisis pour que les vues tiennent (plus petit format à 1:1, sinon réduction), centres des vues placés.
// Bêta 0.14 : format (forcePaper >= 0) ou échelle (forceScale > 0) imposés ; *fits : faux si les vues ne tiennent
// pas (elles sont alors centrées sur la feuille).
DSheet defaultSheet(const std::vector<DrawPart>& parts, const std::vector<std::string>& names, const TitleBlock& title,
                    bool bom, int forcePaper = -1, double forceScale = 0, bool* fits = nullptr);

// Supprime la vue i de la feuille, ses vues filles (coupes, détails) et leurs cotes et annotations ; indices renumérotés.
void removeSheetView(DSheet& s, int i);
// Centre d'une nouvelle vue ramené dans le cadre de la feuille.
void clampToSheet(const DSheet& s, double& x, double& y);
// Place libre la plus proche de (x, y) pour une vue de w × h mm (mm papier) : dans le cadre, hors du cartouche, à
// 12 mm au moins des vues déjà posées ; feuille pleine : la place la moins encombrée (rend faux).
bool freeSpot(const DSheet& s, const std::vector<DViewBox>& boxes, double w, double h, double& x, double& y);

constexpr const char* kHatchLayer = "HACHURES";
constexpr const char* kCutLineLayer = "COUPE";

} // namespace cao::geom
