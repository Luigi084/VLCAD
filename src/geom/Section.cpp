#include "geom/Section.h"

#include <cmath>

#include <BRepAlgoAPI_Common.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepGProp.hxx>
#include <BRep_Builder.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Mat.hxx>
#include <TopTools_ListOfShape.hxx>

namespace cao::geom {

namespace {

// Moment quadratique autour d'un axe de direction d passant par le centre de gravité : dᵀ·M·d, M étant la
// matrice d'inertie d'OpenCASCADE au centre de gravité (pour une surface : ∫(r²·δij − xi·xj) dA).
double axisMoment(const gp_Mat& m, const gp_Dir& d) {
    const double v[3] = {d.X(), d.Y(), d.Z()};
    double s = 0;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) s += v[i] * m.Value(i + 1, j + 1) * v[j];
    return s;
}

bool hasSolid(const TopoDS_Shape& s) {
    return TopExp_Explorer(s, TopAbs_SOLID).More();
}

} // namespace

SectionProps sectionOf(const TopoDS_Shape& shape, const gp_Pln& plane) {
    SectionProps r;
    if (shape.IsNull() || !hasSolid(shape)) return r;   // maillage ou coque ouverte : pas de matière définie
    Bnd_Box box;
    BRepBndLib::Add(shape, box);
    if (box.IsVoid()) return r;
    double x0, y0, z0, x1, y1, z1;
    box.Get(x0, y0, z0, x1, y1, z1);
    // Le plan coupe-t-il la boîte ? (distance signée des 8 coins)
    double dmin = 1e300, dmax = -1e300;
    const gp_Ax3& ax = plane.Position();
    for (int k = 0; k < 8; ++k) {
        const gp_Pnt c((k & 1) ? x1 : x0, (k & 2) ? y1 : y0, (k & 4) ? z1 : z0);
        const double d = gp_Vec(ax.Location(), c).Dot(gp_Vec(ax.Direction()));
        dmin = std::min(dmin, d);
        dmax = std::max(dmax, d);
    }
    if (dmin > 0 || dmax < 0) return r;
    // Face plane assez grande pour couvrir toute la pièce, centrée sur la projection du centre de la boîte.
    const gp_Pnt mid((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
    double u = 0, v = 0;
    {
        const gp_Vec w(ax.Location(), mid);
        u = w.Dot(gp_Vec(ax.XDirection()));
        v = w.Dot(gp_Vec(ax.YDirection()));
    }
    const double half = std::sqrt(box.SquareExtent()) * 0.6 + 1.0;
    try {
        const TopoDS_Face cutter = BRepBuilderAPI_MakeFace(plane, u - half, u + half, v - half, v + half).Face();
        TopTools_ListOfShape args, tools;
        args.Append(cutter);
        tools.Append(shape);
        BRepAlgoAPI_Common common;
        common.SetArguments(args);
        common.SetTools(tools);
        common.SetNonDestructive(Standard_True);   // les pièces d'un assemblage peuvent partager leur géométrie
        common.SetRunParallel(Standard_False);
        common.Build();
        if (!common.IsDone()) return r;
        const TopoDS_Shape res = common.Shape();
        BRep_Builder bb;
        TopoDS_Compound comp;
        bb.MakeCompound(comp);
        for (TopExp_Explorer ex(res, TopAbs_FACE); ex.More(); ex.Next()) {
            bb.Add(comp, ex.Current());
            ++r.faceCount;
        }
        if (r.faceCount == 0) return r;
        GProp_GProps props;
        BRepGProp::SurfaceProperties(comp, props);
        r.area = props.Mass();
        if (r.area <= 1e-12) return SectionProps{};
        r.faces = comp;
        r.centroid = props.CentreOfMass();
        const gp_Mat m = props.MatrixOfInertia();
        r.iu = axisMoment(m, plane.XAxis().Direction());
        r.iv = axisMoment(m, plane.YAxis().Direction());
        r.ip = axisMoment(m, plane.Axis().Direction());
        r.ok = true;
    } catch (const Standard_Failure&) {
        return SectionProps{};
    }
    return r;
}

SectionProps combineSections(const SectionProps* s, int count, const gp_Pln& plane) {
    SectionProps r;
    double a = 0, cx = 0, cy = 0, cz = 0;
    for (int i = 0; i < count; ++i) {
        if (!s[i].ok) continue;
        a += s[i].area;
        cx += s[i].centroid.X() * s[i].area;
        cy += s[i].centroid.Y() * s[i].area;
        cz += s[i].centroid.Z() * s[i].area;
        r.faceCount += s[i].faceCount;
    }
    if (a <= 0) return SectionProps{};
    r.ok = true;
    r.area = a;
    r.centroid = gp_Pnt(cx / a, cy / a, cz / a);
    const gp_Dir du = plane.XAxis().Direction(), dv = plane.YAxis().Direction();
    BRep_Builder bb;
    TopoDS_Compound comp;
    bb.MakeCompound(comp);
    for (int i = 0; i < count; ++i) {
        if (!s[i].ok) continue;
        bb.Add(comp, s[i].faces);
        const gp_Vec d(r.centroid, s[i].centroid);
        // Huygens : I = I_G + A·d², d = distance entre l'axe propre et l'axe commun (dans le plan, perpendiculaire à l'axe).
        const double dv_ = d.Dot(gp_Vec(dv)), du_ = d.Dot(gp_Vec(du));
        r.iu += s[i].iu + s[i].area * dv_ * dv_;
        r.iv += s[i].iv + s[i].area * du_ * du_;
    }
    r.ip = r.iu + r.iv;
    r.faces = comp;
    return r;
}

} // namespace cao::geom
