#include "Contact.h"

#include <algorithm>
#include <array>
#include <cmath>

#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>

namespace cao::geom {
namespace {

struct Tri {
    gp_XYZ a, b, c;
};

double diagonal(const TopoDS_Shape& s) {
    Bnd_Box b;
    BRepBndLib::Add(s, b);
    return b.IsVoid() ? 0.0 : std::sqrt(b.SquareExtent());
}

// Triangles de la forme dans le repère global. Les faces exactes (STEP…) sont maillées finement sur une copie
// (le maillage d'affichage de la pièce n'est pas touché) ; les faces de maillage (STL, OBJ, 3MF) sont prises telles quelles.
std::vector<Tri> trianglesOf(const TopoDS_Shape& s) {
    std::vector<Tri> out;
    auto collect = [&out](const TopoDS_Face& face) {
        TopLoc_Location loc;
        const Handle(Poly_Triangulation) t = BRep_Tool::Triangulation(face, loc);
        if (t.IsNull()) return;
        const gp_Trsf tr = loc.Transformation();
        for (int i = 1; i <= t->NbTriangles(); ++i) {
            int n1 = 0, n2 = 0, n3 = 0;
            t->Triangle(i).Get(n1, n2, n3);
            out.push_back({t->Node(n1).Transformed(tr).XYZ(), t->Node(n2).Transformed(tr).XYZ(), t->Node(n3).Transformed(tr).XYZ()});
        }
    };
    BRep_Builder builder;
    TopoDS_Compound exact;
    builder.MakeCompound(exact);
    bool hasExact = false;
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face f = TopoDS::Face(ex.Current());
        TopLoc_Location loc;
        if (BRep_Tool::Surface(f, loc).IsNull()) collect(f);
        else { builder.Add(exact, f); hasExact = true; }
    }
    if (!hasExact) return out;
    try {
        // Flèche 0,05 % de la taille, au plus 0,05 mm (le maillage d'affichage est plus grossier).
        const TopoDS_Shape copy = BRepBuilderAPI_Copy(exact, true, false).Shape();
        const double defl = std::min(0.05, std::max(1e-4, 5e-4 * diagonal(s)));
        BRepMesh_IncrementalMesh mesh(copy, defl, false, 0.25, false);
        for (TopExp_Explorer ex(copy, TopAbs_FACE); ex.More(); ex.Next()) collect(TopoDS::Face(ex.Current()));
    } catch (const Standard_Failure&) {
    }
    return out;
}

// Points d'échantillonnage : sommets et milieux d'arêtes (rattrape une partie des contacts arête contre arête).
std::vector<gp_XYZ> samplePoints(const std::vector<Tri>& tris) {
    std::vector<gp_XYZ> pts;
    pts.reserve(tris.size() * 6);
    for (const Tri& t : tris) {
        pts.push_back(t.a);
        pts.push_back(t.b);
        pts.push_back(t.c);
        pts.push_back(0.5 * (t.a + t.b));
        pts.push_back(0.5 * (t.b + t.c));
        pts.push_back(0.5 * (t.c + t.a));
    }
    return pts;
}

// Grille 2D des triangles projetés sur le plan perpendiculaire à la direction : un rayon parallèle à la
// direction ne teste que les triangles de sa case.
class RayGrid {
public:
    RayGrid(const std::vector<Tri>& tris, const gp_XYZ& u, const gp_XYZ& v) : m_tris(tris), m_u(u), m_v(v) {
        if (tris.empty()) return;
        m_min[0] = m_min[1] = 1e300;
        double mx[2] = {-1e300, -1e300};
        for (const Tri& t : tris)
            for (const gp_XYZ* p : {&t.a, &t.b, &t.c}) {
                const double pu = p->Dot(u), pv = p->Dot(v);
                m_min[0] = std::min(m_min[0], pu); mx[0] = std::max(mx[0], pu);
                m_min[1] = std::min(m_min[1], pv); mx[1] = std::max(mx[1], pv);
            }
        const double ext = std::max({mx[0] - m_min[0], mx[1] - m_min[1], 1e-9});
        m_n = std::clamp(int(std::sqrt(double(tris.size()))), 1, 256);
        m_cell = ext / m_n * 1.000001;
        m_min[0] -= 1e-9 * ext;
        m_min[1] -= 1e-9 * ext;
        m_cells.assign(size_t(m_n) * size_t(m_n), {});
        for (size_t k = 0; k < tris.size(); ++k) {
            const Tri& t = tris[k];
            double lo[2] = {1e300, 1e300}, hi[2] = {-1e300, -1e300};
            for (const gp_XYZ* p : {&t.a, &t.b, &t.c}) {
                const double pu = p->Dot(u), pv = p->Dot(v);
                lo[0] = std::min(lo[0], pu); hi[0] = std::max(hi[0], pu);
                lo[1] = std::min(lo[1], pv); hi[1] = std::max(hi[1], pv);
            }
            const int i0 = cellOf(lo[0], 0), i1 = cellOf(hi[0], 0), j0 = cellOf(lo[1], 1), j1 = cellOf(hi[1], 1);
            for (int i = i0; i <= i1; ++i)
                for (int j = j0; j <= j1; ++j) m_cells[size_t(i) * size_t(m_n) + size_t(j)].push_back(int(k));
        }
    }

