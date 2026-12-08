#include "SketchEdit.h"
#include "SketchSolver.h"
#include "geom/Text.h"
#include "NumFormat.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <set>
#include <utility>

namespace cao::geom {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTol = 1e-6;
double rad(double d) { return d * kPi / 180.0; }
double deg(double r) { return r * 180.0 / kPi; }
bool near(const Vec2& a, const Vec2& b, double tol = kTol) { return std::hypot(a.x - b.x, a.y - b.y) <= tol; }
double len(const Vec2& v) { return std::hypot(v.x, v.y); }
Vec2 sub(const Vec2& a, const Vec2& b) { return {a.x - b.x, a.y - b.y}; }
Vec2 add(const Vec2& a, const Vec2& b) { return {a.x + b.x, a.y + b.y}; }
Vec2 mul(const Vec2& a, double k) { return {a.x * k, a.y * k}; }
IoResult fail(const std::string& m) { return {false, m}; }
IoResult ok() { return {true, {}}; }
std::string fmt(int decimals, double v) { return fixedNumber(v, decimals); }
bool valid(const Drawing& d, size_t i, EntityKind k) { return i < d.entities.size() && d.entities[i].kind == k; }

} // namespace

double lineLength(const Entity2D& l) { return len(sub(l.b, l.a)); }
double lineAngleDeg(const Entity2D& l) { return normalizeDeg(deg(std::atan2(l.b.y - l.a.y, l.b.x - l.a.x))); }
double arcSweepDeg(const Entity2D& a) {
    const double s = normalizeDeg(a.endDeg - a.startDeg);
    return s < 1e-9 ? 360.0 : s;
}
Vec2 arcStart(const Entity2D& a) { return arcPoint(a, a.startDeg); }
Vec2 arcEnd(const Entity2D& a) { return arcPoint(a, a.endDeg); }

std::optional<Entity2D> arcFromEndpointsSweep(const Vec2& p, const Vec2& q, double sweepDeg) {
    const double c = len(sub(q, p));
    if (c < 1e-9 || sweepDeg <= 1e-9 || sweepDeg >= 360.0 - 1e-9) return std::nullopt;
    const double half = rad(sweepDeg) / 2.0;
    const double r = c / (2.0 * std::sin(half));
    const Vec2 dir = mul(sub(q, p), 1.0 / c);
    const Vec2 left{-dir.y, dir.x};
    // Arc anti-horaire de p vers q : le centre est à gauche de la corde pour une ouverture < 180°.
    const Vec2 center = add(mul(add(p, q), 0.5), mul(left, r * std::cos(half)));
    Entity2D e;
    e.kind = EntityKind::Arc;
    e.center = center;
    e.radius = r;
    e.startDeg = normalizeDeg(deg(std::atan2(p.y - center.y, p.x - center.x)));
    e.endDeg = normalizeDeg(deg(std::atan2(q.y - center.y, q.x - center.x)));
    return e;
}

void moveConnected(Drawing& d, const Vec2& from, const Vec2& to, const std::vector<size_t>& exclude, double tol) {
    if (near(from, to, 1e-12)) return;
    for (size_t i = 0; i < d.entities.size(); ++i) {
        if (std::find(exclude.begin(), exclude.end(), i) != exclude.end()) continue;
        Entity2D& e = d.entities[i];
        switch (e.kind) {
        case EntityKind::Line:
            if (near(e.a, from, tol)) e.a = to;
            if (near(e.b, from, tol)) e.b = to;
            break;
        case EntityKind::Polyline:
            for (Vec2& p : e.points)
                if (near(p, from, tol)) p = to;
            break;
        case EntityKind::Arc: {
            const Vec2 s = arcStart(e), f = arcEnd(e);
            const double sweep = arcSweepDeg(e);
            std::optional<Entity2D> na;
            if (near(s, from, tol)) na = arcFromEndpointsSweep(to, f, sweep);
            else if (near(f, from, tol)) na = arcFromEndpointsSweep(s, to, sweep);
            if (na) {
                na->layer = e.layer;
                e = *na;
            }
            break;
        }
        case EntityKind::Circle:
            break;
        }
    }
}

