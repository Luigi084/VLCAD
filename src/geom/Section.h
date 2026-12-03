#pragma once
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <TopoDS_Shape.hxx>

namespace cao::geom {

// Section plane d'un solide : zone de matière coupée par un plan (ce que montre la vue en coupe).
// Grandeurs de surface ISO : aire (mm²), centre de gravité, moments quadratiques (mm⁴) autour d'axes passant par
// le centre de gravité. u et v sont les axes X et Y du plan (gp_Pln::XAxis / YAxis).
struct SectionProps {
    bool ok = false;          // faux : aucune matière coupée (plan hors de la pièce, maillage ouvert…)
    TopoDS_Shape faces;       // faces de la section (repère du document)
    int faceCount = 0;
    double area = 0;          // mm²
    gp_Pnt centroid;          // repère du document
    double iu = 0;            // moment quadratique autour de l'axe u passant par le centre de gravité (mm⁴)
    double iv = 0;            // idem autour de v
    double ip = 0;            // moment polaire (axe normal au plan) = iu + iv
};

// Section d'une forme (solide, assemblage de solides) par un plan. Les formes d'entrée ne sont jamais modifiées
// (booléen non destructif : les pièces peuvent partager leur géométrie).
SectionProps sectionOf(const TopoDS_Shape& shape, const gp_Pln& plane);

// Réunit plusieurs sections du même plan (sélection de plusieurs pièces) : aires additionnées, centre de gravité
// pondéré, moments ramenés au centre de gravité commun (théorème de Huygens).
SectionProps combineSections(const SectionProps* sections, int count, const gp_Pln& plane);

} // namespace cao::geom
