#include "SketchSolver.h"
#include "geom/Text.h"
#include "NumFormat.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <unordered_map>

namespace cao::geom {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTol = 1e-8;          // écart toléré à la solution (mm)
constexpr double kJoinTol = 1e-6;      // extrémités considérées confondues (mm)
constexpr size_t kMaxEquations = 1500; // au-delà, calcul trop long en dense

IoResult ok() { return {true, {}}; }
IoResult fail(std::string m) { return {false, std::move(m)}; }

bool isLine(const Entity2D& e) { return e.kind == EntityKind::Line; }
bool isRound(const Entity2D& e) { return e.kind == EntityKind::Circle || e.kind == EntityKind::Arc; }
bool isSolvable(const Entity2D& e) { return isLine(e) || isRound(e); }

int paramCount(const Entity2D& e) {
    switch (e.kind) {
    case EntityKind::Line: return 4;
    case EntityKind::Circle: return 3;
    case EntityKind::Arc: return 5;
    default: return 0;
    }
}

double dist(const Vec2& a, const Vec2& b) { return std::hypot(a.x - b.x, a.y - b.y); }

// ---------------------------------------------------------------- paramètres

// Lecture / écriture des paramètres d'une entité (arcs : angles en radians).
void readParams(const Entity2D& e, double* p) {
    switch (e.kind) {
    case EntityKind::Line: p[0] = e.a.x; p[1] = e.a.y; p[2] = e.b.x; p[3] = e.b.y; break;
    case EntityKind::Circle: p[0] = e.center.x; p[1] = e.center.y; p[2] = e.radius; break;
    case EntityKind::Arc: {
        p[0] = e.center.x; p[1] = e.center.y; p[2] = e.radius;
        p[3] = e.startDeg * kPi / 180.0;
        double end = e.endDeg;
        while (end <= e.startDeg) end += 360.0;   // fin après le début : l'ouverture reste continue
        p[4] = end * kPi / 180.0;
        break;
    }
    default: break;
    }
}

void writeParams(Entity2D& e, const double* p) {
    switch (e.kind) {
    case EntityKind::Line: e.a = {p[0], p[1]}; e.b = {p[2], p[3]}; break;
    case EntityKind::Circle: e.center = {p[0], p[1]}; e.radius = p[2]; break;
    case EntityKind::Arc:
        e.center = {p[0], p[1]};
        e.radius = p[2];
        e.startDeg = normalizeDeg(p[3] * 180.0 / kPi);
        e.endDeg = normalizeDeg(p[4] * 180.0 / kPi);
        break;
    default: break;
    }
}

// Point d'une entité à partir de ses paramètres.
bool pointOf(EntityKind k, const double* p, int which, Vec2& out) {
    switch (k) {
    case EntityKind::Line:
        if (which == 0) { out = {p[0], p[1]}; return true; }
        if (which == 1) { out = {p[2], p[3]}; return true; }
        return false;
    case EntityKind::Circle:
        if (which == 2) { out = {p[0], p[1]}; return true; }
        return false;
    case EntityKind::Arc:
        if (which == 2) { out = {p[0], p[1]}; return true; }
        if (which == 0) { out = {p[0] + p[2] * std::cos(p[3]), p[1] + p[2] * std::sin(p[3])}; return true; }
        if (which == 1) { out = {p[0] + p[2] * std::cos(p[4]), p[1] + p[2] * std::sin(p[4])}; return true; }
        return false;
    default: return false;
    }
}

// ---------------------------------------------------------------- équations

enum class Eq {
    PointX, PointY,          // point(b1,w1) - point(b2,w2) (ou point fixe P0 si b2 < 0)
    Horizontal, Vertical,
    Parallel, Perpendicular,
    EqualLength, EqualRadius,
    TangentLine,             // ligne b1, cercle b2 : côté = sign
    TangentRound,            // cercles b1, b2 : sign > 0 extérieur, < 0 intérieur
    MidX, MidY,              // point(b2,w2) = milieu de la ligne b1
    OnLine, OnCircle,        // point(b2,w2) sur la ligne / le cercle b1
    Length, Radius, Diameter,
    Angle,                   // ligne b1 -> ligne b2, angle value (rad) orienté par sign
    Distance,                // point(b1,w1) - point(b2,w2)
    PointLine,               // point(b2,w2) à la ligne b1 : sign * distance signée = value
    ParamFix,                // paramètre index w1 du bloc b1 = value (entité fixe)
    SymMid, SymPerp          // points (b1,w1), (b2,w2) symétriques / ligne b3 : milieu sur l'axe, segment perpendiculaire
};

struct Block {
    int entity = -1;         // indice dans d.entities
    EntityKind kind = EntityKind::Line;
    int offset = 0;          // dans le vecteur des inconnues
};

struct Equation {
    Eq type;
    int b1 = -1, w1 = -1, b2 = -1, w2 = -1;
    double value = 0, sign = 1;
    Vec2 p0;                 // point fixe (PointX / PointY sans second bloc)
    int source = -1;         // contrainte d'origine (indice dans la liste combinée), -1 = implicite
    int b3 = -1;             // SymMid / SymPerp : ligne d'axe
};

struct System {
    std::vector<Block> blocks;
    std::vector<Equation> eqs;
    std::vector<double> x;   // inconnues
    std::vector<char> frozen;  // paramètre figé (entité fixe)

    const double* params(int b) const { return x.data() + blocks[size_t(b)].offset; }