IoResult setLinePoints(Drawing& d, size_t i, const Vec2& a, const Vec2& b) {
    if (!valid(d, i, EntityKind::Line)) return fail(tr("L'entité n'est pas une ligne."));
    if (near(a, b, 1e-9)) return fail(tr("Les deux extrémités sont confondues."));
    const Entity2D old = d.entities[i];
    moveConnected(d, old.a, a, {i});
    moveConnected(d, old.b, b, {i});
    d.entities[i].a = a;
    d.entities[i].b = b;
    return ok();
}

IoResult setLineLength(Drawing& d, size_t i, double length, FixedEnd fixed) {
    if (!valid(d, i, EntityKind::Line)) return fail(tr("L'entité n'est pas une ligne."));
    if (length <= 1e-9) return fail(tr("La longueur doit être strictement positive."));
    const Entity2D& l = d.entities[i];
    const double cur = lineLength(l);
    if (cur < 1e-12) return fail(tr("Ligne de longueur nulle."));
    if (fixed == FixedEnd::Start) {
        const Vec2 nb = add(l.a, mul(sub(l.b, l.a), length / cur));
        return setLinePoints(d, i, l.a, nb);
    }
    const Vec2 na = add(l.b, mul(sub(l.a, l.b), length / cur));
    return setLinePoints(d, i, na, l.b);
}

IoResult setLineAngle(Drawing& d, size_t i, double angleDeg, FixedEnd fixed) {
    if (!valid(d, i, EntityKind::Line)) return fail(tr("L'entité n'est pas une ligne."));
    const Entity2D& l = d.entities[i];
    const double L = lineLength(l);
    const Vec2 u{std::cos(rad(angleDeg)), std::sin(rad(angleDeg))};
    if (fixed == FixedEnd::Start) return setLinePoints(d, i, l.a, add(l.a, mul(u, L)));
    return setLinePoints(d, i, sub(l.b, mul(u, L)), l.b);
}

IoResult setCircle(Drawing& d, size_t i, const Vec2& center, double radius) {
    if (!valid(d, i, EntityKind::Circle)) return fail(tr("L'entité n'est pas un cercle."));
    if (radius <= 1e-9) return fail(tr("Le rayon doit être strictement positif."));
    d.entities[i].center = center;
    d.entities[i].radius = radius;
    return ok();
}

IoResult setArc(Drawing& d, size_t i, const Vec2& center, double radius, double startDeg, double endDeg) {
    if (!valid(d, i, EntityKind::Arc)) return fail(tr("L'entité n'est pas un arc."));
    if (radius <= 1e-9) return fail(tr("Le rayon doit être strictement positif."));
    if (std::abs(normalizeDeg(endDeg - startDeg)) < 1e-9) return fail(tr("Les angles de début et de fin sont identiques."));
    const Vec2 s0 = arcStart(d.entities[i]), e0 = arcEnd(d.entities[i]);
    Entity2D& a = d.entities[i];
    a.center = center;
    a.radius = radius;
    a.startDeg = normalizeDeg(startDeg);
    a.endDeg = normalizeDeg(endDeg);
    const Vec2 s1 = arcStart(a), e1 = arcEnd(a);
    moveConnected(d, s0, s1, {i});
    moveConnected(d, e0, e1, {i});
    return ok();
}

IoResult setArcRadiusKeepEnds(Drawing& d, size_t i, double radius) {
    if (!valid(d, i, EntityKind::Arc)) return fail(tr("L'entité n'est pas un arc."));
    const Entity2D a = d.entities[i];
    const Vec2 s = arcStart(a), e = arcEnd(a);
    const double c = len(sub(e, s));
    if (radius < c / 2.0 - 1e-9)
        return fail(trf("Rayon trop petit : il doit valoir au moins la moitié de la corde (%1 mm).", {fmt(3, c / 2.0)}));
    double sweep = deg(2.0 * std::asin(std::min(1.0, c / (2.0 * radius))));
    if (arcSweepDeg(a) > 180.0) sweep = 360.0 - sweep;   // on garde un grand arc s'il l'était
    std::optional<Entity2D> na = arcFromEndpointsSweep(s, e, sweep);
    if (!na) return fail(tr("Arc impossible avec ce rayon."));
    na->layer = a.layer;
    d.entities[i] = *na;
    return ok();
}

