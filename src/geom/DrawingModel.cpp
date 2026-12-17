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
};

// Points accrochables d'une forme : sommets et centres des cercles / arcs.
std::vector<Cand> candidatesOf(const TopoDS_Shape& s) {
    std::vector<Cand> out;
    TopTools_IndexedMapOfShape vm, em;
    TopExp::MapShapes(s, TopAbs_VERTEX, vm);
    for (int i = 1; i <= vm.Extent(); ++i) out.push_back({0, BRep_Tool::Pnt(TopoDS::Vertex(vm(i))), 0});
    TopExp::MapShapes(s, TopAbs_EDGE, em);
    std::vector<Cand> circles;
    for (int i = 1; i <= em.Extent(); ++i) {
        const TopoDS_Edge& e = TopoDS::Edge(em(i));
        if (BRep_Tool::Degenerated(e)) continue;
        try {
            BRepAdaptor_Curve c(e);
            if (c.GetType() != GeomAbs_Circle) continue;
            const gp_Circ ci = c.Circle();
            const Cand cand{1, ci.Location(), ci.Radius()};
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

Bounds2D unite(Bounds2D a, const Bounds2D& b) {
    if (!b.valid) return a;
    if (!a.valid) return b;
    a.xmin = std::min(a.xmin, b.xmin);
    a.ymin = std::min(a.ymin, b.ymin);
    a.xmax = std::max(a.xmax, b.xmax);
    a.ymax = std::max(a.ymax, b.ymax);
    return a;
}

} // namespace

struct DrawingCache::Entry {
    IoResult status{true, {}};
    ProjView dir = ProjView::Front;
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
};

ProjView sectionDirection(ProjView parent, bool horizontal, bool flip) {
    const VF f = frameOf(parent);
    gp_Dir n = horizontal ? f.y : f.x;
    if (flip) n.Reverse();
    for (ProjView v : {ProjView::Front, ProjView::Back, ProjView::Top, ProjView::Bottom, ProjView::Left, ProjView::Right})
        if (frameOf(v).n.IsEqual(n, 1e-9)) return v;
    return ProjView::Top;
}

std::string dimLabel(const DDim& d, double value, bool comma) {
    std::string v = dimText(value, comma);
    if (d.kind == DDimKind::Diameter) v = "\xC3\x98" + v;
    else if (d.kind == DDimKind::Radius) v = "R" + v;
    if (d.text.empty()) return v;
    std::string t = d.text;
    const size_t at = t.find("<>");
    if (at != std::string::npos) t.replace(at, 2, v);
    return t;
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

std::shared_ptr<const Entry> sectionView(const DView& v, ProjView parentDir, const std::vector<const DrawPart*>& parts,
                                         double sheetScale, const ComposeOptions& opt, DrawingCache& cache) {
    auto e = std::make_shared<Entry>();
    const VF pf = frameOf(parentDir);
    const gp_Dir nrm = v.horizontal ? pf.y : pf.x;
    const gp_Dir obs = v.flip ? nrm.Reversed() : nrm;
    e->dir = sectionDirection(parentDir, v.horizontal, v.flip);
    const VF f = frameOf(e->dir);
    const gp_Pnt origin(nrm.X() * v.cut, nrm.Y() * v.cut, nrm.Z() * v.cut);
    const gp_Pln plane(origin, nrm);
    // Boîte qui retire la matière côté observateur.
    double size = 100;
    std::vector<TopoDS_Shape> plain;
    for (const DrawPart* p : parts) {
        plain.push_back(plainShape(*p, cache));
        if (plain.back().IsNull()) continue;
        const auto b = boxOf(plain.back());
        for (int k = 0; k < 3; ++k) size = std::max(size, std::abs(b[size_t(k)]) + std::abs(b[size_t(k + 3)]));
    }
    const double L = 4 * size + 1000;
    const gp_Dir lx = std::abs(obs.Dot(gp_Dir(0, 0, 1))) < 0.9 ? obs.Crossed(gp_Dir(0, 0, 1)) : obs.Crossed(gp_Dir(1, 0, 0));
    const gp_Dir ly = obs.Crossed(lx);
    const gp_Pnt corner = origin.Translated(gp_Vec(lx) * (-L / 2) + gp_Vec(ly) * (-L / 2));
    TopoDS_Shape box;
    try {
        box = BRepPrimAPI_MakeBox(gp_Ax2(corner, obs, lx), L, L, L).Shape();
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
            TopTools_ListOfShape args, tools;
            args.Append(plain[i]);
            tools.Append(box);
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
        std::vector<Seg> segs;
        const SectionProps sp = sectionOf(plain[i], plane);
        if (sp.ok) faceSegments(sp.faces, f, segs);
        sections.push_back(std::move(segs));
    }
    if (shapes.empty()) {
        e->status = {false, tr("Le plan de coupe ne laisse aucune matière à dessiner.")};
        return e;
    }
    ProjOptions po;
    po.hiddenLines = v.hiddenLines;
    po.exact = opt.exact;
    ProjControl ctl;
    ctl.cancel = opt.cancel;
    ctl.threads = opt.threads;
    e->status = projectParts(shapes, e->dir, ProjLayout::Together, po, e->lines, nullptr, &ctl);
    if (!e->status.ok) return e;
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
    for (const NamedShape& s : shapes) addSnaps(*e, f, s.name, s.shape);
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

// Clé de cache d'une vue standard ou d'une coupe (pdir : direction de la vue mère d'une coupe).
std::string viewKey(const DView& v, ProjView pdir, const std::vector<const DrawPart*>& ps, const ComposeOptions& opt, double s) {
    std::string k = v.kind == DViewKind::Standard
                        ? "S" + std::to_string(int(v.view)) + std::to_string(int(v.autoDims))
                        : "X" + std::to_string(int(pdir)) + std::to_string(int(v.horizontal)) + std::to_string(int(v.flip)) + fmt(v.cut);
    k += "|" + std::to_string(int(v.hiddenLines)) + std::to_string(int(opt.exact)) + std::to_string(int(opt.decimalComma)) + "|" +
         fmt(s) + "|";
    for (const DrawPart* p : ps) k += p->name + "@" + shapeId(p->shape) + ";";
    return k;
}

} // namespace

bool isCached(const DSheet& sheet, const std::vector<DrawPart>& parts, const ComposeOptions& opt, const DrawingCache& cache) {
    const double s = sheet.scale > 0 ? sheet.scale : 1;
    std::vector<ProjView> dirs(sheet.views.size(), ProjView::Front);
    for (size_t i = 0; i < sheet.views.size(); ++i) {
        const DView& v = sheet.views[i];
        if (v.kind == DViewKind::Standard) dirs[i] = v.view;
        else if (v.parent >= 0 && v.parent < int(i))
            dirs[i] = v.kind == DViewKind::Section ? sectionDirection(dirs[size_t(v.parent)], v.horizontal, v.flip) : dirs[size_t(v.parent)];
        else continue;
        if (v.kind == DViewKind::Detail) continue;
        const ProjView pdir = v.kind == DViewKind::Section ? dirs[size_t(v.parent)] : v.view;
        if (!cache.views.count(viewKey(v, pdir, partsOfView(sheet, v, parts), opt, s))) return false;
    }
    return true;
}

ComposedSheet composeSheet(DSheet& sheet, const std::vector<DrawPart>& parts, const ComposeOptions& opt, DrawingCache& cache) {
    ComposedSheet out;
    const double s = sheet.scale > 0 ? sheet.scale : 1;
    std::vector<Placed> placed(sheet.views.size());
    out.views.resize(sheet.views.size());
    // Vue standard ou coupe : vues mères d'abord (une coupe ou un détail désigne une vue d'indice plus petit).
    for (size_t i = 0; i < sheet.views.size(); ++i) {
        if (opt.cancel && opt.cancel->load()) { out.status = {false, tr("Projection annulée.")}; return out; }
        DView& v = sheet.views[i];
        Placed& p = placed[i];
        DViewBox& box = out.views[i];
        const bool child = v.kind != DViewKind::Standard;
        if (child && (v.parent < 0 || v.parent >= int(i) || !placed[size_t(v.parent)].ok || !placed[size_t(v.parent)].e)) {
            box.message = tr("Vue mère absente ou impossible.");
            continue;
        }
        if (v.kind == DViewKind::Standard) {
            const auto ps = partsOfView(sheet, v, parts);
            const std::string k = viewKey(v, v.view, ps, opt, s);
            auto it = cache.views.find(k);
            if (it == cache.views.end()) it = cache.views.emplace(k, standardView(v, ps, s, opt, cache)).first;
            p.e = it->second;
        } else if (v.kind == DViewKind::Section) {
            const auto ps = partsOfView(sheet, v, parts);
            const ProjView pdir = placed[size_t(v.parent)].e->dir;
            const std::string k = viewKey(v, pdir, ps, opt, s);
            auto it = cache.views.find(k);
            if (it == cache.views.end()) it = cache.views.emplace(k, sectionView(v, pdir, ps, s, opt, cache)).first;
            p.e = it->second;
            v.view = p.e->dir;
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
        // Trait de coupe ou cercle de détail sur la vue mère.
        if (v.kind == DViewKind::Section) {
            const Placed& par = placed[size_t(v.parent)];
            const Bounds2D& pb = par.bounds;
            const double ext = 5 / par.k;
            Vec2 a, b;
            if (v.horizontal) { a = {pb.xmin - ext, v.cut}; b = {pb.xmax + ext, v.cut}; }
            else { a = {v.cut, pb.ymin - ext}; b = {v.cut, pb.ymax + ext}; }
            const Vec2 A = par.toPaper(a), B = par.toPaper(b);
            const double len = std::hypot(B.x - A.x, B.y - A.y);
            if (len < 1e-9) continue;
            const Vec2 t{(B.x - A.x) / len, (B.y - A.y) / len};
            out.drawing.entities.push_back(lineE(A, B, kCenterLayer));
            out.drawing.entities.push_back(lineE(A, {A.x + t.x * 6, A.y + t.y * 6}, kCutLineLayer));
            out.drawing.entities.push_back(lineE(B, {B.x - t.x * 6, B.y - t.y * 6}, kCutLineLayer));
            // Flèches dans le sens d'observation (vers la matière gardée), côté observateur, lettres au bout. Repère de
            // la vue mère : le trait horizontal a pour normale l'axe v, le vertical l'axe u ; l'observateur est du côté
            // +normale (retourné : -normale) et regarde vers l'autre côté.
            const double sg = v.flip ? 1 : -1;
            const Vec2 look = v.horizontal ? Vec2{0, sg} : Vec2{sg, 0};
            for (const Vec2 end : {Vec2{A.x + t.x * 3, A.y + t.y * 3}, Vec2{B.x - t.x * 3, B.y - t.y * 3}}) {
                const Vec2 tail{end.x - look.x * 10, end.y - look.y * 10};
                out.drawing.entities.push_back(lineE(tail, end, kDimLayer));
                arrowHead(out.drawing, end, look, 3.5);
                const Vec2 lt{tail.x - look.x * 2, tail.y - look.y * 2 - big / 2};
                addText(out.texts, lt.x + (v.horizontal ? 0 : -look.x * big / 2), lt.y, big, v.label, 1);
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
        if (!sa || !sb) { db.dangling = true; ++out.dangling; continue; }
        const double toModel = 1.0 / (p.k * (v.kind == DViewKind::Detail ? v.magnify : 1.0));
        const Vec2 A = p.toPaper(uvOfSnap(*sa)), B = p.toPaper(uvOfSnap(*sb));
        const Vec2 at{p.at.x + d.px, p.at.y + d.py};
        Drawing dl;
        std::vector<DxfText> dt;
        if (circle) {
            const double r = sa->c.radius * p.k * (v.kind == DViewKind::Detail ? v.magnify : 1.0);
            db.value = d.kind == DDimKind::Diameter ? 2 * sa->c.radius : sa->c.radius;
            drawCircleDim(dl, dt, 1, th, A, r, at, dimLabel(d, db.value, opt.decimalComma), d.kind == DDimKind::Diameter);
        } else {
            Vec2 dir{1, 0};
            if (d.kind == DDimKind::Vertical) dir = {0, 1};
            else if (d.kind == DDimKind::Aligned) dir = {B.x - A.x, B.y - A.y};
            const double dl2 = std::hypot(dir.x, dir.y);
            if (dl2 < 1e-9) { db.dangling = true; ++out.dangling; continue; }
            db.value = std::abs((B.x - A.x) * dir.x + (B.y - A.y) * dir.y) / dl2 * toModel;
            drawLinearDim(dl, dt, 1, th, A, B, dir, at, dimLabel(d, db.value, opt.decimalComma));
        }
        db.rect = drawingBounds(dl, dt);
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
    if (sheet.bom && !opt.bom.empty()) {
        const Vec2 tr = titleBlockTopRight(sp);
        std::vector<TableText> tt;
        bomTable(opt.bom, opt.bomHeaders, tr.x, tr.y, sp.toModel(3.5), frame, tt);
        for (const TableText& t : tt) ft.push_back({t.x, t.y, t.height, t.text, "NOMENCLATURE"});
    }
    scaleDrawing(frame, ft, s);
    out.drawing.entities.insert(out.drawing.entities.end(), frame.entities.begin(), frame.entities.end());
    out.texts.insert(out.texts.end(), ft.begin(), ft.end());
    return out;
}

DSheet defaultSheet(const std::vector<DrawPart>& parts, const std::vector<std::string>& names, const TitleBlock& title,
                    bool bom) {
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
    for (int pp : {1, 0, 2, 3, 4, 5})
        if ((ok = best(pp, 1))) break;
    for (int pp = 2; !ok && pp < paperCount(); ++pp) ok = best(pp, 0);
    if (!ok) {
        sp.paper = 5;
        sp.scale = scales.back();
        sp.x0 = sp.y0 = 0;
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
    sh.views = {front, top, left};
    return sh;
}

} // namespace cao::geom