    Vec2 point(int b, int w) const {
        Vec2 v;
        pointOf(blocks[size_t(b)].kind, params(b), w, v);
        return v;
    }
};

struct LineData {
    Vec2 a, d;
    double len;
};
LineData lineOf(const System& s, int b) {
    const double* p = s.params(b);
    LineData l{{p[0], p[1]}, {p[2] - p[0], p[3] - p[1]}, 0};
    l.len = std::hypot(l.d.x, l.d.y);
    return l;
}

double cross(const Vec2& a, const Vec2& b) { return a.x * b.y - a.y * b.x; }
double dot(const Vec2& a, const Vec2& b) { return a.x * b.x + a.y * b.y; }

double residual(const System& s, const Equation& e) {
    switch (e.type) {
    case Eq::PointX: return s.point(e.b1, e.w1).x - (e.b2 >= 0 ? s.point(e.b2, e.w2).x : e.p0.x);
    case Eq::PointY: return s.point(e.b1, e.w1).y - (e.b2 >= 0 ? s.point(e.b2, e.w2).y : e.p0.y);
    case Eq::Horizontal: { const double* p = s.params(e.b1); return p[3] - p[1]; }
    case Eq::Vertical: { const double* p = s.params(e.b1); return p[2] - p[0]; }
    case Eq::Parallel:
    case Eq::Perpendicular: {
        const LineData l1 = lineOf(s, e.b1), l2 = lineOf(s, e.b2);
        const double n = l1.len * l2.len;
        if (n < 1e-300) return 0;
        const double v = e.type == Eq::Parallel ? cross(l1.d, l2.d) : dot(l1.d, l2.d);
        return v / n * 0.5 * (l1.len + l2.len);   // sans dimension x longueur moyenne : écart en mm
    }
    case Eq::EqualLength: return lineOf(s, e.b1).len - lineOf(s, e.b2).len;
    case Eq::EqualRadius: return s.params(e.b1)[2] - s.params(e.b2)[2];
    case Eq::TangentLine: {
        const LineData l = lineOf(s, e.b1);
        if (l.len < 1e-300) return 0;
        const double* c = s.params(e.b2);
        return e.sign * cross(l.d, {c[0] - l.a.x, c[1] - l.a.y}) / l.len - c[2];
    }
    case Eq::TangentRound: {
        const double* c1 = s.params(e.b1);
        const double* c2 = s.params(e.b2);
        const double d = std::hypot(c1[0] - c2[0], c1[1] - c2[1]);
        return e.sign > 0 ? d - (c1[2] + c2[2]) : d - std::abs(c1[2] - c2[2]);
    }
    case Eq::MidX:
    case Eq::MidY: {
        const double* p = s.params(e.b1);
        const Vec2 q = s.point(e.b2, e.w2);
        return e.type == Eq::MidX ? q.x - 0.5 * (p[0] + p[2]) : q.y - 0.5 * (p[1] + p[3]);
    }
    case Eq::OnLine: {
        const LineData l = lineOf(s, e.b1);
        if (l.len < 1e-300) return 0;
        const Vec2 q = s.point(e.b2, e.w2);
        return cross(l.d, {q.x - l.a.x, q.y - l.a.y}) / l.len;
    }
    case Eq::OnCircle: {
        const double* c = s.params(e.b1);
        const Vec2 q = s.point(e.b2, e.w2);
        return std::hypot(q.x - c[0], q.y - c[1]) - c[2];
    }
    case Eq::Length: return lineOf(s, e.b1).len - e.value;
    case Eq::Radius: return s.params(e.b1)[2] - e.value;
    case Eq::Diameter: return 2.0 * s.params(e.b1)[2] - e.value;
    case Eq::Angle: {
        const LineData l1 = lineOf(s, e.b1), l2 = lineOf(s, e.b2);
        const double n = l1.len * l2.len;
        if (n < 1e-300) return 0;
        const double target = e.sign * e.value;
        return (cross(l1.d, l2.d) * std::cos(target) - dot(l1.d, l2.d) * std::sin(target)) / n * 0.5 * (l1.len + l2.len);
    }
    case Eq::Distance: return dist(s.point(e.b1, e.w1), s.point(e.b2, e.w2)) - e.value;
    case Eq::PointLine: {
        const LineData l = lineOf(s, e.b1);
        if (l.len < 1e-300) return 0;
        const Vec2 q = s.point(e.b2, e.w2);
        return e.sign * cross(l.d, {q.x - l.a.x, q.y - l.a.y}) / l.len - e.value;
    }
    case Eq::ParamFix: return s.params(e.b1)[e.w1] - e.value;
    case Eq::SymMid:
    case Eq::SymPerp: {
        const LineData l = lineOf(s, e.b3);
        if (l.len < 1e-300) return 0;
        const Vec2 p = s.point(e.b1, e.w1), q = s.point(e.b2, e.w2);
        if (e.type == Eq::SymMid) return cross(l.d, {0.5 * (p.x + q.x) - l.a.x, 0.5 * (p.y + q.y) - l.a.y}) / l.len;
        return dot(l.d, {q.x - p.x, q.y - p.y}) / l.len;
    }
    }
    return 0;
}

// Résolution linéaire dense par élimination de Gauss avec pivot partiel (A : n x n, modifiée).
bool solveDense(std::vector<double>& A, std::vector<double>& b, size_t n) {
    for (size_t k = 0; k < n; ++k) {
        size_t piv = k;
        double best = std::abs(A[k * n + k]);
        for (size_t r = k + 1; r < n; ++r)
            if (std::abs(A[r * n + k]) > best) { best = std::abs(A[r * n + k]); piv = r; }
        if (best < 1e-300) return false;
        if (piv != k) {
            for (size_t c = 0; c < n; ++c) std::swap(A[k * n + c], A[piv * n + c]);
            std::swap(b[k], b[piv]);
        }
        const double inv = 1.0 / A[k * n + k];
        for (size_t r = k + 1; r < n; ++r) {
            const double f = A[r * n + k] * inv;
            if (f == 0.0) continue;
            for (size_t c = k; c < n; ++c) A[r * n + c] -= f * A[k * n + c];
            b[r] -= f * b[k];
        }
    }
    for (size_t k = n; k-- > 0;) {
        double v = b[k];
        for (size_t c = k + 1; c < n; ++c) v -= A[k * n + c] * b[c];
        b[k] = v / A[k * n + k];
    }
    return true;
}

struct SparseRow {
    int cols[16];
    double vals[16];
    int n = 0;
};

// Jacobienne par différences finies, seulement sur les paramètres des blocs de chaque équation.
void jacobian(System& s, std::vector<SparseRow>& J) {
    J.assign(s.eqs.size(), {});
    for (size_t i = 0; i < s.eqs.size(); ++i) {
        const Equation& e = s.eqs[i];
        SparseRow& row = J[i];
        for (int b : {e.b1, e.b2, e.b3}) {
            if (b < 0) continue;
            const Block& blk = s.blocks[size_t(b)];
            const int np = paramCount(Entity2D{blk.kind});
            for (int k = 0; k < np; ++k) {
                const int col = blk.offset + k;
                if (s.frozen[size_t(col)]) continue;
                bool dup = false;
                for (int t = 0; t < row.n; ++t) dup = dup || row.cols[t] == col;
                if (dup || row.n >= 16) continue;
                const double x0 = s.x[size_t(col)];
                const double h = 1e-7 * std::max(1.0, std::abs(x0));
                s.x[size_t(col)] = x0 + h;
                const double fp = residual(s, e);
                s.x[size_t(col)] = x0 - h;
                const double fm = residual(s, e);
                s.x[size_t(col)] = x0;
                row.cols[row.n] = col;
                row.vals[row.n] = (fp - fm) / (2 * h);
                ++row.n;
            }
        }
    }
}

double maxAbs(const std::vector<double>& v) {
    double m = 0;
    for (double a : v) m = std::max(m, std::abs(a));
    return m;
}

std::vector<double> residuals(const System& s) {
    std::vector<double> f(s.eqs.size());
    for (size_t i = 0; i < s.eqs.size(); ++i) f[i] = residual(s, s.eqs[i]);
    return f;
}

// Gauss-Newton à pas de norme minimale, amorti (Levenberg) : x reste au plus près du dessin de départ.
bool gaussNewton(System& s, double& finalResidual) {
    const size_t m = s.eqs.size();
    std::vector<double> f = residuals(s);
    double norm = maxAbs(f);
    double lambda = 1e-10;
    std::vector<SparseRow> J;
    for (int it = 0; it < 200 && norm > kTol; ++it) {
        jacobian(s, J);
        std::vector<double> A(m * m, 0.0);
        for (size_t i = 0; i < m; ++i)
            for (size_t j = i; j < m; ++j) {
                double v = 0;
                for (int a = 0; a < J[i].n; ++a)
                    for (int b = 0; b < J[j].n; ++b)
                        if (J[i].cols[a] == J[j].cols[b]) v += J[i].vals[a] * J[j].vals[b];
                A[i * m + j] = A[j * m + i] = v;
            }
        bool improved = false;
        while (lambda < 1e8) {
            std::vector<double> M = A, y = f;
            for (size_t i = 0; i < m; ++i) M[i * m + i] += lambda * (1.0 + A[i * m + i]);
            if (solveDense(M, y, m)) {
                const std::vector<double> x0 = s.x;
                for (size_t i = 0; i < m; ++i)
                    for (int a = 0; a < J[i].n; ++a) s.x[size_t(J[i].cols[a])] -= J[i].vals[a] * y[i];
                std::vector<double> f2 = residuals(s);
                const double n2 = maxAbs(f2);
                if (n2 < norm) {
                    f.swap(f2);
                    norm = n2;
                    lambda = std::max(lambda * 0.1, 1e-12);
                    improved = true;
                    break;
                }
                s.x = x0;
            }
            lambda *= 10.0;
        }
        if (!improved) break;
    }
    finalResidual = norm;
    return norm <= kTol;
}

// Rang de la jacobienne (élimination avec pivot total, tolérance relative).
int rankOf(System& s) {
    std::vector<SparseRow> J;
    jacobian(s, J);
    const size_t m = J.size(), n = s.x.size();
    if (m == 0 || n == 0) return 0;
    std::vector<double> A(m * n, 0.0);
    double maxv = 0;
    for (size_t i = 0; i < m; ++i)
        for (int a = 0; a < J[i].n; ++a) {
            A[i * n + size_t(J[i].cols[a])] = J[i].vals[a];
            maxv = std::max(maxv, std::abs(J[i].vals[a]));
        }
    const double tol = 1e-9 * std::max(1.0, maxv);
    int rank = 0;
    std::vector<char> usedRow(m, 0);
    for (size_t c = 0; c < n; ++c) {
        size_t piv = m;
        double best = tol;
        for (size_t r = 0; r < m; ++r)
            if (!usedRow[r] && std::abs(A[r * n + c]) > best) { best = std::abs(A[r * n + c]); piv = r; }
        if (piv == m) continue;
        usedRow[piv] = 1;
        ++rank;
        for (size_t r = 0; r < m; ++r) {
            if (r == piv || A[r * n + c] == 0.0) continue;
            const double f = A[r * n + c] / A[piv * n + c];
            for (size_t k = c; k < n; ++k) A[r * n + k] -= f * A[piv * n + k];
        }
    }
    return rank;
}

bool validConstraint(const Drawing& d, const SketchConstraint& c) {
    const Entity2D* a = entityById(d, c.e1);
    if (!a || !isSolvable(*a)) return false;
    const Entity2D* b = c.e2 ? entityById(d, c.e2) : nullptr;
    auto hasPoint = [](const Entity2D* e, int w) { return e && entityPoint(*e, w).has_value(); };
    switch (c.type) {
    case ConstraintType::Coincident:
    case ConstraintType::Distance:
        return b && isSolvable(*b) && hasPoint(a, c.p1) && hasPoint(b, c.p2);
    case ConstraintType::Horizontal:
    case ConstraintType::Vertical:
    case ConstraintType::Length:
        return isLine(*a);
    case ConstraintType::Parallel:
    case ConstraintType::Perpendicular:
    case ConstraintType::Angle:
        return b && isLine(*a) && isLine(*b) && c.e1 != c.e2;
    case ConstraintType::Equal:
        return b && c.e1 != c.e2 && ((isLine(*a) && isLine(*b)) || (isRound(*a) && isRound(*b)));
    case ConstraintType::Tangent:
        return b && c.e1 != c.e2 && isSolvable(*b) && (isRound(*a) || isRound(*b)) && !(isLine(*a) && isLine(*b));
    case ConstraintType::Concentric:
        return b && c.e1 != c.e2 && isRound(*a) && isRound(*b);
    case ConstraintType::Fixed:
        return c.p1 < 0 || hasPoint(a, c.p1);
    case ConstraintType::Midpoint:
    case ConstraintType::PointLineDistance:
        return b && isLine(*a) && isSolvable(*b) && hasPoint(b, c.p2) && c.e1 != c.e2;
    case ConstraintType::PointOnEntity:
        return b && isSolvable(*b) && hasPoint(b, c.p2) && c.e1 != c.e2;
    case ConstraintType::Radius:
        return isRound(*a);
    case ConstraintType::Diameter:
        return isRound(*a);
    case ConstraintType::Symmetric: {
        const Entity2D* axis = c.e3 ? entityById(d, c.e3) : nullptr;
        return b && isSolvable(*b) && hasPoint(a, c.p1) && hasPoint(b, c.p2) && axis && isLine(*axis) &&
               c.e3 != c.e1 && c.e3 != c.e2 && !(c.e1 == c.e2 && c.p1 == c.p2);
    }
    }
    return false;
}

// Construit le système : blocs des entités concernées (contraintes + extrémités raccordées), équations.
bool buildSystem(const Drawing& d, const std::vector<SketchConstraint>& all, System& s, std::string& error) {
    // Points d'extrémité (lignes, arcs) pour les coïncidences implicites.
    struct EndPt { Vec2 p; int entity; int which; };
    std::vector<EndPt> ends;
    std::vector<Vec2> polyVerts;
    for (size_t i = 0; i < d.entities.size(); ++i) {
        const Entity2D& e = d.entities[i];
        if (isLine(e) || e.kind == EntityKind::Arc) {
            for (int w : {0, 1}) ends.push_back({*entityPoint(e, w), int(i), w});
        } else if (e.kind == EntityKind::Polyline) {
            for (const Vec2& v : e.points) polyVerts.push_back(v);
        }
    }
    std::sort(ends.begin(), ends.end(), [](const EndPt& a, const EndPt& b) { return a.p.x < b.p.x; });
    // Groupes de points confondus (union-find sur les indices de « ends »).
    std::vector<int> parent(ends.size());
    for (size_t i = 0; i < ends.size(); ++i) parent[i] = int(i);
    auto find = [&](int i) { while (parent[size_t(i)] != i) i = parent[size_t(i)] = parent[size_t(parent[size_t(i)])]; return i; };
    for (size_t i = 0; i < ends.size(); ++i)
        for (size_t j = i + 1; j < ends.size() && ends[j].p.x - ends[i].p.x <= kJoinTol; ++j)
            if (dist(ends[i].p, ends[j].p) <= kJoinTol && ends[i].entity != ends[j].entity) parent[size_t(find(int(j)))] = find(int(i));

    // Entités à résoudre : celles des contraintes, puis celles qui leur sont raccordées (de proche en proche).
    std::vector<char> active(d.entities.size(), 0);
    std::vector<int> queue;
    auto activate = [&](unsigned id) {
        const int i = indexOfId(d, id);
        if (i >= 0 && !active[size_t(i)] && isSolvable(d.entities[size_t(i)])) { active[size_t(i)] = 1; queue.push_back(i); }
    };
    for (const SketchConstraint& c : all) {
        activate(c.e1);
        if (c.e2) activate(c.e2);
        if (c.e3) activate(c.e3);
    }
    std::multimap<int, size_t> byEntity;   // entité -> indices dans ends
    for (size_t k = 0; k < ends.size(); ++k) byEntity.emplace(ends[k].entity, k);
    std::multimap<int, size_t> byGroup;
    for (size_t k = 0; k < ends.size(); ++k) byGroup.emplace(find(int(k)), k);
    for (size_t q = 0; q < queue.size(); ++q) {
        const auto range = byEntity.equal_range(queue[q]);
        for (auto it = range.first; it != range.second; ++it) {
            const auto g = byGroup.equal_range(find(int(it->second)));
            for (auto jt = g.first; jt != g.second; ++jt) {
                const int other = ends[jt->second].entity;
                if (!active[size_t(other)]) { active[size_t(other)] = 1; queue.push_back(other); }
            }
        }
    }

    std::vector<int> blockOf(d.entities.size(), -1);
    int offset = 0;
    for (size_t i = 0; i < d.entities.size(); ++i) {
        if (!active[i]) continue;
        const Entity2D& e = d.entities[i];
        blockOf[i] = int(s.blocks.size());
        s.blocks.push_back({int(i), e.kind, offset});
        s.x.resize(size_t(offset + paramCount(e)));
        readParams(e, s.x.data() + offset);
        offset += paramCount(e);
    }
    s.frozen.assign(s.x.size(), 0);

    // Coïncidences implicites : chaque point d'un groupe lié au premier point du groupe.
    std::map<int, size_t> firstOfGroup;
    for (size_t k = 0; k < ends.size(); ++k) {
        if (blockOf[size_t(ends[k].entity)] < 0) continue;
        const int g = find(int(k));
        auto it = firstOfGroup.find(g);
        if (it == firstOfGroup.end()) { firstOfGroup.emplace(g, k); continue; }
        const EndPt& a = ends[it->second];
        const EndPt& b = ends[k];
        for (Eq t : {Eq::PointX, Eq::PointY})
            s.eqs.push_back({t, blockOf[size_t(a.entity)], a.which, blockOf[size_t(b.entity)], b.which, 0, 1, {}, -1});
    }
    // Extrémités posées sur un sommet de polyligne (immobile).
    for (const EndPt& e : ends) {
        if (blockOf[size_t(e.entity)] < 0) continue;
        for (const Vec2& v : polyVerts)
            if (dist(v, e.p) <= kJoinTol) {
                Equation q{Eq::PointX, blockOf[size_t(e.entity)], e.which, -1, -1, 0, 1, v, -1};
                s.eqs.push_back(q);
                q.type = Eq::PointY;
                s.eqs.push_back(q);
                break;
            }
    }

    // Contraintes explicites.
    for (size_t ci = 0; ci < all.size(); ++ci) {
        const SketchConstraint& c = all[ci];
        const int i1 = indexOfId(d, c.e1), i2 = c.e2 ? indexOfId(d, c.e2) : -1;
        const int b1 = i1 >= 0 ? blockOf[size_t(i1)] : -1, b2 = i2 >= 0 ? blockOf[size_t(i2)] : -1;
        if (b1 < 0) continue;
        auto eq = [&](Eq t, int bb1, int ww1, int bb2, int ww2, double value = 0, double sign = 1) {
            s.eqs.push_back({t, bb1, ww1, bb2, ww2, value, sign, {}, int(ci)});
        };
        const LineData l1 = isLine(d.entities[size_t(i1)]) ? lineOf(s, b1) : LineData{};
        switch (c.type) {
        case ConstraintType::Coincident:
            eq(Eq::PointX, b1, c.p1, b2, c.p2);
            eq(Eq::PointY, b1, c.p1, b2, c.p2);
            break;
        case ConstraintType::Horizontal: eq(Eq::Horizontal, b1, -1, -1, -1); break;
        case ConstraintType::Vertical: eq(Eq::Vertical, b1, -1, -1, -1); break;
        case ConstraintType::Parallel: eq(Eq::Parallel, b1, -1, b2, -1); break;
        case ConstraintType::Perpendicular: eq(Eq::Perpendicular, b1, -1, b2, -1); break;
        case ConstraintType::Equal:
            eq(isLine(d.entities[size_t(i1)]) ? Eq::EqualLength : Eq::EqualRadius, b1, -1, b2, -1);
            break;
        case ConstraintType::Tangent: {
            int lb = b1, cb = b2;
            if (!isLine(d.entities[size_t(i1)]) && i2 >= 0 && isLine(d.entities[size_t(i2)])) std::swap(lb, cb);
            if (s.blocks[size_t(lb)].kind == EntityKind::Line) {
                // Côté de la ligne où se trouve le centre, pris dans la géométrie actuelle.
                const LineData l = lineOf(s, lb);
                const double* cc = s.params(cb);
                const double side = cross(l.d, {cc[0] - l.a.x, cc[1] - l.a.y});
                eq(Eq::TangentLine, lb, -1, cb, -1, 0, side < 0 ? -1.0 : 1.0);
            } else {
                // Contact extérieur ou intérieur : le plus proche de la situation actuelle.
                const double* p = s.params(b1);
                const double* q = s.params(b2);
                const double dd = std::hypot(p[0] - q[0], p[1] - q[1]);
                const double ext = std::abs(dd - (p[2] + q[2])), in = std::abs(dd - std::abs(p[2] - q[2]));
                eq(Eq::TangentRound, b1, -1, b2, -1, 0, ext <= in ? 1.0 : -1.0);
            }
            break;
        }
        case ConstraintType::Concentric:
            eq(Eq::PointX, b1, 2, b2, 2);
            eq(Eq::PointY, b1, 2, b2, 2);
            break;
        case ConstraintType::Fixed:
            if (c.p1 < 0) {
                const Block& blk = s.blocks[size_t(b1)];
                for (int k = 0; k < paramCount(Entity2D{blk.kind}); ++k) s.frozen[size_t(blk.offset + k)] = 1;
            } else {
                const Vec2 p = s.point(b1, c.p1);
                s.eqs.push_back({Eq::PointX, b1, c.p1, -1, -1, 0, 1, p, int(ci)});
                s.eqs.push_back({Eq::PointY, b1, c.p1, -1, -1, 0, 1, p, int(ci)});
            }
            break;
        case ConstraintType::Midpoint:
            eq(Eq::MidX, b1, -1, b2, c.p2);
            eq(Eq::MidY, b1, -1, b2, c.p2);
            break;
        case ConstraintType::PointOnEntity:
            eq(isLine(d.entities[size_t(i1)]) ? Eq::OnLine : Eq::OnCircle, b1, -1, b2, c.p2);
            break;
        case ConstraintType::Length: eq(Eq::Length, b1, -1, -1, -1, c.value); break;
        case ConstraintType::Radius: eq(Eq::Radius, b1, -1, -1, -1, c.value); break;
        case ConstraintType::Diameter: eq(Eq::Diameter, b1, -1, -1, -1, c.value); break;
        case ConstraintType::Angle: {
            const LineData l2 = lineOf(s, b2);
            const double cr = cross(l1.d, l2.d);
            eq(Eq::Angle, b1, -1, b2, -1, c.value * kPi / 180.0, cr < 0 ? -1.0 : 1.0);
            break;
        }
        case ConstraintType::Distance: eq(Eq::Distance, b1, c.p1, b2, c.p2, c.value); break;
        case ConstraintType::PointLineDistance: {
            const Vec2 q = s.point(b2, c.p2);
            const double side = l1.len > 0 ? cross(l1.d, {q.x - l1.a.x, q.y - l1.a.y}) : 1.0;
            eq(Eq::PointLine, b1, -1, b2, c.p2, c.value, side < 0 ? -1.0 : 1.0);
            break;
        }
        case ConstraintType::Symmetric: {
            const int i3 = indexOfId(d, c.e3);
            const int b3 = i3 >= 0 ? blockOf[size_t(i3)] : -1;
            if (b2 < 0 || b3 < 0) break;
            for (Eq t : {Eq::SymMid, Eq::SymPerp}) {
                Equation q{t, b1, c.p1, b2, c.p2, 0, 1, {}, int(ci)};
                q.b3 = b3;
                s.eqs.push_back(q);
            }
            break;
        }
        }
    }
    // Équations sans aucun paramètre libre (entités figées) : remplacées par une vérification.
    if (s.eqs.size() > kMaxEquations) {
        error = trf("Esquisse trop grande pour le solveur de contraintes (%1 équations, maximum %2).",
                    {std::to_string(s.eqs.size()), std::to_string(kMaxEquations)});
        return false;
    }
    return true;
}

bool degenerate(const Drawing& d) {
    for (const Entity2D& e : d.entities) {
        if (isLine(e) && dist(e.a, e.b) < 1e-9) return true;
        if (isRound(e) && !(e.radius > 1e-9)) return true;
        if (!std::isfinite(e.a.x) || !std::isfinite(e.a.y) || !std::isfinite(e.b.x) || !std::isfinite(e.b.y) ||
            !std::isfinite(e.center.x) || !std::isfinite(e.center.y) || !std::isfinite(e.radius))
            return true;
    }
    return false;
}

struct RawSolve {
    bool ok = false;
    double residual = 0;
    int rank = 0, eqs = 0, unknowns = 0;
    std::string error;
};

RawSolve solveRaw(Drawing& d, const std::vector<SketchConstraint>& all) {
    RawSolve r;
    System s;
    if (!buildSystem(d, all, s, r.error)) return r;
    r.eqs = int(s.eqs.size());
    for (char f : s.frozen) r.unknowns += f ? 0 : 1;
    if (!gaussNewton(s, r.residual)) return r;
    Drawing out = d;
    for (const Block& b : s.blocks) writeParams(out.entities[size_t(b.entity)], s.params(int(&b - s.blocks.data())));
    if (degenerate(out)) {
        r.error = tr("La solution écrase une entité (longueur ou rayon nul).");
        return r;
    }
    r.rank = rankOf(s);
    d = std::move(out);
    r.ok = true;
    return r;
}

std::string num(double v, int decimals = 2) { return fixedNumber(v, decimals); }

} // namespace

