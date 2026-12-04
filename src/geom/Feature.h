#pragma once
#include <string>
#include <vector>
#include <TopoDS_Shape.hxx>
#include "Entity2D.h"
#include "EdgeFeatures.h"
#include "IoResult.h"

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
    Chamfer     // chanfrein de distance « distance » sur les arêtes « edges »
};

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
    // Déplacement
    double mx = 0, my = 0, mz = 0;
    // Congé / chanfrein : arêtes désignées par milieu + longueur (retrouvées après recalcul)
    std::vector<EdgeRef> edges;
    // Base / Frozen
    TopoDS_Shape shape;
};

bool isParametric(FeatureKind k);
// Copie déplacée d'une forme (translation).
TopoDS_Shape translated(const TopoDS_Shape& s, double dx, double dy, double dz);
// Libellé lisible : « Extrusion 1 — 10 mm », « Enlèvement — à travers tout »…
std::string featureSummary(const Feature& f);

// Solide d'une fonction seule (outil avant union / enlèvement), placé dans l'espace.
// current : forme actuelle de la pièce (pour « à travers tout »).
IoResult featureSolid(const Feature& f, const TopoDS_Shape& current, TopoDS_Shape& out);

// Rejoue tout l'historique. failedAt : indice de la fonction en échec (sinon inchangé).
IoResult rebuildPart(const std::vector<Feature>& history, TopoDS_Shape& out, size_t* failedAt = nullptr);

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

} // namespace cao::geom