    // Plus petite distance t >= -tol telle que p + t·d touche un triangle ; +inf sinon.
    double cast(const gp_XYZ& p, const gp_XYZ& d, double tol) const {
        if (m_tris.empty()) return std::numeric_limits<double>::infinity();
        const double pu = p.Dot(m_u), pv = p.Dot(m_v);
        if (pu < m_min[0] || pv < m_min[1] || pu > m_min[0] + m_cell * m_n || pv > m_min[1] + m_cell * m_n)
            return std::numeric_limits<double>::infinity();
        const auto& cell = m_cells[size_t(cellOf(pu, 0)) * size_t(m_n) + size_t(cellOf(pv, 1))];
        double best = std::numeric_limits<double>::infinity();
        for (int k : cell) {
            const Tri& t = m_tris[size_t(k)];
            // Möller-Trumbore, avec une petite marge sur les bords (rayons passant pile sur une arête).
            const gp_XYZ e1 = t.b - t.a, e2 = t.c - t.a;
            const gp_XYZ h = d.Crossed(e2);
            const double det = e1.Dot(h);
            if (std::abs(det) < 1e-14 * (e1.Modulus() * e2.Modulus() + 1e-300)) continue;   // rayon parallèle au triangle
            const double inv = 1.0 / det;
            const gp_XYZ s = p - t.a;
            const double a = s.Dot(h) * inv;
            if (a < -1e-9 || a > 1 + 1e-9) continue;
            const gp_XYZ q = s.Crossed(e1);
            const double b = d.Dot(q) * inv;
            if (b < -1e-9 || a + b > 1 + 1e-9) continue;
            const double tt = e2.Dot(q) * inv;
            if (tt >= -tol && tt < best) best = tt;
        }
        return best;
    }

private:
    int cellOf(double x, int axis) const { return std::clamp(int((x - m_min[axis]) / m_cell), 0, m_n - 1); }
    const std::vector<Tri>& m_tris;
    gp_XYZ m_u, m_v;
    double m_min[2] = {0, 0};
    double m_cell = 1;
    int m_n = 1;
    std::vector<std::vector<int>> m_cells;
};

} // namespace