// ---------------------------------------------------------------- identifiants

const Entity2D* entityById(const Drawing& d, unsigned id) {
    const int i = indexOfId(d, id);
    return i < 0 ? nullptr : &d.entities[size_t(i)];
}

int indexOfId(const Drawing& d, unsigned id) {
    if (id == 0) return -1;
    for (size_t i = 0; i < d.entities.size(); ++i)
        if (d.entities[i].id == id) return int(i);
    return -1;
}

void ensureIds(Drawing& d) {
    unsigned next = 0;
    for (const Entity2D& e : d.entities) next = std::max(next, e.id);
    std::set<unsigned> seen;
    for (Entity2D& e : d.entities) {
        if (e.id == 0 || !seen.insert(e.id).second) {
            e.id = ++next;
            seen.insert(e.id);
        }
    }
    d.constraints.erase(std::remove_if(d.constraints.begin(), d.constraints.end(),
                                       [&](const SketchConstraint& c) { return !validConstraint(d, c); }),
                        d.constraints.end());
}

std::optional<Vec2> entityPoint(const Entity2D& e, int which) {
    double p[5];
    readParams(e, p);
    Vec2 v;
    if (!isSolvable(e) || !pointOf(e.kind, p, which, v)) return std::nullopt;
    return v;
}

// ---------------------------------------------------------------- résolution

