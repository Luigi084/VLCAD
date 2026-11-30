#include "CurveFit.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>

namespace cao::geom {

namespace {

constexpr double kPi = 3.14159265358979323846;
double dist(const Vec2& a, const Vec2& b) { return std::hypot(a.x - b.x, a.y - b.y); }

// Distance du point p à la droite (a, b).
double lineDist(const Vec2& a, const Vec2& b, const Vec2& p) {
    const double L = dist(a, b);
    if (L < 1e-12) return dist(a, p);
    return std::abs((b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x)) / L;
}

struct Circ { Vec2 c; double r; };
std::optional<Circ> circumcircle(const Vec2& a, const Vec2& b, const Vec2& c) {
    const double d = 2 * (a.x * (b.y - c.y) + b.x * (c.y - a.y) + c.x * (a.y - b.y));
    if (std::abs(d) < 1e-14) return std::nullopt;
    const double a2 = a.x * a.x + a.y * a.y, b2 = b.x * b.x + b.y * b.y, c2 = c.x * c.x + c.y * c.y;
    const Vec2 o{(a2 * (b.y - c.y) + b2 * (c.y - a.y) + c2 * (a.y - b.y)) / d,
                 (a2 * (c.x - b.x) + b2 * (a.x - c.x) + c2 * (b.x - a.x)) / d};
    return Circ{o, dist(o, a)};
}

double cross(const Vec2& o, const Vec2& a, const Vec2& b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); }

bool collinearRun(const std::vector<Vec2>& p, size_t i, size_t j, double tight, double loose) {
    for (size_t k = i + 1; k < j; ++k)
        if (lineDist(p[i], p[j], p[k]) > tight) return false;
    (void)loose;
    return true;
}

// Cercle passant par la suite p[i..j] : points intérieurs à « tight » près, extrémités à « loose » près,
// et sens de rotation constant (pas de point d'inflexion).
std::optional<Circ> circularRun(const std::vector<Vec2>& p, size_t i, size_t j, double tight, double loose) {
    if (j < i + 3) return std::nullopt;   // au moins 4 points : 3 points tiennent toujours sur un cercle
    // Le cercle est défini par trois points INTÉRIEURS (exactement sur la courbe).
    const size_t a = i + 1, c = j - 1, b = (a + c) / 2;
    if (b == a || b == c) return std::nullopt;
    const auto circ = circumcircle(p[a], p[b], p[c]);
    if (!circ || circ->r > 1e6) return std::nullopt;
    const double s0 = cross(p[i], p[i + 1], p[i + 2]);
    // Une vraie courbe discrétisée avance par petits pas : chaque segment couvre au plus 30° de l'arc.
    // (Sans ce garde-fou, les 4 coins d'un rectangle, toujours sur un même cercle, deviendraient un arc.)
    const double maxChord = 2.0 * circ->r * std::sin(15.0 * kPi / 180.0);
    for (size_t k = i; k < j; ++k)
        if (dist(p[k], p[k + 1]) > maxChord) return std::nullopt;
    for (size_t k = i; k <= j; ++k) {
        const double e = std::abs(dist(circ->c, p[k]) - circ->r);
        if (e > ((k == i || k == j) ? loose : tight)) return std::nullopt;
        if (k + 2 <= j && cross(p[k], p[k + 1], p[k + 2]) * s0 < 0) return std::nullopt;
    }
    return circ;
}

Entity2D makeLine(const Vec2& a, const Vec2& b, const std::string& layer) {
    Entity2D e;
    e.kind = EntityKind::Line;
    e.a = a;
    e.b = b;
    e.layer = layer;
    return e;
}

Entity2D makeArc(const Circ& c, const std::vector<Vec2>& p, size_t i, size_t j, const std::string& layer) {
    Entity2D e;
    e.kind = EntityKind::Arc;
    e.center = c.c;
    e.radius = c.r;
    e.layer = layer;
    double s = std::atan2(p[i].y - c.c.y, p[i].x - c.c.x) * 180 / kPi;
    double f = std::atan2(p[j].y - c.c.y, p[j].x - c.c.x) * 180 / kPi;
    if (cross(p[i], p[i + 1], p[i + 2]) < 0) std::swap(s, f);   // parcours horaire : on inverse (arcs anti-horaires)
    e.startDeg = normalizeDeg(s);
    e.endDeg = normalizeDeg(f);
    return e;
}

} // namespace

