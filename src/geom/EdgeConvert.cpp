#include "EdgeConvert.h"

#include <cmath>
#include <utility>

#include <BRepAdaptor_Curve.hxx>
#include <BRep_Tool.hxx>
#include <GCPnts_QuasiUniformDeflection.hxx>
#include <gp_Circ.hxx>
#include <gp_Pnt.hxx>

namespace cao::geom {

namespace {
constexpr double kPi = 3.14159265358979323846;
Vec2 local(const gp_Pnt& p, const gp_Trsf& t) {
    const gp_Pnt q = p.Transformed(t);
    return {q.X(), q.Y()};
}
} // namespace

bool edgeToEntity(const TopoDS_Edge& edge, const gp_Trsf& t, const std::string& layer, Entity2D& e, double deflection) {
    if (edge.IsNull() || BRep_Tool::Degenerated(edge)) return false;
    BRepAdaptor_Curve c(edge);
    const double u0 = c.FirstParameter(), u1 = c.LastParameter();
    e = Entity2D{};
    e.layer = layer;
    switch (c.GetType()) {
    case GeomAbs_Line:
        e.kind = EntityKind::Line;
        e.a = local(c.Value(u0), t);
        e.b = local(c.Value(u1), t);
        if (std::hypot(e.b.x - e.a.x, e.b.y - e.a.y) < 1e-9) return false;   // arête vue en bout
        return true;
    case GeomAbs_Circle: {
        const gp_Circ circ = c.Circle();
        const gp_Dir axis = circ.Axis().Direction().Transformed(t);
        if (std::abs(axis.Z()) < 1 - 1e-6) break;   // cercle vu de biais : ellipse -> polyligne
        e.center = local(circ.Location(), t);
        e.radius = circ.Radius();
        if (std::fabs(u1 - u0) >= 2.0 * kPi - 1e-7) {
            e.kind = EntityKind::Circle;
        } else {
            e.kind = EntityKind::Arc;
            Vec2 s = local(c.Value(u0), t), f = local(c.Value(u1), t);
            // si l'axe du cercle est inversé dans le repère, le sens de parcours s'inverse
            if (axis.Z() < 0) std::swap(s, f);
            e.startDeg = normalizeDeg(std::atan2(s.y - e.center.y, s.x - e.center.x) * 180.0 / kPi);
            e.endDeg = normalizeDeg(std::atan2(f.y - e.center.y, f.x - e.center.x) * 180.0 / kPi);
        }
        return true;
    }
    default:
        break;
    }
    GCPnts_QuasiUniformDeflection q(c, deflection);
    if (!q.IsDone() || q.NbPoints() < 2) return false;
    e.kind = EntityKind::Polyline;
    for (int i = 1; i <= q.NbPoints(); ++i) e.points.push_back(local(q.Value(i), t));
    e.bulges.assign(e.points.size(), 0.0);
    return true;
}

} // namespace cao::geom