SolveResult solveSketch(Drawing& d, const std::vector<SketchConstraint>& extra) {
    ensureIds(d);
    SolveResult res;
    std::vector<SketchConstraint> all = d.constraints;
    for (const SketchConstraint& c : extra)
        if (validConstraint(d, c)) all.push_back(c);

    // Degrés de liberté des entités hors du système (libres) : comptés aussi.
    auto totalParams = [&]() {
        int n = 0;
        for (const Entity2D& e : d.entities) n += paramCount(e);
        return n;
    };
    Drawing work = d;
    RawSolve r = solveRaw(work, all);
    res.unknowns = r.unknowns;
    res.equations = r.eqs;
    res.residual = r.residual;
    if (r.ok) {
        // Inconnues du système + paramètres des entités non concernées (libres).
        System probe;
        std::string err;
        buildSystem(work, all, probe, err);
        int inSystem = int(probe.x.size());
        res.dof = (totalParams() - inSystem) + (r.unknowns - r.rank);
        res.redundant = r.eqs - r.rank;
        res.ok = true;
        d = std::move(work);
        res.message = res.dof == 0 ? tr("Esquisse entièrement contrainte.")
                                   : trf("Degrés de liberté restants : %1.", {std::to_string(res.dof)});
        return res;
    }
    if (!r.error.empty()) {
        res.message = r.error;
        return res;
    }
    // Échec : recherche des contraintes dont le retrait rend l'esquisse résoluble.
    if (d.constraints.size() <= 60) {
        for (size_t k = 0; k < d.constraints.size(); ++k) {
            std::vector<SketchConstraint> without;
            for (size_t j = 0; j < all.size(); ++j)
                if (j != k) without.push_back(all[j]);
            Drawing w2 = d;
            if (solveRaw(w2, without).ok) res.conflicting.push_back(k);
        }
    }
    res.message = trf("Contraintes incompatibles : l'esquisse ne peut pas les satisfaire toutes (écart %1 mm).",
                      {num(r.residual, 4)});
    return res;
}