namespace {
// Sommet commun et extrémités éloignées de deux lignes raccordées.
bool sharedVertex(const Entity2D& li, const Entity2D& lj, Vec2& v, Vec2& fi, Vec2& fj, bool& jFarIsB) {
    const Vec2 pi[2] = {li.a, li.b}, pj[2] = {lj.a, lj.b};
    for (int x = 0; x < 2; ++x)
        for (int y = 0; y < 2; ++y)
            if (near(pi[x], pj[y], 1e-6)) {
                v = pi[x];
                fi = pi[1 - x];
                fj = pj[1 - y];
                jFarIsB = (y == 0);
                return true;
            }
    return false;
}
} // namespace

std::optional<double> angleBetweenLines(const Drawing& d, size_t i, size_t j, Vec2* vertex) {
    if (i == j || !valid(d, i, EntityKind::Line) || !valid(d, j, EntityKind::Line)) return std::nullopt;
    Vec2 v, fi, fj;
    bool jb = false;
    if (!sharedVertex(d.entities[i], d.entities[j], v, fi, fj, jb)) return std::nullopt;
    const Vec2 u = sub(fi, v), w = sub(fj, v);
    const double lu = len(u), lw = len(w);
    if (lu < 1e-12 || lw < 1e-12) return std::nullopt;
    if (vertex) *vertex = v;
    return deg(std::acos(std::clamp((u.x * w.x + u.y * w.y) / (lu * lw), -1.0, 1.0)));
}

IoResult setAngleBetweenLines(Drawing& d, size_t i, size_t j, double angleDeg) {
    if (angleDeg <= 1e-6 || angleDeg >= 180.0 - 1e-6) return fail(tr("L'angle doit être compris entre 0 et 180°."));
    if (i == j || !valid(d, i, EntityKind::Line) || !valid(d, j, EntityKind::Line))
        return fail(tr("Sélectionnez deux lignes."));
    Vec2 v, fi, fj;
    bool jFarIsB = false;
    if (!sharedVertex(d.entities[i], d.entities[j], v, fi, fj, jFarIsB))
        return fail(tr("Les deux lignes doivent avoir une extrémité commune."));
    const Vec2 u = sub(fi, v), w = sub(fj, v);
    const double phi = std::atan2(u.x * w.y - u.y * w.x, u.x * w.x + u.y * w.y);   // angle signé u -> w
    const double sign = phi >= 0 ? 1.0 : -1.0;
    const double base = std::atan2(u.y, u.x) + sign * rad(angleDeg);
    const Vec2 nf = add(v, mul(Vec2{std::cos(base), std::sin(base)}, len(w)));
    moveConnected(d, fj, nf, {i, j});
    if (jFarIsB) d.entities[j].b = nf; else d.entities[j].a = nf;
    return ok();
}

// ---------- congés et chanfreins ----------

