#pragma once
#include <vector>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include "Entity2D.h"
#include "IoResult.h"

namespace cao::geom {

// Profils fermés construits à partir d'un dessin 2D, dans le plan XY (z = 0).
struct ProfileResult {
    std::vector<TopoDS_Face> faces;   // une face par contour extérieur, trous inclus
    int closedLoops = 0;              // contours fermés trouvés (extérieurs + trous)
    int openChains = 0;               // chaînes non fermées ignorées
};

// Assemble les entités en contours fermés (tolérance en mm), détecte trous et îlots (règle pair/impair).
IoResult buildProfile(const Drawing& drawing, ProfileResult& out, double tolerance = 0.01);

// Extrude les profils selon +Z de la distance donnée (mm, négatif = vers le bas).
IoResult extrude(const ProfileResult& profile, double distance, TopoDS_Shape& out);

// Révolution des profils autour de l'axe (a -> b) du plan XY, angle en degrés (360 = tour complet).
// Échoue si un profil traverse l'axe (le solide serait invalide).
IoResult revolve(const ProfileResult& profile, const Vec2& axisA, const Vec2& axisB, double angleDeg, TopoDS_Shape& out);

// Demi-profil de révolution ouvert dont les deux seules extrémités libres sont sur l'axe (dessiné contre un axe de
// construction, comme dans SolidWorks) : le segment d'axe qui les relie est ajouté et vrai est renvoyé ; sinon le
// dessin est inchangé (alpha 0.36).
bool closeOnAxis(Drawing& drawing, const Vec2& axisA, const Vec2& axisB, double tolerance = 0.01);

// Place un solide construit dans le plan XY (z = direction d'extrusion) dans le repere d'esquisse donne.
TopoDS_Shape placeOnFrame(const TopoDS_Shape& shape, const Frame3& frame);
// Arêtes 3D d'un dessin placé dans un repère d'esquisse (pour afficher l'esquisse dans la vue 3D).
// Les entités du calque « skipLayer » (ex. arêtes cachées) sont ignorées.
TopoDS_Shape drawingToEdges(const Drawing& drawing, const Frame3& frame, const std::string& skipLayer = "CACHE");

// Raccourci pour les plans de base (XY : inchange).
TopoDS_Shape placeOnPlane(const TopoDS_Shape& shape, SketchPlane plane);

} // namespace cao::geom