// ---------------------------------------------------------------- pose des contraintes

bool isDimension(ConstraintType t) {
    switch (t) {
    case ConstraintType::Length:
    case ConstraintType::Radius:
    case ConstraintType::Diameter:
    case ConstraintType::Angle:
    case ConstraintType::Distance:
    case ConstraintType::PointLineDistance:
        return true;
    default:
        return false;
    }
}

std::optional<double> measuredValue(const Drawing& d, const SketchConstraint& c) {
    const Entity2D* a = entityById(d, c.e1);
    const Entity2D* b = c.e2 ? entityById(d, c.e2) : nullptr;
    if (!a) return std::nullopt;
    switch (c.type) {
    case ConstraintType::Length: return isLine(*a) ? std::optional<double>(dist(a->a, a->b)) : std::nullopt;
    case ConstraintType::Radius: return isRound(*a) ? std::optional<double>(a->radius) : std::nullopt;
    case ConstraintType::Diameter: return isRound(*a) ? std::optional<double>(2 * a->radius) : std::nullopt;
    case ConstraintType::Angle: {
        if (!b || !isLine(*a) || !isLine(*b)) return std::nullopt;
        const Vec2 d1{a->b.x - a->a.x, a->b.y - a->a.y}, d2{b->b.x - b->a.x, b->b.y - b->a.y};
        return std::abs(std::atan2(cross(d1, d2), dot(d1, d2))) * 180.0 / kPi;
    }
    case ConstraintType::Distance: {
        if (!b) return std::nullopt;
        const auto p = entityPoint(*a, c.p1), q = entityPoint(*b, c.p2);
        if (!p || !q) return std::nullopt;
        return dist(*p, *q);
    }
    case ConstraintType::PointLineDistance: {
        if (!b || !isLine(*a)) return std::nullopt;
        const auto q = entityPoint(*b, c.p2);
        const double len = dist(a->a, a->b);
        if (!q || len < 1e-300) return std::nullopt;
        return std::abs(cross({a->b.x - a->a.x, a->b.y - a->a.y}, {q->x - a->a.x, q->y - a->a.y})) / len;
    }
    default: return std::nullopt;
    }
}