namespace {

struct Corner {
    Vec2 v;              // sommet
    Vec2 u, w;           // directions unitaires vers les extrémités éloignées des lignes i et j
    double li = 0, lj = 0;
    bool iFarIsB = true, jFarIsB = true;
};

bool cornerOf(const Drawing& d, size_t i, size_t j, Corner& c) {
    if (i == j || !valid(d, i, EntityKind::Line) || !valid(d, j, EntityKind::Line)) return false;
    const Entity2D &a = d.entities[i], &b = d.entities[j];
    const Vec2 pa[2] = {a.a, a.b}, pb[2] = {b.a, b.b};
    for (int x = 0; x < 2; ++x)
        for (int y = 0; y < 2; ++y) {
            if (!near(pa[x], pb[y], 1e-6)) continue;
            c.v = pa[x];
            const Vec2 fi = pa[1 - x], fj = pb[1 - y];
            c.li = len(sub(fi, c.v));
            c.lj = len(sub(fj, c.v));
            if (c.li < 1e-12 || c.lj < 1e-12) return false;
            c.u = mul(sub(fi, c.v), 1.0 / c.li);
            c.w = mul(sub(fj, c.v), 1.0 / c.lj);
            c.iFarIsB = (x == 0);
            c.jFarIsB = (y == 0);
            return true;
        }
    return false;
}

void setNearEnd(Entity2D& line, bool farIsB, const Vec2& p) {
    if (farIsB) line.a = p; else line.b = p;
}

// Les deux lignes d'un coin au point p (exactement deux lignes, aucune autre entité ne s'y raccorde).
IoResult linesAtCorner(const Drawing& d, const Vec2& p, double tol, size_t& i, size_t& j) {
    std::vector<size_t> lines;
    double bestD = tol;
    Vec2 corner{};
    bool found = false;
    // sommet de ligne le plus proche du clic
    for (const auto& e : d.entities) {
        if (e.kind != EntityKind::Line) continue;
        for (const Vec2& q : {e.a, e.b}) {
            const double dd = len(sub(q, p));
            if (dd <= bestD) { bestD = dd; corner = q; found = true; }
        }
    }
    if (!found) return fail(tr("Cliquez près d'un coin entre deux lignes."));
    for (size_t k = 0; k < d.entities.size(); ++k) {
        const auto& e = d.entities[k];
        if (e.kind == EntityKind::Line && (near(e.a, corner, 1e-6) || near(e.b, corner, 1e-6))) lines.push_back(k);
        else if (e.kind == EntityKind::Arc && (near(arcStart(e), corner, 1e-6) || near(arcEnd(e), corner, 1e-6)))
            return fail(tr("Ce coin touche un arc : le congé ne se fait qu'entre deux lignes droites."));
    }
    if (lines.size() != 2) return fail(trf("Ce coin doit relier exactement deux lignes (il en relie %1).", {std::to_string(lines.size())}));
    i = lines[0];
    j = lines[1];
    return ok();
}

} // namespace

IoResult filletLines(Drawing& d, size_t i, size_t j, double radius, int* arcIndex) {
    if (radius <= 1e-9) return fail(tr("Le rayon du congé doit être strictement positif."));
    Corner c;
    if (!cornerOf(d, i, j, c)) return fail(tr("Sélectionnez deux lignes qui ont une extrémité commune."));
    const double theta = std::acos(std::clamp(c.u.x * c.w.x + c.u.y * c.w.y, -1.0, 1.0));   // angle intérieur
    if (theta < 1e-6 || theta > kPi - 1e-6) return fail(tr("Les deux lignes sont alignées : pas de coin à arrondir."));
    const double t = radius / std::tan(theta / 2.0);   // distance du sommet aux points de tangence
    const double tmax = std::min(c.li, c.lj);
    if (t > tmax + 1e-9) {
        const double rmax = tmax * std::tan(theta / 2.0);
        return fail(trf("Rayon trop grand pour ces lignes : %1 mm au maximum.", {fmt(3, rmax)}));
    }
    const Vec2 ti = add(c.v, mul(c.u, t)), tj = add(c.v, mul(c.w, t));
    const Vec2 bis = mul(add(c.u, c.w), 1.0 / len(add(c.u, c.w)));
    const Vec2 center = add(c.v, mul(bis, radius / std::sin(theta / 2.0)));
    Entity2D arc;
    arc.kind = EntityKind::Arc;
    arc.center = center;
    arc.radius = radius;
    arc.layer = d.entities[i].layer;
    const double ai = normalizeDeg(deg(std::atan2(ti.y - center.y, ti.x - center.x)));
    const double aj = normalizeDeg(deg(std::atan2(tj.y - center.y, tj.x - center.x)));
    const double sweep = 180.0 - deg(theta);
    // sens anti-horaire : de ti vers tj ou de tj vers ti, celui dont l'ouverture vaut 180° - angle
    if (std::abs(normalizeDeg(aj - ai) - sweep) < 1e-6) { arc.startDeg = ai; arc.endDeg = aj; }
    else { arc.startDeg = aj; arc.endDeg = ai; }
    // Ligne de longueur nulle après le congé (rayon maximal) : on la supprime.
    setNearEnd(d.entities[i], c.iFarIsB, ti);
    setNearEnd(d.entities[j], c.jFarIsB, tj);
    const size_t insertAt = std::max(i, j) + 1;
    d.entities.insert(d.entities.begin() + static_cast<std::ptrdiff_t>(insertAt), arc);
    int idx = static_cast<int>(insertAt);
    for (size_t k : {std::max(i, j), std::min(i, j)})
        if (lineLength(d.entities[k]) < 1e-9) {
            d.entities.erase(d.entities.begin() + static_cast<std::ptrdiff_t>(k));
            --idx;
        }
    if (arcIndex) *arcIndex = idx;
    return ok();
}

