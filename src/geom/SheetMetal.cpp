#include "SheetMetal.h"
#include "Materials.h"
#include "Drafting.h"
#include "EdgeConvert.h"
#include "Profile.h"
#include "geom/Text.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <BRep_Builder.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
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
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>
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

double sheetKAt(const SheetMetalSpec& s, double radius) {
    if (s.kFactor > 0) return s.kFactor;
    if (s.kByMaterial && s.thickness > 0) {
        const double ratio = radius / s.thickness;
        return ratio <= 1 + 1e-9 ? s.kTable[0] : ratio <= 3 + 1e-9 ? s.kTable[1] : s.kTable[2];
    }
    return dinKFactor(radius, s.thickness);
}

double sheetK(const SheetMetalSpec& s) { return sheetKAt(s, s.radius); }

double flangeSetback(FlangeLength ref, double angleDeg, double radius, double thickness) {
    if (ref == FlangeLength::Tangent) return 0;
    const double r = ref == FlangeLength::OuterSharp ? radius + thickness : radius;
    return angleDeg <= 90 + 1e-9 ? r * std::tan(angleDeg * kPi / 360) : r;
}

std::vector<KFactorRow> defaultKTable() {
    return {{"Aluminiums", {0.33, 0.40, 0.50}},
            {"Cuivreux", {0.33, 0.40, 0.50}},
            {"Aciers", {0.38, 0.43, 0.50}},
            {"Aciers inoxydables", {0.40, 0.45, 0.50}},
            {"Titane", {0.40, 0.45, 0.50}}};
}

int matchKRow(const std::vector<KFactorRow>& table, const std::string& material) {
    if (material.empty()) return -1;
    for (size_t i = 0; i < table.size(); ++i)
        if (table[i].name == material) return int(i);
    if (const IndustrialMaterial* m = findMaterial(material))
        for (size_t i = 0; i < table.size(); ++i)
            if (table[i].name == m->family) return int(i);
    return -1;
}

bool usesSheetBeta16(const SheetMetalSpec& s) { return s.kByMaterial || s.lengthRef != FlangeLength::Tangent; }

double bendAllowance(double angleDeg, double radius, double thickness, double k) {
    return angleDeg * kPi / 180 * (radius + k * thickness);
}

double flangeRadius(const SheetMetalSpec& s, const SheetFlange& f) { return f.radius >= 0 ? f.radius : s.radius; }

double reliefWidthOf(const SheetMetalSpec& s) { return s.reliefWidth > 0 ? s.reliefWidth : s.thickness; }
double reliefDepthOf(const SheetMetalSpec& s) { return s.reliefDepth > 0 ? s.reliefDepth : s.radius + s.thickness; }
double cornerSizeOf(const SheetMetalSpec& s) { return s.cornerSize > 0 ? s.cornerSize : 2 * (s.radius + s.thickness); }

bool usesSheetBeta15(const SheetMetalSpec& s) {
    return std::any_of(s.flanges.begin(), s.flanges.end(), [](const SheetFlange& f) { return !f.next.empty(); });
}

std::vector<SheetFlange> flangeChain(const SheetFlange& f) {
    std::vector<SheetFlange> out{f};
    out.front().next.clear();
    for (const SheetFlange::Next& n : f.next) {
        SheetFlange g = f;
        g.next.clear();
        g.angle = n.angle;
        g.length = n.length;
        g.radius = n.radius;
        g.down = n.down;
        out.push_back(g);
    }
    return out;
}

bool usesSheetBeta14(const SheetMetalSpec& s) {
    if (s.bendRelief != BendRelief::Rectangular || s.cornerRelief != CornerRelief::None || s.reliefWidth > 0 || s.reliefDepth > 0 ||
        s.cornerSize > 0)
        return true;
    for (const SheetFlange& f : s.flanges)
        if (f.offsetStart > 0 || f.offsetEnd > 0) return true;
    return false;
}

double flangeK(const SheetMetalSpec& s, const SheetFlange& f) { return sheetKAt(s, flangeRadius(s, f)); }

