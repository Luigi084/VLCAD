#include "SheetMetal.h"
#include "Drafting.h"
#include "Profile.h"
#include "geom/Text.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRepTools.hxx>
#include <GProp_GProps.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax1.hxx>
#include <gp_Pnt2d.hxx>
#include <gp_Trsf.hxx>

namespace cao::geom {

namespace {
constexpr double kPi = 3.14159265358979323846;
IoResult ok() { return {true, {}}; }
IoResult fail(const std::string& m) { return {false, m}; }

// Entités qui forment la plaque (ni construction, ni arêtes cachées), avec leur rang dans l'esquisse.
Drawing plateDrawing(const Drawing& sketch, std::vector<int>* index = nullptr) {
    Drawing d;
    for (size_t i = 0; i < sketch.entities.size(); ++i) {
        const Entity2D& e = sketch.entities[i];
        if (e.layer == kHiddenLayer || isConstruction(e)) continue;
        d.entities.push_back(e);
        if (index) index->push_back(int(i));
    }
    return d;
}

std::string num(double v, bool comma) { return dimText(v, comma); }
}

double dinKFactor(double radius, double thickness) {
    if (thickness <= 0) return 0.5;
    const double ratio = radius / thickness;
    double k = ratio < 1 ? 0.65 : 0.65 + 0.5 * std::log10(ratio);
    k = std::min(1.0, k);
    return k / 2;
}

double sheetK(const SheetMetalSpec& s) { return s.kFactor > 0 ? s.kFactor : dinKFactor(s.radius, s.thickness); }

double bendAllowance(double angleDeg, double radius, double thickness, double k) {
    return angleDeg * kPi / 180 * (radius + k * thickness);
}

IoResult sheetEdges(const Drawing& sketch, std::vector<SheetEdge>& out) {
    out.clear();
    std::vector<int> index;
    const Drawing d = plateDrawing(sketch, &index);
    if (d.entities.empty()) return fail(tr("L'esquisse est vide."));
    ProfileResult profile;
    if (IoResult r = buildProfile(d, profile); !r.ok) return r;
    if (profile.faces.size() != 1)
        return fail(tr("Une tôle se fait sur un seul contour extérieur fermé (des trous à l'intérieur sont possibles)."));
    try {
        const TopoDS_Face& face = profile.faces.front();
        const TopoDS_Wire outer = BRepTools::OuterWire(face);
        for (size_t i = 0; i < d.entities.size(); ++i) {
            const Entity2D& e = d.entities[i];
            if (e.kind != EntityKind::Line) continue;
            const double len = std::hypot(e.b.x - e.a.x, e.b.y - e.a.y);
            if (len < 1e-6) continue;
            const Vec2 m{(e.a.x + e.b.x) / 2, (e.a.y + e.b.y) / 2};
            BRepExtrema_DistShapeShape dist(BRepBuilderAPI_MakeVertex(gp_Pnt(m.x, m.y, 0)).Vertex(), outer);
            if (!dist.IsDone() || dist.Value() > 1e-4) continue;   // côté d'un trou
            Vec2 n{-(e.b.y - e.a.y) / len, (e.b.x - e.a.x) / len};
            const double eps = std::min(1e-3, len * 1e-3);
            BRepClass_FaceClassifier cls(face, gp_Pnt(m.x + n.x * eps, m.y + n.y * eps, 0), 1e-7);
            if (cls.State() == TopAbs_IN) n = {-n.x, -n.y};
            SheetEdge s;
            s.index = index[i];
            s.id = e.id;
            s.a = e.a;
            s.b = e.b;
            s.out = n;
            s.length = len;
            out.push_back(s);
        }
    } catch (const Standard_Failure&) {
        return fail(tr("Contour de la tôle invalide."));
    }
    return ok();
}

int findSheetEdge(const std::vector<SheetEdge>& edges, const SheetFlange& f) {
    if (f.edgeId != 0)
        for (size_t i = 0; i < edges.size(); ++i)
            if (edges[i].id == f.edgeId) return int(i);
    if (f.edgeId == 0 && f.edgeIndex >= 0)
        for (size_t i = 0; i < edges.size(); ++i)
            if (edges[i].index == f.edgeIndex) return int(i);
    return -1;
}

IoResult validateSheet(const Drawing& sketch, const SheetMetalSpec& s) {
    if (!(s.thickness > 0)) return fail(tr("L'épaisseur de la tôle doit être positive."));
    if (s.radius < 0) return fail(tr("Le rayon de pliage ne peut pas être négatif."));
    if (s.kFactor > 0 && s.kFactor > 1) return fail(tr("Le facteur K doit être compris entre 0 et 1."));
    std::vector<SheetEdge> edges;
    if (IoResult r = sheetEdges(sketch, edges); !r.ok) return r;
    std::set<int> used;
    for (const SheetFlange& f : s.flanges) {
        const int k = findSheetEdge(edges, f);
        if (k < 0) return fail(tr("Un rabat est sur un côté qui n'existe plus dans l'esquisse : refaites-le."));
        if (!used.insert(k).second) return fail(tr("Deux rabats sur le même côté."));
        if (f.angle < 1 - 1e-9 || f.angle > 180 + 1e-9) return fail(tr("L'angle d'un rabat doit être compris entre 1° et 180°."));
        if (f.length < 0) return fail(tr("La longueur d'un rabat ne peut pas être négative."));
    }
    return ok();
}

IoResult sheetMetalSolid(const Drawing& sketch, const SheetMetalSpec& s, TopoDS_Shape& out) {
    if (IoResult r = validateSheet(sketch, s); !r.ok) return r;
    std::vector<SheetEdge> edges;
    sheetEdges(sketch, edges);
    ProfileResult profile;
    if (IoResult r = buildProfile(plateDrawing(sketch), profile); !r.ok) return r;
    const double t = s.thickness;
    TopoDS_Shape plate;
    if (IoResult r = extrude(profile, s.reverse ? -t : t, plate); !r.ok) return r;
    const double zb = s.reverse ? -t : 0, zt = s.reverse ? 0 : t;
    try {
        TopTools_ListOfShape tools;
        for (const SheetFlange& f : s.flanges) {
            const SheetEdge& e = edges[size_t(findSheetEdge(edges, f))];
            const gp_Vec ev(e.b.x - e.a.x, e.b.y - e.a.y, 0), ov(e.out.x, e.out.y, 0);
            // Section du bord de la plaque, dans le plan vertical du côté.
            BRepBuilderAPI_MakePolygon poly(gp_Pnt(e.a.x, e.a.y, zb), gp_Pnt(e.b.x, e.b.y, zb), gp_Pnt(e.b.x, e.b.y, zt),
                                            gp_Pnt(e.a.x, e.a.y, zt), true);
            const TopoDS_Face section = BRepBuilderAPI_MakeFace(poly.Wire(), true).Face();
            // Axe du pli : parallèle au côté, au-dessus de la face supérieure (pli vers le haut) ou au-dessous de la
            // face inférieure, à la distance R ; sens de rotation tel que la section part vers l'extérieur.
            const double za = f.down ? zb - s.radius : zt + s.radius;
            gp_Ax1 axis(gp_Pnt(e.a.x, e.a.y, za), gp_Dir(ev));
            const gp_Pnt mid((e.a.x + e.b.x) / 2, (e.a.y + e.b.y) / 2, (zb + zt) / 2);
            gp_Trsf probe;
            probe.SetRotation(axis, 1e-3);
            if (gp_Vec(mid, mid.Transformed(probe)).Dot(ov) < 0) axis.Reverse();
            const double ang = f.angle * kPi / 180;
            BRepPrimAPI_MakeRevol bend(section, axis, ang);
            if (!bend.IsDone()) return fail(tr("Échec de la construction d'un pli."));
            tools.Append(bend.Shape());
            if (f.length > 1e-9) {
                gp_Trsf rot;
                rot.SetRotation(axis, ang);
                const TopoDS_Shape end = BRepBuilderAPI_Transform(section, rot, true).Shape();
                const gp_Vec dir = ov.Transformed(rot) * f.length;
                BRepPrimAPI_MakePrism wall(end, dir);
                if (!wall.IsDone()) return fail(tr("Échec de la construction d'un rabat."));
                tools.Append(wall.Shape());
            }
        }
        TopoDS_Shape result = plate;
        if (!tools.IsEmpty()) {
            TopTools_ListOfShape args;
            args.Append(plate);
            BRepAlgoAPI_Fuse fuse;
            fuse.SetArguments(args);
            fuse.SetTools(tools);
            fuse.Build();
            if (!fuse.IsDone()) return fail(tr("Échec de l'assemblage des plis et des rabats."));
            ShapeUpgrade_UnifySameDomain unify(fuse.Shape(), true, true, false);
            unify.Build();
            result = unify.Shape();
        }
        if (!BRepCheck_Analyzer(result).IsValid()) return fail(tr("La tôle obtenue n'est pas un solide valide (rabats qui se recoupent ?)."));
        int solids = 0;
        for (TopExp_Explorer ex(result, TopAbs_SOLID); ex.More(); ex.Next()) ++solids;
        if (solids != 1) return fail(tr("Les rabats se recoupent ou se touchent : la tôle n'est plus d'un seul tenant."));
        out = result;
    } catch (const Standard_Failure&) {
        return fail(tr("Échec de la construction de la tôle."));
    }
    return ok();
}

namespace {
// Chevauchement de deux quadrilatères convexes (axes séparateurs), au-delà d'une tolérance.
bool convexOverlap(const std::vector<Vec2>& p, const std::vector<Vec2>& q) {
    for (const auto* poly : {&p, &q}) {
        const size_t n = poly->size();
        for (size_t i = 0; i < n; ++i) {
            const Vec2 a = (*poly)[i], b = (*poly)[(i + 1) % n];
            const Vec2 ax{-(b.y - a.y), b.x - a.x};
            const double l = std::hypot(ax.x, ax.y);
            if (l < 1e-12) continue;
            double pmin = 1e300, pmax = -1e300, qmin = 1e300, qmax = -1e300;
            for (const Vec2& v : p) { const double d = (v.x * ax.x + v.y * ax.y) / l; pmin = std::min(pmin, d); pmax = std::max(pmax, d); }
            for (const Vec2& v : q) { const double d = (v.x * ax.x + v.y * ax.y) / l; qmin = std::min(qmin, d); qmax = std::max(qmax, d); }
            if (pmax <= qmin + 1e-6 || qmax <= pmin + 1e-6) return false;
        }
    }
    return true;
}

Entity2D lineOf(Vec2 a, Vec2 b, const char* layer = "0") {
    Entity2D e;
    e.kind = EntityKind::Line;
    e.a = a;
    e.b = b;
    e.layer = layer;
    return e;
}
}

IoResult flatPattern(const Drawing& sketch, const SheetMetalSpec& s, FlatPattern& out, bool decimalComma) {
    out = FlatPattern{};
    if (IoResult r = validateSheet(sketch, s); !r.ok) return r;
    std::vector<SheetEdge> edges;
    sheetEdges(sketch, edges);
    std::vector<int> index;
    const Drawing plate = plateDrawing(sketch, &index);
    const double k = sheetK(s);
    std::vector<std::vector<Vec2>> rects;
    std::set<int> flanged;   // rangs (esquisse) des côtés remplacés
    std::vector<Entity2D> added;
    for (const SheetFlange& f : s.flanges) {
        const SheetEdge& e = edges[size_t(findSheetEdge(edges, f))];
        flanged.insert(e.index);
        const double ba = bendAllowance(f.angle, s.radius, s.thickness, k);
        const double total = ba + f.length;
        const Vec2 o = e.out;
        const Vec2 a2{e.a.x + o.x * total, e.a.y + o.y * total}, b2{e.b.x + o.x * total, e.b.y + o.y * total};
        added.push_back(lineOf(e.a, a2));
        added.push_back(lineOf(a2, b2));
        added.push_back(lineOf(b2, e.b));
        // Ligne de pliage au milieu de la zone pliée, et son texte (le long de la ligne, côté rabat).
        const Vec2 ma{e.a.x + o.x * ba / 2, e.a.y + o.y * ba / 2}, mb{e.b.x + o.x * ba / 2, e.b.y + o.y * ba / 2};
        added.push_back(lineOf(ma, mb, kBendLayer));
        DxfText txt;
        txt.layer = kBendLayer;
        txt.height = std::clamp(e.length / 20, 1.8, 3.5);
        double rot = std::atan2(e.b.y - e.a.y, e.b.x - e.a.x) * 180 / kPi;
        if (rot > 90.0001) rot -= 180;
        if (rot <= -90.0001) rot += 180;
        txt.rotation = rot;
        txt.halign = 1;
        const double off = ba / 2 + 0.8 + (std::sin((rot + 90) * kPi / 180) * o.y + std::cos((rot + 90) * kPi / 180) * o.x > 0 ? 0 : txt.height);
        txt.x = (e.a.x + e.b.x) / 2 + o.x * off;
        txt.y = (e.a.y + e.b.y) / 2 + o.y * off;
        txt.text = (f.down ? tr("BAS") : tr("HAUT")) + " " + num(f.angle, decimalComma) + "\xC2\xB0 R" + num(s.radius, decimalComma);
        out.texts.push_back(txt);
        rects.push_back({e.a, e.b, b2, a2});
        ++out.bends;
    }
    for (size_t i = 0; i < plate.entities.size(); ++i)
        if (!flanged.count(index[i])) {
            Entity2D e = plate.entities[i];
            e.layer = "0";
            e.id = 0;
            out.drawing.entities.push_back(e);
        }
    out.drawing.entities.insert(out.drawing.entities.end(), added.begin(), added.end());
    for (size_t i = 0; i < rects.size(); ++i)
        for (size_t j = i + 1; j < rects.size(); ++j)
            if (convexOverlap(rects[i], rects[j])) out.overlap = true;
    out.bounds = boundsOf(out.drawing);
    return ok();
}

} // namespace cao::geom