IoResult filletAtCorner(Drawing& d, const Vec2& p, double tol, double radius, int* arcIndex) {
    size_t i = 0, j = 0;
    const IoResult r = linesAtCorner(d, p, tol, i, j);
    if (!r.ok) return r;
    return filletLines(d, i, j, radius, arcIndex);
}

bool isFillet(const Drawing& d, size_t a, size_t* lineA, size_t* lineB) {
    if (!valid(d, a, EntityKind::Arc)) return false;
    const Entity2D& arc = d.entities[a];
    const Vec2 ends[2] = {arcStart(arc), arcEnd(arc)};
    size_t found[2] = {SIZE_MAX, SIZE_MAX};
    for (int k = 0; k < 2; ++k) {
        const Vec2 radial = sub(ends[k], arc.center);
        for (size_t m = 0; m < d.entities.size(); ++m) {
            const Entity2D& l = d.entities[m];
            if (l.kind != EntityKind::Line) continue;
            if (!near(l.a, ends[k], 1e-6) && !near(l.b, ends[k], 1e-6)) continue;
            const Vec2 dir = sub(l.b, l.a);
            const double L = len(dir);
            if (L < 1e-12) continue;
            // tangente : la ligne est perpendiculaire au rayon au point de contact
            if (std::abs(dir.x * radial.x + dir.y * radial.y) / (L * len(radial)) < 1e-6) { found[k] = m; break; }
        }
    }
    if (found[0] == SIZE_MAX || found[1] == SIZE_MAX || found[0] == found[1]) return false;
    if (lineA) *lineA = found[0];
    if (lineB) *lineB = found[1];
    return true;
}

IoResult setFilletRadius(Drawing& d, size_t a, double radius) {
    size_t i = 0, j = 0;
    if (!isFillet(d, a, &i, &j)) return fail(tr("Cet arc n'est pas un congé entre deux lignes tangentes."));
    const Entity2D arc = d.entities[a];
    const Vec2 s = arcStart(arc), e = arcEnd(arc);
    // Coin d'origine : intersection des deux droites prolongées.
    auto touching = [](const Entity2D& l, const Vec2& p) { return near(l.a, p, 1e-6); };
    Entity2D li = d.entities[i], lj = d.entities[j];
    const Vec2 pi0 = touching(li, s) ? li.a : li.b, pi1 = touching(li, s) ? li.b : li.a;   // pi0 : bout côté congé
    const Vec2 pj0 = touching(lj, e) ? lj.a : lj.b, pj1 = touching(lj, e) ? lj.b : lj.a;
    const Vec2 r1 = sub(pi0, pi1), r2 = sub(pj0, pj1);
    const double den = r1.x * r2.y - r1.y * r2.x;
    if (std::abs(den) < 1e-12) return fail(tr("Les lignes du congé sont parallèles."));
    const double tpar = ((pj1.x - pi1.x) * r2.y - (pj1.y - pi1.y) * r2.x) / den;
    const Vec2 corner = add(pi1, mul(r1, tpar));
    // Coin vif rétabli, arc supprimé
    if (touching(li, s)) d.entities[i].a = corner; else d.entities[i].b = corner;
    if (touching(lj, e)) d.entities[j].a = corner; else d.entities[j].b = corner;
    d.entities.erase(d.entities.begin() + static_cast<std::ptrdiff_t>(a));
    if (radius <= 1e-9) return ok();
    const size_t ni = i > a ? i - 1 : i, nj = j > a ? j - 1 : j;
    const Drawing backup = d;
    const IoResult r = filletLines(d, ni, nj, radius);
    if (!r.ok) {
        d = backup;   // rayon impossible : on remet le congé d'origine
        d.entities.insert(d.entities.begin() + static_cast<std::ptrdiff_t>(a), arc);
        if (touching(li, s)) d.entities[i].a = s; else d.entities[i].b = s;
        if (touching(lj, e)) d.entities[j].a = e; else d.entities[j].b = e;
        return r;
    }
    return ok();
}