// Longueurs droites des parois d'un rabat et de ses rabats suivants (bêta 0.16) : longueur saisie moins le recul du pli
// qui la précède et, pour une paroi suivie d'un autre pli, le recul de celui-ci (mesure d'arête vive à arête vive).
std::vector<double> chainStraights(const SheetMetalSpec& s, const std::vector<SheetFlange>& chain) {
    std::vector<double> out;
    for (size_t k = 0; k < chain.size(); ++k) {
        double L = chain[k].length - flangeSetback(s.lengthRef, chain[k].angle, flangeRadius(s, chain[k]), s.thickness);
        if (k + 1 < chain.size()) L -= flangeSetback(s.lengthRef, chain[k + 1].angle, flangeRadius(s, chain[k + 1]), s.thickness);
        out.push_back(L);
    }
    return out;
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
    if (s.kByMaterial)
        for (double k : s.kTable)
            if (!(k > 0) || k > 1) return fail(tr("Le facteur K doit être compris entre 0 et 1."));
    std::vector<SheetEdge> edges;
    if (IoResult r = sheetEdges(sketch, edges); !r.ok) return r;
    std::set<int> used;
    for (const SheetFlange& f : s.flanges) {
        const int k = findSheetEdge(edges, f);
        if (k < 0) return fail(tr("Un rabat est sur un côté qui n'existe plus dans l'esquisse : refaites-le."));
        if (!used.insert(k).second) return fail(tr("Deux rabats sur le même côté."));
        if (f.angle < 1 - 1e-9 || f.angle > 180 + 1e-9) return fail(tr("L'angle d'un rabat doit être compris entre 1° et 180°."));
        if (f.length < 0) return fail(tr("La longueur d'un rabat ne peut pas être négative."));
        if (f.offsetStart < 0 || f.offsetEnd < 0) return fail(tr("Le retrait d'un rabat ne peut pas être négatif."));
        for (const SheetFlange::Next& n : f.next) {
            if (n.angle < 1 - 1e-9 || n.angle > 180 + 1e-9) return fail(tr("L'angle d'un rabat doit être compris entre 1° et 180°."));
            if (n.length < 0) return fail(tr("La longueur d'un rabat ne peut pas être négative."));
        }
        if (s.lengthRef != FlangeLength::Tangent)   // bêta 0.16 : la longueur doit couvrir les reculs des plis
            for (double L : chainStraights(s, flangeChain(f)))
                if (L < -1e-9)
                    return fail(trf("Côté %1 : rabat plus court que le recul du pli (longueur mesurée à l'arête vive) : allongez-le.",
                                    {std::to_string(k + 1)}));
    }
    if (s.reliefWidth < 0 || s.reliefDepth < 0 || s.cornerSize < 0) return fail(tr("Les dimensions des dégagements ne peuvent pas être négatives."));
    for (size_t k = 0; k < s.flanges.size(); ++k) {
        const FlangeSpan sp = flangeSpan(edges, s, int(k));
        if (sp.to - sp.from < 1e-6)
            return fail(trf("Côté %1 : les retraits et les dégagements d'angle ne laissent plus de rabat.",
                            {std::to_string(findSheetEdge(edges, s.flanges[k]) + 1)}));
    }
    return ok();
}

