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
    Extrude,    // esquisse extrudée : sketch, frame, distance, reverse, throughAll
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

struct Feature {
    FeatureKind kind = FeatureKind::Base;
    FeatureOp op = FeatureOp::NewBody;
    std::string name;            // « Extrusion 1 », « Enlèvement 2 », « Trou Ø 8 »…
    // Esquisse (extrusion, révolution)
    Drawing sketch;
    Frame3 frame;
    std::string sketchLabel;     // « plan XY », « face de "Châssis" »… (affichage)
    // Extrusion
    double distance = 10.0;
    bool reverse = false;
    bool throughAll = false;     // enlèvement à travers toute la pièce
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

// Fonction « Esquisse extrudée » à partir d'une esquisse et des options du dialogue.
Feature makeExtrude(const Drawing& sketch, const Frame3& frame, const std::string& label, FeatureOp op,
                    double distance, bool reverse, bool throughAll);

} // namespace cao::geom
