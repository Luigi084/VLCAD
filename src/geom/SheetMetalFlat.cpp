// Développé d'une pièce de tôle avec les perçages et enlèvements faits après la tôle (bêta 0.13).
#include "Feature.h"
#include "HoleWizard.h"
#include "Projection.h"
#include "RefGeometry.h"
#include "SheetMetal.h"
#include "geom/Text.h"

#include <algorithm>
#include <cmath>
#include <BRepAdaptor_Curve.hxx>
#include <GeomAbs_CurveType.hxx>
#include <Standard_Failure.hxx>
#include <gp_Ax3.hxx>
#include <gp_Pnt.hxx>

namespace cao::geom {

namespace {
constexpr double kPi = 3.14159265358979323846;

// Application affine (rigide, éventuellement retournée) du plan d'une esquisse vers le développé.
struct Map2 {
    Vec2 o, x, y;
    Vec2 operator()(Vec2 p) const { return {o.x + p.x * x.x + p.y * y.x, o.y + p.x * x.y + p.y * y.y}; }
    bool mirrored() const { return x.x * y.y - x.y * y.x < 0; }
};

double norm360(double a) {
    while (a < 0) a += 360;
    while (a >= 360) a -= 360;
    return a;
}

Entity2D mapped(const Entity2D& e, const Map2& m) {
    Entity2D r = e;
    r.layer = "0";
    r.id = 0;
    switch (e.kind) {
    case EntityKind::Line:
        r.a = m(e.a);
        r.b = m(e.b);
        break;
    case EntityKind::Circle: r.center = m(e.center); break;
    case EntityKind::Arc: {
        r.center = m(e.center);
        auto at = [&](double deg) {
            const Vec2 p{e.center.x + e.radius * std::cos(deg * kPi / 180), e.center.y + e.radius * std::sin(deg * kPi / 180)};
            const Vec2 q = m(p);
            return norm360(std::atan2(q.y - r.center.y, q.x - r.center.x) * 180 / kPi);
        };
        const double s = at(e.startDeg), t = at(e.endDeg);
        r.startDeg = m.mirrored() ? t : s;   // retourné : le sens de parcours s'inverse
        r.endDeg = m.mirrored() ? s : t;
        if (std::abs(norm360(e.endDeg - e.startDeg)) < 1e-9 && std::abs(e.endDeg - e.startDeg) > 1e-9) r.endDeg = r.startDeg + 360;
        break;
    }
    case EntityKind::Polyline:
        for (Vec2& p : r.points) p = m(p);
        if (m.mirrored())
            for (double& b : r.bulges) b = -b;
        break;
    }
    return r;
}

// Points de contrôle d'une entité (pour vérifier qu'elle est dans une zone).
std::vector<Vec2> samples(const Entity2D& e) {
    std::vector<Vec2> s;
    switch (e.kind) {
    case EntityKind::Line: s = {e.a, e.b, {(e.a.x + e.b.x) / 2, (e.a.y + e.b.y) / 2}}; break;
    case EntityKind::Circle:
        for (int k = 0; k < 8; ++k)
            s.push_back({e.center.x + e.radius * std::cos(k * kPi / 4), e.center.y + e.radius * std::sin(k * kPi / 4)});
        break;
    case EntityKind::Arc: {
        double sweep = norm360(e.endDeg - e.startDeg);
        if (sweep < 1e-9) sweep = 360;
        for (int k = 0; k <= 8; ++k) {
            const double a = (e.startDeg + sweep * k / 8) * kPi / 180;
            s.push_back({e.center.x + e.radius * std::cos(a), e.center.y + e.radius * std::sin(a)});
        }
        break;
    }
    case EntityKind::Polyline: s = e.points; break;
    }
    return s;
}

struct Placed {
    gp_Trsf toLocal;   // coordonnées globales (pièce déplacée comprise) -> repère de l'esquisse de la tôle
};
} // namespace

IoResult partFlatPattern(const std::vector<Feature>& history, int sheet, FlatPattern& out, bool decimalComma,
                         std::vector<std::string>* skipped) {
    if (sheet < 0 || sheet >= int(history.size()) || history[size_t(sheet)].kind != FeatureKind::SheetMetal)
        return {false, tr("Pas de tôle dans cette pièce.")};
    const Feature& sf = history[size_t(sheet)];
    const std::vector<SheetZone> zones = sheetZones(sf.sketch, sf.sheet);
    const double t = sf.sheet.thickness;
    Frame3 fr = sf.frame;
    if (!normalizeFrame(fr)) return {false, tr("Repère d'esquisse invalide.")};
    gp_Trsf sheetToLocal;
    sheetToLocal.SetTransformation(gp_Ax3(gp_Pnt(fr.ox, fr.oy, fr.oz), gp_Dir(fr.nx, fr.ny, fr.nz), gp_Dir(fr.xx, fr.xy, fr.xz)));
    gp_Trsf moved;   // déplacements de la pièce faits après la tôle
    Drawing cuts;
    auto skip = [&](const Feature& g) {
        if (skipped) skipped->push_back(g.name);
    };
    for (size_t i = size_t(sheet) + 1; i < history.size(); ++i) {
        const Feature& g = history[i];
        if (g.kind == FeatureKind::Move) {
            moved = moveTransform(g) * moved;
            continue;
        }
        const bool hole = g.kind == FeatureKind::Hole;
        const bool cut = g.kind == FeatureKind::Extrude && g.op == FeatureOp::Cut;
        if (!hole && !cut) {
            skip(g);
            continue;
        }
        bool through = false, deep = false;
        if (hole) {
            through = g.hole.through;
            deep = g.hole.depth >= t - 1e-9;
        } else {
            through = g.end == ExtrudeEnd::ThroughAll || (g.twoSided && g.side2.end == ExtrudeEnd::ThroughAll);
            deep = (g.end == ExtrudeEnd::Blind || g.end == ExtrudeEnd::MidPlane) && g.distance >= t - 1e-9;
        }
        if (!through && !deep) {   // ne traverse pas la tôle : pas dans le contour de découpe
            skip(g);
            continue;
        }
        Frame3 gf = g.frame;
        if (!normalizeFrame(gf)) {
            skip(g);
            continue;
        }
        const gp_Trsf toLocal = sheetToLocal * moved.Inverted();
        const gp_Pnt o = gp_Pnt(gf.ox, gf.oy, gf.oz).Transformed(toLocal);
        const gp_Dir n = gp_Dir(gf.nx, gf.ny, gf.nz).Transformed(toLocal);
        const gp_Dir xd = gp_Dir(gf.xx, gf.xy, gf.xz).Transformed(toLocal);
        const gp_Dir yd = gp_Dir(gf.nx, gf.ny, gf.nz).Crossed(gp_Dir(gf.xx, gf.xy, gf.xz)).Transformed(toLocal);
        // Entités à reporter (trou : un cercle du Ø de perçage par centre).
        std::vector<Entity2D> ents;
        if (hole) {
            for (const Vec2& c : holeCenters(g.sketch)) {
                Entity2D e;
                e.kind = EntityKind::Circle;
                e.center = c;
                e.radius = g.hole.diameter / 2;
                ents.push_back(e);
            }
        } else {
            for (const Entity2D& e : g.sketch.entities)
                if (e.layer != kHiddenLayer && !isConstruction(e)) ents.push_back(e);
        }
        if (ents.empty()) {
            skip(g);
            continue;
        }
        // Zones perpendiculaires à l'axe qui contiennent tout le profil.
        std::vector<std::pair<double, Map2>> hits;   // (distance du plan d'esquisse à la face de la zone, application)
        for (const SheetZone& z : zones) {
            if (!n.IsParallel(z.normal, 1e-7)) continue;
            auto flat = [&](double u, double v) {
                const gp_Pnt p = o.Translated(gp_Vec(xd) * u + gp_Vec(yd) * v).Transformed(z.unfold);
                return Vec2{p.X(), p.Y()};
            };
            Map2 m;
            m.o = flat(0, 0);
            const Vec2 px = flat(1, 0), py = flat(0, 1);
            m.x = {px.x - m.o.x, px.y - m.o.y};
            m.y = {py.x - m.o.x, py.y - m.o.y};
            bool inside = true;
            for (const Entity2D& e : ents) {
                for (const Vec2& q : samples(e))
                    if (!inZone(sf.sketch, z, m(q))) {
                        inside = false;
                        break;
                    }
                if (!inside) break;
            }
            if (!inside) continue;
            const double d = std::abs(gp_Vec(o.XYZ()).Dot(gp_Vec(z.normal)) - z.surface);
            hits.push_back({d, m});
        }
        if (hits.empty()) {
            skip(g);
            continue;
        }
        if (!through) {   // borgne : seulement la zone la plus proche du plan d'esquisse
            std::sort(hits.begin(), hits.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            hits.resize(1);
        }
        for (const auto& h : hits)
            for (const Entity2D& e : ents) cuts.entities.push_back(mapped(e, h.second));
    }
    return flatPattern(sf.sketch, sf.sheet, out, decimalComma, cuts.entities.empty() ? nullptr : &cuts);
}

int sheetEdgeAt(const std::vector<Feature>& history, int sheet, const TopoDS_Edge& edge) {
    if (sheet < 0 || sheet >= int(history.size()) || history[size_t(sheet)].kind != FeatureKind::SheetMetal || edge.IsNull())
        return -1;
    const Feature& sf = history[size_t(sheet)];
    std::vector<SheetEdge> edges;
    if (!sheetEdges(sf.sketch, edges).ok) return -1;
    Frame3 fr = sf.frame;
    if (!normalizeFrame(fr)) return -1;
    gp_Trsf toLocal;
    toLocal.SetTransformation(gp_Ax3(gp_Pnt(fr.ox, fr.oy, fr.oz), gp_Dir(fr.nx, fr.ny, fr.nz), gp_Dir(fr.xx, fr.xy, fr.xz)));
    gp_Trsf moved;
    for (size_t i = size_t(sheet) + 1; i < history.size(); ++i)
        if (history[i].kind == FeatureKind::Move) moved = moveTransform(history[i]) * moved;
    toLocal = toLocal * moved.Inverted();
    try {
        BRepAdaptor_Curve c(edge);
        if (c.GetType() != GeomAbs_Line) return -1;
        const gp_Pnt p = c.Value(c.FirstParameter()).Transformed(toLocal), q = c.Value(c.LastParameter()).Transformed(toLocal);
        const double t = sf.sheet.thickness, zb = sf.sheet.reverse ? -t : 0, zt = sf.sheet.reverse ? 0 : t;
        constexpr double eps = 1e-5;
        auto onFace = [&](double z) { return std::abs(z - zb) < eps || std::abs(z - zt) < eps; };
        if (!onFace(p.Z()) || std::abs(p.Z() - q.Z()) > eps || p.Distance(q) < eps) return -1;
        for (size_t k = 0; k < edges.size(); ++k) {
            const SheetEdge& e = edges[k];
            const Vec2 d{(e.b.x - e.a.x) / e.length, (e.b.y - e.a.y) / e.length};
            auto on = [&](const gp_Pnt& r) {
                const double rx = r.X() - e.a.x, ry = r.Y() - e.a.y;
                const double along = rx * d.x + ry * d.y, across = std::abs(-rx * d.y + ry * d.x);
                return across < eps && along > -eps && along < e.length + eps;
            };
            if (on(p) && on(q)) return int(k);
        }
    } catch (const Standard_Failure&) {
    }
    return -1;
}

} // namespace cao::geom