ContactResult contactAlong(const TopoDS_Shape& moving, const std::vector<TopoDS_Shape>& obstacles, const gp_Dir& dir) {
    ContactResult res;
    if (moving.IsNull()) return res;
    const gp_XYZ d = dir.XYZ();
    // Base orthonormée du plan perpendiculaire à la direction.
    const gp_XYZ ref = std::abs(d.X()) < 0.9 ? gp_XYZ(1, 0, 0) : gp_XYZ(0, 1, 0);
    gp_XYZ u = d.Crossed(ref);
    u.Normalize();
    const gp_XYZ v = d.Crossed(u);

    Bnd_Box mb;
    BRepBndLib::Add(moving, mb);
    if (mb.IsVoid()) return res;
    const double scale = std::sqrt(mb.SquareExtent());
    const double tol = 1e-7 * std::max(1.0, scale);
    // Étendue de la pièce mobile le long de la direction et dans le plan perpendiculaire.
    auto range = [&](const Bnd_Box& b, double& lo, double& hi, double& ulo, double& uhi, double& vlo, double& vhi) {
        double x0, y0, z0, x1, y1, z1;
        b.Get(x0, y0, z0, x1, y1, z1);
        lo = ulo = vlo = 1e300;
        hi = uhi = vhi = -1e300;
        for (int i = 0; i < 8; ++i) {
            const gp_XYZ c(i & 1 ? x1 : x0, i & 2 ? y1 : y0, i & 4 ? z1 : z0);
            lo = std::min(lo, c.Dot(d)); hi = std::max(hi, c.Dot(d));
            ulo = std::min(ulo, c.Dot(u)); uhi = std::max(uhi, c.Dot(u));
            vlo = std::min(vlo, c.Dot(v)); vhi = std::max(vhi, c.Dot(v));
        }
    };
    double mlo, mhi, mulo, muhi, mvlo, mvhi;
    range(mb, mlo, mhi, mulo, muhi, mvlo, mvhi);

    std::vector<Tri> movingTris;
    bool movingReady = false;
    for (size_t k = 0; k < obstacles.size(); ++k) {
        const TopoDS_Shape& ob = obstacles[k];
        if (ob.IsNull()) continue;
        Bnd_Box b;
        BRepBndLib::Add(ob, b);
        if (b.IsVoid()) continue;
        double lo, hi, ulo, uhi, vlo, vhi;
        range(b, lo, hi, ulo, uhi, vlo, vhi);
        // Hors du couloir balayé, ou entièrement derrière, ou plus loin que le meilleur contact : ignoré.
        if (uhi < mulo - tol || ulo > muhi + tol || vhi < mvlo - tol || vlo > mvhi + tol) continue;
        if (hi < mlo - tol) continue;
        if (lo - mhi > res.distance) continue;
        if (!movingReady) {
            movingTris = trianglesOf(moving);
            movingReady = true;
            if (movingTris.empty()) return res;
        }
        const std::vector<Tri> obTris = trianglesOf(ob);
        if (obTris.empty()) continue;
        res.triangles += int(obTris.size());
        double best = std::numeric_limits<double>::infinity();
        // Pièce mobile -> obstacle (sens d), puis obstacle -> pièce mobile (sens -d).
        // Un rayon qui ne fait qu'effleurer le bord de l'autre pièce (pièces qui glissent face contre face,
        // côte à côte) ne compte pas : le contact doit rester vrai pour des rayons voisins dans les 4 sens.
        const double nudge = 1e-6 * std::max(1.0, scale);
        auto blocking = [&](const RayGrid& g, const gp_XYZ& p, const gp_XYZ& dd) {
            const double t = g.cast(p, dd, tol);
            if (!std::isfinite(t) || t >= best) return std::numeric_limits<double>::infinity();
            for (const gp_XYZ& off : {u, -1.0 * u, v, -1.0 * v}) {
                const double t2 = g.cast(p + nudge * off, dd, tol);
                if (!std::isfinite(t2) || std::abs(t2 - t) > 1e-3 * std::max(1.0, scale)) return std::numeric_limits<double>::infinity();
            }
            return t;
        };
        const RayGrid obGrid(obTris, u, v);
        for (const gp_XYZ& p : samplePoints(movingTris)) best = std::min(best, blocking(obGrid, p, d));
        const RayGrid mvGrid(movingTris, u, v);
        const gp_XYZ back = d.Reversed();
        for (const gp_XYZ& p : samplePoints(obTris)) best = std::min(best, blocking(mvGrid, p, back));
        if (best < res.distance) {
            res.distance = std::max(0.0, best);
            res.obstacle = int(k);
            res.hit = true;
        }
    }
    if (res.hit && res.distance < tol) res.distance = 0;
    return res;
}

} // namespace cao::geom
