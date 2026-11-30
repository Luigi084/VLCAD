#include "SketchModel.h"
#include "SketchSolver.h"

#include <algorithm>
#include <cmath>

namespace cao::geom {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr size_t kMaxUndo = 200;

double dist(const Vec2& a, const Vec2& b) { return std::hypot(a.x - b.x, a.y - b.y); }

double segmentDistance(const Vec2& a, const Vec2& b, const Vec2& p) {
    const double dx = b.x - a.x, dy = b.y - a.y;
    const double l2 = dx * dx + dy * dy;
    if (l2 < 1e-18) return dist(a, p);
    double t = ((p.x - a.x) * dx + (p.y - a.y) * dy) / l2;
    t = std::clamp(t, 0.0, 1.0);
    return dist({a.x + t * dx, a.y + t * dy}, p);
}

double arcDistance(const Entity2D& e, const Vec2& p) {
    const double d = dist(e.center, p);
    const double ang = std::atan2(p.y - e.center.y, p.x - e.center.x) * 180.0 / kPi;
    double sweep = normalizeDeg(e.endDeg - e.startDeg);
    if (sweep <= 1e-9) sweep = 360.0;
    if (normalizeDeg(ang - e.startDeg) <= sweep) return std::fabs(d - e.radius);
    return std::min(dist(arcPoint(e, e.startDeg), p), dist(arcPoint(e, e.endDeg), p));
}

Vec2 bulgeMidpoint(const Vec2& p, const Vec2& q, double bulge) {
    const double d = dist(p, q);
    if (d < 1e-12) return p;
    const double s = bulge * d / 2.0;
    return {(p.x + q.x) / 2.0 + (q.y - p.y) / d * s, (p.y + q.y) / 2.0 - (q.x - p.x) / d * s};
}
} // namespace

bool sameGeometry(const Entity2D& a, const Entity2D& b, double tol) {
    auto eq = [tol](const Vec2& u, const Vec2& v) { return std::abs(u.x - v.x) <= tol && std::abs(u.y - v.y) <= tol; };
    auto angEq = [](double d1, double d2) {
        const double d = std::abs(normalizeDeg(d1) - normalizeDeg(d2));
        return d < 1e-6 || std::abs(d - 360.0) < 1e-6;
    };
    if (a.kind != b.kind) return false;
    switch (a.kind) {
    case EntityKind::Line:
        return (eq(a.a, b.a) && eq(a.b, b.b)) || (eq(a.a, b.b) && eq(a.b, b.a));
    case EntityKind::Circle:
        return eq(a.center, b.center) && std::abs(a.radius - b.radius) <= tol;
    case EntityKind::Arc:
        return eq(a.center, b.center) && std::abs(a.radius - b.radius) <= tol
            && angEq(a.startDeg, b.startDeg) && angEq(a.endDeg, b.endDeg);
    case EntityKind::Polyline:
        if (a.points.size() != b.points.size() || a.closed != b.closed) return false;
        for (size_t i = 0; i < a.points.size(); ++i) {
            if (!eq(a.points[i], b.points[i])) return false;
            const double ba = i < a.bulges.size() ? a.bulges[i] : 0.0;
            const double bb = i < b.bulges.size() ? b.bulges[i] : 0.0;
            if (std::abs(ba - bb) > 1e-9) return false;
        }
        return true;
    }
    return false;
}

double distanceToEntity(const Entity2D& e, const Vec2& p) {
    switch (e.kind) {
    case EntityKind::Line:
        return segmentDistance(e.a, e.b, p);
    case EntityKind::Circle:
        return std::fabs(dist(e.center, p) - e.radius);
    case EntityKind::Arc:
        return arcDistance(e, p);
    case EntityKind::Polyline: {
        const size_t n = e.points.size();
        if (n == 0) return 1e300;
        if (n == 1) return dist(e.points[0], p);
        double best = 1e300;
        const size_t segs = e.closed ? n : n - 1;
        for (size_t i = 0; i < segs; ++i) {
            const Vec2& a = e.points[i];
            const Vec2& b = e.points[(i + 1) % n];
            const double bulge = i < e.bulges.size() ? e.bulges[i] : 0.0;
            double d = segmentDistance(a, b, p);
            if (std::fabs(bulge) > 1e-12) {
                if (auto arc = arcFromThreePoints(a, bulgeMidpoint(a, b, bulge), b)) d = arcDistance(*arc, p);
            }
            best = std::min(best, d);
        }
        return best;
    }
    }
    return 1e300;
}