namespace {

std::vector<int> pointIdsOf(const Entity2D& e, bool withCenter) {
    switch (e.kind) {
    case EntityKind::Line: return {0, 1};
    case EntityKind::Arc: return withCenter ? std::vector<int>{0, 1, 2} : std::vector<int>{0, 1};
    case EntityKind::Circle: return {2};
    default: return {};
    }
}

// Paire de points (un sur chaque entité) la plus proche.
void closestPoints(const Entity2D& a, const Entity2D& b, bool withCenter, int& pa, int& pb) {
    double best = std::numeric_limits<double>::max();
    for (int i : pointIdsOf(a, withCenter))
        for (int j : pointIdsOf(b, withCenter)) {
            const double dd = dist(*entityPoint(a, i), *entityPoint(b, j));
            if (dd < best) { best = dd; pa = i; pb = j; }
        }
}

double pointToEntity(const Entity2D& e, const Vec2& p) {
    if (isLine(e)) {
        const Vec2 d{e.b.x - e.a.x, e.b.y - e.a.y};
        const double len = std::hypot(d.x, d.y);
        return len < 1e-300 ? dist(e.a, p) : std::abs(cross(d, {p.x - e.a.x, p.y - e.a.y})) / len;
    }
    return std::abs(dist(e.center, p) - e.radius);
}

// Symétrique du point p par rapport à la droite (a, b).
Vec2 reflectAcross(const Vec2& p, const Vec2& a, const Vec2& b) {
    const Vec2 d{b.x - a.x, b.y - a.y};
    const double l2 = d.x * d.x + d.y * d.y;
    if (l2 < 1e-300) return p;
    const double t = ((p.x - a.x) * d.x + (p.y - a.y) * d.y) / l2;
    const Vec2 foot{a.x + t * d.x, a.y + t * d.y};
    return {2 * foot.x - p.x, 2 * foot.y - p.y};
}

bool sameConstraint(const SketchConstraint& a, const SketchConstraint& b) {
    if (a.type != b.type) return false;
    const bool direct = a.e1 == b.e1 && a.e2 == b.e2 && a.p1 == b.p1 && a.p2 == b.p2;
    const bool swapped = a.e1 == b.e2 && a.e2 == b.e1 && a.p1 == b.p2 && a.p2 == b.p1;
    if (a.type == ConstraintType::Symmetric) return a.e3 == b.e3 && (direct || swapped);
    switch (a.type) {
    case ConstraintType::Parallel:
    case ConstraintType::Perpendicular:
    case ConstraintType::Equal:
    case ConstraintType::Tangent:
    case ConstraintType::Concentric:
    case ConstraintType::Coincident:
    case ConstraintType::Distance:
        return direct || swapped;
    default:
        return direct;
    }
}

} // namespace

std::string constraintName(ConstraintType t) {
    switch (t) {
    case ConstraintType::Coincident: return tr("Coïncidente");
    case ConstraintType::Horizontal: return tr("Horizontale");
    case ConstraintType::Vertical: return tr("Verticale");
    case ConstraintType::Parallel: return tr("Parallèle");
    case ConstraintType::Perpendicular: return tr("Perpendiculaire");
    case ConstraintType::Equal: return tr("Égale");
    case ConstraintType::Tangent: return tr("Tangente");
    case ConstraintType::Concentric: return tr("Concentrique");
    case ConstraintType::Fixed: return tr("Fixe");
    case ConstraintType::Midpoint: return tr("Milieu");
    case ConstraintType::PointOnEntity: return tr("Point sur");
    case ConstraintType::Length: return tr("Cote de longueur");
    case ConstraintType::Radius: return tr("Cote de rayon");
    case ConstraintType::Diameter: return tr("Cote de diamètre");
    case ConstraintType::Angle: return tr("Cote d'angle");
    case ConstraintType::Distance: return tr("Cote de distance");
    case ConstraintType::PointLineDistance: return tr("Cote de distance");
    case ConstraintType::Symmetric: return tr("Symétrique");
    }
    return "?";
}