FlangeSpan flangeSpan(const std::vector<SheetEdge>& edges, const SheetMetalSpec& s, int k) {
    FlangeSpan sp;
    const SheetFlange& f = s.flanges[size_t(k)];
    const int i = findSheetEdge(edges, f);
    if (i < 0) return sp;
    const SheetEdge& e = edges[size_t(i)];
    // Dégagement d'angle : au sommet V du côté, un autre rabat arrive aussi jusqu'à V (aucun retrait de part et d'autre).
    auto cornerAt = [&](Vec2 v, double ownOffset) {
        if (s.cornerRelief == CornerRelief::None || ownOffset > 1e-9) return 0.0;
        for (size_t j = 0; j < s.flanges.size(); ++j) {
            if (int(j) == k) continue;
            const int ej = findSheetEdge(edges, s.flanges[j]);
            if (ej < 0 || ej == i) continue;
            const SheetEdge& o = edges[size_t(ej)];
            const bool atA = std::hypot(o.a.x - v.x, o.a.y - v.y) < 1e-6, atB = std::hypot(o.b.x - v.x, o.b.y - v.y) < 1e-6;
            if ((atA && s.flanges[j].offsetStart <= 1e-9) || (atB && s.flanges[j].offsetEnd <= 1e-9)) return cornerSizeOf(s) / 2;
        }
        return 0.0;
    };
    sp.cornerStart = cornerAt(e.a, f.offsetStart);
    sp.cornerEnd = cornerAt(e.b, f.offsetEnd);
    sp.from = std::max(f.offsetStart, sp.cornerStart);
    sp.to = e.length - std::max(f.offsetEnd, sp.cornerEnd);
    const Vec2 d{(e.b.x - e.a.x) / e.length, (e.b.y - e.a.y) / e.length};
    sp.a = {e.a.x + d.x * sp.from, e.a.y + d.y * sp.from};
    sp.b = {e.a.x + d.x * sp.to, e.a.y + d.y * sp.to};
    return sp;
}

namespace {
// Face plane tournée vers +Z (faces de même sens : fusionnables en une seule).
TopoDS_Face upwardFace(TopoDS_Face f) {
    BRepAdaptor_Surface surf(f);
    gp_Dir d = surf.Plane().Axis().Direction();
    if (f.Orientation() == TopAbs_REVERSED) d.Reverse();
    if (d.Z() < 0) f.Reverse();
    return f;
}
TopoDS_Face polyFace(const std::vector<Vec2>& p) {
    BRepBuilderAPI_MakePolygon poly;
    for (const Vec2& v : p) poly.Add(gp_Pnt(v.x, v.y, 0));
    poly.Close();
    return upwardFace(BRepBuilderAPI_MakeFace(poly.Wire(), true).Face());
}
TopoDS_Face discFace(Vec2 c, double r) {
    const gp_Circ circ(gp_Ax2(gp_Pnt(c.x, c.y, 0), gp::DZ()), r);
    return upwardFace(BRepBuilderAPI_MakeFace(BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(circ).Edge()).Wire(), true).Face());
}

