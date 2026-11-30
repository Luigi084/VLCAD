#pragma once
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include "IoResult.h"

namespace cao::geom {

// Édition directe de pièces sans historique (STEP importés) : longueurs et rayons d'arrondis.
// (Déplacement et diamètre des trous : voir Hole.h.)

// --- Étirer / raccourcir ---------------------------------------------------------------------------
// La pièce est coupée par un plan perpendiculaire à la normale de la face choisie ; le côté de la face
// est translaté de « delta » (positif = plus long), et la section est extrudée pour combler l'écart
// (ou une tranche uniforme est retirée pour raccourcir). Tout ce qui est du côté de la face (trous,
// découpes…) se déplace avec elle sans être déformé.

// Face plane : la direction est sa normale extérieure.
// Face cylindrique extérieure (axe, arbre, entretoise…) : la direction est l'axe du cylindre, orientée vers
// l'extrémité la plus proche du point cliqué (pick), ou imposée par « dir » (doit être parallèle à l'axe).
struct StretchInfo {
    gp_Dir direction;        // sens d'allongement (normale extérieure de la face plane, ou axe du cylindre)
    bool alongAxis = false;  // direction tirée de l'axe d'une face cylindrique
    double minAlong = 0;     // étendue du solide le long de la direction (coordonnée le long de la normale)
    double maxAlong = 0;
    double length() const { return maxAlong - minAlong; }
};

IoResult analyseStretch(const TopoDS_Shape& part, const TopoDS_Face& face, StretchInfo& out,
                        const gp_Pnt* pick = nullptr, const gp_Dir* dir = nullptr);

// planeAt : position du plan de coupe le long de la direction (entre minAlong et maxAlong) ;
// valeur non finie (NaN) = choix automatique (section la plus simple, loin des trous et découpes).
// usedPlane reçoit la position retenue.
IoResult stretchPart(const TopoDS_Shape& part, const TopoDS_Face& face, double delta, double planeAt,
                     TopoDS_Shape& out, double* usedPlane = nullptr,
                     const gp_Pnt* pick = nullptr, const gp_Dir* dir = nullptr);

// --- Rayon d'un arrondi ----------------------------------------------------------------------------
// Arrondi = face cylindrique raccordant deux faces le long d'arêtes droites (congé d'usinage, angle
// arrondi d'une découpe…). L'arrondi est supprimé (les deux faces voisines sont prolongées) puis refait
// au nouveau rayon. Les plis de tôlerie (deux cylindres coaxiaux) ne sont pas encore pris en charge.

struct BlendInfo {
    double radius = 0;
    bool concave = false;    // creux (angle rentrant) ou bombé (angle sortant)
    double length = 0;       // longueur de l'arrondi le long de son axe
};

IoResult analyseBlend(const TopoDS_Shape& part, const TopoDS_Face& face, BlendInfo& out);
IoResult changeBlendRadius(const TopoDS_Shape& part, const TopoDS_Face& face, double newRadius,
                           TopoDS_Shape& out, BlendInfo* before = nullptr);

} // namespace cao::geom