std::optional<Entity2D> arcFromThreePoints(const Vec2& s, const Vec2& m, const Vec2& e) {
    const double bx = m.x - s.x, by = m.y - s.y;
    const double cx = e.x - s.x, cy = e.y - s.y;
    const double d = 2.0 * (bx * cy - by * cx);
    const double scale = std::hypot(bx, by) * std::hypot(cx, cy);
    if (scale < 1e-12 || std::fabs(d) < 1e-9 * scale) return std::nullopt;
    const double b2 = bx * bx + by * by, c2 = cx * cx + cy * cy;
    const double ux = (cy * b2 - by * c2) / d;
    const double uy = (bx * c2 - cx * b2) / d;

    Entity2D arc;
    arc.kind = EntityKind::Arc;
    arc.layer = "CONTOUR";
    arc.center = {s.x + ux, s.y + uy};
    arc.radius = std::hypot(ux, uy);
    auto angle = [&](const Vec2& p) { return std::atan2(p.y - arc.center.y, p.x - arc.center.x) * 180.0 / kPi; };
    const double as = angle(s), am = angle(m), ae = angle(e);
    const bool ccw = normalizeDeg(am - as) < normalizeDeg(ae - as);
    arc.startDeg = normalizeDeg(ccw ? as : ae);
    arc.endDeg = normalizeDeg(ccw ? ae : as);
    return arc;
}

std::vector<Entity2D> rectangleLines(const Vec2& a, const Vec2& b, const std::string& layer) {
    auto ln = [&](double x1, double y1, double x2, double y2) {
        Entity2D e;
        e.kind = EntityKind::Line;
        e.layer = layer;
        e.a = {x1, y1};
        e.b = {x2, y2};
        return e;
    };
    return {ln(a.x, a.y, b.x, a.y), ln(b.x, a.y, b.x, b.y), ln(b.x, b.y, a.x, b.y), ln(a.x, b.y, a.x, a.y)};
}

void SketchModel::checkpoint() {
    m_undo.push_back(m_current);
    if (m_undo.size() > kMaxUndo) m_undo.erase(m_undo.begin());
    m_redo.clear();
}

void SketchModel::setDrawing(Drawing d) {
    m_current = std::move(d);
    ensureIds(m_current);
    m_undo.clear();
    m_redo.clear();
}

void SketchModel::apply(Drawing d) {
    checkpoint();
    m_current = std::move(d);
    ensureIds(m_current);   // nouvelles entités identifiées, contraintes devenues sans objet retirées
}

void SketchModel::append(const std::vector<Entity2D>& entities) {
    if (entities.empty()) return;
    checkpoint();
    m_current.entities.insert(m_current.entities.end(), entities.begin(), entities.end());
    ensureIds(m_current);
}

void SketchModel::removeAt(size_t index) {
    if (index >= m_current.entities.size()) return;
    checkpoint();
    m_current.entities.erase(m_current.entities.begin() + static_cast<std::ptrdiff_t>(index));
    ensureIds(m_current);
}

void SketchModel::clear() {
    if (m_current.entities.empty()) return;
    checkpoint();
    m_current.entities.clear();
    m_current.constraints.clear();
}

bool SketchModel::undo() {
    if (m_undo.empty()) return false;
    m_redo.push_back(std::move(m_current));
    m_current = std::move(m_undo.back());
    m_undo.pop_back();
    return true;
}

bool SketchModel::redo() {
    if (m_redo.empty()) return false;
    m_undo.push_back(std::move(m_current));
    m_current = std::move(m_redo.back());
    m_redo.pop_back();
    return true;
}

int SketchModel::hitTest(const Vec2& p, double tol) const {
    int best = -1;
    double bestD = tol;
    for (size_t i = 0; i < m_current.entities.size(); ++i) {
        const double d = distanceToEntity(m_current.entities[i], p);
        if (d <= bestD) { bestD = d; best = static_cast<int>(i); }
    }
    return best;
}

std::optional<SnapResult> SketchModel::snap(const Vec2& p, double tol) const {
    std::optional<SnapResult> best;
    double bestScore = tol;
    auto consider = [&](const Vec2& c, SnapKind kind, double bias) {
        const double d = dist(c, p) * bias;
        if (d <= bestScore) { bestScore = d; best = SnapResult{c, kind}; }
    };
    for (const Entity2D& e : m_current.entities) {
        switch (e.kind) {
        case EntityKind::Line:
            consider(e.a, SnapKind::Endpoint, 1.0);
            consider(e.b, SnapKind::Endpoint, 1.0);
            consider({(e.a.x + e.b.x) / 2.0, (e.a.y + e.b.y) / 2.0}, SnapKind::Midpoint, 1.3);
            break;
        case EntityKind::Circle:
            consider(e.center, SnapKind::Center, 1.0);
            break;
        case EntityKind::Arc:
            consider(e.center, SnapKind::Center, 1.0);
            consider(arcPoint(e, e.startDeg), SnapKind::Endpoint, 1.0);
            consider(arcPoint(e, e.endDeg), SnapKind::Endpoint, 1.0);
            break;
        case EntityKind::Polyline:
            for (size_t i = 0; i < e.points.size(); ++i) {
                consider(e.points[i], SnapKind::Endpoint, 1.0);
                if (i + 1 < e.points.size())
                    consider({(e.points[i].x + e.points[i + 1].x) / 2.0, (e.points[i].y + e.points[i + 1].y) / 2.0},
                             SnapKind::Midpoint, 1.3);
            }
            break;
        }
    }
    return best;
}

} // namespace cao::geom
