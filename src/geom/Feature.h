#pragma once
#include <map>
#include <string>
#include <vector>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Shape.hxx>
#include <gp_Trsf.hxx>
#include "Entity2D.h"
#include "EdgeFeatures.h"
#include "Pattern.h"
#include "Sweep.h"
#include "IoResult.h"
#include "HoleWizard.h"
#include "Thread.h"
#include "SheetMetal.h"

namespace cao::geom {

// Historique de construction d'une pièce (arbre des fonctions). La pièce est recalculée en rejouant les
// fonctions dans l'ordre : modifier une esquisse ou une distance met toute la pièce à jour.
//
// Les plans d'esquisse sont enregistrés en absolu (repère Frame3), pas comme « telle face » : une esquisse posée
// sur une face reste à sa place si la pièce change en amont (pas de problème de nommage topologique, mais pas
// de suivi de la face non plus).
enum class FeatureKind {
    Base,       // forme de départ non paramétrique (pièce importée STEP / STL…) : shape
    Extrude,    // esquisse extrudée : sketch, frame, fin (end, distance, upTo…), reverse, 2e direction facultative
    Revolve,    // esquisse tournée autour de la ligne axisId : sketch, frame, angle
    Box,        // boîte sx x sy x sz à l'origine
    Cylinder,   // cylindre rayon r, hauteur h, axe Z à l'origine
    Frozen,     // modification directe (longueur, trou, rayon…) : résultat figé dans shape
    Move,       // déplacement de toute la pièce : mx, my, mz (mm)
    Fillet,     // congé de rayon « radius » sur les arêtes « edges »
    Chamfer,    // chanfrein de distance « distance » sur les arêtes « edges »
    // alpha 0.34
    Shell,           // coque d'épaisseur « distance », faces « faces » retirées, matière vers l'extérieur si « reverse »
    LinearPattern,   // répétition linéaire des fonctions « sources » : direction 1 (dir1, distance = pas, count1),
                     // 2e direction facultative (twoSided : dir2, side2.distance = pas, count2)
    CircularPattern, // répétition circulaire des fonctions « sources » autour de l'axe (axisPoint, dir1) : count1
                     // positions, « angle » (réparti si equalSpacing, sinon entre deux copies)
    Mirror,          // symétrie par rapport au plan « frame » (libellé sketchLabel) : des fonctions « sources », ou
                     // de toute la pièce si wholeBody
    // alpha 0.35
    Sweep,           // balayage : profil « sketch » (repère frame) le long du chemin « path » (repère pathFrame)
    // bêta 0.2
    Hole,            // perçage normalisé « hole » aux centres des cercles de « sketch » (repère frame), vers -normale
                     // (vers +normale si reverse)
    // bêta 0.5
    Thread,          // filetage ou taraudage modélisé « thread » : départ au point (axisX, axisY, axisZ) sur l'axe, le filet
                     // avance dans la direction dir1 ; end == ThroughAll : « sur toute la longueur ». Cylindre d'origine
                     // (dialogue de modification) : longueur « distance », Ø 2 · radius, autre extrémité débouchante si reverse
    // bêta 0.12
    SheetMetal       // tôle « sheet » : plaque du profil « sketch » (repère frame) et rabats pliés (voir SheetMetal.h)
};

// Fonctions dont la matière peut être répétée ou symétrisée (outil d'union ou d'enlèvement) : extrusion,
// révolution, boîte, cylindre, et les répétitions / symétries de fonctions elles-mêmes.
bool isPatternable(FeatureKind k);

enum class FeatureOp {
    NewBody = 0,   // première fonction : crée le corps
    Add = 1,       // ajout de matière (union)
    Cut = 2        // enlèvement de matière
};

// Condition de fin d'une extrusion (comme SolidWorks).
enum class ExtrudeEnd {
    Blind = 0,       // borgne : « distance » mm
    ThroughAll = 1,  // à travers tout (enlèvement seulement)
    MidPlane = 2,    // plan milieu : « distance » au total, moitié de chaque côté du plan d'esquisse (1re direction)
    UpToPlane = 3,   // jusqu'à un plan ou une face plane (upTo), avec un décalage facultatif avant ce plan
    UpToFace = 4     // jusqu'à une face quelconque, courbe comprise (upToFace), prolongée au besoin (alpha 0.30)
};

// Cote nommée (alpha 0.35) : « épaisseur = 10 », « largeur = épaisseur * 12 ». La valeur (mm, ou nombre pour un
// angle) est recalculée par l'interface à partir des expressions ; la géométrie n'utilise que les valeurs.
struct NamedValue {
    std::string name;
    std::string expr;
    double value = 0;
};

// Une direction d'extrusion : condition de fin et ses paramètres.
struct ExtrudeSide {
    ExtrudeEnd end = ExtrudeEnd::Blind;
    double distance = 10.0;
    Frame3 upTo;                 // plan visé (repère absolu) si end == UpToPlane
    double upToOffset = 0.0;     // l'extrusion s'arrête à cette distance avant le plan visé
    std::string upToLabel;       // « plan Dessus », « Plan 1 », « face de "Châssis" à 25 mm »…
    TopoDS_Shape upToFace;       // face visée (copie absolue) si end == UpToFace
};

struct Feature {
    FeatureKind kind = FeatureKind::Base;
    FeatureOp op = FeatureOp::NewBody;
    std::string name;            // « Extrusion 1 », « Enlèvement 2 », « Trou Ø 8 »…
    // Esquisse (extrusion, révolution)
    Drawing sketch;
    Frame3 frame;
    std::string sketchLabel;     // « plan XY », « face de "Châssis" »… (affichage)
    // Extrusion : 1re direction (sens normal, ou inverse avec « reverse ») ; 2e direction facultative, à l'opposé.
    double distance = 10.0;      // aussi : distance du chanfrein
    bool reverse = false;
    ExtrudeEnd end = ExtrudeEnd::Blind;
    Frame3 upTo;
    double upToOffset = 0.0;
    std::string upToLabel;
    TopoDS_Shape upToFace;
    bool twoSided = false;       // 2e direction (impossible avec « plan milieu »)
    ExtrudeSide side2;
    // Révolution
    unsigned axisId = 0;         // identifiant de la ligne d'axe dans l'esquisse
    double angle = 360.0;
    // Primitives
    double sx = 50, sy = 30, sz = 20;
    double radius = 15, height = 40;
    // Déplacement : rotation « rot » (matrice 3 x 3 par lignes, bêta 0.2) puis translation (mx, my, mz)
    double mx = 0, my = 0, mz = 0;
    double rot[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    // Congé / chanfrein : arêtes désignées par milieu + longueur (retrouvées après recalcul)
    std::vector<EdgeRef> edges;
    // Base / Frozen
    TopoDS_Shape shape;
    // alpha 0.34
    unsigned id = 0;                  // identifiant stable dans la pièce (désignation par les répétitions)
    std::vector<FaceRef> faces;       // coque : faces retirées
    std::vector<unsigned> sources;    // répétitions, symétrie : fonctions reproduites (identifiants)
    double dir1x = 1, dir1y = 0, dir1z = 0;   // direction 1 (linéaire) ou direction de l'axe (circulaire)
    double dir2x = 0, dir2y = 1, dir2z = 0;   // direction 2 (linéaire)
    double axisX = 0, axisY = 0, axisZ = 0;   // point de l'axe (circulaire)
    int count1 = 2, count2 = 2;               // nombre de positions, original compris
    bool equalSpacing = true;
    bool wholeBody = false;                   // symétrie de toute la pièce
    // alpha 0.35 : balayage
    Drawing path;                             // chemin (lignes, arcs) dans son esquisse
    Frame3 pathFrame;
    std::string pathLabel;                    // « plan Face », « Plan 1 »… (affichage)
    std::string dirLabel, dir2Label;          // « axe X », « arête de "Châssis" », « Axe 1 », « plan Dessus »… (affichage)
    // alpha 0.35 : paramètres liés à des cotes nommées (clé de paramètre -> expression, ex. "distance" -> "épaisseur * 2")
    std::map<std::string, std::string> exprs;
    // bêta 0.2 : perçage
    HoleSpec hole;
    // bêta 0.5 : filetage
    ThreadSpec thread;
    // bêta 0.12 : tôle
    SheetMetalSpec sheet;
};

// Paramètres numériques d'une fonction qu'on peut lier à une cote nommée : clé, libellé (français, pour tr) et
// adresse de la valeur. Clés : distance, distance2, angle, sx, sy, sz, radius, height, mx, my, mz, thickness, spacing,
// spacing2 ; count et count2 (entiers) à part.
struct FeatureParam {
    const char* key;
    const char* label;
    double* value;
    bool angle = false;
};
std::vector<FeatureParam> featureParams(Feature& f);
int* featureCount(Feature& f, const std::string& key);   // "count" / "count2" des répétitions, sinon nullptr

// Donne un identifiant unique aux fonctions qui n'en ont pas (anciens projets, fonctions nouvelles).
void ensureFeatureIds(std::vector<Feature>& history);
// Indice de la fonction d'identifiant id, -1 si absente.
int featureIndexById(const std::vector<Feature>& history, unsigned id);
// Retire l'identifiant des listes « sources » des répétitions et symétries ; renvoie les indices des répétitions
// devenues vides (à supprimer aussi), symétries de fonctions comprises.
std::vector<size_t> dropSourceId(std::vector<Feature>& history, unsigned id);

bool isParametric(FeatureKind k);
// Copie déplacée d'une forme (translation).
TopoDS_Shape translated(const TopoDS_Shape& s, double dx, double dy, double dz);
// Copie déplacée par un mouvement rigide (rotation + translation), géométrie partagée (bêta 0.2).
TopoDS_Shape rigidMoved(const TopoDS_Shape& s, const gp_Trsf& t);
// Fonction « Déplacement » : mouvement rigide complet, rotation éventuelle comprise.
gp_Trsf moveTransform(const Feature& f);
void setMoveTransform(Feature& f, const gp_Trsf& t);
bool moveHasRotation(const Feature& f);
// Ajoute un mouvement rigide en fin d'historique : fusionné avec une fonction « Déplacement » finale (retirée si le
// total revient à l'identité), sinon nouvelle fonction nommée « name ».
void appendRigidMove(std::vector<Feature>& history, const gp_Trsf& t, const std::string& name);
// Filetage (bêta 0.5) : fonction « Thread » placée sur une face cylindrique (threadPlacement), désignation proposée
// (suggestThread, sinon Ø du cylindre), longueur par défaut : tout le trou débouchant, sinon 1,5·d (taraudage) ou 2·d
// (filetage) sans dépasser le cylindre. Le nom reste à donner.
IoResult threadFeatureOn(const TopoDS_Shape& part, const TopoDS_Face& face, bool otherEnd, Feature& out);
// Replace la fonction sur l'autre extrémité, ou sur la même face après lecture d'un placement.
void setThreadPlacement(Feature& f, const ThreadPlacement& p);
// Longueur « sur toute la longueur » : le cylindre, plus un pas si l'autre extrémité débouche.
double threadWholeLength(const Feature& f);

// Libellé lisible : « Extrusion 1 — 10 mm », « Enlèvement — à travers tout »…
std::string featureSummary(const Feature& f);

// Solide d'une fonction seule (outil avant union / enlèvement), placé dans l'espace.
// current : forme actuelle de la pièce (pour « à travers tout »).
IoResult featureSolid(const Feature& f, const TopoDS_Shape& current, TopoDS_Shape& out);

// Rejoue tout l'historique. failedAt : indice de la fonction en échec (sinon inchangé). warning : avertissement
// sans échec (répétition dont des copies ne touchent pas la pièce : elles n'enlèvent ou n'ajoutent rien de relié),
// vide sinon.
IoResult rebuildPart(const std::vector<Feature>& history, TopoDS_Shape& out, size_t* failedAt = nullptr,
                     std::string* warning = nullptr);

// Fonction « Esquisse extrudée » à partir d'une esquisse et des options du dialogue (fin borgne, ou à travers tout
// pour un enlèvement si throughAll) ; les autres conditions de fin se règlent ensuite dans la fonction.
Feature makeExtrude(const Drawing& sketch, const Frame3& frame, const std::string& label, FeatureOp op,
                    double distance, bool reverse, bool throughAll);
// Les paramètres de la 1re direction, sous forme d'ExtrudeSide.
ExtrudeSide side1Of(const Feature& f);
void setSide1(Feature& f, const ExtrudeSide& s);
// Vrai si l'extrusion utilise des options apparues en alpha 0.27 (plan milieu, jusqu'au plan, 2 directions).
bool usesExtendedExtrude(const Feature& f);
// Vrai si l'extrusion va jusqu'à une face (alpha 0.30).
bool usesUpToFace(const Feature& f);

// Développé de la tôle history[sheet] avec les perçages et les enlèvements qui la suivent (bêta 0.13) : un trou ou un
// profil d'enlèvement perpendiculaire à la plaque ou à la paroi d'un rabat, entièrement dans cette zone, est reporté
// sur le développé (débouchant : dans toutes les zones traversées ; borgne d'au moins l'épaisseur : dans la zone la
// plus proche du plan d'esquisse). « skipped » reçoit le nom des fonctions non reprises (autres fonctions, trous
// obliques, profils à cheval sur un pli, enlèvements moins profonds que la tôle).
IoResult partFlatPattern(const std::vector<Feature>& history, int sheet, FlatPattern& out, bool decimalComma = false,
                         std::vector<std::string>* skipped = nullptr);
// Côté de la tôle history[sheet] (rang dans sheetEdges) dont l'arête 3D « edge » de la pièce terminée est le bord
// supérieur ou inférieur de la plaque, -1 sinon (pour ajouter un rabat en cliquant l'arête).
int sheetEdgeAt(const std::vector<Feature>& history, int sheet, const TopoDS_Edge& edge);

} // namespace cao::geom
