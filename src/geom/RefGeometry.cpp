#include "RefGeometry.h"
#include "geom/Text.h"

#include <algorithm>
#include <cmath>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <gp_Circ.hxx>
#include <gp_Cone.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Torus.hxx>
#include <BRep_Tool.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <GeomAPI_ProjectPointOnCurve.hxx>
#include <Geom_Curve.hxx>
#include <Standard_Failure.hxx>
#include <gp_Ax1.hxx>
#include <gp_Pln.hxx>
#include <gp_Vec.hxx>

namespace cao::geom {
namespace {

IoResult ok() { return {true, {}}; }
IoResult fail(std::string m) { return {false, std::move(m)}; }

gp_Vec nrm(const Frame3& f) { return gp_Vec(f.nx, f.ny, f.nz); }
gp_Vec xax(const Frame3& f) { return gp_Vec(f.xx, f.xy, f.xz); }
gp_Pnt org(const Frame3& f) { return gp_Pnt(f.ox, f.oy, f.oz); }

Frame3 makeFrame(const gp_Pnt& o, const gp_Vec& n, const gp_Vec& x) {
    Frame3 f;
    f.ox = o.X(); f.oy = o.Y(); f.oz = o.Z();
    f.nx = n.X(); f.ny = n.Y(); f.nz = n.Z();
    f.xx = x.X(); f.xy = x.Y(); f.xz = x.Z();
    return f;
}

// Un axe perpendiculaire à n (le plus proche de X, sinon de Y).
gp_Vec perpendicular(const gp_Vec& n) {
    gp_Vec x = gp_Vec(1, 0, 0) - n * n.X();
    if (x.Magnitude() < 1e-6) x = gp_Vec(0, 1, 0) - n * n.Y();
    return x.Normalized();
}

bool edgeCurve(const TopoDS_Edge& e, BRepAdaptor_Curve& c) {
    if (e.IsNull() || BRep_Tool::Degenerated(e)) return false;
    double f, l;
    if (BRep_Tool::Curve(e, f, l).IsNull()) return false;
    c.Initialize(e);
    return true;
}

} // namespace

bool normalizeFrame(Frame3& f) {
    gp_Vec n = nrm(f);
    if (n.Magnitude() < 1e-12) return false;
    n.Normalize();
    gp_Vec x = xax(f) - n * xax(f).Dot(n);
    x = x.Magnitude() < 1e-9 ? perpendicular(n) : x.Normalized();
    f = makeFrame(org(f), n, x);
    return true;
}

bool planeOfFace(const TopoDS_Face& face, Frame3& out) {
    if (face.IsNull()) return false;
    try {
        BRepAdaptor_Surface s(face, Standard_False);
        if (s.GetType() != GeomAbs_Plane) return false;
        const gp_Pln pl = s.Plane();
        const gp_Ax3& ax = pl.Position();
        gp_Vec n(ax.Direction());
        if (!ax.Direct()) n.Reverse();                 // repère indirect : la normale de la surface est X ^ Y
        if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
        // Origine : centre de la face (plus parlant que l'origine de la surface, souvent loin de la pièce).
        double u0, u1, v0, v1;
        u0 = s.FirstUParameter(); u1 = s.LastUParameter(); v0 = s.FirstVParameter(); v1 = s.LastVParameter();
        const gp_Pnt c = s.Value(0.5 * (u0 + u1), 0.5 * (v0 + v1));
        out = makeFrame(c, n, gp_Vec(ax.XDirection()));
        return normalizeFrame(out);
    } catch (const Standard_Failure&) {
        return false;
    }
}

IoResult planeOffset(const Frame3& base, double distance, Frame3& out) {
    Frame3 b = base;
    if (!normalizeFrame(b)) return fail(tr("Plan de base invalide."));
    out = makeFrame(org(b).Translated(nrm(b) * distance), nrm(b), xax(b));
    return ok();
}

IoResult planeThreePoints(const gp_Pnt& a, const gp_Pnt& b, const gp_Pnt& c, Frame3& out) {
    const gp_Vec ab(a, b), ac(a, c);
    if (ab.Magnitude() < 1e-6 || ac.Magnitude() < 1e-6 || gp_Vec(b, c).Magnitude() < 1e-6)
        return fail(tr("Deux des trois points sont confondus."));
    gp_Vec n = ab ^ ac;
    if (n.Magnitude() < 1e-9 * ab.Magnitude() * ac.Magnitude() || n.Magnitude() < 1e-9)
        return fail(tr("Les trois points sont alignés : ils ne définissent pas un plan."));
    n.Normalize();
    // Sens : composante principale positive (plan horizontal -> normale vers le haut…).
    const double ax = std::abs(n.X()), ay = std::abs(n.Y()), az = std::abs(n.Z());
    const double main = az >= ax && az >= ay ? n.Z() : ay >= ax ? n.Y() : n.X();
    if (main < 0) n.Reverse();
    out = makeFrame(a, n, ab.Normalized());
    normalizeFrame(out);
    return ok();
}

IoResult planeMid(const Frame3& pa, const Frame3& pb, Frame3& out) {
    Frame3 a = pa, b = pb;
    if (!normalizeFrame(a) || !normalizeFrame(b)) return fail(tr("Plan invalide."));
    const gp_Vec n1 = nrm(a), n2 = nrm(b);
    const gp_Pnt o1 = org(a), o2 = org(b);
    const bool parallel = std::abs(n1.Dot(n2)) > std::cos(1e-4);   // moins de 0,006°
    if (parallel && std::abs(gp_Vec(o1, o2).Dot(n1)) < 1e-6) return fail(tr("Les deux plans sont confondus."));
    // Plan de symétrie : il échange les deux plans (n1 . (p - o1) = n2 . (p - o2)), donc normale n1 - n2. Deux faces
    // en vis-à-vis -> plan à mi-distance ; deux faces inclinées d'un toit -> plan vertical du faîte. Normales de
    // même sens (plans parallèles orientés pareil) : n1 . (p - o1) = -n2 . (p - o2), plan à mi-distance aussi.
    const bool same = n1.Dot(n2) > std::cos(1e-4);
    const gp_Vec N = same ? n1 + n2 : n1 - n2;
    const double c = same ? n1.Dot(gp_Vec(o1.XYZ())) + n2.Dot(gp_Vec(o2.XYZ())) : n1.Dot(gp_Vec(o1.XYZ())) - n2.Dot(gp_Vec(o2.XYZ()));
    const gp_Pnt m((o1.XYZ() + o2.XYZ()) * 0.5);
    const gp_Pnt o = m.Translated(N * ((c - N.Dot(gp_Vec(m.XYZ()))) / N.SquareMagnitude()));
    out = makeFrame(o, N.Normalized(), xax(a));
    normalizeFrame(out);
    return ok();
}

double edgeFractionAt(const TopoDS_Edge& edge, const gp_Pnt& p) {
    try {
        BRepAdaptor_Curve c;
        if (!edgeCurve(edge, c)) return 0.5;
        double f, l;
        const Handle(Geom_Curve) g = BRep_Tool::Curve(edge, f, l);
        // Courbe de l'arête dans son emplacement : point ramené dans le repère de la courbe.
        const gp_Pnt local = p.Transformed(edge.Location().Transformation().Inverted());
        GeomAPI_ProjectPointOnCurve proj(local, g, f, l);
        double u = proj.NbPoints() > 0 ? proj.LowerDistanceParameter() : 0.5 * (f + l);
        u = std::clamp(u, c.FirstParameter(), c.LastParameter());
        const double total = GCPnts_AbscissaPoint::Length(c);
        if (total < 1e-12) return 0.5;
        double t = GCPnts_AbscissaPoint::Length(c, c.FirstParameter(), u) / total;
        if (edge.Orientation() == TopAbs_REVERSED) t = 1.0 - t;
        return std::clamp(t, 0.0, 1.0);
    } catch (const Standard_Failure&) {
        return 0.5;
    }
}

IoResult planeNormalToEdge(const TopoDS_Edge& edge, double fraction, Frame3& out) {
    try {
        BRepAdaptor_Curve c;
        if (!edgeCurve(edge, c)) return fail(tr("Arête sans courbe (dégénérée)."));
        fraction = std::clamp(fraction, 0.0, 1.0);
        const bool rev = edge.Orientation() == TopAbs_REVERSED;
        const double t = rev ? 1.0 - fraction : fraction;   // fraction comptée dans le sens de l'arête
        const double total = GCPnts_AbscissaPoint::Length(c);
        if (total < 1e-9) return fail(tr("Arête de longueur nulle."));
        double u = c.FirstParameter();
        if (t >= 1.0) u = c.LastParameter();
        else if (t > 0.0) {
            GCPnts_AbscissaPoint ap(c, t * total, c.FirstParameter());
            if (!ap.IsDone()) return fail(tr("Point de l'arête introuvable."));
            u = ap.Parameter();
        }
        gp_Pnt p;
        gp_Vec d;
        c.D1(u, p, d);
        if (d.Magnitude() < 1e-12) return fail(tr("Tangente nulle en ce point de l'arête."));
        d.Normalize();
        if (rev) d.Reverse();
        out = makeFrame(p, d, perpendicular(d));
        return ok();
    } catch (const Standard_Failure& e) {
        return fail(trf("Erreur OpenCASCADE : %1", {e.GetMessageString() ? std::string(e.GetMessageString()) : std::string("?")}));
    }
}

IoResult planeAngledAboutLine(const Frame3& base, const gp_Pnt& p, const gp_Vec& dir, double angleDeg, Frame3& out) {
    Frame3 b = base;
    if (!normalizeFrame(b)) return fail(tr("Plan de base invalide."));
    if (dir.Magnitude() < 1e-12) return fail(tr("Axe de rotation invalide."));
    const gp_Vec d = dir.Normalized();
    if (std::abs(d.Dot(nrm(b))) > 1e-3)
        return fail(tr("L'axe doit être parallèle au plan de base (il sert d'axe de rotation dans ce plan)."));
    const gp_Vec n = nrm(b).Rotated(gp_Ax1(gp::Origin(), gp_Dir(d)), angleDeg * 3.14159265358979323846 / 180.0);
    out = makeFrame(p, n, d);
    normalizeFrame(out);
    return ok();
}

IoResult planeAngled(const Frame3& base, const TopoDS_Edge& lineEdge, double angleDeg, Frame3& out) {
    BRepAdaptor_Curve c;
    if (!edgeCurve(lineEdge, c) || c.GetType() != GeomAbs_Line) return fail(tr("Choisissez une arête droite (axe de rotation)."));
    const IoResult r = planeAngledAboutLine(base, c.Value(c.FirstParameter()), gp_Vec(c.Line().Direction()), angleDeg, out);
    if (!r.ok && r.message == tr("L'axe doit être parallèle au plan de base (il sert d'axe de rotation dans ce plan)."))
        return fail(tr("L'arête doit être parallèle au plan de base (elle sert d'axe de rotation dans ce plan)."));
    return r;
}

namespace {
template <class T>
std::string nextName(const std::vector<T>& v, const std::string& base) {
    for (int k = 1;; ++k) {
        const std::string n = base + " " + std::to_string(k);
        bool used = false;
        for (const T& p : v) used = used || p.name == n;
        if (!used) return n;
    }
}

void setAxis(RefAxis& a, const gp_Pnt& p, gp_Vec d) {
    d.Normalize();
    a.ox = p.X(); a.oy = p.Y(); a.oz = p.Z();
    a.dx = d.X(); a.dy = d.Y(); a.dz = d.Z();
}
} // namespace

std::string nextAxisName(const std::vector<RefAxis>& axes) { return nextName(axes, tr("Axe")); }
std::string nextPointName(const std::vector<RefPoint>& points) { return nextName(points, tr("Point")); }

IoResult axisTwoPoints(const gp_Pnt& a, const gp_Pnt& b, RefAxis& out) {
    if (a.Distance(b) < 1e-6) return fail(tr("Les deux points sont confondus."));
    setAxis(out, a, gp_Vec(a, b));
    return ok();
}

IoResult axisOfEdge(const TopoDS_Edge& edge, RefAxis& out) {
    BRepAdaptor_Curve c;
    if (!edgeCurve(edge, c)) return fail(tr("Arête sans courbe (dégénérée)."));
    switch (c.GetType()) {
    case GeomAbs_Line: {
        gp_Vec d(c.Line().Direction());
        if (edge.Orientation() == TopAbs_REVERSED) d.Reverse();
        setAxis(out, c.Value(c.FirstParameter()), d);
        return ok();
    }
    case GeomAbs_Circle: {
        const gp_Circ ci = c.Circle();
        setAxis(out, ci.Location(), gp_Vec(ci.Axis().Direction()));
        return ok();
    }
    default: return fail(tr("Arête ni droite ni circulaire : elle ne définit pas d'axe."));
    }
}

IoResult axisOfFace(const TopoDS_Face& face, RefAxis& out) {
    try {
        BRepAdaptor_Surface s(face, Standard_False);
        gp_Ax1 ax;
        switch (s.GetType()) {
        case GeomAbs_Cylinder: ax = s.Cylinder().Axis(); break;
        case GeomAbs_Cone: ax = s.Cone().Axis(); break;
        case GeomAbs_Torus: ax = s.Torus().Axis(); break;
        case GeomAbs_SurfaceOfRevolution: ax = s.AxeOfRevolution(); break;
        default: return fail(tr("Face sans axe : choisissez une face cylindrique, conique ou torique."));
        }
        // Point de l'axe : projection du centre de la face (axe affiché au droit de la face).
        GProp_GProps g;
        BRepGProp::SurfaceProperties(face, g);
        const gp_Vec d(ax.Direction());
        const gp_Pnt c = g.CentreOfMass();
        const gp_Pnt p = ax.Location().Translated(d * gp_Vec(ax.Location(), c).Dot(d));
        setAxis(out, p, d);
        return ok();
    } catch (const Standard_Failure&) {
        return fail(tr("Axe de la face introuvable."));
    }
}

IoResult axisTwoPlanes(const Frame3& pa, const Frame3& pb, RefAxis& out) {
    Frame3 a = pa, b = pb;
    if (!normalizeFrame(a) || !normalizeFrame(b)) return fail(tr("Plan invalide."));
    const gp_Vec n1 = nrm(a), n2 = nrm(b);
    const gp_Vec d = n1 ^ n2;
    if (d.Magnitude() < 1e-6) return fail(tr("Les deux plans sont parallèles : pas de droite d'intersection."));
    // Point de la droite : p = (c1 (n2 x d) + c2 (d x n1)) / |d|²  avec ci = ni . oi.
    const double c1 = n1.Dot(gp_Vec(org(a).XYZ())), c2 = n2.Dot(gp_Vec(org(b).XYZ()));
    const gp_Vec p = ((n2 ^ d) * c1 + (d ^ n1) * c2) / d.SquareMagnitude();
    setAxis(out, gp_Pnt(p.XYZ()), d);
    return ok();
}

TopoDS_Edge axisEdge(const RefAxis& axis, double half, const gp_Pnt& around) {
    gp_Vec d(axis.dx, axis.dy, axis.dz);
    d.Normalize();
    const gp_Pnt o(axis.ox, axis.oy, axis.oz);
    const gp_Pnt c = o.Translated(d * gp_Vec(o, around).Dot(d));
    return BRepBuilderAPI_MakeEdge(c.Translated(d * -half), c.Translated(d * half)).Edge();
}

IoResult pointCenterOfEdge(const TopoDS_Edge& edge, gp_Pnt& out) {
    BRepAdaptor_Curve c;
    if (!edgeCurve(edge, c)) return fail(tr("Arête sans courbe (dégénérée)."));
    if (c.GetType() == GeomAbs_Circle) {
        out = c.Circle().Location();
        return ok();
    }
    Frame3 f;
    if (IoResult r = planeNormalToEdge(edge, 0.5, f); !r.ok) return r;
    out = org(f);
    return ok();
}

IoResult pointCenterOfFace(const TopoDS_Face& face, gp_Pnt& out) {
    GProp_GProps g;
    BRepGProp::SurfaceProperties(face, g);
    if (g.Mass() < 1e-12) return fail(tr("Face d'aire nulle."));
    out = g.CentreOfMass();
    return ok();
}

IoResult planeNormalToAxis(const RefAxis& axis, const gp_Pnt& through, Frame3& out) {
    gp_Vec d(axis.dx, axis.dy, axis.dz);
    if (d.Magnitude() < 1e-12) return fail(tr("Axe invalide."));
    d.Normalize();
    out = makeFrame(through, d, perpendicular(d));
    return ok();
}

std::string nextPlaneName(const std::vector<RefPlane>& planes) {
    for (int k = 1;; ++k) {
        const std::string n = trf("Plan %1", {std::to_string(k)});
        bool used = false;
        for (const RefPlane& p : planes) used = used || p.name == n;
        if (!used) return n;
    }
}

} // namespace cao::geom
