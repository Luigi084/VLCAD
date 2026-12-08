#pragma once
#include <vector>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include "Entity2D.h"
#include "IoResult.h"

namespace cao::geom {

// Coque, répétitions et symétrie (alpha 0.34) : les briques géométriques, sans historique.
//
// Dans l'historique, une face est désignée par une signature (FaceRef) retrouvée dans la pièce recalculée,
// comme les arêtes des congés (EdgeFeatures.h) :
//  1. même centre et même aire : face inchangée ;
//  2. sinon, parmi les faces de même type (plan, cylindre…) et de même normale (plan) ou de même axe (cylindre) :
//     la seule candidate, ou la plus proche si elle l'est nettement (la suivante au moins 1,5 fois plus loin) —
//     face agrandie ou déplacée par une modification en amont ;
//  3. sinon le recalcul s'arrête sur la fonction avec un message clair.

struct FaceRef {
    gp_Pnt center;       // centre de gravité de la surface
    double area = 0;
    int type = 0;        // 0 : autre surface, 1 : plan, 2 : cylindre, 3 : cône, 4 : sphère, 5 : tore
    gp_Dir dir;          // plan : normale extérieure ; cylindre, cône, tore : axe (signe sans importance)
};

FaceRef faceRef(const TopoDS_Face& face);
// Retrouve chaque référence dans la forme. missing : nombre de faces introuvables (0 si tout est retrouvé).
std::vector<TopoDS_Face> findFaces(const TopoDS_Shape& shape, const std::vector<FaceRef>& refs, int* missing = nullptr);

// Coque d'épaisseur « thickness » mm : les faces « openFaces » sont retirées (ouvertures), les autres deviennent
// des parois. Matière vers l'intérieur (cotes extérieures conservées) ou vers l'extérieur (cotes intérieures
// conservées). Sans face retirée : solide creux fermé.
IoResult shellSolid(const TopoDS_Shape& shape, const std::vector<TopoDS_Face>& openFaces, double thickness, bool outward,
                    TopoDS_Shape& out);

// Transformations des copies (l'original n'est pas compris).
// Linéaire : count1 x count2 positions (count2 = 1 : une seule direction), pas spacing1 / spacing2 mm.
std::vector<gp_Trsf> linearPatternTransforms(const gp_Dir& dir1, double spacing1, int count1,
                                             const gp_Dir* dir2, double spacing2, int count2);
// Circulaire autour de l'axe (point, direction) : count positions en tout. equalSpacing : réparties sur
// « angleDeg » (360 : le tour complet, sinon de la première à la dernière) ; sinon « angleDeg » entre deux copies.
std::vector<gp_Trsf> circularPatternTransforms(const gp_Pnt& axisPoint, const gp_Dir& axisDir, int count, double angleDeg,
                                               bool equalSpacing);
// Symétrie par rapport au plan (origine et normale de « plane »).
gp_Trsf mirrorTransform(const Frame3& plane);

// Copie transformée d'une forme.
TopoDS_Shape transformed(const TopoDS_Shape& s, const gp_Trsf& t);

// Pièce + sa symétrique, fusionnées (une seule pièce si elles se touchent).
IoResult mirrorBody(const TopoDS_Shape& shape, const Frame3& plane, TopoDS_Shape& out);

} // namespace cao::geom
