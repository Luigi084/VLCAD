#pragma once
#include <vector>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include "Entity2D.h"
#include "IoResult.h"

namespace cao::geom {

// Balayage (alpha 0.35) : un profil fermé (esquisse) suit un chemin (deuxième esquisse), comme le « Balayage » de
// SolidWorks : tube cintré, rampe, poignée, joint torique…
//
// Chemin : une seule chaîne de lignes et d'arcs bout à bout (ouverte ou fermée), ou un cercle complet. Les arêtes
// cachées d'une projection et les lignes d'axe sont ignorées.

struct SweepPathInfo {
    TopoDS_Wire wire;     // chemin placé dans l'espace
    gp_Pnt start;         // point de départ
    gp_Dir tangent;       // tangente au départ
    bool closed = false;
    int segments = 0;     // lignes + arcs (un cercle compte pour 1)
    double length = 0;    // mm
    double minArcRadius = 0;   // plus petit rayon d'arc du chemin (0 : aucun arc)
};

IoResult sweepPath(const Drawing& path, const Frame3& frame, SweepPathInfo& out);

// Repère d'esquisse du profil : perpendiculaire au chemin à son départ (origine au départ, normale = tangente,
// axe X = normale du plan du chemin, pour que le profil se dessine « debout » sur ce plan).
IoResult sweepProfileFrame(const Drawing& path, const Frame3& pathFrame, Frame3& out);

// Balayage des profils (faces déjà placées dans l'espace, trous compris) le long du chemin. Coins vifs du chemin :
// raccord en onglet (comme un tube soudé).
IoResult sweepFaces(const std::vector<TopoDS_Face>& faces, const TopoDS_Wire& spine, TopoDS_Shape& out);

} // namespace cao::geom
