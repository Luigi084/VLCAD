#pragma once
#include <string>
#include <vector>

#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Pnt.hxx>

#include "Entity2D.h"
#include "IoResult.h"

namespace cao::geom {

// Plan de référence du document (comme les « Plans » de SolidWorks) : sert de support d'esquisse, de limite
// d'extrusion (« jusqu'au plan ») et de plan de coupe. Enregistré en absolu (repère Frame3), comme les esquisses :
// il ne suit pas la face ou les points qui ont servi à le construire.
struct RefPlane {
    std::string name;          // « Plan 1 »…
    Frame3 frame;              // origine, normale, axe X
    std::string definition;    // comment il a été construit : « Décalé de 20 mm du plan Dessus »… (affichage)
    bool visible = true;
};

// Axe de référence (comme les « Axes » de SolidWorks) : droite infinie (point, direction unitaire). Sert d'axe de
// rotation (plan incliné), de normale (plan perpendiculaire). Enregistré en absolu.
struct RefAxis {
    std::string name;          // « Axe 1 »…
    double ox = 0, oy = 0, oz = 0;
    double dx = 0, dy = 0, dz = 1;
    std::string definition;
    bool visible = true;
};

// Point de référence. Enregistré en absolu.
struct RefPoint {
    std::string name;          // « Point 1 »…
    double x = 0, y = 0, z = 0;
    std::string definition;
    bool visible = true;
};

// Repère normalisé (normale et axe X unitaires et perpendiculaires) ; faux si la normale est nulle.
bool normalizeFrame(Frame3& f);

// Plan d'une face plane, normale vers l'extérieur de la matière (orientation de la face). Faux si la face
// n'est pas plane.
bool planeOfFace(const TopoDS_Face& face, Frame3& out);

// Décalé de « distance » mm le long de la normale du plan de base (négatif : de l'autre côté).
IoResult planeOffset(const Frame3& base, double distance, Frame3& out);

// Par trois points non alignés (origine au premier point, axe X vers le deuxième).
IoResult planeThreePoints(const gp_Pnt& a, const gp_Pnt& b, const gp_Pnt& c, Frame3& out);

// Plan milieu de deux plans (plan de symétrie qui les échange) : à mi-distance s'ils sont parallèles, sinon plan
// bissecteur qui passe par leur droite d'intersection (pour deux faces de pièce : celui situé entre leurs normales
// extérieures, comme le faîte d'un toit). Échoue si les plans sont confondus.
IoResult planeMid(const Frame3& a, const Frame3& b, Frame3& out);

// Perpendiculaire à une arête, au point situé à « fraction » de sa longueur (0 : début, 1 : fin). La normale suit
// le sens de l'arête.
IoResult planeNormalToEdge(const TopoDS_Edge& edge, double fraction, Frame3& out);
// Fraction de la longueur de l'arête au point de l'arête le plus proche de p (0 … 1).
double edgeFractionAt(const TopoDS_Edge& edge, const gp_Pnt& p);

// Incliné : tourne le plan de base de « angleDeg » autour d'une arête droite parallèle à ce plan ; le nouveau plan
// contient l'arête.
IoResult planeAngled(const Frame3& base, const TopoDS_Edge& lineEdge, double angleDeg, Frame3& out);
// Idem autour d'une droite (point, direction) parallèle au plan de base, par exemple un axe de l'origine : sans pièce.
IoResult planeAngledAboutLine(const Frame3& base, const gp_Pnt& p, const gp_Vec& dir, double angleDeg, Frame3& out);

// Premier nom libre « Plan N ».
std::string nextPlaneName(const std::vector<RefPlane>& planes);
std::string nextAxisName(const std::vector<RefAxis>& axes);
std::string nextPointName(const std::vector<RefPoint>& points);

// Axes : par deux points ; d'une arête (droite : son support ; cercle ou arc : l'axe du cercle) ; d'une face de
// révolution (cylindre, cône, tore, surface de révolution) ; intersection de deux plans.
IoResult axisTwoPoints(const gp_Pnt& a, const gp_Pnt& b, RefAxis& out);
IoResult axisOfEdge(const TopoDS_Edge& edge, RefAxis& out);
IoResult axisOfFace(const TopoDS_Face& face, RefAxis& out);
IoResult axisTwoPlanes(const Frame3& a, const Frame3& b, RefAxis& out);
// Segment de l'axe (longueur 2 * half, centré sur le point de l'axe le plus proche de « around ») : affichage et
// désignation (il se comporte comme une arête droite).
TopoDS_Edge axisEdge(const RefAxis& axis, double half, const gp_Pnt& around);

// Points : centre d'une arête (cercle / arc : son centre ; sinon le milieu de l'arête) ; centre d'une face
// (centre de gravité de la surface) ; plan perpendiculaire à un axe passant par un point.
IoResult pointCenterOfEdge(const TopoDS_Edge& edge, gp_Pnt& out);
IoResult pointCenterOfFace(const TopoDS_Face& face, gp_Pnt& out);
IoResult planeNormalToAxis(const RefAxis& axis, const gp_Pnt& through, Frame3& out);

} // namespace cao::geom