// Formes des dégagements (repère de l'esquisse), qui débordent un peu hors de la plaque pour la couper franchement.
std::vector<TopoDS_Face> reliefTools(const std::vector<SheetEdge>& edges, const SheetMetalSpec& s) {
    std::vector<TopoDS_Face> tools;
    const double ext = std::max(0.5, s.thickness);   // débord hors de la plaque
    std::vector<Vec2> corners;
    for (size_t k = 0; k < s.flanges.size(); ++k) {
        const SheetFlange& f = s.flanges[k];
        const int i = findSheetEdge(edges, f);
        if (i < 0) continue;
        const SheetEdge& e = edges[size_t(i)];
        const FlangeSpan sp = flangeSpan(edges, s, int(k));
        const Vec2 d{(e.b.x - e.a.x) / e.length, (e.b.y - e.a.y) / e.length}, o = e.out;
        // Dégagement de pliage au bout p du rabat, côté retrait (sens « side » le long du côté), largeur au plus le retrait.
        auto bendRelief = [&](Vec2 p, double side, double room) {
            if (s.bendRelief == BendRelief::None || room <= 1e-9) return;
            const double w = std::min(reliefWidthOf(s), room), depth = reliefDepthOf(s);
            const Vec2 q{p.x + d.x * side * w, p.y + d.y * side * w};
            const bool round = s.bendRelief == BendRelief::Obround;
            const double straight = round ? std::max(0.0, depth - w / 2) : depth;
            auto at = [&](Vec2 v, double u) { return Vec2{v.x - o.x * u, v.y - o.y * u}; };
            tools.push_back(polyFace({at(p, -ext), at(q, -ext), at(q, straight), at(p, straight)}));
            if (round) tools.push_back(discFace(at(Vec2{(p.x + q.x) / 2, (p.y + q.y) / 2}, straight), w / 2));
        };
        if (sp.cornerStart <= 1e-9 && f.offsetStart > 1e-9) bendRelief(sp.a, -1, sp.from);
        if (sp.cornerEnd <= 1e-9 && f.offsetEnd > 1e-9) bendRelief(sp.b, 1, e.length - sp.to);
        // Dégagements d'angle : un par sommet.
        for (const auto& [v, c] : {std::pair<Vec2, double>{e.a, sp.cornerStart}, std::pair<Vec2, double>{e.b, sp.cornerEnd}}) {
            if (c <= 1e-9) continue;
            if (std::any_of(corners.begin(), corners.end(), [&](Vec2 w) { return std::hypot(w.x - v.x, w.y - v.y) < 1e-6; })) continue;
            corners.push_back(v);
            if (s.cornerRelief == CornerRelief::Round) {
                tools.push_back(discFace(v, c));
                continue;
            }
            // Carré (losange si l'angle n'est pas droit) aux côtés parallèles aux deux côtés de la plaque.
            Vec2 d2 = d;
            for (const SheetEdge& other : edges) {
                if (&other == &e) continue;
                if (std::hypot(other.a.x - v.x, other.a.y - v.y) < 1e-6 || std::hypot(other.b.x - v.x, other.b.y - v.y) < 1e-6)
                    d2 = {(other.b.x - other.a.x) / other.length, (other.b.y - other.a.y) / other.length};
            }
            auto pt = [&](double u, double w) { return Vec2{v.x + d.x * u + d2.x * w, v.y + d.y * u + d2.y * w}; };
            tools.push_back(polyFace({pt(-c, -c), pt(c, -c), pt(c, c), pt(-c, c)}));
        }
    }
    return tools;
}
} // namespace

IoResult relievedPlate(const Drawing& sketch, const SheetMetalSpec& s, TopoDS_Face& out) {
    std::vector<SheetEdge> edges;
    if (IoResult r = sheetEdges(sketch, edges); !r.ok) return r;
    ProfileResult profile;
    if (IoResult r = buildProfile(plateDrawing(sketch), profile); !r.ok) return r;
    if (profile.faces.empty()) return fail(tr("Contour de la tôle invalide."));
    out = profile.faces.front();
    const std::vector<TopoDS_Face> tools = reliefTools(edges, s);
    if (tools.empty()) return ok();
    try {
        TopTools_ListOfShape args, tl;
        args.Append(upwardFace(out));
        for (const TopoDS_Face& f : tools) tl.Append(f);
        BRepAlgoAPI_Cut cut;
        cut.SetArguments(args);
        cut.SetTools(tl);
        cut.Build();
        if (!cut.IsDone()) return fail(tr("Échec du calcul des dégagements."));
        ShapeUpgrade_UnifySameDomain unify(cut.Shape(), true, true, false);
        unify.Build();
        std::vector<TopoDS_Face> faces;
        for (TopExp_Explorer ex(unify.Shape(), TopAbs_FACE); ex.More(); ex.Next()) faces.push_back(TopoDS::Face(ex.Current()));
        if (faces.size() != 1) return fail(tr("Un dégagement coupe la plaque en morceaux : réduisez-le."));
        out = upwardFace(faces.front());
    } catch (const Standard_Failure&) {
        return fail(tr("Échec du calcul des dégagements."));
    }
    return ok();
}

