#include "Assembly.h"
#include "Document.h"
#include "NumFormat.h"
#include "geom/Text.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Circ.hxx>
#include <gp_Lin.hxx>
#include <math_Jacobi.hxx>
#include <math_Matrix.hxx>
#include <math_Vector.hxx>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <Standard_Failure.hxx>
#include <gp_Ax1.hxx>
#include <gp_Cone.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Mat.hxx>
#include <gp_XYZ.hxx>

namespace cao::geom {

namespace {
IoResult ok() { return {true, {}}; }
IoResult fail(std::string m) { return {false, std::move(m)}; }
constexpr double kPi = 3.14159265358979323846;
constexpr double kTol = 1e-6;   // écart accepté (mm)

int indexOfPart(const std::vector<Part>& parts, unsigned id) {
    for (size_t i = 0; i < parts.size(); ++i)
        if (parts[i].id == id) return int(i);
    return -1;
}

// Géométrie d'un élément désigné : plan (point, normale extérieure), axe (point, direction ; rayon d'un cylindre ou
// d'un cercle) ou point. Bêta 0.14 : arête droite (Line), arête circulaire (Circle : axe passant par le centre, de
// direction la normale du cercle ; son centre sert de point), sommet (Point).
enum class GeoKind { Plane, Cylinder, Cone, Line, Circle, Point };
struct Geo {
    GeoKind kind = GeoKind::Plane;
    gp_XYZ p;
    gp_XYZ d;
    double r = 0;
    // Bêta 0.16 (contraintes mécaniques) : direction de repère perpendiculaire à l'axe, entraînée par la pièce (u), et
    // la même dans la position de départ (u0) ; point de départ (p0).
    gp_XYZ u, u0, p0;
    bool axis() const { return kind == GeoKind::Cylinder || kind == GeoKind::Cone || kind == GeoKind::Line || kind == GeoKind::Circle; }
    bool point() const { return kind == GeoKind::Point; }
    bool plane() const { return kind == GeoKind::Plane; }
};

bool geoOfFace(const TopoDS_Face& f, Geo& out) {
    try {
        BRepAdaptor_Surface s(f, true);
        switch (s.GetType()) {
        case GeomAbs_Plane: {
            const FaceRef r = faceRef(f);
            out.kind = GeoKind::Plane;
            out.p = r.center.XYZ();
            out.d = r.dir.XYZ();
            return true;
        }
        case GeomAbs_Cylinder: {
            const gp_Cylinder c = s.Cylinder();
            out.kind = GeoKind::Cylinder;
            out.p = c.Axis().Location().XYZ();
            out.d = c.Axis().Direction().XYZ();
            out.r = c.Radius();
            return true;
        }
        case GeomAbs_Cone: {
            const gp_Ax1 a = s.Cone().Axis();
            out.kind = GeoKind::Cone;
            out.p = a.Location().XYZ();
            out.d = a.Direction().XYZ();
            return true;
        }
        default: return false;
        }
    } catch (const Standard_Failure&) {
        return false;
    }
}

bool geoOfEdge(const TopoDS_Edge& e, Geo& out) {
    try {
        BRepAdaptor_Curve c(e);
        switch (c.GetType()) {
        case GeomAbs_Line: {
            const gp_Lin l = c.Line();
            out.kind = GeoKind::Line;
            out.p = c.Value((c.FirstParameter() + c.LastParameter()) / 2).XYZ();
            out.d = l.Direction().XYZ();
            return true;
        }
        case GeomAbs_Circle: {
            const gp_Circ ci = c.Circle();
            out.kind = GeoKind::Circle;
            out.p = ci.Location().XYZ();
            out.d = ci.Axis().Direction().XYZ();
            out.r = ci.Radius();
            return true;
        }
        default: return false;
        }
    } catch (const Standard_Failure&) {
        return false;
    }
}

bool geoOf(const TopoDS_Shape& s, Geo& out) {
    if (s.IsNull()) return false;
    switch (s.ShapeType()) {
    case TopAbs_FACE: return geoOfFace(TopoDS::Face(s), out);
    case TopAbs_EDGE: return geoOfEdge(TopoDS::Edge(s), out);
    case TopAbs_VERTEX:
        out.kind = GeoKind::Point;
        out.p = BRep_Tool::Pnt(TopoDS::Vertex(s)).XYZ();
        out.d = gp_XYZ(0, 0, 1);
        return true;
    default: return false;
    }
}

bool resolveFace(const Part& part, const FaceRef& ref, TopoDS_Face& face) {
    if (part.shape.IsNull()) return false;
    int missing = 0;
    const std::vector<TopoDS_Face> faces = findFaces(part.shape, {ref}, &missing);
    if (missing || faces.size() != 1) return false;
    face = faces[0];
    return true;
}

gp_XYZ perpendicular(const gp_XYZ& n);

bool resolve(const Part& part, const MateRef& ref, Geo& out) {
    if (part.shape.IsNull()) return false;
    bool good = false;
    if (ref.kind == MateRefKind::Face) {
        TopoDS_Face f;
        good = resolveFace(part, ref.face, f) && geoOfFace(f, out);
    } else {
        good = geoOf(findMateElement(part.shape, ref), out);
    }
    if (good) {
        out.u = out.u0 = perpendicular(out.d);
        out.p0 = out.p;
    }
    return good;
}

// Angle (radians) dont la pièce a tourné autour de l'axe de g depuis la position de départ.
double turned(const Geo& g) {
    const gp_XYZ c = g.u0.Crossed(g.u);
    return std::atan2(c.Dot(g.d), g.u0.Dot(g.u));
}

// Paire rangée : le point d'abord, puis l'axe, puis le plan (les écarts sont écrits pour cet ordre).
int rankOf(const Geo& g) { return g.point() ? 0 : g.axis() ? 1 : 2; }

// La paire de géométries convient-elle au type ?
bool fits(MateType t, const Geo& a, const Geo& b) {
    switch (t) {
    case MateType::Coincident:
    case MateType::Distance: return true;   // plans, axes, points : toutes les paires (bêta 0.14)
    case MateType::Concentric: return a.axis() && b.axis();
    case MateType::Parallel: return !a.point() && !b.point();
    case MateType::Angle: return !a.point() && !b.point() && a.axis() == b.axis();
    case MateType::Tangent:
        return (a.kind == GeoKind::Cylinder && b.kind == GeoKind::Cylinder) || (a.kind == GeoKind::Plane && b.kind == GeoKind::Cylinder) ||
               (a.kind == GeoKind::Cylinder && b.kind == GeoKind::Plane);
    case MateType::Gear: return a.axis() && b.axis() && a.kind != GeoKind::Line && b.kind != GeoKind::Line;
    case MateType::RackPinion:
        return (a.axis() && a.kind != GeoKind::Line && b.kind == GeoKind::Line) || (b.axis() && b.kind != GeoKind::Line && a.kind == GeoKind::Line);
    }
    return false;
}

// Sens indéterminé (deux solutions d'orientation) : les deux sont essayés par le solveur.
bool ambiguous(MateType t, const Geo& a, const Geo& b) {
    switch (t) {
    case MateType::Coincident:
    case MateType::Distance: return a.axis() && b.axis();   // deux axes : parallèles dans un sens ou dans l'autre
    case MateType::Concentric: return true;
    case MateType::Parallel: return a.axis() == b.axis();
    case MateType::Angle: return a.axis();
    case MateType::Tangent: return a.axis() && b.axis();
    default: return false;
    }
}

// Écarts d'une contrainte (en mm ; directions multipliées par la longueur L de l'ensemble). « sgn » (+1 / -1) :
// sens retenu des directions quand il est indéterminé ; l'écart d_b - sgn d_a n'a pas de point plat à 90°
// (contrairement au produit vectoriel).
// Bornes (bêta 0.14) : écart nul tant que la grandeur mesurée q est dans [lo, hi].
double bounded(double q, double lo, double hi) { return q < lo ? q - lo : q > hi ? q - hi : 0.0; }

void residuals(MateType type, double value, bool flip, const Geo& a0, const Geo& b0, double L, std::vector<double>& r,
               double sgn = 1, const Mate* lim = nullptr) {
    const bool swap = (type == MateType::Coincident || type == MateType::Distance) && rankOf(b0) < rankOf(a0);
    const Geo& a = swap ? b0 : a0;
    const Geo& b = swap ? a0 : b0;
    const bool limited = lim && lim->limited && (type == MateType::Distance || type == MateType::Angle);
    auto push3 = [&r](const gp_XYZ& v) {
        r.push_back(v.X());
        r.push_back(v.Y());
        r.push_back(v.Z());
    };
    switch (type) {
    case MateType::Concentric:
        push3((b.d - a.d * sgn) * L);
        push3((b.p - a.p).Crossed(a.d));
        return;
    case MateType::Parallel:
        if (a.axis() == b.axis()) push3((b.d - a.d * sgn) * L);
        else r.push_back(a.d.Dot(b.d) * L);   // axe parallèle au plan : perpendiculaire à sa normale
        return;
    case MateType::Angle:
        if (limited) {   // angle entre les bornes : écart en radians, ramené en mm
            const double q = std::acos(std::clamp(sgn * a.d.Dot(b.d), -1.0, 1.0));
            r.push_back(bounded(q, lim->min * kPi / 180.0, lim->max * kPi / 180.0) * L);
            return;
        }
        if (const double c = std::cos(value * kPi / 180.0); std::abs(c) > 1 - 1e-12) {   // 0° ou 180° : parallélisme
            push3((b.d - a.d * (sgn * c)) * L);
            return;
        }
        r.push_back((sgn * a.d.Dot(b.d) - std::cos(value * kPi / 180.0)) * L);
        return;
    case MateType::Gear: {   // bêta 0.16 : rotations liées, b mesurée autour d'un axe orienté comme celui de a
        const double s = a.d.Dot(b.d) < -1e-9 ? -1.0 : 1.0;
        const double ta = turned(a), tb = s * turned(b);
        r.push_back((tb + (flip ? -value : value) * ta) * L);
        return;
    }
    case MateType::RackPinion: {   // avance de la crémaillère = rayon primitif × rotation du pignon
        const Geo& pin = a.kind == GeoKind::Line ? b : a;
        const Geo& rack = a.kind == GeoKind::Line ? a : b;
        const double travel = (rack.p - rack.p0).Dot(rack.d);
        r.push_back(travel - (flip ? -value : value) * turned(pin));
        return;
    }
    case MateType::Tangent: {
        if (a.axis() && b.axis()) {   // deux cylindres : axes parallèles, entraxe = somme (ou différence) des rayons
            push3((b.d - a.d * sgn) * L);
            const double gap = (b.p - a.p).Crossed(a.d).Modulus();
            r.push_back(gap - (flip ? std::abs(a.r - b.r) : a.r + b.r));
            return;
        }
        const Geo& pl = a.axis() ? b : a;
        const Geo& cy = a.axis() ? a : b;
        r.push_back(cy.d.Dot(pl.d) * L);   // axe parallèle au plan
        r.push_back((cy.p - pl.p).Dot(pl.d) - (flip ? -cy.r : cy.r));
        return;
    }
    case MateType::Coincident:
    case MateType::Distance:
        break;
    }
    // Distance mesurée q -> écart (valeur visée, bornes, ou 0 pour une coïncidence).
    auto dist = [&](double q) {
        if (type == MateType::Coincident) r.push_back(q);
        else if (limited) r.push_back(bounded(q, lim->min, lim->max));
        else r.push_back(q - value);
    };
    if (a.plane() && b.plane()) {   // deux plans : normales opposées (ou de même sens si flip), écart le long de a
        push3(flip ? (a.d - b.d) * L : (a.d + b.d) * L);
        dist((b.p - a.p).Dot(a.d));
        return;
    }
    if (a.point() && b.point()) {
        if (type == MateType::Coincident) push3(b.p - a.p);
        else dist((b.p - a.p).Modulus());
        return;
    }
    if (a.point() && b.plane()) {   // point sur le plan (ou à distance, du côté de la normale)
        dist((a.p - b.p).Dot(b.d));
        return;
    }
    if (a.point() && b.axis()) {    // point sur l'axe (ou à distance de l'axe)
        const gp_XYZ v = (a.p - b.p).Crossed(b.d);
        if (type == MateType::Coincident) push3(v);
        else dist(v.Modulus());
        return;
    }
    if (a.axis() && b.plane()) {    // axe dans le plan (ou parallèle, à distance)
        r.push_back(a.d.Dot(b.d) * L);
        dist((a.p - b.p).Dot(b.d));
        return;
    }
    // Deux axes : confondus (coïncidence), ou parallèles à distance.
    push3((b.d - a.d * sgn) * L);
    const gp_XYZ v = (b.p - a.p).Crossed(a.d);
    if (type == MateType::Coincident) push3(v);
    else dist(v.Modulus());
}


// Angle visé (radians) entre les directions, quand la contrainte en impose un ; -1 sinon. Sert à sortir d'un départ
// sur un point plat (directions confondues ou opposées, où la dérivée de l'écart d'orientation est nulle).
double targetAngle(MateType type, double value, bool flip, const Geo& a, const Geo& b, double sgn) {
    switch (type) {
    case MateType::Coincident:
    case MateType::Distance:
        if (a.plane() && b.plane()) return flip ? 0.0 : kPi;
        if ((a.axis() && b.plane()) || (a.plane() && b.axis())) return kPi / 2;
        return -1;
    case MateType::Parallel: return a.axis() != b.axis() ? kPi / 2 : -1;
    case MateType::Tangent: return a.axis() != b.axis() ? kPi / 2 : -1;
    case MateType::Angle: {
        const double al = value * kPi / 180.0;
        return sgn > 0 ? al : kPi - al;
    }
    default: return -1;
    }
}

// Rotation de vecteur w (angle = |w|, formule de Rodrigues).
gp_Mat rotationOf(const gp_XYZ& w) {
    const double a = w.Modulus();
    gp_Mat m(1, 0, 0, 0, 1, 0, 0, 0, 1);
    if (a < 1e-300) return m;
    const gp_XYZ k = w / a;
    const gp_Mat K(0, -k.Z(), k.Y(), k.Z(), 0, -k.X(), -k.Y(), k.X(), 0);
    gp_Mat K2 = K;
    K2.Multiply(K);
    m.Add(K.Multiplied(std::sin(a)));
    m.Add(K2.Multiplied(1 - std::cos(a)));
    return m;
}

gp_XYZ perpendicular(const gp_XYZ& n) {
    const gp_XYZ t = std::abs(n.X()) < 0.9 ? gp_XYZ(1, 0, 0) : gp_XYZ(0, 1, 0);
    gp_XYZ p = n.Crossed(t);
    return p / p.Modulus();
}

// Système linéaire dense (n petit) : élimination de Gauss avec pivot partiel. Faux si singulier.
bool solveLinear(std::vector<double> A, std::vector<double> b, int n, std::vector<double>& x) {
    for (int c = 0; c < n; ++c) {
        int piv = c;
        for (int r = c + 1; r < n; ++r)
            if (std::abs(A[size_t(r * n + c)]) > std::abs(A[size_t(piv * n + c)])) piv = r;
        if (std::abs(A[size_t(piv * n + c)]) < 1e-300) return false;
        if (piv != c) {
            for (int k = 0; k < n; ++k) std::swap(A[size_t(c * n + k)], A[size_t(piv * n + k)]);
            std::swap(b[size_t(c)], b[size_t(piv)]);
        }
        for (int r = c + 1; r < n; ++r) {
            const double f = A[size_t(r * n + c)] / A[size_t(c * n + c)];
            if (f == 0) continue;
            for (int k = c; k < n; ++k) A[size_t(r * n + k)] -= f * A[size_t(c * n + k)];
            b[size_t(r)] -= f * b[size_t(c)];
        }
    }
    x.assign(size_t(n), 0);
    for (int r = n - 1; r >= 0; --r) {
        double s = b[size_t(r)];
        for (int k = r + 1; k < n; ++k) s -= A[size_t(r * n + k)] * x[size_t(k)];
        x[size_t(r)] = s / A[size_t(r * n + r)];
    }
    return true;
}

double maxAbs(const std::vector<double>& v) {
    double m = 0;
    for (double x : v) m = std::max(m, std::abs(x));
    return m;
}
double sumSq(const std::vector<double>& v) {
    double s = 0;
    for (double x : v) s += x * x;
    return s;
}

} // namespace

const char* mateTypeName(MateType t) {
    switch (t) {
    case MateType::Coincident: return GT_NOOP("Coïncidence");
    case MateType::Distance: return GT_NOOP("Distance");
    case MateType::Concentric: return GT_NOOP("Concentricité");
    case MateType::Parallel: return GT_NOOP("Parallélisme");
    case MateType::Angle: return GT_NOOP("Angle");
    case MateType::Tangent: return GT_NOOP("Tangence");
    case MateType::Gear: return GT_NOOP("Engrenage");
    case MateType::RackPinion: return GT_NOOP("Pignon-crémaillère");
    }
    return "?";
}

IoResult checkMateFace(MateType t, const TopoDS_Face& face) {
    try {
        BRepAdaptor_Surface s(face, true);
        const GeomAbs_SurfaceType k = s.GetType();
        switch (t) {
        case MateType::Concentric:
            if (k != GeomAbs_Cylinder && k != GeomAbs_Cone)
                return fail(tr("Concentricité : choisissez une face cylindrique ou conique (alésage, arbre, perçage)."));
            break;
        case MateType::Coincident:
        case MateType::Distance:
            if (k != GeomAbs_Plane) return fail(tr("Coïncidence et distance : choisissez une face plane."));
            break;
        case MateType::Parallel:
        case MateType::Angle:
            if (k != GeomAbs_Plane && k != GeomAbs_Cylinder && k != GeomAbs_Cone)
                return fail(tr("Parallélisme et angle : choisissez une face plane, cylindrique ou conique."));
            break;
        case MateType::Tangent:
            if (k != GeomAbs_Plane && k != GeomAbs_Cylinder)
                return fail(tr("Tangence : choisissez une face plane ou cylindrique."));
            break;
        case MateType::Gear:
        case MateType::RackPinion:
            if (k != GeomAbs_Cylinder && k != GeomAbs_Cone)
                return fail(tr("Engrenage : choisissez une face cylindrique ou conique (ou une arête circulaire) de la roue ; "
                               "pour la crémaillère, une arête droite dans le sens de sa course."));
            break;
        }
    } catch (const Standard_Failure&) {
        return fail(tr("Face illisible."));
    }
    return ok();
}

IoResult checkMatePair(MateType t, const TopoDS_Face& fa, const TopoDS_Face& fb) {
    for (const TopoDS_Face* f : {&fa, &fb})
        if (IoResult r = checkMateFace(t, *f); !r.ok) return r;
    Geo a, b;
    if (!geoOfFace(fa, a) || !geoOfFace(fb, b)) return fail(tr("Face illisible."));
    if (fits(t, a, b)) return ok();
    if (t == MateType::Angle) return fail(tr("Angle : choisissez deux faces planes, ou deux faces cylindriques ou coniques."));
    if (t == MateType::Tangent) return fail(tr("Tangence : il faut au moins une face cylindrique (cylindre sur plan, ou deux cylindres)."));
    if (t == MateType::RackPinion) return fail(tr("Pignon-crémaillère : une face cylindrique du pignon et une arête droite de la crémaillère."));
    return fail(tr("Ces deux faces ne conviennent pas à cette contrainte."));
}

FaceRef mateEdgeRef(const TopoDS_Edge& edge) {
    FaceRef r;
    try {
        GProp_GProps g;
        BRepGProp::LinearProperties(edge, g);
        r.area = g.Mass();
        BRepAdaptor_Curve c(edge);
        r.center = c.Value((c.FirstParameter() + c.LastParameter()) / 2);
        if (c.GetType() == GeomAbs_Line) {
            r.type = 1;
            r.dir = c.Line().Direction();
        } else if (c.GetType() == GeomAbs_Circle) {
            r.type = 2;
            r.center = c.Circle().Location();
            r.dir = c.Circle().Axis().Direction();
        }
    } catch (const Standard_Failure&) {
    }
    return r;
}

FaceRef mateVertexRef(const TopoDS_Vertex& v) {
    FaceRef r;
    r.center = BRep_Tool::Pnt(v);
    return r;
}

TopoDS_Shape findMateElement(const TopoDS_Shape& shape, const MateRef& ref) {
    if (shape.IsNull()) return {};
    if (ref.kind == MateRefKind::Face) {
        int missing = 0;
        const std::vector<TopoDS_Face> f = findFaces(shape, {ref.face}, &missing);
        return missing || f.size() != 1 ? TopoDS_Shape() : TopoDS_Shape(f[0]);
    }
    Bnd_Box bb;
    BRepBndLib::Add(shape, bb);
    const double tol = std::max(1e-4, 1e-6 * (bb.IsVoid() ? 1.0 : std::sqrt(bb.SquareExtent())));
    TopTools_IndexedMapOfShape map;
    TopExp::MapShapes(shape, ref.kind == MateRefKind::Edge ? TopAbs_EDGE : TopAbs_VERTEX, map);
    // 1. Élément inchangé : même point (et même longueur, même type pour une arête) ; le plus proche.
    // 2. Sinon, arête du même type et de même direction, ou sommet : le seul, ou nettement le plus proche
    //    (pièce modifiée, comme pour les faces).
    int best = -1, near1 = -1;
    double bestD = 1e300, d1 = 1e300, d2 = 1e300;
    for (int i = 1; i <= map.Extent(); ++i) {
        const FaceRef c = ref.kind == MateRefKind::Edge ? mateEdgeRef(TopoDS::Edge(map(i))) : mateVertexRef(TopoDS::Vertex(map(i)));
        if (ref.kind == MateRefKind::Edge && c.type != ref.face.type) continue;
        if (ref.kind == MateRefKind::Edge && c.type != 0 && !c.dir.IsParallel(ref.face.dir, 1e-6)) continue;
        const double d = c.center.Distance(ref.face.center);
        const bool sameLen = ref.kind == MateRefKind::Vertex || std::abs(c.area - ref.face.area) <= 1e-3 * std::max(ref.face.area, 1e-9);
        if (d <= 10 * tol && sameLen && d < bestD) {
            bestD = d;
            best = i;
        }
        if (d < d1) {
            d2 = d1;
            d1 = d;
            near1 = i;
        } else if (d < d2) {
            d2 = d;
        }
    }
    if (best < 0 && near1 > 0 && (d2 > 1e299 || d1 * 3 < d2)) best = near1;
    return best < 0 ? TopoDS_Shape() : map(best);
}

double mateElementRadius(const TopoDS_Shape& element) {
    Geo g;
    return geoOf(element, g) && (g.kind == GeoKind::Cylinder || g.kind == GeoKind::Circle) ? g.r : 0.0;
}

MateRef mateRefOf(unsigned part, const TopoDS_Shape& element) {
    MateRef r;
    r.part = part;
    if (element.IsNull()) return r;
    switch (element.ShapeType()) {
    case TopAbs_EDGE: r.kind = MateRefKind::Edge; r.face = mateEdgeRef(TopoDS::Edge(element)); break;
    case TopAbs_VERTEX: r.kind = MateRefKind::Vertex; r.face = mateVertexRef(TopoDS::Vertex(element)); break;
    default: r.face = faceRef(TopoDS::Face(element)); break;
    }
    return r;
}

IoResult checkMateElement(MateType t, const TopoDS_Shape& element) {
    if (element.IsNull()) return fail(tr("Élément illisible."));
    if (element.ShapeType() == TopAbs_FACE) return checkMateFace(t, TopoDS::Face(element));
    Geo g;
    if (!geoOf(element, g)) return fail(tr("Arête non prise en charge : choisissez une arête droite ou circulaire."));
    switch (t) {
    case MateType::Coincident:
    case MateType::Distance: return ok();
    case MateType::Concentric:
        if (!g.axis()) return fail(tr("Concentricité : choisissez une face cylindrique ou conique, ou une arête droite ou circulaire."));
        return ok();
    case MateType::Parallel:
    case MateType::Angle:
        if (g.point()) return fail(tr("Parallélisme et angle : un sommet n'a pas de direction ; choisissez une face ou une arête."));
        return ok();
    case MateType::Tangent: return fail(tr("Tangence : choisissez une face plane ou cylindrique."));
    case MateType::Gear:
        if (!g.axis() || g.kind == GeoKind::Line) return fail(tr("Engrenage : choisissez une face cylindrique ou conique, ou une arête circulaire."));
        return ok();
    case MateType::RackPinion:
        if (!g.axis()) return fail(tr("Pignon-crémaillère : une face cylindrique ou une arête circulaire du pignon, une arête droite de la crémaillère."));
        return ok();
    }
    return ok();
}

IoResult checkMateElements(MateType t, const TopoDS_Shape& ea, const TopoDS_Shape& eb) {
    if (!ea.IsNull() && !eb.IsNull() && ea.ShapeType() == TopAbs_FACE && eb.ShapeType() == TopAbs_FACE)
        return checkMatePair(t, TopoDS::Face(ea), TopoDS::Face(eb));
    for (const TopoDS_Shape* e : {&ea, &eb})
        if (IoResult r = checkMateElement(t, *e); !r.ok) return r;
    Geo a, b;
    if (!geoOf(ea, a) || !geoOf(eb, b)) return fail(tr("Élément illisible."));
    if (fits(t, a, b)) return ok();
    if (t == MateType::Angle) return fail(tr("Angle : choisissez deux plans, ou deux axes (faces cylindriques, arêtes droites ou circulaires)."));
    if (t == MateType::RackPinion) return fail(tr("Pignon-crémaillère : une face cylindrique du pignon et une arête droite de la crémaillère."));
    return fail(tr("Ces deux éléments ne conviennent pas à cette contrainte."));
}

bool usesMatesBeta14(const std::vector<Mate>& mates) {
    for (const Mate& m : mates)
        if (m.limited || m.a.kind != MateRefKind::Face || m.b.kind != MateRefKind::Face) return true;
    return false;
}

bool usesMatesBeta16(const std::vector<Mate>& mates) {
    return std::any_of(mates.begin(), mates.end(), [](const Mate& m) { return m.type == MateType::Gear || m.type == MateType::RackPinion; });
}

bool currentMateValue(const std::vector<Part>& parts, const Mate& m, double& out) {
    const int ia = indexOfPart(parts, m.a.part), ib = indexOfPart(parts, m.b.part);
    if (ia < 0 || ib < 0) return false;
    Geo a, b;
    if (!resolve(parts[size_t(ia)], m.a, a) || !resolve(parts[size_t(ib)], m.b, b) || !fits(m.type, a, b)) return false;
    if (m.type == MateType::Angle) {
        out = std::acos(std::clamp(a.d.Dot(b.d), -1.0, 1.0)) * 180.0 / kPi;
        return true;
    }
    if (m.type != MateType::Distance) return false;
    std::vector<double> r;
    const double sgn = ambiguous(m.type, a, b) && a.d.Dot(b.d) < 0 ? -1 : 1;
    residuals(MateType::Distance, 0.0, m.flip, a, b, 1.0, r, sgn);
    if (r.empty()) return false;
    out = r.back();
    return true;
}

double currentMateAngle(const TopoDS_Face& fa, const TopoDS_Face& fb) {
    Geo a, b;
    if (!geoOfFace(fa, a) || !geoOfFace(fb, b)) return -1;
    return std::acos(std::clamp(a.d.Dot(b.d), -1.0, 1.0)) * 180.0 / kPi;
}

int refreshMateRefs(const std::vector<Part>& parts, std::vector<Mate>& mates) {
    int n = 0;
    for (Mate& m : mates)
        for (MateRef* r : {&m.a, &m.b}) {
            const int i = indexOfPart(parts, r->part);
            if (i < 0) continue;
            const TopoDS_Shape f = findMateElement(parts[size_t(i)].shape, *r);
            if (f.IsNull()) continue;
            const FaceRef now = mateRefOf(r->part, f).face;
            if (now.center.Distance(r->face.center) > 1e-9 || std::abs(now.area - r->face.area) > 1e-9 || !now.dir.IsEqual(r->face.dir, 1e-12)) {
                r->face = now;
                ++n;
            }
        }
    return n;
}

FaceRef transformedRef(const FaceRef& r, const gp_Trsf& t) {
    FaceRef o = r;
    o.center = r.center.Transformed(t);
    if (r.type != 0 && r.type != 4) o.dir = r.dir.Transformed(t);
    return o;
}

void transformMateRefs(std::vector<Mate>& mates, unsigned partId, const gp_Trsf& t) {
    for (Mate& m : mates) {
        if (m.a.part == partId) m.a.face = transformedRef(m.a.face, t);
        if (m.b.part == partId) m.b.face = transformedRef(m.b.face, t);
    }
}

int dropMatesOf(std::vector<Mate>& mates, unsigned partId) {
    const size_t before = mates.size();
    mates.erase(std::remove_if(mates.begin(), mates.end(), [partId](const Mate& m) { return m.a.part == partId || m.b.part == partId; }),
                mates.end());
    return int(before - mates.size());
}

namespace {
double assemblySize(const std::vector<Part>& parts, const std::vector<int>& which) {
    Bnd_Box bb;
    for (int i : which)
        if (!parts[size_t(i)].shape.IsNull()) BRepBndLib::Add(parts[size_t(i)].shape, bb);
    if (bb.IsVoid()) return 1;
    return std::max(1.0, std::sqrt(bb.SquareExtent()));
}
} // namespace

double mateError(const std::vector<Part>& parts, const Mate& m) {
    const int ia = indexOfPart(parts, m.a.part), ib = indexOfPart(parts, m.b.part);
    if (ia < 0 || ib < 0) return -1;
    Geo a, b;
    if (!resolve(parts[size_t(ia)], m.a, a) || !resolve(parts[size_t(ib)], m.b, b)) return -1;
    if (!fits(m.type, a, b)) return -1;
    const double L = assemblySize(parts, {ia, ib});
    double best = 1e300;
    for (double sgn : {1.0, -1.0}) {   // sens indéterminé : le meilleur des deux
        if (sgn < 0 && !ambiguous(m.type, a, b)) break;
        std::vector<double> r;
        residuals(m.type, m.value, m.flip, a, b, L, r, sgn, &m);
        best = std::min(best, maxAbs(r));
    }
    return best;
}

namespace {
// Glisser (dragWithMates) ou analyse des degrés de liberté (mateDof) : options du résolveur commun.
struct SolveOpts {
    int drag = -1;          // pièce tirée à la souris (jamais la référence de son groupe)
    gp_XYZ grab, target;    // point saisi de la pièce, point visé
    DofReport* dof = nullptr;   // non nul : analyse seulement, rien n'est résolu
};

// Rang numérique d'une matrice symétrique positive (valeurs propres au-dessus de tol · la plus grande, au moins tol).
int symRank(const math_Matrix& M, double tol, math_Matrix* vecs = nullptr, math_Vector* vals = nullptr) {
    math_Jacobi J(M);
    if (!J.IsDone()) return 0;
    double mx = 0;
    for (int i = M.LowerRow(); i <= M.UpperRow(); ++i) mx = std::max(mx, J.Value(i));
    int rank = 0;
    for (int i = M.LowerRow(); i <= M.UpperRow(); ++i)
        if (J.Value(i) > tol * std::max(1.0, mx)) ++rank;
    if (vecs) *vecs = J.Vectors();
    if (vals) *vals = J.Values();
    return rank;
}

IoResult solveCore(const std::vector<Part>& parts, const std::vector<Mate>& mates, MateSolve& out, const SolveOpts& opt) {
    out = MateSolve{};
    // Contraintes utilisables : pièces et éléments retrouvés, éléments du bon type.
    struct Eq {
        int mate, pa, pb;
        Geo a, b;
        double sgn = 1;   // sens indéterminé (concentricité…) : directions de même sens (+1) ou opposées (-1)
    };
    std::vector<Eq> eqs;
    for (size_t k = 0; k < mates.size(); ++k) {
        const Mate& m = mates[k];
        Eq e{int(k), indexOfPart(parts, m.a.part), indexOfPart(parts, m.b.part), {}, {}, 1};
        if (e.pa < 0 || e.pb < 0 || e.pa == e.pb || !resolve(parts[size_t(e.pa)], m.a, e.a) ||
            !resolve(parts[size_t(e.pb)], m.b, e.b) || !fits(m.type, e.a, e.b)) {
            out.broken.push_back(int(k));
            continue;
        }
        e.sgn = ambiguous(m.type, e.a, e.b) && e.a.d.Dot(e.b.d) < 0 ? -1 : 1;
        eqs.push_back(e);
    }
    const int np = int(parts.size());
    if (opt.drag >= 0) {
        if (opt.drag >= np) return fail(tr("Pièce introuvable."));
        if (parts[size_t(opt.drag)].fixed) return fail(tr("Cette pièce est fixée : elle ne peut pas être déplacée."));
    }

    // Groupes de pièces reliées ; pièces fixes.
    std::vector<int> group(static_cast<size_t>(np));
    for (int i = 0; i < np; ++i) group[size_t(i)] = i;
    auto find = [&](int i) {
        while (group[size_t(i)] != i) i = group[size_t(i)] = group[size_t(group[size_t(i)])];
        return i;
    };
    std::vector<bool> involved(static_cast<size_t>(np), false);
    for (const Eq& e : eqs) {
        involved[size_t(e.pa)] = involved[size_t(e.pb)] = true;
        group[size_t(find(e.pa))] = find(e.pb);
    }
    if (opt.drag >= 0 && !involved[size_t(opt.drag)]) {   // pièce libre : simple translation
        gp_Trsf T;
        T.SetTranslation(gp_Vec(opt.target - opt.grab));
        out.moves.emplace_back(opt.drag, T);
        return ok();
    }
    if (opt.drag >= 0) {
        // Glisser : seules les pièces reliées à la pièce tirée sans passer par une pièce fixe sont concernées ;
        // les autres ne bougent pas (deux pièces posées sur le même bâti fixe sont indépendantes).
        std::vector<int> mg(static_cast<size_t>(np));
        for (int i = 0; i < np; ++i) mg[size_t(i)] = i;
        auto mfind = [&](int i) {
            while (mg[size_t(i)] != i) i = mg[size_t(i)] = mg[size_t(mg[size_t(i)])];
            return i;
        };
        for (const Eq& e : eqs)
            if (!parts[size_t(e.pa)].fixed && !parts[size_t(e.pb)].fixed) mg[size_t(mfind(e.pa))] = mfind(e.pb);
        const int g = mfind(opt.drag);
        auto mine = [&](int p) { return !parts[size_t(p)].fixed && mfind(p) == g; };
        eqs.erase(std::remove_if(eqs.begin(), eqs.end(), [&](const Eq& e) { return !mine(e.pa) && !mine(e.pb); }), eqs.end());
        std::fill(involved.begin(), involved.end(), false);
        for (int i = 0; i < np; ++i) group[size_t(i)] = i;
        for (const Eq& e : eqs) {
            involved[size_t(e.pa)] = involved[size_t(e.pb)] = true;
            group[size_t(find(e.pa))] = find(e.pb);
        }
    }
    std::map<int, bool> groupFixed;
    for (int i = 0; i < np; ++i)
        if (involved[size_t(i)] && parts[size_t(i)].fixed) groupFixed[find(i)] = true;
    std::vector<int> var(static_cast<size_t>(np), -1);   // rang de la pièce dans les inconnues, -1 : immobile
    std::vector<int> movers;
    std::map<int, bool> anchored;
    std::vector<bool> isRef(static_cast<size_t>(np), false);
    for (int i = 0; i < np; ++i) {
        if (!involved[size_t(i)] || parts[size_t(i)].fixed) continue;
        const int g = find(i);
        if (!groupFixed[g] && !anchored[g] && i != opt.drag) {   // première pièce d'un groupe sans pièce fixée : référence
            anchored[g] = true;
            isRef[size_t(i)] = true;
            continue;
        }
        var[size_t(i)] = int(movers.size());
        movers.push_back(i);
    }
    if (opt.dof) {
        DofReport& rep = *opt.dof;
        rep = DofReport{};
        for (int i = 0; i < np; ++i) {
            PartDof d;
            d.part = i;
            d.fixed = parts[size_t(i)].fixed;
            d.reference = isRef[size_t(i)];
            d.constrained = involved[size_t(i)];
            if (d.fixed || d.reference) d.dof = d.rotations = d.translations = 0;
            rep.parts.push_back(d);
        }
    }
    if (eqs.empty()) return ok();
    std::vector<int> all;
    for (int i = 0; i < np; ++i)
        if (involved[size_t(i)]) all.push_back(i);
    const double L = assemblySize(parts, all);
    std::vector<gp_XYZ> center(static_cast<size_t>(np));
    for (int i : movers) {
        Bnd_Box bb;
        BRepBndLib::Add(parts[size_t(i)].shape, bb);
        double x0, y0, z0, x1, y1, z1;
        bb.Get(x0, y0, z0, x1, y1, z1);
        center[size_t(i)] = gp_XYZ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
    }
    const int n = 6 * int(movers.size());

    // Position d'une géométrie de la pièce p pour les inconnues X (rotation w = X / L autour du centre, translation).
    auto place = [&](const std::vector<double>& X, int p, const Geo& g) {
        const int v = var[size_t(p)];
        if (v < 0) return g;
        const size_t o = size_t(6 * v);
        const gp_Mat R = rotationOf(gp_XYZ(X[o], X[o + 1], X[o + 2]) / L);
        const gp_XYZ c = center[size_t(p)], t(X[o + 3], X[o + 4], X[o + 5]);
        Geo r = g;
        r.p = (g.p - c).Multiplied(R) + c + t;
        r.d = g.d.Multiplied(R);
        r.u = g.u.Multiplied(R);
        return r;
    };
    using Resid = std::function<std::vector<double>(const std::vector<double>&)>;
    const Resid resid = [&](const std::vector<double>& X) {
        std::vector<double> r;
        for (const Eq& e : eqs) {
            const Mate& m = mates[size_t(e.mate)];
            residuals(m.type, m.value, m.flip, place(X, e.pa, e.a), place(X, e.pb, e.b), L, r, e.sgn, &m);
        }
        return r;
    };
    // Jacobienne par différences centrées (m lignes, n colonnes, rangée par lignes).
    auto jacobian = [&](const Resid& f, const std::vector<double>& X, size_t m) {
        const int n = int(X.size());
        std::vector<double> J(m * size_t(n));
        for (int j = 0; j < n; ++j) {
            std::vector<double> Xp = X, Xm = X;
            const double h = 1e-6 * std::max(1.0, std::abs(X[size_t(j)]));
            Xp[size_t(j)] += h;
            Xm[size_t(j)] -= h;
            const std::vector<double> rp = f(Xp), rm = f(Xm);
            for (size_t i = 0; i < m; ++i) J[i * size_t(n) + size_t(j)] = (rp[i] - rm[i]) / (2 * h);
        }
        return J;
    };

    // Degrés de liberté : noyau de la jacobienne des contraintes, dans la position actuelle.
    if (opt.dof) {
        DofReport& rep = *opt.dof;
        if (n > 0) {
            const std::vector<double> X(size_t(n), 0.0);
            // Lignes de chaque contrainte dans la jacobienne.
            std::vector<std::pair<size_t, size_t>> rows;
            {
                std::vector<double> r;
                for (const Eq& e : eqs) {
                    const size_t from = r.size();
                    const Mate& mt = mates[size_t(e.mate)];
                    residuals(mt.type, mt.value, mt.flip, e.a, e.b, L, r, e.sgn, &mt);
                    rows.emplace_back(from, r.size());
                }
            }
            const size_t m = resid(X).size();
            const std::vector<double> J = jacobian(resid, X, m);
            // J^T J, sans les lignes [skipFrom, skipTo).
            auto normal = [&](size_t skipFrom, size_t skipTo) {
                math_Matrix A(1, n, 1, n, 0.0);
                for (int a = 0; a < n; ++a)
                    for (int b = a; b < n; ++b) {
                        double sum = 0;
                        for (size_t i = 0; i < m; ++i)
                            if (i < skipFrom || i >= skipTo) sum += J[i * size_t(n) + size_t(a)] * J[i * size_t(n) + size_t(b)];
                        A(a + 1, b + 1) = A(b + 1, a + 1) = sum;
                    }
                return A;
            };
            const math_Matrix A = normal(0, 0);
            math_Matrix V(1, n, 1, n);
            math_Vector ev(1, n);
            const int rank = symRank(A, 1e-9, &V, &ev);
            // Contrainte redondante : sans elle, les mouvements possibles sont les mêmes. Une borne non atteinte ne
            // retire rien par nature (elle sert d'arrêt) : elle n'est pas signalée.
            for (size_t k = 0; k < eqs.size(); ++k) {
                const Mate& mt = mates[size_t(eqs[k].mate)];
                if (mt.limited && (mt.type == MateType::Distance || mt.type == MateType::Angle) && rows[k].second > rows[k].first) {
                    const size_t i = rows[k].second - 1;   // ligne de la grandeur bornée (la dernière)
                    bool active = false;
                    for (int j = 0; j < n && !active; ++j) active = std::abs(J[i * size_t(n) + size_t(j)]) > 1e-9;
                    if (!active) continue;
                }
                if (symRank(normal(rows[k].first, rows[k].second), 1e-9) == rank) rep.redundantMates.push_back(eqs[k].mate);
            }
            double mx = 0;
            for (int i = 1; i <= n; ++i) mx = std::max(mx, ev(i));
            std::vector<int> nul;   // colonnes de V formant le noyau
            for (int i = 1; i <= n; ++i)
                if (ev(i) <= 1e-9 * std::max(1.0, mx)) nul.push_back(i);
            for (int p : movers) {
                const int o = 6 * var[size_t(p)];
                // Rang des mouvements libres de la pièce (6 composantes), puis de leur seule partie rotation.
                auto rankRows = [&](int first, int count) {
                    if (nul.empty()) return 0;
                    math_Matrix G(1, count, 1, count, 0.0);
                    for (int a = 0; a < count; ++a)
                        for (int b = 0; b < count; ++b) {
                            double sum = 0;
                            for (int c : nul) sum += V(o + first + a + 1, c) * V(o + first + b + 1, c);
                            G(a + 1, b + 1) = sum;
                        }
                    return symRank(G, 1e-6);
                };
                PartDof& d = rep.parts[size_t(p)];
                d.dof = rankRows(0, 6);
                d.rotations = rankRows(0, 3);
                d.translations = d.dof - d.rotations;
            }
        }
        if (n == 0)   // toutes les pièces immobiles : chaque contrainte est en trop
            for (const Eq& e : eqs) rep.redundantMates.push_back(e.mate);
        rep.redundant = int(rep.redundantMates.size());
        return ok();
    }

    // Une résolution (Levenberg-Marquardt) à partir de X0, jusqu'à ce que le plus grand écart passe sous « stop ».
    struct Run {
        std::vector<double> X;
        double f = 1e300;
        int it = 0;
    };
    auto lm = [&](const Resid& f, std::vector<double> X, double stop, int maxIt) {
        const int n = int(X.size());
        std::vector<double> r = f(X);
        double fx = sumSq(r);
        double lambda = 1e-6;
        int it = 0;
        for (; it < maxIt && n > 0 && maxAbs(r) > stop; ++it) {
            const size_t m = r.size();
            const std::vector<double> J = jacobian(f, X, m);
            std::vector<double> A(size_t(n * n), 0.0), g(size_t(n), 0.0);
            for (int a = 0; a < n; ++a) {
                for (size_t i = 0; i < m; ++i) g[size_t(a)] += J[i * size_t(n) + size_t(a)] * r[i];
                for (int b = a; b < n; ++b) {
                    double sum = 0;
                    for (size_t i = 0; i < m; ++i) sum += J[i * size_t(n) + size_t(a)] * J[i * size_t(n) + size_t(b)];
                    A[size_t(a * n + b)] = A[size_t(b * n + a)] = sum;
                }
            }
            bool improved = false;
            while (lambda < 1e12) {
                std::vector<double> M = A, d, rhs(static_cast<size_t>(n));
                for (int a = 0; a < n; ++a) {
                    M[size_t(a * n + a)] += lambda;   // Levenberg : pas de norme minimale, les pièces bougent le moins possible
                    rhs[size_t(a)] = -g[size_t(a)];
                }
                if (!solveLinear(M, rhs, n, d)) { lambda *= 10; continue; }
                std::vector<double> Xn = X;
                for (int a = 0; a < n; ++a) Xn[size_t(a)] += d[size_t(a)];
                const std::vector<double> rn = f(Xn);
                const double fn = sumSq(rn);
                if (fn < fx) {
                    const bool tiny = fx - fn < 1e-14 * std::max(1.0, fx);
                    X = Xn;
                    r = rn;
                    fx = fn;
                    lambda = std::max(lambda / 10, 1e-12);
                    improved = !tiny;
                    break;
                }
                lambda *= 10;
            }
            if (!improved) break;
        }
        return Run{X, fx, it};
    };
    auto expandT = [&](const std::vector<double>& Y) {   // translations seules -> inconnues complètes
        std::vector<double> X(size_t(n), 0.0);
        for (size_t k = 0; k < movers.size(); ++k)
            for (size_t j = 0; j < 3; ++j) X[6 * k + 3 + j] = Y[3 * k + j];
        return X;
    };
    auto run = [&]() {
        std::vector<double> X(size_t(n), 0.0);
        // Départ sur un point plat (directions confondues ou opposées alors qu'un autre angle est visé, par exemple
        // faces à retourner d'un demi-tour) : la pièce est tournée d'abord de l'écart d'angle, autour d'une
        // perpendiculaire.
        for (const Eq& e : eqs) {
            const Mate& m = mates[size_t(e.mate)];
            const Geo a = place(X, e.pa, e.a), b = place(X, e.pb, e.b);
            if (m.limited && (m.type == MateType::Distance || m.type == MateType::Angle)) continue;
            const double target = targetAngle(m.type, m.value, m.flip, a, b, e.sgn);
            if (target < 0) continue;
            const double dot = a.d.Dot(b.d);
            if (std::abs(dot) < 0.999) continue;
            const double now = dot > 0 ? 0.0 : kPi;
            if (std::abs(now - target) < 1e-3) continue;
            const int p = var[size_t(e.pb)] >= 0 ? e.pb : e.pa;
            const int v = var[size_t(p)];
            if (v < 0) continue;
            const size_t o = size_t(6 * v);
            if (X[o] != 0 || X[o + 1] != 0 || X[o + 2] != 0) continue;
            const gp_XYZ w = perpendicular(p == e.pb ? b.d : a.d) * (std::abs(target - now) * L);
            X[o] = w.X(); X[o + 1] = w.Y(); X[o + 2] = w.Z();
        }
        // D'abord sans rotation : si les contraintes se satisfont par une simple translation (sommet sur sommet,
        // pose sur un plan…), la pièce ne tourne pas du tout.
        bool flat = true;
        for (double v : X) flat = flat && v == 0;
        if (flat) {
            const Resid tf = [&](const std::vector<double>& Y) { return resid(expandT(Y)); };
            const Run t = lm(tf, std::vector<double>(size_t(n / 2), 0.0), kTol * 0.1, 300);
            if (maxAbs(tf(t.X)) <= kTol * 0.5) return Run{expandT(t.X), t.f, t.it};
        }
        return lm(resid, X, kTol * 0.1, 300);
    };
    Run best;
    if (opt.drag >= 0) {
        // 1. Le point saisi va vers la cible, les contraintes pesant beaucoup plus lourd ; 2. les contraintes sont
        // remises exactement en place à partir de là (déplacement minimal).
        constexpr double W = 1e3;
        Geo grab;
        grab.kind = GeoKind::Point;
        grab.p = opt.grab;
        const Resid soft = [&](const std::vector<double>& X) {
            std::vector<double> r = resid(X);
            for (double& v : r) v *= W;
            const gp_XYZ q = place(X, opt.drag, grab).p - opt.target;
            r.push_back(q.X());
            r.push_back(q.Y());
            r.push_back(q.Z());
            return r;
        };
        const Run first = lm(soft, std::vector<double>(size_t(n), 0.0), 1e-9, 80);
        best = lm(resid, first.X, kTol * 0.1, 300);
        best.it += first.it;
    } else {
        // Sens des axes des concentricités : les deux sont essayés (un axe de vis n'a pas de sens imposé, la
        // coïncidence de la tête décide) ; on garde la solution qui satisfait tout en bougeant le moins (au plus 2^5).
        std::vector<size_t> conc;
        for (size_t k = 0; k < eqs.size(); ++k)
            if (ambiguous(mates[size_t(eqs[k].mate)].type, eqs[k].a, eqs[k].b) && conc.size() < 5) conc.push_back(k);
        std::vector<double> start(conc.size());
        for (size_t j = 0; j < conc.size(); ++j) start[j] = eqs[conc[j]].sgn;
        std::vector<double> bestSgn(start);
        bool bestOk = false;
        double bestMotion = 1e300;
        for (unsigned combo = 0; combo < (1u << conc.size()); ++combo) {
            for (size_t j = 0; j < conc.size(); ++j) eqs[conc[j]].sgn = (combo >> j) & 1u ? -start[j] : start[j];
            Run rr = run();
            const bool okRun = maxAbs(resid(rr.X)) <= kTol * 0.5;
            const double motion = sumSq(rr.X);
            if ((okRun && (!bestOk || motion < bestMotion - 1e-9)) || (!bestOk && !okRun && rr.f < best.f)) {
                best = rr;
                bestOk = okRun;
                bestMotion = motion;
                for (size_t j = 0; j < conc.size(); ++j) bestSgn[j] = eqs[conc[j]].sgn;
            }
        }
        for (size_t j = 0; j < conc.size(); ++j) eqs[conc[j]].sgn = bestSgn[j];
    }
    const std::vector<double> X = best.X.empty() ? std::vector<double>(size_t(n), 0.0) : best.X;
    out.iterations = best.it;

    // Mouvements rigides, puis contrôle sur les vraies géométries déplacées.
    std::vector<gp_Trsf> moves(static_cast<size_t>(np));
    for (int p : movers) {
        const size_t o = size_t(6 * var[size_t(p)]);
        const gp_Mat R = rotationOf(gp_XYZ(X[o], X[o + 1], X[o + 2]) / L);
        const gp_XYZ c = center[size_t(p)], t(X[o + 3], X[o + 4], X[o + 5]);
        const gp_XYZ tr = c + t - c.Multiplied(R);
        gp_Trsf T;
        T.SetValues(R(1, 1), R(1, 2), R(1, 3), tr.X(), R(2, 1), R(2, 2), R(2, 3), tr.Y(), R(3, 1), R(3, 2), R(3, 3), tr.Z());
        moves[size_t(p)] = T;
    }
    for (const Eq& e : eqs) {
        const Mate& m = mates[size_t(e.mate)];
        Geo a = e.a, b = e.b;
        for (Geo* g : {&a, &b}) {
            const gp_Trsf& T = moves[size_t(g == &a ? e.pa : e.pb)];
            gp_Pnt p(g->p);
            p.Transform(T);
            g->p = p.XYZ();
            gp_Vec d(g->d);
            d.Transform(T);
            g->d = d.XYZ();
            gp_Vec u(g->u);   // repère de rotation (contraintes mécaniques, bêta 0.16)
            u.Transform(T);
            g->u = u.XYZ();
        }
        std::vector<double> rr;
        residuals(m.type, m.value, m.flip, a, b, L, rr, e.sgn, &m);
        const double err = maxAbs(rr);
        out.maxError = std::max(out.maxError, err);
        if (err > kTol) out.unsatisfied.push_back(e.mate);
    }
    if (!out.unsatisfied.empty()) {
        std::string names;
        for (int k : out.unsatisfied) {
            if (!names.empty()) names += ", ";
            names += mates[size_t(k)].name.empty() ? tr(mateTypeName(mates[size_t(k)].type)) : mates[size_t(k)].name;
        }
        return fail(trf("Contraintes incompatibles ou impossibles à satisfaire ensemble : %1 (écart restant %2 mm). "
                        "Vérifiez les faces choisies, les distances, ou retournez une coïncidence.",
                        {names, fixedNumber(out.maxError, 4)}));
    }
    for (int p : movers) {
        const gp_Trsf& T = moves[size_t(p)];
        bool identity = true;
        const double eps = opt.drag >= 0 ? 1e-9 : 1e-12;   // glisser : les pièces entraînées sans raison ne bougent pas
        for (int i = 1; i <= 3; ++i)
            for (int j = 1; j <= 4; ++j)
                if (std::abs(T.Value(i, j) - (i == j ? 1.0 : 0.0)) > eps) identity = false;
        if (!identity) out.moves.emplace_back(p, T);
    }
    return ok();
}
} // namespace

IoResult solveMates(const std::vector<Part>& parts, const std::vector<Mate>& mates, MateSolve& out) {
    return solveCore(parts, mates, out, {});
}

IoResult dragWithMates(const std::vector<Part>& parts, const std::vector<Mate>& mates, int dragPart, const gp_Pnt& grab,
                       const gp_Pnt& target, MateSolve& out) {
    SolveOpts o;
    o.drag = dragPart;
    o.grab = grab.XYZ();
    o.target = target.XYZ();
    if (dragPart < 0) return fail(tr("Pièce introuvable."));
    return solveCore(parts, mates, out, o);
}

IoResult mateDof(const std::vector<Part>& parts, const std::vector<Mate>& mates, DofReport& out) {
    SolveOpts o;
    o.dof = &out;
    MateSolve s;
    return solveCore(parts, mates, s, o);
}

} // namespace cao::geom
