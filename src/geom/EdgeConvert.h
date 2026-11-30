#pragma once
#include <string>
#include <TopoDS_Edge.hxx>
#include <gp_Trsf.hxx>
#include "Entity2D.h"

namespace cao::geom {

// Convertit une arête 3D en entité 2D dans le repère donné (t : coordonnées globales -> repère, z ignoré).
// Droite -> LINE, cercle -> CIRCLE / ARC (sens remis en anti-horaire), autre courbe -> polyligne
// (flèche maximale « deflection » en mm). Renvoie faux pour une arête dégénérée ou non discrétisable.
bool edgeToEntity(const TopoDS_Edge& edge, const gp_Trsf& t, const std::string& layer, Entity2D& out,
                  double deflection = 0.01);

} // namespace cao::geom