namespace {
// Axe et angle d'un pli dans le repère de l'esquisse : axe parallèle au côté, au-dessus de la face supérieure (pli vers
// le haut) ou au-dessous de la face inférieure, à la distance R ; sens tel que la section du bord part vers l'extérieur.
gp_Ax1 bendAxis(const SheetEdge& e, const SheetFlange& f, double radius, double zb, double zt) {
    const gp_Vec ev(e.b.x - e.a.x, e.b.y - e.a.y, 0), ov(e.out.x, e.out.y, 0);
    const double za = f.down ? zb - radius : zt + radius;
    gp_Ax1 axis(gp_Pnt(e.a.x, e.a.y, za), gp_Dir(ev));
    const gp_Pnt mid((e.a.x + e.b.x) / 2, (e.a.y + e.b.y) / 2, (zb + zt) / 2);
    gp_Trsf probe;
    probe.SetRotation(axis, 1e-3);
    if (gp_Vec(mid, mid.Transformed(probe)).Dot(ov) < 0) axis.Reverse();
    return axis;
}

// Plis successifs d'un rabat (bêta 0.15). Chaque pli est calculé comme un premier pli sur le bord à plat (repère
// « virtuel »), puis porté au bout de la paroi précédente par place. flat : distance à plat, depuis le bord de la
// plaque, du début de sa zone pliée.
struct ChainBend {
    SheetFlange f;
    gp_Trsf place;   // repère virtuel -> pièce
    gp_Ax1 axis;     // axe du pli, repère virtuel
    gp_Trsf rot;     // rotation du pli, repère virtuel
    double radius = 0, ba = 0, flat = 0;
};
std::vector<ChainBend> chainBends(const SheetMetalSpec& s, const SheetFlange& f, const SheetEdge& e, double zb, double zt) {
    std::vector<ChainBend> out;
    gp_Trsf place;
    double flat = 0;
    const gp_Vec ov(e.out.x, e.out.y, 0);
    const std::vector<SheetFlange> chain = flangeChain(f);
    const std::vector<double> straight = chainStraights(s, chain);
    for (size_t gi = 0; gi < chain.size(); ++gi) {
        SheetFlange g = chain[gi];
        g.length = std::max(0.0, straight[gi]);   // longueur droite de la paroi (bêta 0.16 : mesure à l'arête vive)
        ChainBend c;
        c.f = g;
        c.place = place;
        c.radius = flangeRadius(s, g);
        c.axis = bendAxis(e, g, c.radius, zb, zt);
        c.rot.SetRotation(c.axis, g.angle * kPi / 180);
        c.ba = bendAllowance(g.angle, c.radius, s.thickness, flangeK(s, g));
        c.flat = flat;
        out.push_back(c);
        gp_Trsf along;
        along.SetTranslation(ov.Transformed(c.rot) * g.length);
        place = place * (along * c.rot);   // bout de la paroi : bord du pli suivant
        flat += c.ba + g.length;
    }
    return out;
}
}

