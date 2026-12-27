#include "DrawingModel.h"
#include "Drafting.h"
#include "Section.h"
#include "Text.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <tuple>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <gp_Ax3.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBndLib.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GCPnts_TangentialDeflection.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>
#include <gp_Pln.hxx>

namespace cao::geom {

namespace {

constexpr double kPi = 3.14159265358979323846;

struct VF {
    gp_Dir x, y, n;
};

VF frameOf(ProjView v) {
    const Frame3 f = viewFrame(v);
    const gp_Dir n(f.nx, f.ny, f.nz), x(f.xx, f.xy, f.xz);
    return {x, n.Crossed(x), n};
}

double dot3(const gp_Pnt& p, const gp_Dir& d) { return p.X() * d.X() + p.Y() * d.Y() + p.Z() * d.Z(); }
Vec2 uvOf(const VF& f, const gp_Pnt& p) { return {dot3(p, f.x), dot3(p, f.y)}; }
double dot3v(const gp_Vec& p, const gp_Dir& d) { return p.X() * d.X() + p.Y() * d.Y() + p.Z() * d.Z(); }

std::array<double, 6> boxOf(const TopoDS_Shape& s) {
    Bnd_Box b;
    try {
        BRepBndLib::AddOptimal(s, b, false, false);
    } catch (const Standard_Failure&) {
        BRepBndLib::Add(s, b, false);
    }
    if (b.IsVoid()) return {0, 0, 0, 0, 0, 0};
    double x0, y0, z0, x1, y1, z1;
    b.Get(x0, y0, z0, x1, y1, z1);
    return {x0, y0, z0, x1, y1, z1};
}

struct Cand {
    int kind = 0;
    gp_Pnt p;
    double radius = 0;
    gp_Vec half;                       // milieu d'arête droite : demi-arête (bêta 0.15, cotes entre arêtes)
};

// Points accrochables d'une forme : sommets (kind 0), centres des cercles / arcs (1), milieux des arêtes droites (2).
std::vector<Cand> candidatesOf(const TopoDS_Shape& s) {
    std::vector<Cand> out;
    TopTools_IndexedMapOfShape vm, em;
    TopExp::MapShapes(s, TopAbs_VERTEX, vm);
    for (int i = 1; i <= vm.Extent(); ++i) out.push_back({0, BRep_Tool::Pnt(TopoDS::Vertex(vm(i))), 0, gp_Vec()});
    TopExp::MapShapes(s, TopAbs_EDGE, em);
    std::vector<Cand> circles;
    for (int i = 1; i <= em.Extent(); ++i) {
        const TopoDS_Edge& e = TopoDS::Edge(em(i));
        if (BRep_Tool::Degenerated(e)) continue;
        try {
            BRepAdaptor_Curve c(e);
            if (c.GetType() == GeomAbs_Line) {   // bêta 0.13 : milieu des arêtes droites
                const gp_Pnt a = c.Value(c.FirstParameter()), b = c.Value(c.LastParameter());
                out.push_back({2, c.Value((c.FirstParameter() + c.LastParameter()) / 2), 0, gp_Vec(a, b) * 0.5});
                continue;
            }
            if (c.GetType() != GeomAbs_Circle) continue;
            const gp_Circ ci = c.Circle();
            const Cand cand{1, ci.Location(), ci.Radius(), gp_Vec()};
            const bool dup = std::any_of(circles.begin(), circles.end(), [&](const Cand& o) {
                return o.p.Distance(cand.p) < 1e-6 && std::abs(o.radius - cand.radius) < 1e-6;
            });
            if (!dup) circles.push_back(cand);
        } catch (const Standard_Failure&) {
        }
    }
    out.insert(out.end(), circles.begin(), circles.end());
    return out;
}

std::string fmt(double v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.9g", v);
    return b;
}

// Identité d'une forme pour le cache : géométrie partagée + position.
std::string shapeId(const TopoDS_Shape& s) {
    char b[40];
    std::snprintf(b, sizeof b, "%p/%d/", static_cast<const void*>(s.TShape().get()), int(s.Orientation()));
    std::string id = b;
    const gp_Trsf t = s.Location().Transformation();
    for (int r = 1; r <= 3; ++r)
        for (int c = 1; c <= 4; ++c) id += fmt(t.Value(r, c)) + ",";
    return id;
}

// ---- Hachures ---------------------------------------------------------------------------------------------------

using Seg = std::pair<Vec2, Vec2>;

void faceSegments(const TopoDS_Shape& faces, const VF& f, std::vector<Seg>& segs) {
    for (TopExp_Explorer fx(faces, TopAbs_FACE); fx.More(); fx.Next())
        for (TopExp_Explorer ex(fx.Current(), TopAbs_EDGE); ex.More(); ex.Next()) {
            const TopoDS_Edge& e = TopoDS::Edge(ex.Current());
            if (BRep_Tool::Degenerated(e)) continue;
            try {
                BRepAdaptor_Curve c(e);
                GCPnts_TangentialDeflection pts(c, 0.05, 0.005);
                for (int i = 1; i < pts.NbPoints(); ++i) segs.push_back({uvOf(f, pts.Value(i)), uvOf(f, pts.Value(i + 1))});
            } catch (const Standard_Failure&) {
            }
        }
}

// Hachures (pair-impair : les bords communs à deux faces s'annulent) à angleDeg, pas « spacing ».
void hatch(const std::vector<Seg>& segs, double angleDeg, double spacing, Drawing& out) {
    if (segs.empty() || spacing <= 0) return;
    const double a = angleDeg * kPi / 180, ca = std::cos(a), sa = std::sin(a);
    auto rot = [&](Vec2 p) { return Vec2{p.x * ca + p.y * sa, -p.x * sa + p.y * ca}; };   // hachures horizontales
    auto back = [&](Vec2 p) { return Vec2{p.x * ca - p.y * sa, p.x * sa + p.y * ca}; };
    std::vector<Seg> r;
    double ymin = 1e300, ymax = -1e300;
    for (const Seg& s : segs) {
        r.push_back({rot(s.first), rot(s.second)});
        ymin = std::min({ymin, r.back().first.y, r.back().second.y});
        ymax = std::max({ymax, r.back().first.y, r.back().second.y});
    }
    if ((ymax - ymin) / spacing > 20000) return;
    for (double y = (std::floor(ymin / spacing) + 0.5) * spacing; y < ymax; y += spacing) {
        std::vector<double> xs;
        for (const Seg& s : r) {
            const Vec2 p = s.first, q = s.second;
            if ((p.y <= y && y < q.y) || (q.y <= y && y < p.y)) xs.push_back(p.x + (y - p.y) / (q.y - p.y) * (q.x - p.x));
        }
        std::sort(xs.begin(), xs.end());
        for (size_t i = 0; i + 1 < xs.size(); i += 2) {
            if (xs[i + 1] - xs[i] < 1e-9) continue;
            Entity2D e;
            e.kind = EntityKind::Line;
            e.layer = kHatchLayer;
            e.a = back({xs[i], y});
            e.b = back({xs[i + 1], y});
            out.entities.push_back(e);
        }
    }
}

// ---- Découpe d'un dessin par un cercle (vue de détail) --------------------------------------------------------

bool inside(Vec2 p, Vec2 c, double R) { return std::hypot(p.x - c.x, p.y - c.y) <= R; }

void clipLine(const Entity2D& e, Vec2 c, double R, Drawing& out) {
    const double dx = e.b.x - e.a.x, dy = e.b.y - e.a.y, fx = e.a.x - c.x, fy = e.a.y - c.y;
    const double A = dx * dx + dy * dy, B = 2 * (fx * dx + fy * dy), C = fx * fx + fy * fy - R * R;
    std::vector<double> ts{0, 1};
    const double disc = B * B - 4 * A * C;
    if (A > 1e-18 && disc > 0) {
        const double sq = std::sqrt(disc);
        for (double t : {(-B - sq) / (2 * A), (-B + sq) / (2 * A)})
            if (t > 0 && t < 1) ts.push_back(t);
    }
    std::sort(ts.begin(), ts.end());
    for (size_t i = 0; i + 1 < ts.size(); ++i) {
        const double tm = (ts[i] + ts[i + 1]) / 2;
        if (ts[i + 1] - ts[i] < 1e-12 || !inside({e.a.x + tm * dx, e.a.y + tm * dy}, c, R)) continue;
        Entity2D l = e;
        l.kind = EntityKind::Line;
        l.a = {e.a.x + ts[i] * dx, e.a.y + ts[i] * dy};
        l.b = {e.a.x + ts[i + 1] * dx, e.a.y + ts[i + 1] * dy};
        out.entities.push_back(l);
    }
}

// Arc (ou cercle si sweep = 360) de centre o, rayon r, de a0 sur sweep degrés (sens trigonométrique).
void clipArc(const Entity2D& src, Vec2 o, double r, double a0, double sweep, Vec2 c, double R, Drawing& out) {
    std::vector<double> cuts{0, sweep};
    const double d = std::hypot(c.x - o.x, c.y - o.y);
    if (d > 1e-12 && d < R + r && d > std::abs(R - r)) {
        const double base = std::atan2(c.y - o.y, c.x - o.x) * 180 / kPi;
        const double al = std::acos(std::clamp((r * r + d * d - R * R) / (2 * r * d), -1.0, 1.0)) * 180 / kPi;
        for (double ang : {base - al, base + al}) {
            const double rel = normalizeDeg(ang - a0);
            if (rel > 1e-9 && rel < sweep - 1e-9) cuts.push_back(rel);
        }
    }
    std::sort(cuts.begin(), cuts.end());
    const bool full = sweep >= 360 - 1e-9;
    for (size_t i = 0; i + 1 < cuts.size(); ++i) {
        const double m = a0 + (cuts[i] + cuts[i + 1]) / 2;
        if (cuts[i + 1] - cuts[i] < 1e-9 || !inside({o.x + r * std::cos(m * kPi / 180), o.y + r * std::sin(m * kPi / 180)}, c, R)) continue;
        Entity2D e = src;
        e.points.clear();
        e.bulges.clear();
        e.center = o;
        e.radius = r;
        if (full && cuts.size() == 2) {
            e.kind = EntityKind::Circle;
        } else {
            e.kind = EntityKind::Arc;
            e.startDeg = normalizeDeg(a0 + cuts[i]);
            e.endDeg = normalizeDeg(a0 + cuts[i + 1]);
        }
        out.entities.push_back(e);
    }
}

void clipToCircle(const Drawing& in, Vec2 c, double R, Drawing& out) {
    for (const Entity2D& e : in.entities) {
        switch (e.kind) {
        case EntityKind::Line:
            clipLine(e, c, R, out);
            break;
        case EntityKind::Circle:
            clipArc(e, e.center, e.radius, 0, 360, c, R, out);
            break;
        case EntityKind::Arc: {
            double sweep = e.endDeg - e.startDeg;
            while (sweep <= 0) sweep += 360;
            clipArc(e, e.center, e.radius, e.startDeg, sweep, c, R, out);
            break;
        }
        case EntityKind::Polyline: {
            const size_t n = e.points.size(), segs = e.closed ? n : (n ? n - 1 : 0);
            for (size_t i = 0; i < segs; ++i) {
                const Vec2 p = e.points[i], q = e.points[(i + 1) % n];
                const double b = i < e.bulges.size() ? e.bulges[i] : 0;
                if (std::abs(b) < 1e-12) {
                    Entity2D l = e;
                    l.kind = EntityKind::Line;
                    l.a = p;
                    l.b = q;
                    clipLine(l, c, R, out);
                    continue;
                }
                const double theta = 4 * std::atan(b), cx = q.x - p.x, cy = q.y - p.y, chord = std::hypot(cx, cy);
                if (chord < 1e-12) continue;
                const double off = chord / 2 / std::tan(theta / 2);
                const Vec2 o{(p.x + q.x) / 2 - cy / chord * off, (p.y + q.y) / 2 + cx / chord * off};
                const double r = std::hypot(p.x - o.x, p.y - o.y);
                double a0 = std::atan2(p.y - o.y, p.x - o.x) * 180 / kPi, sweep = theta * 180 / kPi;
                if (sweep < 0) { a0 += sweep; sweep = -sweep; }
                clipArc(e, o, r, a0, sweep, c, R, out);
            }
            break;
        }
        }
    }
}

void scaleAbout(Drawing& d, Vec2 c, double k) {
    for (Entity2D& e : d.entities) {
        auto s = [&](Vec2& p) { p = {(p.x - c.x) * k, (p.y - c.y) * k}; };
        s(e.a);
        s(e.b);
        s(e.center);
        e.radius *= k;
        for (Vec2& p : e.points) s(p);
    }
}

Entity2D lineE(Vec2 a, Vec2 b, const char* layer) {
    Entity2D e;
    e.kind = EntityKind::Line;
    e.layer = layer;
    e.a = a;
    e.b = b;
    return e;
}

void arrowHead(Drawing& d, Vec2 tip, Vec2 u, double len) {
    const double half = len * std::tan(15.0 * kPi / 180.0);
    const Vec2 base{tip.x - u.x * len, tip.y - u.y * len};
    Entity2D e;
    e.kind = EntityKind::Polyline;
    e.layer = kDimLayer;
    e.closed = true;
    e.points = {tip, {base.x - u.y * half, base.y + u.x * half}, {base.x + u.y * half, base.y - u.x * half}};
    e.bulges.assign(3, 0.0);
    d.entities.push_back(e);
}

void addText(std::vector<DxfText>& t, double x, double y, double h, const std::string& s, int halign, const char* layer = "TEXTE") {
    DxfText x0;
    x0.x = x;
    x0.y = y;
    x0.height = h;
    x0.text = s;
    x0.layer = layer;
    x0.halign = halign;
    t.push_back(x0);
}

double textWidthOf(const std::string& s, double h) {
    int n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++n;
    return n * 0.7 * h;
}

} // namespace

namespace {
void boxLines(Drawing& d, double x0, double y0, double x1, double y1) {
    d.entities.push_back(lineE({x0, y0}, {x1, y0}, kDimLayer));
    d.entities.push_back(lineE({x1, y0}, {x1, y1}, kDimLayer));
    d.entities.push_back(lineE({x1, y1}, {x0, y1}, kDimLayer));
    d.entities.push_back(lineE({x0, y1}, {x0, y0}, kDimLayer));
}

void circleE(Drawing& d, Vec2 c, double r) {
    Entity2D e;
    e.kind = EntityKind::Circle;
    e.layer = kDimLayer;
    e.center = c;
    e.radius = r;
    d.entities.push_back(e);
}

void arcE(Drawing& d, Vec2 c, double r, double a0, double a1) {
    Entity2D e;
    e.kind = EntityKind::Arc;
    e.layer = kDimLayer;
    e.center = c;
    e.radius = r;
    e.startDeg = a0;
    e.endDeg = a1;
    d.entities.push_back(e);
}

// Symbole de caractéristique ISO 1101 centré en c, de taille s (hauteur utile de la case).
void gdtGlyph(Drawing& d, const std::string& key, Vec2 c, double s) {
    auto P = [&](double x, double y) { return Vec2{c.x + x * s, c.y + y * s}; };
    auto L = [&](double x0, double y0, double x1, double y1) { d.entities.push_back(lineE(P(x0, y0), P(x1, y1), kDimLayer)); };
    const double c60 = std::cos(60 * kPi / 180), s60 = std::sin(60 * kPi / 180);
    if (key == "straightness") L(-0.5, 0, 0.5, 0);
    else if (key == "flatness") { L(-0.5, -0.22, 0.25, -0.22); L(0.25, -0.22, 0.5, 0.22); L(0.5, 0.22, -0.25, 0.22); L(-0.25, 0.22, -0.5, -0.22); }
    else if (key == "circularity") circleE(d, c, 0.4 * s);
    else if (key == "cylindricity") {
        circleE(d, c, 0.28 * s);
        for (double sg : {-1.0, 1.0}) {   // deux droites à 60°, tangentes au cercle
            const double ox = -s60 * 0.28 * sg, oy = c60 * 0.28 * sg;
            L(ox - c60 * 0.5, oy - s60 * 0.5, ox + c60 * 0.5, oy + s60 * 0.5);
        }
    } else if (key == "lineProfile") arcE(d, P(0, -0.2), 0.45 * s, 0, 180);
    else if (key == "surfaceProfile") { arcE(d, P(0, -0.2), 0.45 * s, 0, 180); L(-0.45, -0.2, 0.45, -0.2); }
    else if (key == "parallelism") { L(-0.45, -0.4, -0.05, 0.4); L(0.05, -0.4, 0.45, 0.4); }
    else if (key == "perpendicularity") { L(-0.45, -0.4, 0.45, -0.4); L(0, -0.4, 0, 0.45); }
    else if (key == "angularity") { L(-0.45, -0.4, 0.45, -0.4); L(-0.45, -0.4, 0.45, 0.12); }
    else if (key == "position") { circleE(d, c, 0.28 * s); L(-0.5, 0, 0.5, 0); L(0, -0.5, 0, 0.5); }
    else if (key == "concentricity") { circleE(d, c, 0.2 * s); circleE(d, c, 0.42 * s); }
    else if (key == "symmetry") { L(-0.5, 0, 0.5, 0); L(-0.3, 0.25, 0.3, 0.25); L(-0.3, -0.25, 0.3, -0.25); }
    else if (key == "circularRunout" || key == "totalRunout") {
        const bool total = key == "totalRunout";
        for (double dx : total ? std::vector<double>{-0.25, 0.15} : std::vector<double>{-0.05}) {
            const Vec2 a = P(dx - 0.2, -0.4), b = P(dx + 0.2, 0.42);
            d.entities.push_back(lineE(a, b, kDimLayer));
            const double l = std::hypot(b.x - a.x, b.y - a.y);
            arrowHead(d, b, {(b.x - a.x) / l, (b.y - a.y) / l}, 0.3 * s);
        }
        if (total) L(-0.45, -0.4, 0.35, -0.4);
    }
}
} // namespace

struct DrawingCache::Entry {
    IoResult status{true, {}};
    ProjView dir = ProjView::Front;   // direction standard (coupe : celle de même normale, s'il y en a une)
    VF frame = frameOf(ProjView::Front);   // repère de la vue (vue auxiliaire : quelconque)
    Drawing lines;                    // arêtes et hachures (repère de la vue, mm du modèle)
    Drawing ann;                      // annotations automatiques (cotes, filets)
    std::vector<DxfText> texts;
    Bounds2D bounds;                  // arêtes seules
    struct Snap {
        Vec2 uv;
        double depth = 0;             // vers l'observateur
        std::string part;
        Cand c;
    };
    std::vector<Snap> snaps;
    std::map<std::string, std::array<double, 6>> boxes;   // boîte englobante de chaque pièce montrée
    std::string caption;              // développé : « DÉVELOPPÉ — ÉP. 2 »
};

ProjView sectionDirection(ProjView parent, bool horizontal, bool flip) {
    const VF f = frameOf(parent);
    gp_Dir n = horizontal ? f.y : f.x;
    if (flip) n.Reverse();
    for (ProjView v : {ProjView::Front, ProjView::Back, ProjView::Top, ProjView::Bottom, ProjView::Left, ProjView::Right})
        if (frameOf(v).n.IsEqual(n, 1e-9)) return v;
    return ProjView::Top;
}

namespace {
std::string signedText(double v, bool comma) {
    if (std::abs(v) < 5e-7) return "0";
    return (v > 0 ? "+" : "-") + dimText(std::abs(v), comma);
}
} // namespace

std::string dimLabel(const DDim& d, double value, bool comma) {
    std::string v = dimText(value, comma);
    if (d.kind == DDimKind::Diameter) v = "\xC3\x98" + v;
    else if (d.kind == DDimKind::Radius) v = "R" + v;
    else if (d.kind == DDimKind::Angle) v += "\xC2\xB0";
    if (d.tol.kind == 1) v += " \xC2\xB1" + dimText(std::abs(d.tol.upper), comma) + (d.kind == DDimKind::Angle ? "\xC2\xB0" : "");
    else if (d.tol.kind == 3 && !d.tol.fit.empty()) v += " " + d.tol.fit;
    else if (d.tol.kind == 4) v.clear();   // cotes limites : seulement les valeurs superposées
    if (d.text.empty()) return v;
    std::string t = d.text;
    const size_t at = t.find("<>");
    if (at != std::string::npos) t.replace(at, 2, v);
    return t;
}

DimTolText dimTolerance(const DDim& d, double value, bool comma) {
    DimTolText t;
    if (d.tol.kind == 2) {
        t.upper = signedText(d.tol.upper, comma);
        t.lower = signedText(d.tol.lower, comma);
    } else if (d.tol.kind == 4) {
        const std::string pre = d.kind == DDimKind::Diameter ? "\xC3\x98" : d.kind == DDimKind::Radius ? "R" : "";
        t.upper = pre + dimText(value + d.tol.upper, comma);
        t.lower = pre + dimText(value + d.tol.lower, comma);
    }
    return t;
}

std::string chamferLabel(double dx, double dy, bool comma) {
    if (dx < 1e-9 || dy < 1e-9) return dimText(std::max(dx, dy), comma);
    if (std::abs(dx - dy) < 1e-3) return dimText(dx, comma) + " \xC3\x97 45\xC2\xB0";
    return dimText(dx, comma) + " \xC3\x97 " + dimText(std::atan2(dy, dx) * 180 / kPi, comma) + "\xC2\xB0";
}

ProjView projectedDirection(ProjView parent, double dx, double dy) {
    // Méthode européenne : la vue posée à droite est vue de gauche (observateur à -x), etc.
    const VF f = frameOf(parent);
    gp_Vec dir = std::abs(dx) >= std::abs(dy) ? gp_Vec(f.x) * (dx >= 0 ? -1.0 : 1.0) : gp_Vec(f.y) * (dy >= 0 ? -1.0 : 1.0);
    const gp_Dir n(dir);
    for (ProjView w : {ProjView::Front, ProjView::Back, ProjView::Top, ProjView::Bottom, ProjView::Left, ProjView::Right})
        if (frameOf(w).n.IsEqual(n, 1e-9)) return w;
    return parent;
}

const std::vector<GdtSymbol>& gdtSymbols() {
    // Noms groupés comme dans ISO 1101 (forme, orientation, position, battement).
    static const std::vector<GdtSymbol> s{
        {"straightness", GT_NOOP("Forme — rectitude"), false},
        {"flatness", GT_NOOP("Forme — planéité"), false},
        {"circularity", GT_NOOP("Forme — circularité"), false},
        {"cylindricity", GT_NOOP("Forme — cylindricité"), false},
        {"lineProfile", GT_NOOP("Forme — profil d'une ligne"), true},
        {"surfaceProfile", GT_NOOP("Forme — profil d'une surface"), true},
        {"parallelism", GT_NOOP("Orientation — parallélisme"), true},
        {"perpendicularity", GT_NOOP("Orientation — perpendicularité"), true},
        {"angularity", GT_NOOP("Orientation — inclinaison"), true},
        {"position", GT_NOOP("Position — localisation"), true},
        {"concentricity", GT_NOOP("Position — concentricité"), true},
        {"symmetry", GT_NOOP("Position — symétrie"), true},
        {"circularRunout", GT_NOOP("Battement — circulaire"), true},
        {"totalRunout", GT_NOOP("Battement — total"), true}};
    return s;
}

const std::vector<WeldSymbol>& weldSymbols() {
    static const std::vector<WeldSymbol> s{{"fillet", GT_NOOP("Soudure d'angle")}, {"square", GT_NOOP("Soudure bord à bord (en I)")},
                                           {"v", GT_NOOP("Soudure en V")},          {"bevel", GT_NOOP("Soudure en demi-V")}};
    return s;
}

bool usesDrawingBeta13(const DrawingModel& m) {
    for (const DSheet& s : m.sheets) {
        if (s.bomMoved) return true;
        for (const DNote& n : s.notes)
            if (n.kind == DNoteKind::Gdt || n.kind == DNoteKind::Datum || n.kind == DNoteKind::Weld || n.anchor.kind == 2) return true;
        for (const DDim& d : s.dims)
            if (d.a.kind == 2 || d.b.kind == 2 || d.c.kind == 2) return true;
        for (const DView& v : s.views)
            if (v.kind == DViewKind::Flat) return true;
    }
    return false;
}

bool usesDrawingBeta15(const DrawingModel& m) {
    for (const DSheet& s : m.sheets) {
        for (const DDim& d : s.dims)
            if (d.kind == DDimKind::Parallel) return true;
        for (const DView& v : s.views)
            if (v.kind == DViewKind::Section && std::abs(v.angle) > 1e-9) return true;
    }
    return false;
}

bool usesDrawingBeta16(const DrawingModel& m) {
    for (const DSheet& s : m.sheets) {
        if (s.bomSheet) return true;
        for (const DDim& d : s.dims)
            if (d.kind == DDimKind::EdgePoint) return true;
    }
    return false;
}

bool usesDrawingAnnotations(const DrawingModel& m) {
    for (const DSheet& s : m.sheets) {
        if (!s.notes.empty()) return true;
        for (const DDim& d : s.dims)
            if (d.kind == DDimKind::Angle || d.kind == DDimKind::Chamfer || d.tol.kind != 0) return true;
        for (const DView& v : s.views)
            if (v.kind == DViewKind::Auxiliary || !v.path.empty()) return true;
    }
    return false;
}

std::string nextViewLabel(const DrawingModel& m) {
    std::vector<std::string> used;
    for (const DSheet& s : m.sheets)
        for (const DView& v : s.views)
            if (!v.label.empty()) used.push_back(v.label);
    const std::string letters = "ABCDEFGHJKLMNPRSTUVWXYZ";   // I, O et Q évités (confusion avec 1 et 0)
    for (int k = 0;; ++k) {
        std::string l;
        if (k < int(letters.size())) l = letters.substr(size_t(k), 1);
        else l = std::string(2, letters[size_t(k - int(letters.size())) % letters.size()]);
        if (std::find(used.begin(), used.end(), l) == used.end()) return l;
        if (k > 1000) return "?";
    }
}

void scaleDrawing(Drawing& d, std::vector<DxfText>& texts, double k) {
    scaleAbout(d, {0, 0}, k);
    for (DxfText& t : texts) {
        t.x *= k;
        t.y *= k;
        t.height *= k;
    }
}

namespace {

using Entry = DrawingCache::Entry;

TopoDS_Shape plainShape(const DrawPart& p, DrawingCache& cache) {
    const void* key = p.shape.TShape().get();
    auto it = cache.plain.find(key);
    if (it != cache.plain.end() && it->second.first.IsSame(p.shape) && it->second.first.Location().IsEqual(p.shape.Location()))
        return it->second.second;
    TopoDS_Shape s = p.shape, plain;
    if (!p.history.empty() && drawingShape(p.history, plain)) s = plain;
    cache.plain[key] = {p.shape, s};
    return s;
}

void addSnaps(Entry& e, const VF& f, const std::string& part, const TopoDS_Shape& s) {
    e.boxes[part] = boxOf(s);
    for (const Cand& c : candidatesOf(s)) e.snaps.push_back({uvOf(f, c.p), dot3(c.p, f.n), part, c});
}

std::shared_ptr<const Entry> standardView(const DView& v, const std::vector<const DrawPart*>& parts, double sheetScale,
                                          const ComposeOptions& opt, DrawingCache& cache) {
    auto e = std::make_shared<Entry>();
    e->dir = v.view;
    e->frame = frameOf(v.view);
    std::vector<NamedShape> shapes;
    std::vector<const DrawPart*> used;
    for (const DrawPart* p : parts) {
        NamedShape ns;
        ns.name = p->name;
        ns.shape = plainShape(*p, cache);
        if (ns.shape.IsNull()) continue;
        shapes.push_back(ns);
        used.push_back(p);
    }
    if (shapes.empty()) {
        e->status = {false, tr("Aucune pièce à dessiner dans cette vue.")};
        return e;
    }
    ProjOptions po;
    po.hiddenLines = v.hiddenLines;
    po.exact = opt.exact;
    ProjReport rep;
    ProjControl ctl;
    ctl.cancel = opt.cancel;
    ctl.threads = opt.threads;
    e->status = projectParts(shapes, v.view, ProjLayout::Together, po, e->lines, &rep, &ctl);
    if (!e->status.ok) return e;
    e->bounds = boundsOf(e->lines);
    // Filets ISO 6410 toujours ; cotes et repères si la cotation automatique est demandée.
    std::vector<DraftPart> drafts;
    for (size_t i = 0; i < shapes.size(); ++i) drafts.push_back(draftInfo(shapes[i].shape, used[i]->history, opt.decimalComma));
    DraftOptions dopt;
    dopt.overall = dopt.holes = dopt.positions = v.autoDims;
    dopt.hiddenLines = v.hiddenLines;
    dopt.decimalComma = opt.decimalComma;
    dopt.paperScale = 1.0 / sheetScale;
    annotateDrawing(rep.placements, ProjLayout::Together, drafts, dopt, e->ann, e->texts);
    const VF f = frameOf(v.view);
    for (size_t i = 0; i < shapes.size(); ++i) addSnaps(*e, f, shapes[i].name, shapes[i].shape);
    return e;
}

// Développé (bêta 0.13) de la première pièce de tôle de la vue, perçages et enlèvements compris ; points accrochables :
// extrémités des segments et centres des cercles, en coordonnées du développé (z = 0).
std::shared_ptr<const Entry> flatView(const std::vector<const DrawPart*>& parts, double sheetScale, const ComposeOptions& opt) {
    auto e = std::make_shared<Entry>();
    e->dir = ProjView::Top;
    e->frame = frameOf(ProjView::Top);
    const DrawPart* part = nullptr;
    int sheet = -1;
    for (const DrawPart* p : parts) {
        for (int i = int(p->history.size()) - 1; i >= 0 && sheet < 0; --i)
            if (p->history[size_t(i)].kind == FeatureKind::SheetMetal) sheet = i;
        if (sheet >= 0) {
            part = p;
            break;
        }
    }
    if (!part) {
        e->status = {false, tr("Pas de pièce de tôle dans cette vue.")};
        return e;
    }
    FlatPattern fp;
    e->status = partFlatPattern(part->history, sheet, fp, opt.decimalComma);
    if (!e->status.ok) return e;
    for (Entity2D en : fp.drawing.entities) {
        en.layer = en.layer == kBendLayer ? kCenterLayer : kVisibleLayer;
        e->lines.entities.push_back(en);
    }
    for (DxfText t : fp.texts) {
        t.layer = kDimLayer;
        const double h = 2.5 / sheetScale;   // 2,5 mm sur le papier
        t.height = h;
        e->texts.push_back(t);
    }
    e->bounds = boundsOf(e->lines);
    e->boxes[part->name] = {e->bounds.xmin, e->bounds.ymin, 0, e->bounds.xmax, e->bounds.ymax, 0};
    auto snap = [&](Vec2 q, int kind, double radius, Vec2 half = {0, 0}) {
        for (const Entry::Snap& s : e->snaps)
            if (s.c.kind == kind && std::hypot(s.uv.x - q.x, s.uv.y - q.y) < 1e-6) return;
        Entry::Snap sn;
        sn.uv = q;
        sn.part = part->name;
        sn.c.kind = kind;
        sn.c.p = gp_Pnt(q.x, q.y, 0);
        sn.c.radius = radius;
        sn.c.half = gp_Vec(e->frame.x) * half.x + gp_Vec(e->frame.y) * half.y;
        e->snaps.push_back(sn);
    };
    for (const Entity2D& en : fp.drawing.entities) {
        if (en.kind == EntityKind::Line) {
            snap(en.a, 0, 0);
            snap(en.b, 0, 0);
            if (en.layer != kBendLayer) snap({(en.a.x + en.b.x) / 2, (en.a.y + en.b.y) / 2}, 2, 0, {(en.b.x - en.a.x) / 2, (en.b.y - en.a.y) / 2});
        } else if (en.kind == EntityKind::Circle || en.kind == EntityKind::Arc) {
            snap(en.center, 1, en.radius);
        } else {
            for (const Vec2& q : en.points) snap(q, 0, 0);
        }
    }
    const double t = part->history[size_t(sheet)].sheet.thickness;
    e->caption = trf("DÉVELOPPÉ — ÉP. %1", {dimText(t, opt.decimalComma)});
    return e;
}

// Projection dans un repère quelconque (x, y, n) : les pièces sont tournées pour que ce repère devienne celui de la
// vue de face, puis projetées de face (coordonnées identiques : P · x, P · y).
IoResult projectInFrame(std::vector<NamedShape> shapes, const VF& f, const DView& v, const ComposeOptions& opt, Drawing& out) {
    const VF front = frameOf(ProjView::Front);
    gp_Trsf t;
    t.SetDisplacement(gp_Ax3(gp_Pnt(0, 0, 0), f.n, f.x), gp_Ax3(gp_Pnt(0, 0, 0), front.n, front.x));
    for (NamedShape& s : shapes) s.shape = rigidMoved(s.shape, t);
    ProjOptions po;
    po.hiddenLines = v.hiddenLines;
    po.exact = opt.exact;
    ProjControl ctl;
    ctl.cancel = opt.cancel;
    ctl.threads = opt.threads;
    return projectParts(shapes, ProjView::Front, ProjLayout::Together, po, out, nullptr, &ctl);
}

// Repère standard dont la normale est n, sinon repère construit (y donné).
VF frameFacing(const gp_Dir& n, const gp_Dir& keepY) {
    for (ProjView w : {ProjView::Front, ProjView::Back, ProjView::Top, ProjView::Bottom, ProjView::Left, ProjView::Right})
        if (frameOf(w).n.IsEqual(n, 1e-9)) return frameOf(w);
    const gp_Dir x = keepY.Crossed(n);
    return {x, keepY, n};
}

VF sectionFrame(const VF& pf, bool horizontal, bool flip) {
    const gp_Dir Nl = horizontal ? pf.y : pf.x;
    const gp_Dir obs = flip ? Nl.Reversed() : Nl;
    return horizontal ? frameFacing(obs, obs.Crossed(pf.x)) : frameFacing(obs, pf.y);
}

// Coupe oblique (bêta 0.15) : trait droit incliné.
bool isOblique(const DView& v) { return v.kind == DViewKind::Section && std::abs(v.angle) > 1e-9 && v.path.size() < 2; }

// Sens du trait (A) et normale des plans de coupe (Nl), en 3D, d'une coupe dont la vue mère a le repère pf.
void cutAxes(const VF& pf, const DView& v, gp_Dir& A, gp_Dir& Nl) {
    if (isOblique(v)) {
        const double t = v.angle * kPi / 180;
        A = gp_Dir(gp_Vec(pf.x) * std::cos(t) + gp_Vec(pf.y) * std::sin(t));
        Nl = gp_Dir(gp_Vec(pf.x) * -std::sin(t) + gp_Vec(pf.y) * std::cos(t));
        return;
    }
    A = v.horizontal ? pf.x : pf.y;
    Nl = v.horizontal ? pf.y : pf.x;
}

VF sectionFrameOf(const VF& pf, const DView& v) {
    if (!isOblique(v)) return sectionFrame(pf, v.horizontal, v.flip);
    gp_Dir A, Nl;
    cutAxes(pf, v, A, Nl);
    const gp_Dir obs = v.flip ? Nl.Reversed() : Nl;
    return frameFacing(obs, obs.Crossed(A));   // le trait devient l'axe horizontal de la coupe
}

bool auxFrame(const VF& pf, Vec2 a, Vec2 b, bool flip, VF& out) {
    const double dx = b.x - a.x, dy = b.y - a.y, l = std::hypot(dx, dy);
    if (l < 1e-9) return false;
    gp_Vec m = gp_Vec(pf.x) * (-dy / l) + gp_Vec(pf.y) * (dx / l);
    if (flip) m.Reverse();
    const gp_Dir n(m);
    // x le long de l'arête (vraie grandeur), y = n × x : la profondeur de la vue mère devient la hauteur.
    const gp_Dir x = pf.n.Crossed(n);
    out = {x, n.Crossed(x), n};
    return true;
}

std::string frameKey(const VF& f) {
    std::string k;
    for (const gp_Dir& d : {f.x, f.y, f.n}) k += fmt(std::round(d.X() * 1e9) / 1e9) + "," + fmt(std::round(d.Y() * 1e9) / 1e9) + "," + fmt(std::round(d.Z() * 1e9) / 1e9) + ";";
    return k;
}

std::shared_ptr<const Entry> sectionView(const DView& v, const VF& pf, const std::vector<const DrawPart*>& parts,
                                         double sheetScale, const ComposeOptions& opt, DrawingCache& cache) {
    auto e = std::make_shared<Entry>();
    // Sens principal du trait (A) et normale des plans de coupe (Nl) dans le repère de la vue mère.
    gp_Dir A, Nl;
    cutAxes(pf, v, A, Nl);
    const gp_Dir obs = v.flip ? Nl.Reversed() : Nl;
    e->frame = sectionFrameOf(pf, v);
    for (ProjView w : {ProjView::Front, ProjView::Back, ProjView::Top, ProjView::Bottom, ProjView::Left, ProjView::Right})
        if (frameOf(w).n.IsEqual(obs, 1e-9)) e->dir = w;
    double size = 100;
    std::vector<TopoDS_Shape> plain;
    for (const DrawPart* p : parts) {
        plain.push_back(plainShape(*p, cache));
        if (plain.back().IsNull()) continue;
        const auto b = boxOf(plain.back());
        for (int k = 0; k < 3; ++k) size = std::max(size, std::abs(b[size_t(k)]) + std::abs(b[size_t(k + 3)]));
    }
    const double L = 4 * size + 1000;
    // Trait : segments principaux (a0..a1 au niveau « level ») et raccords perpendiculaires (coordonnée a).
    struct Main { double a0, a1, level; };
    struct Joint { double a; bool terminal; };
    std::vector<Main> mains;
    std::vector<Joint> joints;
    auto along = [&](Vec2 q) { return v.horizontal ? q.x : q.y; };
    auto level = [&](Vec2 q) { return v.horizontal ? q.y : q.x; };
    if (isOblique(v)) {
        mains.push_back({-L, L, v.center.x * gp_Vec(pf.x).Dot(gp_Vec(Nl)) + v.center.y * gp_Vec(pf.y).Dot(gp_Vec(Nl))});
    } else if (v.path.size() < 2) {
        mains.push_back({-L, L, v.cut});
    } else {
        const size_t n = v.path.size() - 1;
        for (size_t i = 0; i < n; ++i) {
            const Vec2 p = v.path[i], q = v.path[i + 1];
            const bool isMain = std::abs(level(q) - level(p)) <= std::abs(along(q) - along(p));
            if (isMain) {
                double a0 = along(p), a1 = along(q);
                if (i == 0) a0 = a0 < a1 ? -L : L;       // début du trait prolongé
                if (i + 1 == n) a1 = a1 > a0 ? L : -L;   // fin du trait prolongée
                mains.push_back({std::min(a0, a1), std::max(a0, a1), level(p)});
            } else {
                joints.push_back({along(p), i == 0 || i + 1 == n});
            }
        }
    }
    if (mains.empty()) {
        e->status = {false, tr("Coupe impossible.")};
        return e;
    }
    TopTools_ListOfShape tools;
    try {
        for (const Main& m : mains) {
            const gp_Dir ay = obs.Crossed(A);
            const gp_Pnt corner(A.X() * m.a0 + Nl.X() * m.level - ay.X() * L / 2, A.Y() * m.a0 + Nl.Y() * m.level - ay.Y() * L / 2,
                                A.Z() * m.a0 + Nl.Z() * m.level - ay.Z() * L / 2);
            tools.Append(BRepPrimAPI_MakeBox(gp_Ax2(corner, obs, A), m.a1 - m.a0, L, L).Shape());
        }
    } catch (const Standard_Failure&) {
        e->status = {false, tr("Coupe impossible.")};
        return e;
    }
    std::vector<NamedShape> shapes;
    std::vector<std::vector<Seg>> sections;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (opt.cancel && opt.cancel->load()) { e->status = {false, tr("Projection annulée.")}; return e; }
        if (plain[i].IsNull()) continue;
        TopoDS_Shape kept;
        try {
            BRepAlgoAPI_Cut cut;
            TopTools_ListOfShape args;
            args.Append(plain[i]);
            cut.SetArguments(args);
            cut.SetTools(tools);
            cut.SetNonDestructive(true);   // pièces partagées avec l'affichage : jamais modifiées
            cut.Build();
            if (!cut.IsDone()) continue;
            kept = cut.Shape();
        } catch (const Standard_Failure&) {
            continue;
        }
        if (kept.IsNull() || !TopExp_Explorer(kept, TopAbs_FACE).More()) continue;   // pièce entièrement retirée
        NamedShape ns;
        ns.name = parts[i]->name;
        ns.shape = kept;
        shapes.push_back(ns);
        // Faces de coupe : faces planes de la pièce coupée posées sur un plan de coupe, dans la plage de son segment.
        std::vector<Seg> segs;
        for (TopExp_Explorer fx(kept, TopAbs_FACE); fx.More(); fx.Next()) {
            const TopoDS_Face& face = TopoDS::Face(fx.Current());
            BRepAdaptor_Surface sf(face, false);
            if (sf.GetType() != GeomAbs_Plane) continue;
            const gp_Pln pl = sf.Plane();
            if (!pl.Axis().Direction().IsParallel(Nl, 1e-9)) continue;
            Bnd_Box fb;
            BRepBndLib::Add(face, fb, false);
            if (fb.IsVoid()) continue;
            double x0, y0, z0, x1, y1, z1;
            fb.Get(x0, y0, z0, x1, y1, z1);
            const gp_Pnt c((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
            const double lv = dot3(pl.Location(), Nl), ac = dot3(c, A);
            const bool onCut = std::any_of(mains.begin(), mains.end(), [&](const Main& m) {
                return std::abs(lv - m.level) < 1e-6 && ac >= m.a0 - 1e-6 && ac <= m.a1 + 1e-6;
            });
            if (onCut) faceSegments(face, e->frame, segs);
        }
        sections.push_back(std::move(segs));
    }
    if (shapes.empty()) {
        e->status = {false, tr("Le plan de coupe ne laisse aucune matière à dessiner.")};
        return e;
    }
    e->status = projectInFrame(shapes, e->frame, v, opt, e->lines);
    if (!e->status.ok) return e;
    // Raccords d'une coupe brisée : arêtes des marches effacées (ISO 128-44) ; raccord final d'une demi-coupe :
    // trait d'axe à la limite entre la moitié coupée et la moitié extérieure.
    if (!joints.empty()) {
        const bool onX = std::abs(e->frame.x.Dot(A)) > 0.5;
        const double sgnA = (onX ? e->frame.x.Dot(A) : e->frame.y.Dot(A)) > 0 ? 1 : -1;
        std::vector<Entity2D> kept;
        for (Entity2D& en : e->lines.entities) {
            bool drop = false;
            if (en.kind == EntityKind::Line && (en.layer == kVisibleLayer || en.layer == kHiddenLayer)) {
                for (const Joint& j : joints) {
                    const double c = sgnA * j.a;
                    const double ca = onX ? en.a.x : en.a.y, cb = onX ? en.b.x : en.b.y;
                    if (std::abs(ca - c) < 1e-6 && std::abs(cb - c) < 1e-6) {
                        if (j.terminal) en.layer = kCenterLayer;
                        else drop = true;
                    }
                }
            }
            if (!drop) kept.push_back(en);
        }
        e->lines.entities = std::move(kept);
    }
    e->bounds = boundsOf(e->lines);
    // ISO 128-50 : hachures fines à 45°, orientation ou pas différents pour des pièces voisines.
    const double spacing = 2.5 / sheetScale;
    int cut = 0;
    for (const auto& segs : sections) {
        if (segs.empty()) continue;
        hatch(segs, cut % 2 == 0 ? 45 : 135, spacing * (cut % 4 >= 2 ? 1.6 : 1.0), e->lines);
        ++cut;
    }
    if (cut == 0) {
        e->status = {false, tr("Le plan de coupe ne traverse aucune pièce.")};
        return e;
    }
    for (const NamedShape& sh : shapes) addSnaps(*e, e->frame, sh.name, sh.shape);
    return e;
}

// Vue auxiliaire : regarde perpendiculairement à l'arête A-B de la vue mère, dans le plan de celle-ci.
std::shared_ptr<const Entry> auxiliaryView(const DView& v, const VF& pf, const std::vector<const DrawPart*>& parts,
                                           const ComposeOptions& opt, DrawingCache& cache) {
    auto e = std::make_shared<Entry>();
    if (!auxFrame(pf, v.auxA, v.auxB, v.flip, e->frame)) {
        e->status = {false, tr("Vue auxiliaire sans arête.")};
        return e;
    }
    std::vector<NamedShape> shapes;
    for (const DrawPart* p : parts) {
        NamedShape ns;
        ns.name = p->name;
        ns.shape = plainShape(*p, cache);
        if (!ns.shape.IsNull()) shapes.push_back(ns);
    }
    if (shapes.empty()) {
        e->status = {false, tr("Aucune pièce à dessiner dans cette vue.")};
        return e;
    }
    e->status = projectInFrame(shapes, e->frame, v, opt, e->lines);
    if (!e->status.ok) return e;
    e->bounds = boundsOf(e->lines);
    for (const NamedShape& sh : shapes) addSnaps(*e, e->frame, sh.name, sh.shape);
    return e;
}

// Ancre retrouvée parmi les points de la vue : position exacte, sinon même position relative dans la boîte de la
// pièce (la pièce a changé de taille ou bougé), à condition qu'un seul point s'en approche.
const Entry::Snap* resolve(DAnchor& a, const Entry& e) {
    const Entry::Snap* exact = nullptr;
    for (const auto& s : e.snaps)
        if (s.part == a.part && s.c.kind == a.kind && s.c.p.Distance(gp_Pnt(a.p[0], a.p[1], a.p[2])) < 1e-4) {
            if (!exact || (a.kind == 1 && std::abs(s.c.radius - a.radius) < std::abs(exact->c.radius - a.radius))) exact = &s;
        }
    auto box = e.boxes.find(a.part);
    if (box == e.boxes.end()) return nullptr;
    const auto& b = box->second;
    auto update = [&](const Entry::Snap& s) {
        a.p[0] = s.c.p.X();
        a.p[1] = s.c.p.Y();
        a.p[2] = s.c.p.Z();
        a.radius = s.c.radius;
        for (int k = 0; k < 3; ++k) {
            const double len = b[size_t(k + 3)] - b[size_t(k)];
            a.rel[k] = len > 1e-9 ? (a.p[k] - b[size_t(k)]) / len : 0.5;
        }
    };
    if (exact) {
        update(*exact);
        return exact;
    }
    const gp_Pnt pred(b[0] + a.rel[0] * (b[3] - b[0]), b[1] + a.rel[1] * (b[4] - b[1]), b[2] + a.rel[2] * (b[5] - b[2]));
    const double diag = std::sqrt((b[3] - b[0]) * (b[3] - b[0]) + (b[4] - b[1]) * (b[4] - b[1]) + (b[5] - b[2]) * (b[5] - b[2]));
    const double tol = std::max(0.5, 0.02 * diag);
    const Entry::Snap* best = nullptr;
    double d1 = 1e300, d2 = 1e300;
    for (const auto& s : e.snaps) {
        if (s.part != a.part || s.c.kind != a.kind) continue;
        double d = s.c.p.Distance(pred);
        if (a.kind == 1) d += 0.25 * std::abs(s.c.radius - a.radius);
        if (d < d1) { d2 = d1; d1 = d; best = &s; }
        else if (d < d2) d2 = d;
    }
    if (!best || d1 > tol || d2 - d1 < 0.5 * tol) return nullptr;
    update(*best);
    return best;
}

struct Placed {
    std::shared_ptr<const Entry> e;   // vue standard ou coupe
    Drawing detail;                   // vue de détail : arêtes découpées et agrandies (centrées en 0)
    std::vector<Entry::Snap> detailSnaps;
    Bounds2D bounds;
    Vec2 c;                           // centre des arêtes (repère de la vue)
    double k = 1;                     // mm papier par unité de la vue
    Vec2 at;                          // centre de la vue sur la feuille
    VF frame = frameOf(ProjView::Front);
    bool ok = false;
    Vec2 toPaper(Vec2 uv) const { return {at.x + (uv.x - c.x) * k, at.y + (uv.y - c.y) * k}; }
};

void transformInto(const Drawing& src, const Placed& p, Drawing& dst) {
    Drawing d = src;
    scaleAbout(d, p.c, p.k);
    translate(d, p.at.x, p.at.y);
    dst.entities.insert(dst.entities.end(), d.entities.begin(), d.entities.end());
}

} // namespace

namespace {

std::vector<const DrawPart*> partsOfView(const DSheet& sheet, const DView& v0, const std::vector<DrawPart>& parts) {
    // Coupe : pièces de la vue standard dont elle descend.
    const DView* v = &v0;
    for (int guard = 0; v->kind != DViewKind::Standard && v->parent >= 0 && v->parent < int(sheet.views.size()) && guard < 100; ++guard)
        v = &sheet.views[size_t(v->parent)];
    std::vector<const DrawPart*> r;
    for (const DrawPart& p : parts)
        if (v->parts.empty() || std::find(v->parts.begin(), v->parts.end(), p.name) != v->parts.end()) r.push_back(&p);
    return r;
}

// Repère de chaque vue de la feuille (vues mères d'abord) ; faux pour une vue sans vue mère valable.
std::vector<std::pair<bool, VF>> sheetFrames(const DSheet& sheet) {
    std::vector<std::pair<bool, VF>> f(sheet.views.size(), {false, frameOf(ProjView::Front)});
    for (size_t i = 0; i < sheet.views.size(); ++i) {
        const DView& v = sheet.views[i];
        if (v.kind == DViewKind::Standard) { f[i] = {true, frameOf(v.view)}; continue; }
        if (v.kind == DViewKind::Flat) { f[i] = {true, frameOf(ProjView::Top)}; continue; }   // plan du développé
        if (v.parent < 0 || v.parent >= int(i) || !f[size_t(v.parent)].first) continue;
        const VF& pf = f[size_t(v.parent)].second;
        if (v.kind == DViewKind::Section) f[i] = {true, sectionFrameOf(pf, v)};
        else if (v.kind == DViewKind::Detail) f[i] = {true, pf};
        else f[i].first = auxFrame(pf, v.auxA, v.auxB, v.flip, f[i].second);
    }
    return f;
}

// Clé de cache d'une vue standard, d'une coupe ou d'une vue auxiliaire (pf : repère de la vue mère).
std::string viewKey(const DView& v, const VF& pf, const std::vector<const DrawPart*>& ps, const ComposeOptions& opt, double s) {
    std::string k;
    if (v.kind == DViewKind::Standard) k = "S" + std::to_string(int(v.view)) + std::to_string(int(v.autoDims));
    else if (v.kind == DViewKind::Flat) k = "F";
    else if (v.kind == DViewKind::Section) {
        k = "X" + frameKey(pf) + std::to_string(int(v.horizontal)) + std::to_string(int(v.flip)) + fmt(v.cut) + "/";
        for (const Vec2& q : v.path) k += fmt(q.x) + "," + fmt(q.y) + ";";
        if (isOblique(v)) k += "O" + fmt(v.angle) + "," + fmt(v.center.x) + "," + fmt(v.center.y);
    } else {
        k = "A" + frameKey(pf) + std::to_string(int(v.flip)) + fmt(v.auxA.x) + "," + fmt(v.auxA.y) + "," + fmt(v.auxB.x) + "," + fmt(v.auxB.y);
    }
    k += "|" + std::to_string(int(v.hiddenLines)) + std::to_string(int(opt.exact)) + std::to_string(int(opt.decimalComma)) + "|" +
         fmt(s) + "|";
    for (const DrawPart* p : ps) k += p->name + "@" + shapeId(p->shape) + ";";
    return k;
}

} // namespace

bool isCached(const DSheet& sheet, const std::vector<DrawPart>& parts, const ComposeOptions& opt, const DrawingCache& cache) {
    const double s = sheet.scale > 0 ? sheet.scale : 1;
    const auto frames = sheetFrames(sheet);
    for (size_t i = 0; i < sheet.views.size(); ++i) {
        const DView& v = sheet.views[i];
        if (v.kind == DViewKind::Detail || !frames[i].first) continue;
        const VF pf = v.kind == DViewKind::Standard || v.kind == DViewKind::Flat ? frames[i].second : frames[size_t(v.parent)].second;
        if (!cache.views.count(viewKey(v, pf, partsOfView(sheet, v, parts), opt, s))) return false;
    }
    return true;
}

ComposedSheet composeSheet(DSheet& sheet, const std::vector<DrawPart>& parts, const ComposeOptions& opt, DrawingCache& cache) {
    ComposedSheet out;
    const double s = sheet.scale > 0 ? sheet.scale : 1;
    std::vector<Placed> placed(sheet.views.size());
    out.views.resize(sheet.views.size());
    // Rappel de projection : une vue alignée prend l'abscisse (ou l'ordonnée) de sa vue d'alignement.
    for (size_t i = 0; i < sheet.views.size(); ++i) {
        DView& v = sheet.views[i];
        if (v.align < 0 || v.align >= int(i)) continue;
        const DView& a = sheet.views[size_t(v.align)];
        if (v.alignX) v.x = a.x;
        else v.y = a.y;
    }
    // Vue standard ou coupe : vues mères d'abord (une coupe ou un détail désigne une vue d'indice plus petit).
    for (size_t i = 0; i < sheet.views.size(); ++i) {
        if (opt.cancel && opt.cancel->load()) { out.status = {false, tr("Projection annulée.")}; return out; }
        DView& v = sheet.views[i];
        Placed& p = placed[i];
        DViewBox& box = out.views[i];
        const bool child = v.kind != DViewKind::Standard && v.kind != DViewKind::Flat;
        if (child && (v.parent < 0 || v.parent >= int(i) || !placed[size_t(v.parent)].ok || !placed[size_t(v.parent)].e)) {
            box.message = tr("Vue mère absente ou impossible.");
            continue;
        }
        if (v.kind == DViewKind::Standard) {
            const auto ps = partsOfView(sheet, v, parts);
            const std::string k = viewKey(v, frameOf(v.view), ps, opt, s);
            auto it = cache.views.find(k);
            if (it == cache.views.end()) it = cache.views.emplace(k, standardView(v, ps, s, opt, cache)).first;
            p.e = it->second;
        } else if (v.kind == DViewKind::Flat) {
            const auto ps = partsOfView(sheet, v, parts);
            const std::string k = viewKey(v, frameOf(ProjView::Top), ps, opt, s);
            auto it = cache.views.find(k);
            if (it == cache.views.end()) it = cache.views.emplace(k, flatView(ps, s, opt)).first;
            p.e = it->second;
        } else if (v.kind == DViewKind::Section) {
            const auto ps = partsOfView(sheet, v, parts);
            const VF pf = placed[size_t(v.parent)].frame;
            const std::string k = viewKey(v, pf, ps, opt, s);
            auto it = cache.views.find(k);
            if (it == cache.views.end()) it = cache.views.emplace(k, sectionView(v, pf, ps, s, opt, cache)).first;
            p.e = it->second;
            v.view = p.e->dir;
        } else if (v.kind == DViewKind::Auxiliary) {
            const auto ps = partsOfView(sheet, v, parts);
            const VF pf = placed[size_t(v.parent)].frame;
            const std::string k = viewKey(v, pf, ps, opt, s);
            auto it = cache.views.find(k);
            if (it == cache.views.end()) it = cache.views.emplace(k, auxiliaryView(v, pf, ps, opt, cache)).first;
            p.e = it->second;
        } else {
            const Placed& par = placed[size_t(v.parent)];
            if (v.radius <= 0 || v.magnify <= 0) { box.message = tr("Vue de détail sans cercle."); continue; }
            clipToCircle(par.e->lines, v.center, v.radius, p.detail);
            scaleAbout(p.detail, v.center, v.magnify);
            Entity2D ring;
            ring.kind = EntityKind::Circle;
            ring.layer = kDimLayer;
            ring.radius = v.radius * v.magnify;
            p.detail.entities.push_back(ring);
            for (Entry::Snap sn : par.e->snaps)
                if (inside(sn.uv, v.center, v.radius)) {
                    sn.uv = {(sn.uv.x - v.center.x) * v.magnify, (sn.uv.y - v.center.y) * v.magnify};
                    p.detailSnaps.push_back(sn);
                }
            p.e = par.e;   // ancres : mêmes pièces, même repère
            p.frame = par.frame;
            p.bounds = {true, -ring.radius, -ring.radius, ring.radius, ring.radius};
            p.c = {0, 0};
            p.k = s;
            p.at = {v.x, v.y};
            p.ok = true;
            box.ok = true;
            box.rect = {true, v.x - ring.radius * s, v.y - ring.radius * s, v.x + ring.radius * s, v.y + ring.radius * s};
            box.origin = p.at;
            box.k = s;
            continue;
        }
        if (!p.e->status.ok) {
            box.message = p.e->status.message;
            if (opt.cancel && opt.cancel->load()) { out.status = p.e->status; return out; }
            continue;
        }
        p.frame = p.e->frame;
        p.bounds = p.e->bounds;
        p.c = {(p.bounds.xmin + p.bounds.xmax) / 2, (p.bounds.ymin + p.bounds.ymax) / 2};
        p.k = s;
        p.at = {v.x, v.y};
        p.ok = true;
        box.ok = true;
        const Vec2 lo = p.toPaper({p.bounds.xmin, p.bounds.ymin}), hi = p.toPaper({p.bounds.xmax, p.bounds.ymax});
        box.rect = {true, lo.x, lo.y, hi.x, hi.y};
        box.origin = p.toPaper({0, 0});
        box.k = p.k;
    }

    // Arêtes, annotations automatiques, légendes.
    const double th = 3.5, big = 5;
    for (size_t i = 0; i < sheet.views.size(); ++i) {
        const DView& v = sheet.views[i];
        const Placed& p = placed[i];
        if (!p.ok) continue;
        if (v.kind == DViewKind::Detail) {
            transformInto(p.detail, p, out.drawing);
        } else {
            transformInto(p.e->lines, p, out.drawing);
            transformInto(p.e->ann, p, out.drawing);
            for (DxfText t : p.e->texts) {
                const Vec2 q = p.toPaper({t.x, t.y});
                t.x = q.x;
                t.y = q.y;
                t.height *= p.k;
                out.texts.push_back(t);
            }
        }
        const Bounds2D& r = out.views[i].rect;
        if (v.kind == DViewKind::Section)
            addText(out.texts, (r.xmin + r.xmax) / 2, r.ymin - 6 - big, big, trf("COUPE %1-%1", {v.label}), 1);
        else if (v.kind == DViewKind::Detail)
            addText(out.texts, (r.xmin + r.xmax) / 2, r.ymin - 6 - big, big,
                    trf("DÉTAIL %1 (%2)", {v.label, scaleText(s * v.magnify)}), 1);
        else if (v.kind == DViewKind::Auxiliary)
            addText(out.texts, (r.xmin + r.xmax) / 2, r.ymin - 6 - big, big, trf("VUE %1", {v.label}), 1);
        else if (v.kind == DViewKind::Flat)
            addText(out.texts, (r.xmin + r.xmax) / 2, r.ymin - 6 - big, big, p.e->caption, 1);
        // Vue auxiliaire : flèche perpendiculaire à l'arête, au milieu, dans le sens d'observation, et sa lettre.
        if (v.kind == DViewKind::Auxiliary) {
            const Placed& par = placed[size_t(v.parent)];
            const Vec2 A = par.toPaper(v.auxA), B = par.toPaper(v.auxB);
            const double l = std::hypot(B.x - A.x, B.y - A.y);
            if (l > 1e-9) {
                const double sgn = v.flip ? -1 : 1;
                const Vec2 nrm{-(B.y - A.y) / l * sgn, (B.x - A.x) / l * sgn};   // côté de l'observateur
                const Vec2 mid{(A.x + B.x) / 2 + nrm.x * 4, (A.y + B.y) / 2 + nrm.y * 4};
                const Vec2 tail{mid.x + nrm.x * 12, mid.y + nrm.y * 12};
                out.drawing.entities.push_back(lineE(tail, mid, kDimLayer));
                arrowHead(out.drawing, mid, {-nrm.x, -nrm.y}, 3.5);
                addText(out.texts, tail.x + nrm.x * 3, tail.y + nrm.y * 3 - big / 2, big, v.label, 1);
            }
        }
        // Trait de coupe ou cercle de détail sur la vue mère.
        if (v.kind == DViewKind::Section) {
            const Placed& par = placed[size_t(v.parent)];
            const Bounds2D& pb = par.bounds;
            const double ext = 5 / par.k;
            // Trait (repère de la vue mère) : droit à « cut », ou brisé (path), prolongé à ses deux bouts jusqu'à 5 mm
            // au-delà de la vue mère.
            std::vector<Vec2> pts;
            const double ta = v.angle * kPi / 180;
            const Vec2 tl{std::cos(ta), std::sin(ta)};   // coupe oblique : sens du trait (repère de la vue mère)
            if (isOblique(v)) {
                // Trait prolongé jusqu'à 5 mm (papier) au-delà de la boîte de la vue mère, des deux côtés.
                double t0 = 1e300, t1 = -1e300;
                for (const Vec2 q : {Vec2{pb.xmin, pb.ymin}, Vec2{pb.xmax, pb.ymin}, Vec2{pb.xmin, pb.ymax}, Vec2{pb.xmax, pb.ymax}}) {
                    const double t = (q.x - v.center.x) * tl.x + (q.y - v.center.y) * tl.y;
                    t0 = std::min(t0, t);
                    t1 = std::max(t1, t);
                }
                pts = {{v.center.x + tl.x * (t0 - ext), v.center.y + tl.y * (t0 - ext)},
                       {v.center.x + tl.x * (t1 + ext), v.center.y + tl.y * (t1 + ext)}};
            } else if (v.path.size() < 2) {
                if (v.horizontal) pts = {{pb.xmin - ext, v.cut}, {pb.xmax + ext, v.cut}};
                else pts = {{v.cut, pb.ymin - ext}, {v.cut, pb.ymax + ext}};
            } else {
                pts = v.path;
                auto stretch = [&](Vec2& end, Vec2 prev) {
                    const double dx = end.x - prev.x, dy = end.y - prev.y;
                    if (std::abs(dx) >= std::abs(dy)) end.x = dx < 0 ? std::min(end.x, pb.xmin - ext) : std::max(end.x, pb.xmax + ext);
                    else end.y = dy < 0 ? std::min(end.y, pb.ymin - ext) : std::max(end.y, pb.ymax + ext);
                };
                stretch(pts.front(), pts[1]);
                stretch(pts.back(), pts[pts.size() - 2]);
            }
            std::vector<Vec2> P;
            for (const Vec2& q : pts) P.push_back(par.toPaper(q));
            auto unit = [](Vec2 a2, Vec2 b2) {
                const double l = std::hypot(b2.x - a2.x, b2.y - a2.y);
                return l < 1e-9 ? Vec2{0, 0} : Vec2{(b2.x - a2.x) / l, (b2.y - a2.y) / l};
            };
            // ISO 128-44 : trait mixte fin, fort aux extrémités et aux changements de direction.
            for (size_t k = 0; k + 1 < P.size(); ++k) out.drawing.entities.push_back(lineE(P[k], P[k + 1], kCenterLayer));
            const Vec2 t0 = unit(P[0], P[1]), t1 = unit(P[P.size() - 1], P[P.size() - 2]);
            out.drawing.entities.push_back(lineE(P[0], {P[0].x + t0.x * 6, P[0].y + t0.y * 6}, kCutLineLayer));
            out.drawing.entities.push_back(lineE(P.back(), {P.back().x + t1.x * 6, P.back().y + t1.y * 6}, kCutLineLayer));
            for (size_t k = 1; k + 1 < P.size(); ++k) {
                const Vec2 ta = unit(P[k], P[k - 1]), tb = unit(P[k], P[k + 1]);
                out.drawing.entities.push_back(lineE({P[k].x + ta.x * 3, P[k].y + ta.y * 3}, P[k], kCutLineLayer));
                out.drawing.entities.push_back(lineE(P[k], {P[k].x + tb.x * 3, P[k].y + tb.y * 3}, kCutLineLayer));
            }
            // Flèches dans le sens d'observation (vers la matière gardée), côté observateur, lettres au bout. Repère de
            // la vue mère : le trait horizontal a pour normale l'axe v, le vertical l'axe u ; l'observateur est du côté
            // +normale (retourné : -normale) et regarde vers l'autre côté.
            const double sg = v.flip ? 1 : -1;
            Vec2 look = v.horizontal ? Vec2{0, sg} : Vec2{sg, 0};
            if (isOblique(v)) look = {-tl.y * sg, tl.x * sg};   // normale (-sin, cos) du trait : même règle
            for (const Vec2 end : {Vec2{P[0].x + t0.x * 3, P[0].y + t0.y * 3}, Vec2{P.back().x + t1.x * 3, P.back().y + t1.y * 3}}) {
                const Vec2 tail{end.x - look.x * 10, end.y - look.y * 10};
                out.drawing.entities.push_back(lineE(tail, end, kDimLayer));
                arrowHead(out.drawing, end, look, 3.5);
                const Vec2 lt{tail.x - look.x * 2, tail.y - look.y * 2 - big / 2};
                addText(out.texts, lt.x + (v.horizontal && !isOblique(v) ? 0 : -look.x * big / 2), lt.y, big, v.label, 1);
            }
        } else if (v.kind == DViewKind::Detail) {
            const Placed& par = placed[size_t(v.parent)];
            Entity2D ring;
            ring.kind = EntityKind::Circle;
            ring.layer = kDimLayer;
            ring.center = par.toPaper(v.center);
            ring.radius = v.radius * par.k;
            out.drawing.entities.push_back(ring);
            const double d45 = ring.radius * 0.7071 + 2;
            addText(out.texts, ring.center.x + d45, ring.center.y + d45, big, v.label, 0);
        }
    }

    // Cotes manuelles.
    out.dims.resize(sheet.dims.size());
    for (size_t i = 0; i < sheet.dims.size(); ++i) {
        DDim& d = sheet.dims[i];
        DDimBox& db = out.dims[i];
        const bool circle = d.kind == DDimKind::Diameter || d.kind == DDimKind::Radius;
        const bool angle = d.kind == DDimKind::Angle;
        if (d.view < 0 || d.view >= int(placed.size()) || !placed[size_t(d.view)].ok) { db.dangling = true; ++out.dangling; continue; }
        const Placed& p = placed[size_t(d.view)];
        const DView& v = sheet.views[size_t(d.view)];
        // Détail : points du parent ramenés au repère du détail.
        auto uvOfSnap = [&](const Entry::Snap& sn) {
            if (v.kind != DViewKind::Detail) return sn.uv;
            return Vec2{(sn.uv.x - v.center.x) * v.magnify, (sn.uv.y - v.center.y) * v.magnify};
        };
        const Entry::Snap* sa = resolve(d.a, *p.e);
        const Entry::Snap* sb = circle ? sa : resolve(d.b, *p.e);
        const Entry::Snap* sc = angle ? resolve(d.c, *p.e) : sa;
        if (!sa || !sb || !sc) { db.dangling = true; ++out.dangling; continue; }
        const double toModel = 1.0 / (p.k * (v.kind == DViewKind::Detail ? v.magnify : 1.0));
        const Vec2 A = p.toPaper(uvOfSnap(*sa)), B = p.toPaper(uvOfSnap(*sb)), C = p.toPaper(uvOfSnap(*sc));
        const Vec2 at{p.at.x + d.px, p.at.y + d.py};
        Drawing dl;
        std::vector<DxfText> dt;
        if (circle) {
            const double r = sa->c.radius * p.k * (v.kind == DViewKind::Detail ? v.magnify : 1.0);
            db.value = d.kind == DDimKind::Diameter ? 2 * sa->c.radius : sa->c.radius;
            drawCircleDim(dl, dt, 1, th, A, r, at, dimLabel(d, db.value, opt.decimalComma), d.kind == DDimKind::Diameter,
                          dimTolerance(d, db.value, opt.decimalComma));
        } else if (angle) {
            db.value = angleSectorAt(A, B, C, at);
            if (db.value < 1e-9) { db.dangling = true; ++out.dangling; continue; }
            drawAngleDim(dl, dt, 1, th, A, B, C, at, dimLabel(d, db.value, opt.decimalComma), dimTolerance(d, db.value, opt.decimalComma));
        } else if (d.kind == DDimKind::Chamfer) {
            const double cx = std::abs(B.x - A.x) * toModel, cy = std::abs(B.y - A.y) * toModel;
            if (cx < 1e-9 && cy < 1e-9) { db.dangling = true; ++out.dangling; continue; }
            db.value = cx > 1e-9 ? cx : cy;
            std::string label = chamferLabel(cx, cy, opt.decimalComma);
            if (!d.text.empty()) {
                std::string t = d.text;
                const size_t pos = t.find("<>");
                if (pos != std::string::npos) t.replace(pos, 2, label);
                label = t;
            }
            drawLeaderText(dl, dt, 1, th, {(A.x + B.x) / 2, (A.y + B.y) / 2}, at, label, false);
        } else if (d.kind == DDimKind::Parallel || d.kind == DDimKind::EdgePoint) {
            // Bêta 0.15 : distance entre deux arêtes droites parallèles dans la vue, perpendiculairement à elles ;
            // bêta 0.16 : d'un point à une arête droite.
            const bool edgePoint = d.kind == DDimKind::EdgePoint;
            const Vec2 ua{dot3v(sa->c.half, p.frame.x), dot3v(sa->c.half, p.frame.y)};
            const Vec2 ub{dot3v(sb->c.half, p.frame.x), dot3v(sb->c.half, p.frame.y)};
            const double la = std::hypot(ua.x, ua.y), lb = std::hypot(ub.x, ub.y);
            if (sa->c.kind != 2 || la < 1e-9 ||
                (!edgePoint && (sb->c.kind != 2 || lb < 1e-9 || std::abs(ua.x * ub.y - ua.y * ub.x) / (la * lb) > std::sin(0.5 * kPi / 180)))) {
                db.dangling = true;   // arête vue en bout, ou arêtes non parallèles dans cette vue
                ++out.dangling;
                continue;
            }
            const Vec2 nrm{-ua.y / la, ua.x / la};
            db.value = std::abs((B.x - A.x) * nrm.x + (B.y - A.y) * nrm.y) * toModel;
            if (db.value < 1e-9) { db.dangling = true; ++out.dangling; continue; }
            drawLinearDim(dl, dt, 1, th, A, B, nrm, at, dimLabel(d, db.value, opt.decimalComma), dimTolerance(d, db.value, opt.decimalComma));
        } else {
            Vec2 dir{1, 0};
            if (d.kind == DDimKind::Vertical) dir = {0, 1};
            else if (d.kind == DDimKind::Aligned) dir = {B.x - A.x, B.y - A.y};
            const double dl2 = std::hypot(dir.x, dir.y);
            if (dl2 < 1e-9) { db.dangling = true; ++out.dangling; continue; }
            db.value = std::abs((B.x - A.x) * dir.x + (B.y - A.y) * dir.y) / dl2 * toModel;
            drawLinearDim(dl, dt, 1, th, A, B, dir, at, dimLabel(d, db.value, opt.decimalComma), dimTolerance(d, db.value, opt.decimalComma));
        }
        db.rect = drawingBounds(dl, dt);
        out.drawing.entities.insert(out.drawing.entities.end(), dl.entities.begin(), dl.entities.end());
        out.texts.insert(out.texts.end(), dt.begin(), dt.end());
    }

    // Annotations : texte, bulle de repère, état de surface.
    out.notes.resize(sheet.notes.size());
    for (size_t i = 0; i < sheet.notes.size(); ++i) {
        DNote& n = sheet.notes[i];
        DDimBox& nb = out.notes[i];
        const Placed* p = n.view >= 0 && n.view < int(placed.size()) && placed[size_t(n.view)].ok ? &placed[size_t(n.view)] : nullptr;
        if (n.view >= 0 && !p) { nb.dangling = true; continue; }
        const Vec2 at = p ? Vec2{p->at.x + n.px, p->at.y + n.py} : Vec2{n.px, n.py};
        // Point de repère : ancre retrouvée dans la vue (détail : ramené à son repère).
        bool haveTarget = false;
        Vec2 target;
        const bool needsTarget = n.leader || n.kind == DNoteKind::Balloon || n.kind == DNoteKind::Datum || n.kind == DNoteKind::Weld;
        if (needsTarget && p) {
            if (const Entry::Snap* sn = resolve(n.anchor, *p->e)) {
                const DView& v = sheet.views[size_t(n.view)];
                Vec2 uv = sn->uv;
                if (v.kind == DViewKind::Detail) uv = {(uv.x - v.center.x) * v.magnify, (uv.y - v.center.y) * v.magnify};
                target = p->toPaper(uv);
                haveTarget = true;
            }
        }
        if (needsTarget && !haveTarget) nb.dangling = true;
        const double h = n.height > 0 ? n.height : th;
        Drawing dl;
        std::vector<DxfText> dt;
        if (n.kind == DNoteKind::Balloon) {
            std::string num = n.text;
            if (num.empty()) {
                auto it = opt.partItems.find(n.anchor.part);
                num = it != opt.partItems.end() ? std::to_string(it->second) : "?";
            }
            const double R = std::max(h * 1.1, textWidthOf(num, h) / 2 + 1.5);
            Entity2D c;
            c.kind = EntityKind::Circle;
            c.layer = kDimLayer;
            c.center = at;
            c.radius = R;
            dl.entities.push_back(c);
            addText(dt, at.x, at.y - h / 2, h, num, 1, kDimLayer);
            if (haveTarget) {
                const double dx = target.x - at.x, dy = target.y - at.y, l = std::hypot(dx, dy);
                if (l > R) drawLeaderText(dl, dt, 1, h, target, {at.x + dx / l * R, at.y + dy / l * R}, "", true);
            }
        } else if (n.kind == DNoteKind::Surface) {
            // ISO 1302 : symbole de base (branches à 60°), fermé si enlèvement de matière exigé, trait horizontal
            // portant l'exigence. La pointe est en « at » ; ligne de repère avec flèche vers la surface.
            const double H1 = 1.4 * h, H2 = 2 * H1, t60 = std::tan(60.0 * kPi / 180);
            const Vec2 L{at.x - H1 / t60, at.y + H1}, R{at.x + H2 / t60, at.y + H2};
            dl.entities.push_back(lineE(L, at, kDimLayer));
            dl.entities.push_back(lineE(at, R, kDimLayer));
            if (n.removal) dl.entities.push_back(lineE(L, {at.x + H1 / t60, at.y + H1}, kDimLayer));
            const double w = std::max(textWidthOf(n.text, h) + 1, 2 * h);
            dl.entities.push_back(lineE(R, {R.x + w, R.y}, kDimLayer));
            if (!n.text.empty()) addText(dt, R.x + 0.5, R.y - h - 0.6, h, n.text, 0, kDimLayer);
            if (haveTarget) drawLeaderText(dl, dt, 1, h, target, at, "", false);
        } else if (n.kind == DNoteKind::Gdt) {
            // Cadre ISO 1101 : case du symbole, case de la tolérance (Ø, valeur, modificateur entouré), une case par
            // référence. « at » : milieu du bord gauche ; ligne de repère fléchée depuis le bord le plus proche.
            const double H = 2 * h, y0 = at.y - H / 2, y1 = at.y + H / 2;
            double x = at.x;
            std::vector<double> seps;
            const double symW = H;
            gdtGlyph(dl, n.symbol, {x + symW / 2, at.y}, 0.62 * H);
            x += symW;
            seps.push_back(x);
            const std::string val = (n.diameter ? std::string("\xC3\x98") : std::string()) + n.text;
            const double tw = 1.15 * textWidthOf(val, h);   // chiffres plus larges que la moyenne de textWidthOf
            const double valW = tw + 2 + (n.modifier ? 0.9 * H : 0);
            addText(dt, x + 1, at.y - h / 2, h, val, 0, kDimLayer);
            if (n.modifier) {
                const Vec2 mc{x + 1 + tw + 0.45 * H, at.y};
                circleE(dl, mc, 0.36 * H);
                addText(dt, mc.x, mc.y - 0.6 * h / 2, 0.6 * h, std::string(1, n.modifier), 1, kDimLayer);
            }
            x += std::max(valW, H);
            const GdtSymbol* sym = nullptr;
            for (const GdtSymbol& g : gdtSymbols())
                if (n.symbol == g.key) sym = &g;
            if (!sym || sym->datums) {
                size_t a0 = 0;
                while (!n.datums.empty()) {
                    const size_t e = n.datums.find('|', a0);
                    const std::string dname = n.datums.substr(a0, e == std::string::npos ? std::string::npos : e - a0);
                    seps.push_back(x);
                    const double w = std::max(H, textWidthOf(dname, h) + 2);
                    addText(dt, x + w / 2, at.y - h / 2, h, dname, 1, kDimLayer);
                    x += w;
                    if (e == std::string::npos) break;
                    a0 = e + 1;
                }
            }
            boxLines(dl, at.x, y0, x, y1);
            for (double sx : seps) dl.entities.push_back(lineE({sx, y0}, {sx, y1}, kDimLayer));
            if (haveTarget) {
                const Vec2 from = std::abs(target.x - at.x) <= std::abs(target.x - x) ? Vec2{at.x, at.y} : Vec2{x, at.y};
                drawLeaderText(dl, dt, 1, h, target, from, "", false);
            }
        } else if (n.kind == DNoteKind::Datum) {
            // Référence spécifiée : lettre dans un carré centré en « at », relié au triangle noirci posé sur la
            // surface (pointe vers le carré).
            const double H = 2 * h;
            boxLines(dl, at.x - H / 2, at.y - H / 2, at.x + H / 2, at.y + H / 2);
            addText(dt, at.x, at.y - h / 2, h, n.text, 1, kDimLayer);
            if (haveTarget) {
                const double dx = at.x - target.x, dy = at.y - target.y, l = std::hypot(dx, dy);
                if (l > H) {
                    const Vec2 u{dx / l, dy / l};
                    const double side = 0.8 * H, ht = side * std::sqrt(3.0) / 2;
                    Entity2D tri;
                    tri.kind = EntityKind::Polyline;
                    tri.layer = kDimLayer;   // fermé, calque des cotes : noirci
                    tri.closed = true;
                    tri.points = {{target.x - u.y * side / 2, target.y + u.x * side / 2}, {target.x + u.y * side / 2, target.y - u.x * side / 2},
                                  {target.x + u.x * ht, target.y + u.y * ht}};
                    tri.bulges.assign(3, 0.0);
                    dl.entities.push_back(tri);
                    // Trait du triangle au bord du carré le plus proche.
                    const double tx = std::abs(u.x) > std::abs(u.y) ? H / 2 / std::abs(u.x) : H / 2 / std::abs(u.y);
                    dl.entities.push_back(lineE({target.x + u.x * ht, target.y + u.y * ht}, {at.x - u.x * tx, at.y - u.y * tx}, kDimLayer));
                }
            }
        } else if (n.kind == DNoteKind::Weld) {
            // ISO 2553 : ligne de repère fléchée de la soudure au début de la ligne de référence (« at »), ligne de
            // référence continue doublée d'une ligne d'identification en tirets (du côté opposé au symbole), symbole
            // élémentaire sous la ligne (côté de la flèche) ou au-dessus (autre côté), cote à gauche, longueur à
            // droite ; cercle « tout autour » et drapeau « chantier » à la jonction.
            const double len = std::max(8 * h, textWidthOf(n.text, h) + textWidthOf(n.extra, h) + 6 * h);
            const bool right = !haveTarget || target.x <= at.x;   // la ligne de référence part à l'opposé de la soudure
            const double dir = right ? 1 : -1;
            const Vec2 end{at.x + dir * len, at.y};
            dl.entities.push_back(lineE(at, end, kDimLayer));
            const double side = n.otherSide ? 1 : -1;   // côté du symbole (-1 : sous la ligne)
            {   // ligne d'identification en tirets, de l'autre côté
                const double yi = at.y - side * 0.9;
                const double dash = 1.5, gap = 1;
                for (double t0 = 0; t0 < len - 1e-9; t0 += dash + gap)
                    dl.entities.push_back(lineE({at.x + dir * t0, yi}, {at.x + dir * std::min(len, t0 + dash), yi}, kDimLayer));
            }
            const double sx = at.x + dir * len * 0.45, H = 1.6 * h;
            auto Ls = [&](double x0, double y0, double x1, double y1) {
                dl.entities.push_back(lineE({sx + x0, at.y + side * y0}, {sx + x1, at.y + side * y1}, kDimLayer));
            };
            if (n.symbol == "fillet") { Ls(-H / 2, 0, -H / 2, H); Ls(-H / 2, H, H / 2, 0); }
            else if (n.symbol == "square") { Ls(-H / 4, 0, -H / 4, H); Ls(H / 4, 0, H / 4, H); }
            else if (n.symbol == "v") { Ls(0, 0, -H / 2, H); Ls(0, 0, H / 2, H); }
            else if (n.symbol == "bevel") { Ls(-H / 4, 0, -H / 4, H); Ls(-H / 4, 0, H / 4, H); }
            const double ty = side < 0 ? at.y - H / 2 - h / 2 : at.y + H / 2 - h / 2;
            if (!n.text.empty()) addText(dt, sx - H / 2 - 1, ty, h, n.text, 2, kDimLayer);
            if (!n.extra.empty()) addText(dt, sx + H / 2 + 1, ty, h, n.extra, 0, kDimLayer);
            if (n.allAround) circleE(dl, at, 0.6 * h);
            if (n.fieldWeld) {   // drapeau au sommet d'un mât vertical à la jonction
                const Vec2 top{at.x, at.y + 2.2 * h};
                dl.entities.push_back(lineE(at, top, kDimLayer));
                Entity2D flag;
                flag.kind = EntityKind::Polyline;
                flag.layer = kDimLayer;
                flag.closed = true;
                flag.points = {top, {top.x + dir * 1.6 * h, top.y - 0.45 * h}, {top.x, top.y - 0.9 * h}};
                flag.bulges.assign(3, 0.0);
                dl.entities.push_back(flag);
            }
            if (haveTarget) drawLeaderText(dl, dt, 1, h, target, at, "", false);
        } else {
            // Texte libre (plusieurs lignes), ligne de repère facultative.
            std::vector<std::string> lines;
            size_t a0 = 0;
            for (;;) {
                const size_t e = n.text.find('\n', a0);
                lines.push_back(n.text.substr(a0, e == std::string::npos ? std::string::npos : e - a0));
                if (e == std::string::npos) break;
                a0 = e + 1;
            }
            for (size_t k = 0; k < lines.size(); ++k) addText(dt, at.x, at.y - double(k) * h * 1.6, h, lines[k], 0, kDimLayer);
            if (haveTarget) {
                const Vec2 from{at.x - 1, at.y + h / 2};
                drawLeaderText(dl, dt, 1, h, target, from, "", false);
            }
        }
        nb.rect = drawingBounds(dl, dt);
        if (!nb.rect.valid) nb.rect = {true, at.x - 2, at.y - 2, at.x + 2, at.y + 2};
        out.drawing.entities.insert(out.drawing.entities.end(), dl.entities.begin(), dl.entities.end());
        out.texts.insert(out.texts.end(), dt.begin(), dt.end());
    }

    // Points accrochables (le plus proche de l'observateur à chaque endroit de la vue).
    for (size_t i = 0; i < placed.size(); ++i) {
        const Placed& p = placed[i];
        if (!p.ok) continue;
        const DView& v = sheet.views[i];
        const std::vector<Entry::Snap>& src = v.kind == DViewKind::Detail ? p.detailSnaps : p.e->snaps;
        std::map<std::tuple<long long, long long, int>, const Entry::Snap*> front;
        for (const auto& sn : src) {
            const auto k = std::make_tuple(std::llround(sn.uv.x * 1e4), std::llround(sn.uv.y * 1e4), sn.c.kind);
            auto it = front.find(k);
            if (it == front.end() || sn.depth > it->second->depth) front[k] = &sn;
        }
        for (const auto& [k, sn] : front) {
            DSnap ds;
            ds.at = p.toPaper(sn->uv);
            ds.view = int(i);
            ds.anchor.part = sn->part;
            ds.anchor.kind = sn->c.kind;
            ds.anchor.p[0] = sn->c.p.X();
            ds.anchor.p[1] = sn->c.p.Y();
            ds.anchor.p[2] = sn->c.p.Z();
            ds.anchor.radius = sn->c.radius;
            if (sn->c.kind == 2) {   // bêta 0.15 : extrémités de l'arête projetée (cotes entre arêtes)
                const double mg = v.kind == DViewKind::Detail ? v.magnify : 1.0;
                const Vec2 hv{dot3v(sn->c.half, p.frame.x) * mg, dot3v(sn->c.half, p.frame.y) * mg};
                ds.e0 = p.toPaper({sn->uv.x - hv.x, sn->uv.y - hv.y});
                ds.e1 = p.toPaper({sn->uv.x + hv.x, sn->uv.y + hv.y});
            }
            auto b = p.e->boxes.find(sn->part);
            if (b != p.e->boxes.end())
                for (int q = 0; q < 3; ++q) {
                    const double len = b->second[size_t(q + 3)] - b->second[size_t(q)];
                    ds.anchor.rel[q] = len > 1e-9 ? (ds.anchor.p[q] - b->second[size_t(q)]) / len : 0.5;
                }
            out.snaps.push_back(ds);
        }
    }

    // Cadre, cartouche (échelle de la feuille) et nomenclature, dessinés à l'échelle puis ramenés au papier.
    SheetPlacement sp;
    sp.paper = sheet.paper;
    sp.scale = s;
    Drawing frame;
    std::vector<DxfText> ft;
    drawSheet(sp, sheet.title, frame, ft);
    size_t bomFirst = 0, bomLast = 0;
    if (sheet.bomSheet && !opt.bom.empty()) {
        // Feuille de nomenclature (bêta 0.16) : colonnes de droite à gauche, chacune entre le bord haut du cadre et le
        // dessus du cartouche, en-tête en haut de chaque colonne.
        const PaperFormat& pf = paperFormat(sheet.paper);
        const double gap = 5, th = sp.toModel(3.5), rowH = th * 2;
        const double top = sp.toModel(pf.height - kFrameMargin - gap), bottom = sp.toModel(kFrameMargin + kTitleBlockHeight + gap);
        const double minLeft = sp.toModel(kFrameLeft + gap);
        const int perCol = std::max(1, int(std::floor((top - bottom) / rowH + 1e-9)) - 1);
        double right = sp.toModel(pf.width - kFrameMargin - gap);
        std::vector<TableText> tt;
        bomFirst = frame.entities.size();
        size_t at = 0;
        while (at < opt.bom.size()) {
            const size_t n = std::min(opt.bom.size() - at, size_t(perCol));
            const std::vector<BomLine> chunk(opt.bom.begin() + long(at), opt.bom.begin() + long(at + n));
            Drawing col;
            std::vector<TableText> ct;
            bomTable(chunk, opt.bomHeaders, right, top - rowH * double(n + 1), th, col, ct, true);
            const Bounds2D cb = boundsOf(col);
            if (cb.xmin < minLeft - 1e-9) break;   // plus de place à gauche
            frame.entities.insert(frame.entities.end(), col.entities.begin(), col.entities.end());
            tt.insert(tt.end(), ct.begin(), ct.end());
            ++out.bomColumns;
            at += n;
            right = cb.xmin - sp.toModel(gap);
        }
        out.bomOverflow = int(opt.bom.size() - at);
        bomLast = frame.entities.size();
        for (const TableText& t : tt) ft.push_back({t.x, t.y, t.height, t.text, "NOMENCLATURE"});
    } else if (sheet.bom && !opt.bom.empty()) {
        Vec2 tr = titleBlockTopRight(sp);
        if (sheet.bomMoved) tr = {sheet.bomX / s, sheet.bomY / s};   // coin bas droit choisi (mm papier)
        std::vector<TableText> tt;
        bomFirst = frame.entities.size();
        bomTable(opt.bom, opt.bomHeaders, tr.x, tr.y, sp.toModel(3.5), frame, tt);
        bomLast = frame.entities.size();
        for (const TableText& t : tt) ft.push_back({t.x, t.y, t.height, t.text, "NOMENCLATURE"});
    }
    scaleDrawing(frame, ft, s);
    if (bomLast > bomFirst) {
        Drawing bd;
        bd.entities.assign(frame.entities.begin() + long(bomFirst), frame.entities.begin() + long(bomLast));
        out.bom = boundsOf(bd);
        out.bomTooTall = !sheet.bomSheet && out.bom.ymax > paperFormat(sheet.paper).height - kFrameMargin + 1e-6;
    }
    out.drawing.entities.insert(out.drawing.entities.end(), frame.entities.begin(), frame.entities.end());
    out.texts.insert(out.texts.end(), ft.begin(), ft.end());
    return out;
}

DSheet defaultSheet(const std::vector<DrawPart>& parts, const std::vector<std::string>& names, const TitleBlock& title,
                    bool bom, int forcePaper, double forceScale, bool* fits) {
    DSheet sh;
    sh.title = title;
    sh.bom = bom;
    Bnd_Box all;
    for (const DrawPart& p : parts)
        if (names.empty() || std::find(names.begin(), names.end(), p.name) != names.end()) {
            const auto b = boxOf(p.shape);
            all.Update(b[0], b[1], b[2]);
            all.Update(b[3], b[4], b[5]);
        }
    double x0 = 0, y0 = 0, z0 = 0, x1 = 100, y1 = 100, z1 = 100;
    if (!all.IsVoid()) all.Get(x0, y0, z0, x1, y1, z1);
    const double dx = std::max(1.0, x1 - x0), dy = std::max(1.0, y1 - y0), dz = std::max(1.0, z1 - z0);
    // Méthode européenne : face en haut à gauche, dessus sous la face, gauche à droite de la face.
    auto fit = [&](int paper, double scale, SheetPlacement& out) {
        const double gap = 20 / scale, m = 10 / scale;
        const Bounds2D b{true, 0, 0, dx + gap + dy + 2 * m, dz + gap + dy + 2 * m};
        return placeOnSheet(b, paper, scale, bom ? 120 : 0, bom ? 40 : 0, out);
    };
    std::vector<double> scales = standardScales();
    scales.erase(std::remove_if(scales.begin(), scales.end(), [](double v) { return v > 5; }), scales.end());
    SheetPlacement sp;
    bool ok = false;
    auto best = [&](int paper, double minScale) {
        for (double sc : scales)
            if (sc >= minScale - 1e-12 && fit(paper, sc, sp)) return true;
        return false;
    };
    if (forceScale > 0) scales = {forceScale};   // format ou échelle imposés (bêta 0.14, assistant IA)
    if (forcePaper >= 0 && forcePaper < paperCount()) {
        ok = best(forcePaper, forceScale > 0 ? 0 : 1) || (forceScale <= 0 && best(forcePaper, 0));
    } else {
        for (int pp : {1, 0, 2, 3, 4, 5})
            if ((ok = best(pp, forceScale > 0 ? 0 : 1))) break;
        for (int pp = 2; !ok && pp < paperCount(); ++pp) ok = best(pp, 0);
    }
    if (fits) *fits = ok;
    if (!ok) {   // rien ne tient : vues centrées sur la feuille demandée (ou la plus grande)
        sp.paper = forcePaper >= 0 && forcePaper < paperCount() ? forcePaper : 5;
        sp.scale = forceScale > 0 ? forceScale : scales.back();
        sp.x0 = sp.y0 = 0;
        if (forcePaper >= 0 || forceScale > 0) {
            const PaperFormat& f = paperFormat(sp.paper);
            const double gap = 20 / sp.scale, m = 10 / sp.scale;
            sp.x0 = (dx + gap + dy + 2 * m) / 2 - f.width / 2 / sp.scale;
            sp.y0 = (dz + gap + dy + 2 * m) / 2 - f.height / 2 / sp.scale;
        }
    }
    sh.paper = sp.paper;
    sh.scale = sp.scale;
    const double gap = 20 / sp.scale, m = 10 / sp.scale;
    auto paper = [&](double mx, double my) { return Vec2{(mx - sp.x0) * sp.scale, (my - sp.y0) * sp.scale}; };
    DView front, top, left;
    front.view = ProjView::Front;
    top.view = ProjView::Top;
    left.view = ProjView::Left;
    for (DView* v : {&front, &top, &left}) v->parts = names;
    const Vec2 pf = paper(m + dx / 2, m + dy + gap + dz / 2), pt = paper(m + dx / 2, m + dy / 2),
               pl = paper(m + dx + gap + dy / 2, m + dy + gap + dz / 2);
    front.x = pf.x; front.y = pf.y;
    top.x = pt.x; top.y = pt.y;
    left.x = pl.x; left.y = pl.y;
    top.align = 0;      // rappel de projection : dessus dans la colonne de la face, gauche dans sa rangée
    top.alignX = true;
    left.align = 0;
    left.alignX = false;
    sh.views = {front, top, left};
    return sh;
}

// Place une nouvelle vue dans la feuille (centre ramené dans le cadre).
void clampToSheet(const DSheet& s, double& x, double& y) {
    const PaperFormat& f = paperFormat(s.paper);
    x = std::clamp(x, kFrameLeft + 20, f.width - kFrameMargin - 20);
    y = std::clamp(y, kFrameMargin + kTitleBlockHeight + 20, f.height - kFrameMargin - 20);
}

// Place libre la plus proche de « pref » pour une vue de w × h mm : dans le cadre, hors du cartouche, à 10 mm au
// moins des vues déjà posées (cotes et légendes autour).
bool freeSpot(const DSheet& s, const std::vector<DViewBox>& boxes, double w, double h, double& x, double& y) {
    const PaperFormat& f = paperFormat(s.paper);
    const double x0 = kFrameLeft + 5, x1 = f.width - kFrameMargin - 5, y0 = kFrameMargin + 5,
                 y1 = f.height - kFrameMargin - 5;
    const double tbx = f.width - kFrameMargin - kTitleBlockWidth, tby = kFrameMargin + kTitleBlockHeight;
    auto overlap = [](double a, double b, double c, double d, double xa, double ya, double xb, double yb) {
        const double ox = std::min(c, xb) - std::max(a, xa), oy = std::min(d, yb) - std::max(b, ya);
        return ox > 0 && oy > 0 ? ox * oy : 0.0;
    };
    // Coût d'une place : recouvrement des vues (marge de 12 mm) et du cartouche ; -1 si hors du cadre.
    auto cost = [&](double cx, double cy) {
        const double a = cx - w / 2, b = cy - h / 2, c = cx + w / 2, d = cy + h / 2;
        if (a < x0 || c > x1 || b < y0 || d > y1) return -1.0;
        double k = overlap(a, b, c, d, tbx, 0, f.width, tby + 5);
        for (const DViewBox& v : boxes)
            if (v.rect.valid) k += overlap(a, b, c, d, v.rect.xmin - 12, v.rect.ymin - 12, v.rect.xmax + 12, v.rect.ymax + 12);
        return k;
    };
    double best = -1, bx = x, by = y;
    for (double dist = 0; dist < 600; dist += 5)
        for (int k = 0; k < (dist == 0 ? 1 : 24); ++k) {
            const double t = k * 2 * 3.14159265358979 / 24;
            const double cx = x + dist * std::cos(t), cy = y + dist * std::sin(t);
            const double c = cost(cx, cy);
            if (c == 0) {
                x = cx;
                y = cy;
                return true;
            }
            if (c > 0 && (best < 0 || c < best - 1e-9)) {
                best = c;
                bx = cx;
                by = cy;
            }
        }
    // Feuille pleine : la place la moins encombrée (sinon à l'endroit voulu, ramené dans la feuille).
    x = bx;
    y = by;
    if (best < 0) clampToSheet(s, x, y);
    return false;
}

// Supprime la vue i, ses vues filles et leurs cotes ; indices renumérotés.
void removeSheetView(DSheet& s, int i) {
    std::vector<int> gone{i};
    for (size_t k = 0; k < gone.size(); ++k)
        for (int j = 0; j < int(s.views.size()); ++j)
            if (s.views[size_t(j)].parent == gone[k] && std::find(gone.begin(), gone.end(), j) == gone.end()) gone.push_back(j);
    std::sort(gone.begin(), gone.end());
    std::vector<int> newIndex(s.views.size(), -1);
    std::vector<DView> kept;
    for (int j = 0; j < int(s.views.size()); ++j)
        if (!std::binary_search(gone.begin(), gone.end(), j)) {
            newIndex[size_t(j)] = int(kept.size());
            kept.push_back(s.views[size_t(j)]);
        }
    for (DView& v : kept)
        if (v.parent >= 0) v.parent = newIndex[size_t(v.parent)];
    std::vector<DDim> dims;
    for (DDim d : s.dims)
        if (d.view >= 0 && d.view < int(newIndex.size()) && newIndex[size_t(d.view)] >= 0) {
            d.view = newIndex[size_t(d.view)];
            dims.push_back(d);
        }
    std::vector<DNote> notes;
    for (DNote n : s.notes) {
        if (n.view >= 0) {
            if (n.view >= int(newIndex.size()) || newIndex[size_t(n.view)] < 0) continue;
            n.view = newIndex[size_t(n.view)];
        }
        notes.push_back(n);
    }
    for (DView& v : kept)
        if (v.align >= 0) v.align = v.align < int(newIndex.size()) ? newIndex[size_t(v.align)] : -1;
    s.views = std::move(kept);
    s.dims = std::move(dims);
    s.notes = std::move(notes);
}

} // namespace cao::geom