IoResult chamferAtCorner(Drawing& d, const Vec2& p, double tol, double distance) {
    if (distance <= 1e-9) return fail(tr("La distance du chanfrein doit être strictement positive."));
    size_t i = 0, j = 0;
    IoResult r = linesAtCorner(d, p, tol, i, j);
    if (!r.ok) return r;
    Corner c;
    if (!cornerOf(d, i, j, c)) return fail(tr("Coin introuvable."));
    if (distance > std::min(c.li, c.lj) + 1e-9)
        return fail(trf("Chanfrein trop grand : %1 mm au maximum.", {fmt(3, std::min(c.li, c.lj))}));
    const Vec2 pi = add(c.v, mul(c.u, distance)), pj = add(c.v, mul(c.w, distance));
    setNearEnd(d.entities[i], c.iFarIsB, pi);
    setNearEnd(d.entities[j], c.jFarIsB, pj);
    Entity2D l;
    l.kind = EntityKind::Line;
    l.a = pi;
    l.b = pj;
    l.layer = d.entities[i].layer;
    d.entities.insert(d.entities.begin() + static_cast<std::ptrdiff_t>(std::max(i, j) + 1), l);
    for (size_t k : {std::max(i, j), std::min(i, j)})
        if (lineLength(d.entities[k]) < 1e-9) d.entities.erase(d.entities.begin() + static_cast<std::ptrdiff_t>(k));
    return ok();
}

Vec2 reflectPoint(const Vec2& p, const Vec2& a, const Vec2& b) {
    const Vec2 d{b.x - a.x, b.y - a.y};
    const double l2 = d.x * d.x + d.y * d.y;
    if (l2 < 1e-300) return p;
    const double t = ((p.x - a.x) * d.x + (p.y - a.y) * d.y) / l2;
    return {2 * (a.x + t * d.x) - p.x, 2 * (a.y + t * d.y) - p.y};
}