IoResult sheetMetalSolid(const Drawing& sketch, const SheetMetalSpec& s, TopoDS_Shape& out) {
    if (IoResult r = validateSheet(sketch, s); !r.ok) return r;
    std::vector<SheetEdge> edges;
    sheetEdges(sketch, edges);
    ProfileResult profile;
    if (IoResult r = buildProfile(plateDrawing(sketch), profile); !r.ok) return r;
    const double t = s.thickness;
    TopoDS_Shape plate;
    if (reliefTools(edges, s).empty()) {
        if (IoResult r = extrude(profile, s.reverse ? -t : t, plate); !r.ok) return r;
    } else {   // dégagements (bêta 0.14) : plaque découpée avant d'être épaissie, comme le développé
        TopoDS_Face face;
        if (IoResult r = relievedPlate(sketch, s, face); !r.ok) return r;
        try {
            BRepPrimAPI_MakePrism prism(face, gp_Vec(0, 0, s.reverse ? -t : t));
            if (!prism.IsDone()) return fail(tr("Échec de la construction de la tôle."));
            plate = prism.Shape();
        } catch (const Standard_Failure&) {
            return fail(tr("Échec de la construction de la tôle."));
        }
    }
    const double zb = s.reverse ? -t : 0, zt = s.reverse ? 0 : t;
    try {
        TopTools_ListOfShape tools;
        for (size_t k = 0; k < s.flanges.size(); ++k) {
            const SheetFlange& f = s.flanges[k];
            const SheetEdge& full = edges[size_t(findSheetEdge(edges, f))];
            const FlangeSpan sp = flangeSpan(edges, s, int(k));
            SheetEdge e = full;   // partie pliée du côté
            e.a = sp.a;
            e.b = sp.b;
            e.length = sp.to - sp.from;
            const gp_Vec ov(e.out.x, e.out.y, 0);
            // Section du bord de la plaque, dans le plan vertical du côté.
            BRepBuilderAPI_MakePolygon poly(gp_Pnt(e.a.x, e.a.y, zb), gp_Pnt(e.b.x, e.b.y, zb), gp_Pnt(e.b.x, e.b.y, zt),
                                            gp_Pnt(e.a.x, e.a.y, zt), true);
            const TopoDS_Face section = BRepBuilderAPI_MakeFace(poly.Wire(), true).Face();
            for (const ChainBend& c : chainBends(s, f, e, zb, zt)) {   // le pli, puis les rabats sur le rabat
                BRepPrimAPI_MakeRevol bend(section, c.axis, c.f.angle * kPi / 180);
                if (!bend.IsDone()) return fail(tr("Échec de la construction d'un pli."));
                tools.Append(BRepBuilderAPI_Transform(bend.Shape(), c.place, true).Shape());
                if (c.f.length > 1e-9) {
                    const TopoDS_Shape end = BRepBuilderAPI_Transform(section, c.rot, true).Shape();
                    BRepPrimAPI_MakePrism wall(end, ov.Transformed(c.rot) * c.f.length);
                    if (!wall.IsDone()) return fail(tr("Échec de la construction d'un rabat."));
                    tools.Append(BRepBuilderAPI_Transform(wall.Shape(), c.place, true).Shape());
                }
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

std::vector<SheetZone> sheetZones(const Drawing& sketch, const SheetMetalSpec& s) {
    std::vector<SheetZone> zones;
    if (!validateSheet(sketch, s).ok) return zones;
    std::vector<SheetEdge> edges;
    sheetEdges(sketch, edges);
    const double t = s.thickness;
    const double zb = s.reverse ? -t : 0, zt = s.reverse ? 0 : t;
    SheetZone plate;
    plate.normal = gp_Dir(0, 0, 1);
    plate.surface = zt;
    relievedPlate(sketch, s, plate.plate);
    zones.push_back(plate);
    for (size_t k = 0; k < s.flanges.size(); ++k) {
        const SheetFlange& f = s.flanges[k];
        SheetEdge e = edges[size_t(findSheetEdge(edges, f))];
        const FlangeSpan sp = flangeSpan(edges, s, int(k));
        e.a = sp.a;
        e.b = sp.b;
        e.length = sp.to - sp.from;
        for (const ChainBend& c : chainBends(s, f, e, zb, zt)) {   // une zone par paroi droite (rabats sur le rabat compris)
            if (c.f.length <= 1e-9) continue;   // pli seul : pas de paroi droite
            const double start = c.flat + c.ba;
            gp_Trsf shift;
            shift.SetTranslation(gp_Vec(e.out.x * start, e.out.y * start, 0));
            const gp_Trsf onPart = c.place * c.rot;   // paroi à plat (repère virtuel, au ras du bord) -> pièce
            SheetZone z;
            z.flange = int(k);
            z.unfold = shift * onPart.Inverted();   // dépliée : paroi ramenée dans le plan de la plaque, à sa place
            z.normal = gp_Dir(0, 0, 1).Transformed(onPart);
            z.surface = gp_Pnt(e.a.x, e.a.y, zt).Transformed(onPart).XYZ().Dot(z.normal.XYZ());
            z.a = e.a;
            z.e = {(e.b.x - e.a.x) / e.length, (e.b.y - e.a.y) / e.length};
            z.o = e.out;
            z.length = e.length;
            z.from = start;
            z.to = start + c.f.length;
            zones.push_back(z);
        }
    }
    return zones;
}

bool inZone(const Drawing& sketch, const SheetZone& z, Vec2 p) {
    constexpr double eps = 1e-6;
    if (z.flange >= 0) {
        const double s = (p.x - z.a.x) * z.e.x + (p.y - z.a.y) * z.e.y, u = (p.x - z.a.x) * z.o.x + (p.y - z.a.y) * z.o.y;
        return s > -eps && s < z.length + eps && u > z.from - eps && u < z.to + eps;
    }
    TopoDS_Face face = z.plate;
    if (face.IsNull()) {
        ProfileResult profile;
        if (!buildProfile(plateDrawing(sketch), profile).ok || profile.faces.empty()) return false;
        face = profile.faces.front();
    }
    BRepClass_FaceClassifier cls(face, gp_Pnt(p.x, p.y, 0), 1e-6);
    return cls.State() == TopAbs_IN || cls.State() == TopAbs_ON;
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

// Face plane du développé tournée vers +Z (faces de même sens : fusionnables en une seule).
TopoDS_Face upward(TopoDS_Face f) {
    BRepAdaptor_Surface surf(f);
    gp_Dir d = surf.Plane().Axis().Direction();
    if (f.Orientation() == TopAbs_REVERSED) d.Reverse();
    if (d.Z() < 0) f.Reverse();
    return f;
}

TopoDS_Face polygonFace(const std::vector<Vec2>& p) {
    BRepBuilderAPI_MakePolygon poly;
    for (const Vec2& v : p) poly.Add(gp_Pnt(v.x, v.y, 0));
    poly.Close();
    return upward(BRepBuilderAPI_MakeFace(poly.Wire(), true).Face());
}
}

IoResult flatPattern(const Drawing& sketch, const SheetMetalSpec& s, FlatPattern& out, bool decimalComma, const Drawing* cuts) {
    out = FlatPattern{};
    if (IoResult r = validateSheet(sketch, s); !r.ok) return r;
    std::vector<SheetEdge> edges;
    sheetEdges(sketch, edges);
    TopoDS_Face plateFace;
    if (IoResult r = relievedPlate(sketch, s, plateFace); !r.ok) return r;
    std::vector<std::vector<Vec2>> rects;
    for (size_t k = 0; k < s.flanges.size(); ++k) {
        const SheetFlange& f = s.flanges[k];
        SheetEdge e = edges[size_t(findSheetEdge(edges, f))];
        const FlangeSpan sp = flangeSpan(edges, s, int(k));
        e.a = sp.a;
        e.b = sp.b;
        e.length = sp.to - sp.from;
        const double t0 = s.thickness;
        const std::vector<ChainBend> chain = chainBends(s, f, e, s.reverse ? -t0 : 0, s.reverse ? 0 : t0);
        double total = 0;
        for (const ChainBend& c : chain) total += c.ba + c.f.length;
        const Vec2 o = e.out;
        const Vec2 a2{e.a.x + o.x * total, e.a.y + o.y * total}, b2{e.b.x + o.x * total, e.b.y + o.y * total};
        rects.push_back({e.a, e.b, b2, a2});
        for (const ChainBend& c : chain) {   // une ligne de pliage par pli (rabats sur le rabat compris)
        const double radius = c.radius, ba = c.ba, at = c.flat;
        // Ligne de pliage au milieu de la zone pliée, et son texte (le long de la ligne, côté rabat).
        const Vec2 ma{e.a.x + o.x * (at + ba / 2), e.a.y + o.y * (at + ba / 2)}, mb{e.b.x + o.x * (at + ba / 2), e.b.y + o.y * (at + ba / 2)};
        out.drawing.entities.push_back(lineOf(ma, mb, kBendLayer));
        DxfText txt;
        txt.layer = kBendLayer;
        txt.height = std::clamp(e.length / 20, 1.8, 3.5);
        double rot = std::atan2(e.b.y - e.a.y, e.b.x - e.a.x) * 180 / kPi;
        if (rot > 90.0001) rot -= 180;
        if (rot <= -90.0001) rot += 180;
        txt.rotation = rot;
        txt.halign = 1;
        // Texte du côté du rabat : décalé de sa hauteur quand son « haut » regarde vers la plaque.
        const Vec2 up{std::cos((rot + 90) * kPi / 180), std::sin((rot + 90) * kPi / 180)};
        const double off = at + ba / 2 + 0.8 + (up.x * o.x + up.y * o.y > 0 ? 0 : txt.height);
        txt.x = (e.a.x + e.b.x) / 2 + o.x * off;
        txt.y = (e.a.y + e.b.y) / 2 + o.y * off;
        txt.text = (c.f.down ? tr("BAS") : tr("HAUT")) + " " + num(c.f.angle, decimalComma) + "\xC2\xB0 R" + num(radius, decimalComma);
        out.texts.push_back(txt);
        ++out.bends;
        }
    }
    for (size_t i = 0; i < rects.size(); ++i)
        for (size_t j = i + 1; j < rects.size(); ++j)
            if (convexOverlap(rects[i], rects[j])) out.overlap = true;
    // Contour à plat : plaque (trous de l'esquisse compris) unie aux rabats dépliés, moins les découpes.
    try {
        TopoDS_Shape flat = upward(plateFace);
        if (!rects.empty()) {
            TopTools_ListOfShape args, tools;
            args.Append(flat);
            for (const auto& q : rects) tools.Append(polygonFace(q));
            BRepAlgoAPI_Fuse fuse;
            fuse.SetArguments(args);
            fuse.SetTools(tools);
            fuse.Build();
            if (!fuse.IsDone()) return fail(tr("Échec du calcul du développé."));
            flat = fuse.Shape();
        }
        if (cuts && !cuts->entities.empty()) {
            ProfileResult cp;
            if (IoResult r = buildProfile(*cuts, cp); !r.ok) return fail(trf("Découpes du développé : %1", {r.message}));
            TopTools_ListOfShape args, tools;
            args.Append(flat);
            for (const TopoDS_Face& f : cp.faces) tools.Append(f);
            BRepAlgoAPI_Cut cut;
            cut.SetArguments(args);
            cut.SetTools(tools);
            cut.Build();
            if (!cut.IsDone()) return fail(tr("Échec du calcul du développé."));
            flat = cut.Shape();
        }
        // Faces coplanaires du résultat rassemblées dans une coque pour être fusionnées en une seule face par morceau.
        {
            BRep_Builder builder;
            TopoDS_Shell shell;
            builder.MakeShell(shell);
            for (TopExp_Explorer ex(flat, TopAbs_FACE); ex.More(); ex.Next()) builder.Add(shell, upward(TopoDS::Face(ex.Current())));
            ShapeUpgrade_UnifySameDomain unify(shell, true, true, false);
            unify.Build();
            flat = unify.Shape();
        }
        int faces = 0;
        for (TopExp_Explorer ex(flat, TopAbs_FACE); ex.More(); ex.Next()) ++faces;
        if (faces == 0) return fail(tr("Échec du calcul du développé."));
        out.pieces = faces;
        std::vector<Entity2D> outline;
        TopTools_IndexedMapOfShape edgesMap;   // une arête commune à deux faces une seule fois
        TopExp::MapShapes(flat, TopAbs_EDGE, edgesMap);
        for (int i = 1; i <= edgesMap.Extent(); ++i) {
            Entity2D e;
            if (!edgeToEntity(TopoDS::Edge(edgesMap(i)), gp_Trsf(), "0", e)) continue;
            outline.push_back(e);
        }
        out.drawing.entities.insert(out.drawing.entities.begin(), outline.begin(), outline.end());
    } catch (const Standard_Failure&) {
        return fail(tr("Échec du calcul du développé."));
    }
    out.bounds = boundsOf(out.drawing);
    return ok();
}

} // namespace cao::geom