std::vector<Entity2D> fitPolyline(const std::vector<Vec2>& in, bool closed, double tight, double loose,
                                  const std::string& layer) {
    std::vector<Entity2D> out;
    std::vector<Vec2> p;
    for (const Vec2& v : in)
        if (p.empty() || dist(p.back(), v) > 1e-9) p.push_back(v);
    if (closed && p.size() > 1 && dist(p.front(), p.back()) < 1e-9) p.pop_back();
    if (p.size() < 2) return out;

    // Contour fermé entièrement circulaire : un CERCLE.
    if (closed && p.size() >= 6) {
        const auto c = circumcircle(p[0], p[p.size() / 3], p[2 * p.size() / 3]);
        bool ok = c.has_value();
        for (size_t k = 0; ok && k < p.size(); ++k) ok = std::abs(dist(c->c, p[k]) - c->r) <= tight;
        // petits pas uniquement (sinon un carré, dont les coins sont sur un cercle, deviendrait un cercle)
        const double maxChord = ok ? 2.0 * c->r * std::sin(15.0 * kPi / 180.0) : 0;
        for (size_t k = 0; ok && k < p.size(); ++k) ok = dist(p[k], p[(k + 1) % p.size()]) <= maxChord;
        if (ok) {
            Entity2D e;
            e.kind = EntityKind::Circle;
            e.center = c->c;
            e.radius = c->r;
            e.layer = layer;
            out.push_back(e);
            return out;
        }
    }
    if (closed) p.push_back(p.front());

    std::vector<Vec2> pending;   // points non reconnus, regroupés en une polyligne
    auto flushPending = [&] {
        if (pending.size() >= 3) {
            Entity2D pl;
            pl.kind = EntityKind::Polyline;
            pl.points = pending;
            pl.bulges.assign(pending.size(), 0.0);
            pl.layer = layer;
            out.push_back(pl);
        } else if (pending.size() == 2) {
            out.push_back(makeLine(pending[0], pending[1], layer));
        }
        pending.clear();
    };

    const size_t n = p.size();
    size_t i = 0;
    while (i + 1 < n) {
        // plus longue droite depuis i
        size_t jl = i + 1;
        while (jl + 1 < n && collinearRun(p, i, jl + 1, tight, loose)) ++jl;
        // plus long arc depuis i
        size_t ja = i;
        std::optional<Circ> best;
        for (size_t j = i + 3; j < n; ++j) {
            const auto c = circularRun(p, i, j, tight, loose);
            if (!c) {
                if (best) break;   // l'arc ne se prolonge plus
                continue;
            }
            best = c;
            ja = j;
        }
        if (best && ja > jl) {
            flushPending();
            out.push_back(makeArc(*best, p, i, ja, layer));
            i = ja;
        } else if (jl > i + 1) {
            flushPending();
            out.push_back(makeLine(p[i], p[jl], layer));   // droite discrétisée en plusieurs points
            i = jl;
        } else {
            // Segment isolé : morceau d'une courbe gauche s'il prolonge ses voisins presque sans angle,
            // sinon une vraie droite (côté d'un rectangle, par exemple).
            auto turn = [&](size_t a, size_t b, size_t c) {
                const double u = std::atan2(p[b].y - p[a].y, p[b].x - p[a].x), v = std::atan2(p[c].y - p[b].y, p[c].x - p[b].x);
                double d = std::abs(v - u) * 180 / kPi;
                return d > 180 ? 360 - d : d;
            };
            const bool smoothBefore = i > 0 && turn(i - 1, i, i + 1) < 25;
            const bool smoothAfter = i + 2 < n && turn(i, i + 1, i + 2) < 25;
            if (smoothBefore || smoothAfter) {
                if (pending.empty()) pending.push_back(p[i]);
                pending.push_back(p[i + 1]);
            } else {
                flushPending();
                out.push_back(makeLine(p[i], p[i + 1], layer));
            }
            i = i + 1;
        }
    }
    flushPending();
    return out;
}

std::vector<PointChain> chainSegments(const std::vector<std::pair<Vec2, Vec2>>& segs, double tol) {
    // Index spatial grossier : clé = point arrondi à la tolérance.
    auto key = [tol](const Vec2& v) { return std::make_pair(std::llround(v.x / tol), std::llround(v.y / tol)); };
    std::multimap<std::pair<long long, long long>, size_t> ends;   // clé -> 2*i (début) ou 2*i+1 (fin)
    for (size_t i = 0; i < segs.size(); ++i) {
        ends.emplace(key(segs[i].first), 2 * i);
        ends.emplace(key(segs[i].second), 2 * i + 1);
    }
    std::vector<char> used(segs.size(), 0);
    // Extrémité libre (non utilisée) au point v, en cherchant dans les cases voisines.
    auto findFree = [&](const Vec2& v) -> long long {
        const auto k = key(v);
        for (long long dx = -1; dx <= 1; ++dx)
            for (long long dy = -1; dy <= 1; ++dy) {
                auto range = ends.equal_range({k.first + dx, k.second + dy});
                for (auto it = range.first; it != range.second; ++it) {
                    const size_t s = it->second / 2;
                    if (used[s]) continue;
                    const Vec2& q = (it->second % 2 == 0) ? segs[s].first : segs[s].second;
                    if (dist(q, v) <= tol) return static_cast<long long>(it->second);
                }
            }
        return -1;
    };
    // Nombre d'extrémités en chaque point : on démarre les chaînes aux bouts libres (degré 1) en priorité.
    std::vector<PointChain> chains;
    auto grow = [&](size_t start, bool fromFirst) {
        PointChain c;
        used[start] = 1;
        Vec2 a = fromFirst ? segs[start].first : segs[start].second;
        Vec2 b = fromFirst ? segs[start].second : segs[start].first;
        c.points = {a, b};
        for (;;) {   // vers l'avant
            const long long e = findFree(c.points.back());
            if (e < 0) break;
            const size_t s = static_cast<size_t>(e) / 2;
            used[s] = 1;
            c.points.push_back((e % 2 == 0) ? segs[s].second : segs[s].first);
        }
        for (;;) {   // vers l'arrière
            const long long e = findFree(c.points.front());
            if (e < 0) break;
            const size_t s = static_cast<size_t>(e) / 2;
            used[s] = 1;
            c.points.insert(c.points.begin(), (e % 2 == 0) ? segs[s].second : segs[s].first);
        }
        c.closed = c.points.size() > 3 && dist(c.points.front(), c.points.back()) <= tol;
        chains.push_back(std::move(c));
    };
    for (size_t i = 0; i < segs.size(); ++i)
        if (!used[i]) grow(i, true);
    return chains;
}

} // namespace cao::geom
