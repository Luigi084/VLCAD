#include "Hole.h"
#include "geom/Text.h"
#include "MeshIO.h"
#include "Boolean.h"
#include "OcctAliases.h"

#include <algorithm>
#include <cmath>

#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Defeaturing.hxx>
#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Cylinder.hxx>

namespace cao::geom {

namespace {

constexpr double kLinTol = 1e-3;   // mm
constexpr double kAngTol = 1e-4;   // rad

IoResult fail(const std::string& m) { return {false, m}; }

bool cylinderOf(const TopoDS_Face& f, gp_Cylinder& c) {
    BRepAdaptor_Surface s(f, true);
    if (s.GetType() != GeomAbs_Cylinder) return false;
    c = s.Cylinder();
    return true;
}

// Intervalle couvert par la face le long de l'axe commun (O, D).
void axialRange(const TopoDS_Face& f, const gp_Cylinder& c, const gp_Pnt& O, const gp_Dir& D, double& t0, double& t1) {
    double u0, u1, v0, v1;
    BRepTools::UVBounds(f, u0, u1, v0, v1);
    const double base = gp_Vec(O, c.Location()).Dot(gp_Vec(D));
    const double k = c.Axis().Direction().Dot(D);   // +1 ou -1
    const double a = base + v0 * k, b = base + v1 * k;
    t0 = std::min(a, b);
    t1 = std::max(a, b);
}

double distanceToAxis(const gp_Pnt& p, const gp_Pnt& O, const gp_Dir& D) {
    const gp_Vec v(O, p);
    const gp_Vec along = gp_Vec(D) * v.Dot(gp_Vec(D));
    return (v - along).Magnitude();
}

// Solide de la pièce contenant la face (la pièce peut être un compound de plusieurs solides).
bool findSolid(const TopoDS_Shape& part, const TopoDS_Face& face, TopoDS_Shape& solid) {
    for (TopExp_Explorer ex(part, TopAbs_SOLID); ex.More(); ex.Next()) {
        vlc::occ::ShapeIndexedMap faces;
        TopExp::MapShapes(ex.Current(), TopAbs_FACE, faces);
        if (faces.Contains(face)) {
            solid = ex.Current();
            return true;
        }
    }
    return false;
}

bool isInside(BRepClass3d_SolidClassifier& cls, const gp_Pnt& p) {
    cls.Perform(p, 1e-7);
    return cls.State() == TopAbs_IN;
}

// Une extrémité est borgne si de la matière se trouve juste au-delà, sur l'axe (fond plat ou conique).
bool endIsOpen(BRepClass3d_SolidClassifier& cls, const gp_Pnt& O, const gp_Dir& D, double t, double outward, double r) {
    for (double k : {0.02, 0.25, 0.5, 1.0, 1.5}) {
        const gp_Pnt p = O.Translated(gp_Vec(D) * (t + outward * k * r));
        if (isInside(cls, p)) return false;
    }
    return true;
}

double diagonalOf(const TopoDS_Shape& s) {
    Bnd_Box box;
    BRepBndLib::Add(s, box);
    if (box.IsVoid()) return 1000.0;
    return std::sqrt(box.SquareExtent());
}

struct Analysis {
    HoleInfo info;
    TopoDS_Shape solid;
    gp_Pnt O;
    gp_Dir D;
    double r = 0, t0 = 0, t1 = 0;
};

IoResult analyse(const TopoDS_Shape& part, const TopoDS_Face& face, Analysis& a, bool allowExternal = false) {
    gp_Cylinder cyl;
    if (isMeshFace(face)) return fail(tr("Face de maillage (STL, OBJ, 3MF) : pas de géométrie exacte, opération impossible."));
    if (face.IsNull() || !cylinderOf(face, cyl))
        return fail(allowExternal ? tr("La face choisie n'est pas cylindrique : sélectionnez la paroi du trou ou de l'arbre.")
                                  : tr("La face choisie n'est pas cylindrique : sélectionnez la paroi du trou."));
    if (!findSolid(part, face, a.solid))
        return fail(tr("La face choisie n'appartient à aucun solide de la pièce (surface ou maillage)."));

    a.O = cyl.Location();
    a.D = cyl.Axis().Direction();
    a.r = cyl.Radius();

    // Trou ou cylindre extérieur ? La normale extérieure de la matière pointe vers l'axe pour un trou.
    double u0, u1, v0, v1;
    BRepTools::UVBounds(face, u0, u1, v0, v1);
    BRepAdaptor_Surface surf(face, true);
    BRepLProp_SLProps props(surf, 0.5 * (u0 + u1), 0.5 * (v0 + v1), 1, 1e-7);
    if (!props.IsNormalDefined()) return fail(tr("Impossible de calculer la normale de la face."));
    gp_Dir n = props.Normal();
    if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
    const gp_Pnt P = props.Value();
    const gp_Vec along = gp_Vec(a.D) * gp_Vec(a.O, P).Dot(gp_Vec(a.D));
    const gp_Vec radial = gp_Vec(a.O, P) - along;
    if (radial.Magnitude() < 1e-9) return fail(tr("Impossible de calculer la normale de la face."));
    a.info.external = gp_Vec(n).Dot(radial) > 0;
    if (a.info.external && !allowExternal)
        return fail(tr("Cette face est un cylindre extérieur (arbre, bossage), pas un trou."));

    // Faces coaxiales de même rayon, contiguës le long de l'axe : un trou est souvent découpé en 2 demi-cylindres.
    struct Cand { TopoDS_Face f; double t0, t1; bool used; };
    std::vector<Cand> cands;
    vlc::occ::ShapeIndexedMap faces;
    TopExp::MapShapes(a.solid, TopAbs_FACE, faces);
    for (int i = 1; i <= faces.Extent(); ++i) {
        const TopoDS_Face f = TopoDS::Face(faces(i));
        gp_Cylinder c;
        if (!cylinderOf(f, c)) continue;
        if (std::abs(c.Radius() - a.r) > kLinTol) continue;
        if (!c.Axis().Direction().IsParallel(a.D, kAngTol)) continue;
        if (distanceToAxis(c.Location(), a.O, a.D) > kLinTol) continue;
        Cand cd{f, 0, 0, false};
        axialRange(f, c, a.O, a.D, cd.t0, cd.t1);
        cands.push_back(cd);
    }
    axialRange(face, cyl, a.O, a.D, a.t0, a.t1);
    std::vector<TopoDS_Face> group;
    for (auto& c : cands)
        if (c.f.IsSame(face)) { c.used = true; group.push_back(c.f); }
    if (group.empty()) group.push_back(face);
    for (bool grown = true; grown;) {
        grown = false;
        for (auto& c : cands) {
            if (c.used || c.t1 < a.t0 - kLinTol || c.t0 > a.t1 + kLinTol) continue;
            c.used = true;
            group.push_back(c.f);
            a.t0 = std::min(a.t0, c.t0);
            a.t1 = std::max(a.t1, c.t1);
            grown = true;
        }
    }

    BRepClass3d_SolidClassifier cls(a.solid);
    a.info.diameter = 2.0 * a.r;
    a.info.depth = a.t1 - a.t0;
    a.info.openStart = endIsOpen(cls, a.O, a.D, a.t0, -1.0, a.r);
    a.info.openEnd = endIsOpen(cls, a.O, a.D, a.t1, +1.0, a.r);
    a.info.axis = gp_Ax1(a.O.Translated(gp_Vec(a.D) * a.t0), a.D);
    a.info.faces = group;
    return {true, {}};
}

// Faces de fond d'un trou borgne : voisines du trou, entièrement dans son rayon, au-delà de l'extrémité borgne.
void collectBottomFaces(const Analysis& a, std::vector<TopoDS_Face>& out) {
    vlc::occ::ShapeListMap edgeFaces;
    TopExp::MapShapesAndAncestors(a.solid, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
    vlc::occ::ShapeIndexedMap inGroup;
    for (const auto& f : a.info.faces) inGroup.Add(f);

    auto qualifies = [&](const TopoDS_Face& f) {
        vlc::occ::ShapeIndexedMap verts;
        TopExp::MapShapes(f, TopAbs_VERTEX, verts);
        if (verts.Extent() == 0) return false;
        bool beyondStart = true, beyondEnd = true;
        for (int i = 1; i <= verts.Extent(); ++i) {
            const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(verts(i)));
            if (distanceToAxis(p, a.O, a.D) > a.r + 10 * kLinTol) return false;
            const double t = gp_Vec(a.O, p).Dot(gp_Vec(a.D));
            if (t > a.t0 + 10 * kLinTol) beyondStart = false;
            if (t < a.t1 - 10 * kLinTol) beyondEnd = false;
        }
        return (beyondStart && !a.info.openStart) || (beyondEnd && !a.info.openEnd);
    };

    // Parcours en largeur : le fond peut comporter plusieurs faces (cône + petit plat, etc.).
    std::vector<TopoDS_Face> frontier(a.info.faces.begin(), a.info.faces.end());
    while (!frontier.empty()) {
        const TopoDS_Face cur = frontier.back();
        frontier.pop_back();
        for (TopExp_Explorer ex(cur, TopAbs_EDGE); ex.More(); ex.Next()) {
            const int idx = edgeFaces.FindIndex(ex.Current());
            if (idx == 0) continue;
            for (vlc::occ::ShapeList::Iterator it(edgeFaces(idx)); it.More(); it.Next()) {
                const TopoDS_Face f = TopoDS::Face(it.Value());
                if (inGroup.Contains(f) || !qualifies(f)) continue;
                inGroup.Add(f);
                out.push_back(f);
                frontier.push_back(f);
            }
        }
    }
}

// Remet le solide modifié à sa place dans la pièce.
TopoDS_Shape rebuildPart(const TopoDS_Shape& part, const TopoDS_Shape& oldSolid, const TopoDS_Shape& newSolid) {
    int solids = 0;
    for (TopExp_Explorer ex(part, TopAbs_SOLID); ex.More(); ex.Next()) ++solids;
    if (solids <= 1) return newSolid;
    BRep_Builder b;
    TopoDS_Compound c;
    b.MakeCompound(c);
    for (TopExp_Explorer ex(part, TopAbs_SOLID); ex.More(); ex.Next())
        b.Add(c, ex.Current().IsSame(oldSolid) ? newSolid : ex.Current());
    return c;
}

} // namespace

IoResult analyseHole(const TopoDS_Shape& part, const TopoDS_Face& face, HoleInfo& out) {
    try {
        Analysis a;
        const IoResult r = analyse(part, face, a);
        if (r.ok) out = a.info;
        return r;
    } catch (const Standard_Failure& e) {
        return fail(trf("Erreur OpenCASCADE : %1", {e.GetMessageString() ? std::string(e.GetMessageString()) : tr("inconnue")}));
    }
}

IoResult analyseCylinder(const TopoDS_Shape& part, const TopoDS_Face& face, HoleInfo& out) {
    try {
        Analysis a;
        const IoResult r = analyse(part, face, a, true);
        if (r.ok) out = a.info;
        return r;
    } catch (const Standard_Failure& e) {
        return fail(trf("Erreur OpenCASCADE : %1", {e.GetMessageString() ? std::string(e.GetMessageString()) : tr("inconnue")}));
    }
}

IoResult resizeHole(const TopoDS_Shape& part, const TopoDS_Face& face, double newDiameter,
                    TopoDS_Shape& out, HoleInfo* before) {
    try {
        Analysis a;
        IoResult r = analyse(part, face, a);
        if (!r.ok) return r;
        if (before) *before = a.info;
        if (newDiameter <= 10 * kLinTol) return fail(tr("Le diamètre doit être strictement positif."));
        const double newR = 0.5 * newDiameter;
        if (std::abs(newR - a.r) < kLinTol) return fail(tr("Le trou a déjà ce diamètre."));

        TopoDS_Shape base = a.solid;
        if (newR < a.r) {
            // Réduction : on rebouche d'abord le trou en supprimant ses faces (et celles du fond s'il est borgne).
            std::vector<TopoDS_Face> toRemove = a.info.faces;
            collectBottomFaces(a, toRemove);
            BRepAlgoAPI_Defeaturing df;
            df.SetShape(a.solid);
            for (const auto& f : toRemove) df.AddFaceToRemove(f);
            df.SetRunParallel(true);
            df.SetToFillHistory(false);
            df.Build();
            if (!df.IsDone() || df.Shape().IsNull())
                return fail(tr("Impossible de reboucher le trou avant de le réduire (forme de trou non prise en charge : "
                            "lamage, chanfrein ou intersection avec un autre trou)."));
            base = df.Shape();
        }

        // Outil : cylindre au nouveau rayon, prolongé au-delà des extrémités débouchantes.
        const double L = 2.0 * diagonalOf(a.solid) + 10.0;
        const double tStart = a.info.openStart ? a.t0 - L : a.t0;
        const double tEnd = a.info.openEnd ? a.t1 + L : a.t1;
        const gp_Ax2 ax(a.O.Translated(gp_Vec(a.D) * tStart), a.D);
        const TopoDS_Shape tool = BRepPrimAPI_MakeCylinder(ax, newR, tEnd - tStart).Shape();

        TopoDS_Shape result;
        r = combine(base, tool, BoolOp::Cut, result);
        if (!r.ok) return r;
        if (!BRepCheck_Analyzer(result).IsValid())
            return fail(tr("La modification du trou a produit une géométrie invalide ; la pièce n'a pas été modifiée."));
        out = rebuildPart(part, a.solid, result);
        return {true, {}};
    } catch (const Standard_Failure& e) {
        return fail(trf("Erreur OpenCASCADE : %1", {e.GetMessageString() ? std::string(e.GetMessageString()) : tr("inconnue")}));
    }
}

namespace {
double volumeOf(const TopoDS_Shape& s) {
    GProp_GProps g;
    BRepGProp::VolumeProperties(s, g);
    return g.Mass();
}
} // namespace

IoResult moveHole(const TopoDS_Shape& part, const TopoDS_Face& face, const gp_Vec& delta,
                  TopoDS_Shape& out, HoleInfo* before) {
    try {
        Analysis a;
        IoResult r = analyse(part, face, a);
        if (!r.ok) return r;
        if (before) *before = a.info;
        // Seule la composante perpendiculaire à l'axe déplace le trou.
        const gp_Vec move = delta - gp_Vec(a.D) * delta.Dot(gp_Vec(a.D));
        if (move.Magnitude() < kLinTol) return fail(tr("Déplacement nul (la composante le long de l'axe du trou est ignorée)."));

        std::vector<TopoDS_Face> toRemove = a.info.faces;
        collectBottomFaces(a, toRemove);
        BRepAlgoAPI_Defeaturing df;
        df.SetShape(a.solid);
        for (const auto& f : toRemove) df.AddFaceToRemove(f);
        df.SetRunParallel(true);
        df.SetToFillHistory(false);
        df.Build();
        if (!df.IsDone() || df.Shape().IsNull())
            return fail(tr("Impossible de reboucher le trou avant de le déplacer (forme de trou non prise en charge : "
                        "lamage, chanfrein ou intersection avec un autre trou)."));
        const TopoDS_Shape base = df.Shape();

        const double L = 2.0 * diagonalOf(a.solid) + 10.0;
        const double tStart = a.info.openStart ? a.t0 - L : a.t0;
        const double tEnd = a.info.openEnd ? a.t1 + L : a.t1;
        const gp_Ax2 ax(a.O.Translated(move + gp_Vec(a.D) * tStart), a.D);
        const TopoDS_Shape tool = BRepPrimAPI_MakeCylinder(ax, a.r, tEnd - tStart).Shape();

        TopoDS_Shape result;
        r = combine(base, tool, BoolOp::Cut, result);
        if (!r.ok) return r;
        if (volumeOf(base) - volumeOf(result) < 1e-6 * std::max(1.0, volumeOf(base)))
            return fail(tr("À cette position, le trou ne traverse aucune matière : la pièce n'a pas été modifiée."));
        if (!BRepCheck_Analyzer(result).IsValid())
            return fail(tr("Le déplacement du trou a produit une géométrie invalide ; la pièce n'a pas été modifiée."));
        out = rebuildPart(part, a.solid, result);
        return {true, {}};
    } catch (const Standard_Failure& e) {
        return fail(trf("Erreur OpenCASCADE : %1", {e.GetMessageString() ? std::string(e.GetMessageString()) : tr("inconnue")}));
    }
}

} // namespace cao::geom
