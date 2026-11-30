#pragma once
#include <TopoDS_Face.hxx>
#include "Entity2D.h"
#include "IoResult.h"

namespace cao::geom {

// Convertit le contour d'une face PLANE (extérieur + trous) en dessin 2D vu de l'extérieur de la pièce.
// Lignes -> LINE, cercles -> CIRCLE/ARC, autres courbes -> polylignes (flèche 0,01 mm).
// Si normalizeOrigin est vrai, le dessin est translaté pour que son coin inférieur gauche soit en (0,0).
// Si frameOut est fourni, il reçoit le repere 3D de la face (normale = vers l'exterieur de la matiere) :
// avec normalizeOrigin = false, les coordonnees du dessin sont exprimees dans ce repere.
IoResult faceToDrawing(const TopoDS_Face& face, Drawing& out, bool normalizeOrigin = true, Frame3* frameOut = nullptr);

} // namespace cao::geom
