#include "Assembly.h"
#include "Document.h"
#include "NumFormat.h"
#include "geom/Text.h"

#include <algorithm>
#include <cmath>
#include <map>

#include <BRepAdaptor_Surface.hxx>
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

// Géométrie d'une face désignée : plan (point, normale extérieure) ou axe (point, direction ; rayon d'un cylindre).
enum class GeoKind { Plane, Cylinder, Cone };
struct Geo {
    GeoKind kind = GeoKind::Plane;
    gp_XYZ p;
    gp_XYZ d;
    double r = 0;
    bool axis() const { return kind != GeoKind::Plane; }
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

bool resolveFace(const Part& part, const FaceRef& ref, TopoDS_Face& face) {
    if (part.shape.IsNull()) return false;
    int missing = 0;
    const std::vector<TopoDS_Face> faces = findFaces(part.shape, {ref}, &missing);
    if (missing || faces.size() != 1) return false;
    face = faces[0];
    return true;
}

bool resolve(const Part& part, const FaceRef& ref, Geo& out) {
    TopoDS_Face f;
    return resolveFace(part, ref, f) && geoOfFace(f, out);
}

// La paire de géométries convient-elle au type ?
bool fits(MateType t, const Geo& a, const Geo& b) {
    switch (t) {
    case MateType::Coincident:
    case MateType::Distance: return !a.axis() && !b.axis();
    case MateType::Concentric: return a.axis() && b.axis();
    case MateType::Parallel: return true;
    case MateType::Angle: return a.axis() == b.axis();
    case MateType::Tangent:
        return (a.kind == GeoKind::Cylinder && b.kind == GeoKind::Cylinder) || (a.kind == GeoKind::Plane && b.kind == GeoKind::Cylinder) ||
               (a.kind == GeoKind::Cylinder && b.kind == GeoKind::Plane);
    }
    return false;
}

// Sens indéterminé (deux solutions d'orientation) : les deux sont essayés par le solveur.
bool ambiguous(MateType t, const Geo& a, const Geo& b) {
    switch (t) {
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
void residuals(MateType type, double value, bool flip, const Geo& a, const Geo& b, double L, std::vector<double>& r,
               double sgn = 1) {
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
        r.push_back((sgn * a.d.Dot(b.d) - std::cos(value * kPi / 180.0)) * L);
        return;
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
    push3(flip ? (a.d - b.d) * L : (a.d + b.d) * L);
    r.push_back((b.p - a.p).Dot(a.d) - (type == MateType::Distance ? value : 0.0));
}

// Angle visé (radians) entre les directions, quand la contrainte en impose un ; -1 sinon. Sert à sortir d'un départ
// sur un point plat (directions confondues ou opposées, où la dérivée de l'écart d'orientation est nulle).
double targetAngle(MateType type, double value, bool flip, const Geo& a, const Geo& b, double sgn) {
    switch (type) {
    case MateType::Coincident:
    case MateType::Distance: return flip ? 0.0 : kPi;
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
    return fail(tr("Ces deux faces ne conviennent pas à cette contrainte."));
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
            TopoDS_Face f;
            if (i < 0 || !resolveFace(parts[size_t(i)], r->face, f)) continue;
            const FaceRef now = faceRef(f);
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
    if (!resolve(parts[size_t(ia)], m.a.face, a) || !resolve(parts[size_t(ib)], m.b.face, b)) return -1;
    if (!fits(m.type, a, b)) return -1;
    const double L = assemblySize(parts, {ia, ib});
    double best = 1e300;
    for (double sgn : {1.0, -1.0}) {   // sens indéterminé : le meilleur des deux
        if (sgn < 0 && !ambiguous(m.type, a, b)) break;
        std::vector<double> r;
        residuals(m.type, m.value, m.flip, a, b, L, r, sgn);
        best = std::min(best, maxAbs(r));
    }
    return best;
}

IoResult solveMates(const std::vector<Part>& parts, const std::vector<Mate>& mates, MateSolve& out) {
    out = MateSolve{};
    // Contraintes utilisables : pièces et faces retrouvées, faces du bon type.
    struct Eq {
        int mate, pa, pb;
        Geo a, b;
        double sgn = 1;   // sens indéterminé (concentricité…) : directions de même sens (+1) ou opposées (-1)
    };
    std::vector<Eq> eqs;
    for (size_t k = 0; k < mates.size(); ++k) {
        const Mate& m = mates[k];
        Eq e{int(k), indexOfPart(parts, m.a.part), indexOfPart(parts, m.b.part), {}, {}, 1};
        if (e.pa < 0 || e.pb < 0 || e.pa == e.pb || !resolve(parts[size_t(e.pa)], m.a.face, e.a) ||
            !resolve(parts[size_t(e.pb)], m.b.face, e.b) || !fits(m.type, e.a, e.b)) {
            out.broken.push_back(int(k));
            continue;
        }
        e.sgn = ambiguous(m.type, e.a, e.b) && e.a.d.Dot(e.b.d) < 0 ? -1 : 1;
        eqs.push_back(e);
    }
    if (eqs.empty()) return ok();

    // Groupes de pièces reliées ; pièces fixes.
    const int np = int(parts.size());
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
    std::map<int, bool> groupFixed;
    for (int i = 0; i < np; ++i)
        if (involved[size_t(i)] && parts[size_t(i)].fixed) groupFixed[find(i)] = true;
    std::vector<int> var(static_cast<size_t>(np), -1);   // rang de la pièce dans les inconnues, -1 : immobile
    std::vector<int> movers;
    std::map<int, bool> anchored;
    for (int i = 0; i < np; ++i) {
        if (!involved[size_t(i)] || parts[size_t(i)].fixed) continue;
        const int g = find(i);
        if (!groupFixed[g] && !anchored[g]) {   // première pièce d'un groupe sans pièce fixée : référence
            anchored[g] = true;
            continue;
        }
        var[size_t(i)] = int(movers.size());
        movers.push_back(i);
    }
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
        return r;
    };
    auto resid = [&](const std::vector<double>& X) {
        std::vector<double> r;
        for (const Eq& e : eqs) {
            const Mate& m = mates[size_t(e.mate)];
            residuals(m.type, m.value, m.flip, place(X, e.pa, e.a), place(X, e.pb, e.b), L, r, e.sgn);
        }
        return r;
    };

    // Une résolution (Levenberg-Marquardt) pour un choix de sens des axes concentriques.
    struct Run {
        std::vector<double> X;
        double f = 1e300;
        int it = 0;
    };
    auto run = [&]() {
        std::vector<double> X(size_t(n), 0.0);
        // Départ sur un point plat (directions confondues ou opposées alors qu'un autre angle est visé, par exemple
        // faces à retourner d'un demi-tour) : la pièce est tournée d'abord de l'écart d'angle, autour d'une
        // perpendiculaire.
        for (const Eq& e : eqs) {
            const Mate& m = mates[size_t(e.mate)];
            const Geo a = place(X, e.pa, e.a), b = place(X, e.pb, e.b);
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

        std::vector<double> r = resid(X);
        double f = sumSq(r);
        double lambda = 1e-6;
        int it = 0;
        for (; it < 300 && n > 0 && maxAbs(r) > kTol * 0.1; ++it) {
            // Jacobienne par différences centrées.
            const size_t m = r.size();
            std::vector<double> J(m * size_t(n));
            for (int j = 0; j < n; ++j) {
                std::vector<double> Xp = X, Xm = X;
                const double h = 1e-6 * std::max(1.0, std::abs(X[size_t(j)]));
                Xp[size_t(j)] += h;
                Xm[size_t(j)] -= h;
                const std::vector<double> rp = resid(Xp), rm = resid(Xm);
                for (size_t i = 0; i < m; ++i) J[i * size_t(n) + size_t(j)] = (rp[i] - rm[i]) / (2 * h);
            }
            std::vector<double> A(size_t(n * n), 0.0), g(size_t(n), 0.0);
            for (int a = 0; a < n; ++a) {
                for (size_t i = 0; i < m; ++i) g[size_t(a)] += J[i * size_t(n) + size_t(a)] * r[i];
                for (int b = a; b < n; ++b) {
                    double s = 0;
                    for (size_t i = 0; i < m; ++i) s += J[i * size_t(n) + size_t(a)] * J[i * size_t(n) + size_t(b)];
                    A[size_t(a * n + b)] = A[size_t(b * n + a)] = s;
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
                const std::vector<double> rn = resid(Xn);
                const double fn = sumSq(rn);
                if (fn < f) {
                    X = Xn;
                    r = rn;
                    f = fn;
                    lambda = std::max(lambda / 10, 1e-12);
                    improved = true;
                    break;
                }
                lambda *= 10;
            }
            if (!improved) break;
        }
        return Run{X, f, it};
    };
    // Sens des axes des concentricités : les deux sont essayés (un axe de vis n'a pas de sens imposé, la coïncidence
    // de la tête décide) ; on garde la solution qui satisfait tout en bougeant le moins (au plus 2^5 essais).
    std::vector<size_t> conc;
    for (size_t k = 0; k < eqs.size(); ++k)
        if (ambiguous(mates[size_t(eqs[k].mate)].type, eqs[k].a, eqs[k].b) && conc.size() < 5) conc.push_back(k);
    std::vector<double> start(conc.size());
    for (size_t j = 0; j < conc.size(); ++j) start[j] = eqs[conc[j]].sgn;
    Run best;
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
    const std::vector<double> X = best.X;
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
        }
        std::vector<double> rr;
        residuals(m.type, m.value, m.flip, a, b, L, rr, e.sgn);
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
        for (int i = 1; i <= 3; ++i)
            for (int j = 1; j <= 4; ++j)
                if (std::abs(T.Value(i, j) - (i == j ? 1.0 : 0.0)) > 1e-12) identity = false;
        if (!identity) out.moves.emplace_back(p, T);
    }
    return ok();
}

} // namespace cao::geom