IoResult mirrorEntities(Drawing& d, const std::vector<size_t>& selection, size_t axisIndex, MirrorReport* report) {
    if (axisIndex >= d.entities.size() || d.entities[axisIndex].kind != EntityKind::Line)
        return fail(tr("Symétrie : l'axe doit être une ligne."));
    if (lineLength(d.entities[axisIndex]) < 1e-9) return fail(tr("Symétrie : l'axe est de longueur nulle."));
    ensureIds(d);
    Drawing work = d;
    MirrorReport rep;
    Entity2D& axisLine = work.entities[axisIndex];
    if (axisLine.layer != kAxisLayer) {
        axisLine.layer = kAxisLayer;
        rep.axisConverted = true;
    }
    const Entity2D axis = axisLine;
    const double phi = std::atan2(axis.b.y - axis.a.y, axis.b.x - axis.a.x) * 180.0 / kPi;
    auto onAxis = [&](const Vec2& p) {
        const Vec2 q = reflectPoint(p, axis.a, axis.b);
        return std::hypot(q.x - p.x, q.y - p.y) <= 1e-7;
    };
    unsigned next = 0;
    for (const Entity2D& e : work.entities) next = std::max(next, e.id);
    // Points déjà liés (sur l'axe, ou symétriques) : une jonction de deux entités ne reçoit qu'un lien, sinon
    // l'équation en double serait redondante (les extrémités confondues restent confondues d'elles-mêmes).
    std::set<std::pair<long long, long long>> pinned, paired;
    std::vector<size_t> sel = selection;
    std::sort(sel.begin(), sel.end());
    sel.erase(std::unique(sel.begin(), sel.end()), sel.end());
    for (size_t i : sel) {
        if (i >= d.entities.size() || i == axisIndex) continue;
        const Entity2D& src = d.entities[i];
        Entity2D m = src;
        m.id = ++next;
        bool allOnAxis = false;
        switch (src.kind) {
        case EntityKind::Line:
            m.a = reflectPoint(src.a, axis.a, axis.b);
            m.b = reflectPoint(src.b, axis.a, axis.b);
            allOnAxis = onAxis(src.a) && onAxis(src.b);
            break;
        case EntityKind::Circle:
            m.center = reflectPoint(src.center, axis.a, axis.b);
            break;
        case EntityKind::Arc:
            // Le sens anti-horaire s'inverse : début et fin échangés.
            m.center = reflectPoint(src.center, axis.a, axis.b);
            m.startDeg = normalizeDeg(2 * phi - src.endDeg);
            m.endDeg = normalizeDeg(2 * phi - src.startDeg);
            break;
        case EntityKind::Polyline:
            allOnAxis = true;
            for (Vec2& p : m.points) {
                allOnAxis = allOnAxis && onAxis(p);
                p = reflectPoint(p, axis.a, axis.b);
            }
            for (double& b : m.bulges) b = -b;
            break;
        }
        if (allOnAxis) { ++rep.onAxis; continue; }
        rep.added.push_back(int(work.entities.size()));
        work.entities.push_back(m);
        if (src.kind == EntityKind::Polyline) continue;   // non contraignable : copie seule
        // Liens : paires de points symétriques ; un point déjà sur l'axe (confondu avec sa copie) y reste posé.
        auto pair = [&](int p1, int p2) {
            const Vec2 p = *entityPoint(src, p1);
            const std::pair<long long, long long> key{std::llround(p.x * 1e6), std::llround(p.y * 1e6)};
            if (onAxis(p)) {
                if (pinned.insert(key).second) work.constraints.push_back({ConstraintType::PointOnEntity, axis.id, src.id, -1, p1, 0});
                return;
            }
            if (p1 != 2 && !paired.insert(key).second) return;   // centre : jamais partagé
            SketchConstraint c{ConstraintType::Symmetric, src.id, m.id, p1, p2, 0};
            c.e3 = axis.id;
            work.constraints.push_back(c);
        };
        if (src.kind == EntityKind::Line) {
            pair(0, 0);
            pair(1, 1);
        } else if (src.kind == EntityKind::Circle) {
            pair(2, 2);
            work.constraints.push_back({ConstraintType::Equal, src.id, m.id, -1, -1, 0});
        } else {
            pair(0, 1);
            pair(1, 0);
            work.constraints.push_back({ConstraintType::Equal, src.id, m.id, -1, -1, 0});
        }
        ++rep.linked;
    }
    if (rep.added.empty())
        return fail(rep.onAxis > 0 ? tr("Symétrie : les entités choisies sont sur l'axe, rien à copier.")
                                   : tr("Symétrie : sélectionnez les entités à copier, puis la ligne d'axe en dernier."));
    if (!work.constraints.empty()) {
        const SolveResult r = solveSketch(work);
        if (!r.ok) return fail(trf("Symétrie impossible : %1", {r.message}));
    }
    d = std::move(work);
    if (report) *report = rep;
    return ok();
}

IoResult explodePolyline(Drawing& d, size_t i) {
    if (!valid(d, i, EntityKind::Polyline)) return fail(tr("L'entité n'est pas une polyligne."));
    const Entity2D pl = d.entities[i];
    const size_t n = pl.points.size();
    if (n < 2) return fail(tr("Polyligne vide."));
    std::vector<Entity2D> parts;
    const size_t segs = pl.closed ? n : n - 1;
    for (size_t k = 0; k < segs; ++k) {
        const Vec2 p = pl.points[k], q = pl.points[(k + 1) % n];
        if (near(p, q, 1e-9)) continue;
        const double b = k < pl.bulges.size() ? pl.bulges[k] : 0.0;
        if (std::abs(b) < 1e-12) {
            Entity2D l;
            l.kind = EntityKind::Line;
            l.a = p;
            l.b = q;
            l.layer = pl.layer;
            parts.push_back(l);
            continue;
        }
        const double sweep = deg(4.0 * std::atan(std::abs(b)));
        std::optional<Entity2D> a = b > 0 ? arcFromEndpointsSweep(p, q, sweep) : arcFromEndpointsSweep(q, p, sweep);
        if (!a) continue;
        a->layer = pl.layer;
        parts.push_back(*a);
    }
    if (parts.empty()) return fail(tr("Polyligne sans segment exploitable."));
    d.entities.erase(d.entities.begin() + static_cast<std::ptrdiff_t>(i));
    d.entities.insert(d.entities.begin() + static_cast<std::ptrdiff_t>(i), parts.begin(), parts.end());
    return ok();
}

