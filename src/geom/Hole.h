#pragma once
#include <vector>
#include <gp_Ax1.hxx>
#include <gp_Vec.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include "IoResult.h"

namespace cao::geom {

// Trou cylindrique reconnu à partir d'une de ses faces.
struct HoleInfo {
    double diameter = 0;           // mm
    double depth = 0;              // longueur de la partie cylindrique, mm
    bool openStart = false;        // extrémité « début » débouchante (côté -axe)
    bool openEnd = false;          // extrémité « fin » débouchante (côté +axe)
    bool through() const { return openStart && openEnd; }
    bool external = false;         // bêta 0.5 (analyseCylinder) : cylindre extérieur (arbre, bossage) ; une extrémité
                                   // « débouchante » est alors une extrémité libre (pas de matière au-delà, sur l'axe)
    gp_Ax1 axis;                   // origine = centre de l'extrémité « début », direction = axe du trou
    std::vector<TopoDS_Face> faces;   // faces cylindriques qui forment le trou (souvent 1 ou 2)
};

// Reconnaît le trou dont fait partie la face cylindrique donnée (face concave de la pièce).
// Échoue avec un message clair si la face n'est pas cylindrique ou si c'est un cylindre extérieur (arbre, bossage).
IoResult analyseHole(const TopoDS_Shape& part, const TopoDS_Face& face, HoleInfo& out);
// Même analyse pour un trou ou un cylindre extérieur (bêta 0.5, filetages).
IoResult analyseCylinder(const TopoDS_Shape& part, const TopoDS_Face& face, HoleInfo& out);

// Change le diamètre du trou. Agrandir : la pièce est recoupée. Réduire : le trou est rebouché
// (suppression de ses faces) puis recoupé. Un trou borgne garde sa profondeur cylindrique ; son fond
// devient plat lorsqu'il est réduit. La pièce peut contenir plusieurs solides : seul celui du trou change.
IoResult resizeHole(const TopoDS_Shape& part, const TopoDS_Face& face, double newDiameter,
                    TopoDS_Shape& out, HoleInfo* before = nullptr);

// Déplace le trou (perpendiculairement à son axe ; la composante de « delta » le long de l'axe est ignorée).
// L'ancien trou est rebouché (suppression de ses faces), puis le même trou (diamètre, profondeur, débouchant /
// borgne) est recoupé à la nouvelle position. Échoue si la nouvelle position ne coupe aucune matière.
IoResult moveHole(const TopoDS_Shape& part, const TopoDS_Face& face, const gp_Vec& delta,
                  TopoDS_Shape& out, HoleInfo* before = nullptr);

} // namespace cao::geom
