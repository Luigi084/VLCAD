#include "Entity2D.h"

#include <algorithm>
#include <cmath>

namespace cao::geom {

namespace {
constexpr double kPi = 3.14159265358979323846;

void grow(Bounds2D& b, double x, double y) {
    if (!b.valid) {
        b = {true, x, y, x, y};
        return;
    }
    b.xmin = std::min(b.xmin, x);
    b.ymin = std::min(b.ymin, y);
    b.xmax = std::max(b.xmax, x);
    b.ymax = std::max(b.ymax, y);
}
} // namespace

Frame3 frameOf(SketchPlane plane) {
    Frame3 f;
    switch (plane) {
    case SketchPlane::XY: break;
    case SketchPlane::XZ: f.nx = 0; f.ny = -1; f.nz = 0; break;                       // x -> X, y -> Z, extrusion vers -Y
    case SketchPlane::YZ: f.nx = 1; f.ny = 0; f.nz = 0; f.xx = 0; f.xy = 1; f.xz = 0; break;   // x -> Y, y -> Z, extrusion vers +X
    }
    return f;
}

double normalizeDeg(double deg) {
    double r = std::fmod(deg, 360.0);
    if (r < 0) r += 360.0;
    if (r >= 360.0 - 1e-9) r = 0.0;   // evite 359.99999999 pour un angle nul au bruit numerique pres
    return r;
}

Vec2 arcPoint(const Entity2D& e, double deg) {
    const double t = deg * kPi / 180.0;
    return {e.center.x + e.radius * std::cos(t), e.center.y + e.radius * std::sin(t)};
}

Bounds2D boundsOf(const Drawing& d) {
    Bounds2D b;
    for (const Entity2D& e : d.entities) {
        switch (e.kind) {
        case EntityKind::Line:
            grow(b, e.a.x, e.a.y);
            grow(b, e.b.x, e.b.y);
            break;
        case EntityKind::Circle:
            grow(b, e.center.x - e.radius, e.center.y - e.radius);
            grow(b, e.center.x + e.radius, e.center.y + e.radius);
            break;
        case EntityKind::Arc: {
            const Vec2 s = arcPoint(e, e.startDeg), t = arcPoint(e, e.endDeg);
            grow(b, s.x, s.y);
            grow(b, t.x, t.y);
            double sweep = normalizeDeg(e.endDeg - e.startDeg);
            if (sweep <= 0) sweep = 360.0;
            for (double q : {0.0, 90.0, 180.0, 270.0}) {
                if (normalizeDeg(q - e.startDeg) <= sweep) {
                    const Vec2 p = arcPoint(e, q);
                    grow(b, p.x, p.y);
                }
            }
            break;
        }
        case EntityKind::Polyline:
            for (const Vec2& p : e.points) grow(b, p.x, p.y);
            break;
        }
    }
    return b;
}

void translate(Drawing& d, double dx, double dy) {
    for (Entity2D& e : d.entities) {
        e.a.x += dx; e.a.y += dy;
        e.b.x += dx; e.b.y += dy;
        e.center.x += dx; e.center.y += dy;
        for (Vec2& p : e.points) { p.x += dx; p.y += dy; }
    }
}

} // namespace cao::geom