std::string constraintSymbol(const SketchConstraint& c) {
    switch (c.type) {
    case ConstraintType::Coincident: return "•";
    case ConstraintType::Horizontal: return "H";
    case ConstraintType::Vertical: return "V";
    case ConstraintType::Parallel: return "//";
    case ConstraintType::Perpendicular: return "⊥";
    case ConstraintType::Equal: return "=";
    case ConstraintType::Tangent: return "T";
    case ConstraintType::Concentric: return "◎";
    case ConstraintType::Fixed: return tr("Fixe");
    case ConstraintType::Midpoint: return "M";
    case ConstraintType::PointOnEntity: return tr("Sur");
    case ConstraintType::Length: return num(c.value);
    case ConstraintType::Radius: return "R " + num(c.value);
    case ConstraintType::Diameter: return "Ø " + num(c.value);
    case ConstraintType::Angle: return num(c.value, 1) + "°";
    case ConstraintType::Distance:
    case ConstraintType::PointLineDistance: return num(c.value);
    case ConstraintType::Symmetric: return "↔";
    }
    return "?";
}

IoResult addConstraint(Drawing& d, ConstraintType type, const std::vector<size_t>& sel, double value, SolveResult* solve) {
    ensureIds(d);
    for (size_t i : sel)
        if (i >= d.entities.size()) return fail(tr("Sélection invalide."));
    std::vector<const Entity2D*> es;
    for (size_t i : sel) es.push_back(&d.entities[i]);
    for (const Entity2D* e : es)
        if (e->kind == EntityKind::Polyline)
            return fail(tr("Les polylignes ne peuvent pas être contraintes : éclatez-les d'abord (Esquisse > Éclater)."));
    const std::string name = constraintName(type);
    auto need = [&](size_t n) {
        return es.size() == n ? ok() : fail(n > 1 ? trf("%1 : sélectionnez %2 entités.", {name, std::to_string(n)})
                                                   : trf("%1 : sélectionnez %2 entité.", {name, std::to_string(n)}));
    };

    std::vector<SketchConstraint> toAdd;
    switch (type) {
    case ConstraintType::Horizontal:
    case ConstraintType::Vertical:
    case ConstraintType::Fixed:
        if (es.empty()) return fail(trf("%1 : sélectionnez au moins une entité.", {name}));
        for (const Entity2D* e : es) {
            if (type != ConstraintType::Fixed && !isLine(*e)) return fail(trf("%1 : ne s'applique qu'aux lignes.", {name}));
            toAdd.push_back({type, e->id, 0, -1, -1, 0});
        }
        break;
    case ConstraintType::Equal:
        if (es.size() < 2) return fail(tr("Égale : sélectionnez au moins deux lignes, ou deux cercles / arcs."));
        for (size_t k = 1; k < es.size(); ++k) {
            if (!((isLine(*es[0]) && isLine(*es[k])) || (isRound(*es[0]) && isRound(*es[k]))))
                return fail(tr("Égale : des lignes entre elles (longueurs) ou des cercles / arcs entre eux (rayons)."));
            toAdd.push_back({type, es[0]->id, es[k]->id, -1, -1, 0});
        }
        break;
    case ConstraintType::Parallel:
    case ConstraintType::Perpendicular:
        if (IoResult r = need(2); !r.ok) return r;
        if (!isLine(*es[0]) || !isLine(*es[1])) return fail(trf("%1 : sélectionnez deux lignes.", {name}));
        toAdd.push_back({type, es[0]->id, es[1]->id, -1, -1, 0});
        break;
    case ConstraintType::Tangent:
        if (IoResult r = need(2); !r.ok) return r;
        if (!isRound(*es[0]) && !isRound(*es[1])) return fail(tr("Tangente : une ligne et un cercle / arc, ou deux cercles / arcs."));
        toAdd.push_back({type, es[0]->id, es[1]->id, -1, -1, 0});
        break;
    case ConstraintType::Concentric:
        if (IoResult r = need(2); !r.ok) return r;
        if (!isRound(*es[0]) || !isRound(*es[1])) return fail(tr("Concentrique : sélectionnez deux cercles / arcs."));
        toAdd.push_back({type, es[0]->id, es[1]->id, 2, 2, 0});
        break;
    case ConstraintType::Coincident: {
        if (IoResult r = need(2); !r.ok) return r;
        int pa = -1, pb = -1;
        closestPoints(*es[0], *es[1], true, pa, pb);
        if (pa < 0) return fail(tr("Coïncidente : ces entités n'ont pas de point à relier."));
        toAdd.push_back({type, es[0]->id, es[1]->id, pa, pb, 0});
        break;
    }
    case ConstraintType::Midpoint: {
        if (IoResult r = need(2); !r.ok) return r;
        // La ligne dont le milieu est le plus proche d'un point de l'autre entité.
        double best = std::numeric_limits<double>::max();
        SketchConstraint c{type, 0, 0, -1, -1, 0};
        for (int k = 0; k < 2; ++k) {
            const Entity2D* l = es[size_t(k)];
            const Entity2D* o = es[size_t(1 - k)];
            if (!isLine(*l)) continue;
            const Vec2 mid{0.5 * (l->a.x + l->b.x), 0.5 * (l->a.y + l->b.y)};
            for (int w : pointIdsOf(*o, true)) {
                const double dd = dist(*entityPoint(*o, w), mid);
                if (dd < best) { best = dd; c.e1 = l->id; c.e2 = o->id; c.p2 = w; }
            }
        }
        if (!c.e1) return fail(tr("Milieu : sélectionnez une ligne et l'entité dont un point ira en son milieu."));
        toAdd.push_back(c);
        break;
    }
    case ConstraintType::PointOnEntity: {
        if (IoResult r = need(2); !r.ok) return r;
        double best = std::numeric_limits<double>::max();
        SketchConstraint c{type, 0, 0, -1, -1, 0};
        for (int k = 0; k < 2; ++k) {
            const Entity2D* host = es[size_t(k)];
            const Entity2D* o = es[size_t(1 - k)];
            for (int w : pointIdsOf(*o, true)) {
                const double dd = pointToEntity(*host, *entityPoint(*o, w));
                if (dd < best) { best = dd; c.e1 = host->id; c.e2 = o->id; c.p2 = w; }
            }
        }
        toAdd.push_back(c);
        break;
    }
    case ConstraintType::Length:
        if (IoResult r = need(1); !r.ok) return r;
        if (!isLine(*es[0])) return fail(tr("Cote de longueur : sélectionnez une ligne."));
        toAdd.push_back({type, es[0]->id, 0, -1, -1, value});
        break;
    case ConstraintType::Radius:
    case ConstraintType::Diameter:
        if (IoResult r = need(1); !r.ok) return r;
        if (!isRound(*es[0])) return fail(trf("%1 : sélectionnez un cercle ou un arc.", {name}));
        toAdd.push_back({type, es[0]->id, 0, -1, -1, value});
        break;
    case ConstraintType::Angle:
        if (IoResult r = need(2); !r.ok) return r;
        if (!isLine(*es[0]) || !isLine(*es[1])) return fail(tr("Cote d'angle : sélectionnez deux lignes."));
        toAdd.push_back({type, es[0]->id, es[1]->id, -1, -1, value});
        break;
    case ConstraintType::Distance: {
        if (IoResult r = need(2); !r.ok) return r;
        int pa = -1, pb = -1;
        // Cercles et arcs : de centre à centre ; sinon les points les plus proches.
        if (isRound(*es[0]) && isRound(*es[1])) { pa = 2; pb = 2; }
        else closestPoints(*es[0], *es[1], true, pa, pb);
        toAdd.push_back({type, es[0]->id, es[1]->id, pa, pb, value});
        break;
    }
    case ConstraintType::Symmetric: {
        // Axe : la seule ligne de construction de la sélection, sinon la dernière entité sélectionnée.
        const std::string how = tr("Symétrique : sélectionnez deux lignes, deux cercles ou deux arcs, puis la ligne d'axe "
                                   "(ou une ligne / un arc seul et l'axe : ses extrémités deviennent symétriques).");
        if (es.size() < 2 || es.size() > 3) return fail(how);
        int ax = -1;
        for (size_t k = 0; k < es.size(); ++k)
            if (isLine(*es[k]) && isConstruction(*es[k])) ax = ax == -1 ? int(k) : -2;
        if (ax < 0) ax = int(es.size()) - 1;
        const Entity2D* axis = es[size_t(ax)];
        if (!isLine(*axis)) return fail(how);
        std::vector<const Entity2D*> o;
        for (size_t k = 0; k < es.size(); ++k)
            if (int(k) != ax) o.push_back(es[k]);
        // Paire de points : symétriques, ou posés sur l'axe s'ils sont déjà confondus (sur l'axe).
        auto pair = [&](const Entity2D* e1, int p1, const Entity2D* e2, int p2) {
            if (e1 != e2 && dist(*entityPoint(*e1, p1), *entityPoint(*e2, p2)) <= kJoinTol)
                toAdd.push_back({ConstraintType::PointOnEntity, axis->id, e1->id, -1, p1, 0});
            else {
                SketchConstraint c{type, e1->id, e2->id, p1, p2, 0};
                c.e3 = axis->id;
                toAdd.push_back(c);
            }
        };
        auto mismatch = [&](const Entity2D* e1, int p1, const Entity2D* e2, int p2) {
            return dist(reflectAcross(*entityPoint(*e1, p1), axis->a, axis->b), *entityPoint(*e2, p2));
        };
        if (o.size() == 1) {
            if (isRound(*o[0]) && o[0]->kind == EntityKind::Circle)
                return fail(tr("Symétrique : un cercle seul n'a pas de symétrique ; sélectionnez deux cercles et l'axe."));
            pair(o[0], 0, o[0], 1);
            break;
        }
        const Entity2D* A = o[0];
        const Entity2D* B = o[1];
        if (A->kind != B->kind) return fail(tr("Symétrique : deux entités du même type (deux lignes, deux cercles ou deux arcs)."));
        if (A->kind == EntityKind::Circle) {
            pair(A, 2, B, 2);
            toAdd.push_back({ConstraintType::Equal, A->id, B->id, -1, -1, 0});
        } else {
            // Extrémités appariées au plus près de la symétrie actuelle (un arc symétrique est parcouru en sens inverse).
            const bool straight = mismatch(A, 0, B, 0) + mismatch(A, 1, B, 1) <= mismatch(A, 0, B, 1) + mismatch(A, 1, B, 0);
            pair(A, 0, B, straight ? 0 : 1);
            pair(A, 1, B, straight ? 1 : 0);
            if (A->kind == EntityKind::Arc) toAdd.push_back({ConstraintType::Equal, A->id, B->id, -1, -1, 0});
        }
        break;
    }
    case ConstraintType::PointLineDistance: {
        if (IoResult r = need(2); !r.ok) return r;
        int li = isLine(*es[0]) ? 0 : (isLine(*es[1]) ? 1 : -1);
        if (li < 0) return fail(tr("Distance à une ligne : sélectionnez une ligne et une autre entité."));
        const Entity2D* l = es[size_t(li)];
        const Entity2D* o = es[size_t(1 - li)];
        int w = isRound(*o) ? 2 : 0;   // cercle / arc : son centre ; ligne : son départ (parallèle)
        toAdd.push_back({type, l->id, o->id, -1, w, value});
        break;
    }
    }

    Drawing work = d;
    size_t added = 0;
    for (SketchConstraint c : toAdd) {
        if (isDimension(c.type) && !std::isfinite(c.value)) {
            const auto m = measuredValue(work, c);
            if (!m) return fail(trf("%1 : valeur impossible à mesurer.", {name}));
            c.value = *m;
        }
        if (isDimension(c.type) && !(c.value > 0) && c.type != ConstraintType::Angle && c.type != ConstraintType::PointLineDistance)
            return fail(trf("%1 : la valeur doit être positive.", {name}));
        bool replaced = false;
        for (SketchConstraint& old : work.constraints)
            if (sameConstraint(old, c)) {
                if (isDimension(c.type)) { old.value = c.value; replaced = true; ++added; }
                else replaced = true;
            }
        if (!replaced) { work.constraints.push_back(c); ++added; }
    }
    if (added == 0) return fail(trf("%1 : déjà présente.", {name}));
    SolveResult r = solveSketch(work, {});
    if (solve) *solve = r;
    if (!r.ok) {
        std::string msg = trf("%1 impossible : %2", {name, r.message});
        if (!r.conflicting.empty()) {
            msg += tr(" En conflit avec :");
            for (size_t k : r.conflicting)
                if (k < work.constraints.size()) msg += " " + constraintName(work.constraints[k].type) + ",";
            msg.back() = '.';
        }
        return fail(msg);
    }
    d = std::move(work);
    return ok();
}