std::vector<SketchDimLabel> sketchDimensions(const Drawing& d, double off) {
    std::vector<SketchDimLabel> out;
    // Extrémités de lignes regroupées par position (pour les angles).
    struct End { int line; Vec2 far; Vec2 at; };
    std::map<std::pair<long long, long long>, std::vector<End>> ends;
    auto key = [](const Vec2& p) { return std::make_pair(std::llround(p.x * 1e4), std::llround(p.y * 1e4)); };

    for (size_t i = 0; i < d.entities.size(); ++i) {
        const Entity2D& e = d.entities[i];
        SketchDimLabel l;
        l.entity = static_cast<int>(i);
        switch (e.kind) {
        case EntityKind::Line: {
            const double L = lineLength(e);
            if (L < 1e-9) break;
            const Vec2 dir = mul(sub(e.b, e.a), 1.0 / L);
            const Vec2 n{-dir.y, dir.x};
            l.kind = SketchDimLabel::Kind::Length;
            l.anchor = add(mul(add(e.a, e.b), 0.5), mul(n, off));
            l.p1 = e.a;
            l.p2 = e.b;
            l.text = fmt(2, L);
            out.push_back(l);
            ends[key(e.a)].push_back({static_cast<int>(i), e.b, e.a});
            ends[key(e.b)].push_back({static_cast<int>(i), e.a, e.b});
            break;
        }
        case EntityKind::Circle:
            l.kind = SketchDimLabel::Kind::Diameter;
            l.anchor = {e.center.x, e.center.y + e.radius + off};
            l.text = "Ø " + fmt(2, 2.0 * e.radius);
            out.push_back(l);
            break;
        case EntityKind::Arc: {
            const double mid = e.startDeg + arcSweepDeg(e) / 2.0;
            const Vec2 pm = arcPoint(e, mid);
            const Vec2 radial{std::cos(rad(mid)), std::sin(rad(mid))};
            l.kind = SketchDimLabel::Kind::Radius;
            l.anchor = add(pm, mul(radial, off));
            l.text = "R " + fmt(2, e.radius);
            out.push_back(l);
            break;
        }
        case EntityKind::Polyline:
            break;
        }
    }

    for (const auto& kv : ends) {
        const auto& lst = kv.second;
        if (lst.size() != 2 || lst[0].line == lst[1].line) continue;   // angle seulement entre deux lignes
        const Vec2 vertex = lst[0].at;
        const Vec2 u = sub(lst[0].far, vertex), w = sub(lst[1].far, vertex);
        const double lu = len(u), lw = len(w);
        if (lu < 1e-9 || lw < 1e-9) continue;
        const double ang = deg(std::acos(std::clamp((u.x * w.x + u.y * w.y) / (lu * lw), -1.0, 1.0)));
        if (ang > 179.9 || ang < 0.1) continue;   // lignes alignées : pas d'angle à afficher
        double au = normalizeDeg(deg(std::atan2(u.y, u.x))), aw = normalizeDeg(deg(std::atan2(w.y, w.x)));
        if (normalizeDeg(aw - au) > 180.0) std::swap(au, aw);   // arc de cote anti-horaire du côté de l'angle intérieur
        SketchDimLabel l;
        l.kind = SketchDimLabel::Kind::Angle;
        l.entity = lst[0].line;
        l.vertex = vertex;
        l.arcRadius = std::min({off * 2.5, lu * 0.4, lw * 0.4});
        l.fromDeg = au;
        l.toDeg = au + normalizeDeg(aw - au);
        const double bis = rad((l.fromDeg + l.toDeg) / 2.0);
        l.anchor = add(vertex, mul(Vec2{std::cos(bis), std::sin(bis)}, l.arcRadius + off));
        l.text = fmt(1, ang) + "°";
        out.push_back(l);
    }
    return out;
}

} // namespace cao::geom