size_t removeConstraintsOf(Drawing& d, const std::vector<size_t>& sel) {
    std::set<unsigned> ids;
    for (size_t i : sel)
        if (i < d.entities.size()) ids.insert(d.entities[i].id);
    const size_t before = d.constraints.size();
    d.constraints.erase(std::remove_if(d.constraints.begin(), d.constraints.end(),
                                       [&](const SketchConstraint& c) {
                                           return ids.count(c.e1) || (c.e2 && ids.count(c.e2)) || (c.e3 && ids.count(c.e3));
                                       }),
                        d.constraints.end());
    return before - d.constraints.size();
}

void syncChangedDimensions(const Drawing& before, Drawing& after) {
    for (SketchConstraint& c : after.constraints) {
        if (!isDimension(c.type)) continue;
        const auto b = measuredValue(before, c), a = measuredValue(after, c);
        if (b && a && std::abs(*b - c.value) < 1e-6 && std::abs(*a - *b) > 1e-9) c.value = *a;
    }
}

void syncDimensionsOf(Drawing& d, unsigned id) {
    for (SketchConstraint& c : d.constraints) {
        if (!isDimension(c.type) || (c.e1 != id && c.e2 != id)) continue;
        if (const auto m = measuredValue(d, c)) c.value = *m;
    }
}

} // namespace cao::geom
