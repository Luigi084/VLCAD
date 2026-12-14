#include "Projection.h"
#include "geom/Text.h"
#include "CurveFit.h"
#include "EdgeConvert.h"
#include "Parallel.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include <BRepBndLib.hxx>
#include <BRep_Builder.hxx>
#include <Bnd_Box.hxx>
#include <BRep_Tool.hxx>
#include <TopoDS_Compound.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <HLRAlgo_Projector.hxx>
#include <HLRBRep_PolyAlgo.hxx>
#include <HLRBRep_PolyHLRToShape.hxx>
#include <HLRBRep_Algo.hxx>
#include <HLRBRep_HLRToShape.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Ax2.hxx>

namespace cao::geom {

namespace {

IoResult fail(const std::string& m) { return {false, m}; }

// Repère de vue : direction vers l'observateur (N) et axe x de la vue (Vx). y = N ^ Vx.
gp_Ax2 viewAxes(ProjView v) {
    const gp_Pnt o(0, 0, 0);
    switch (v) {
    case ProjView::Top:    return gp_Ax2(o, gp::DZ(), gp::DX());
    case ProjView::Bottom: return gp_Ax2(o, -gp::DZ(), gp::DX());
    case ProjView::Front:  return gp_Ax2(o, -gp::DY(), gp::DX());
    case ProjView::Back:   return gp_Ax2(o, gp::DY(), -gp::DX());
    case ProjView::Left:   return gp_Ax2(o, -gp::DX(), -gp::DY());
    case ProjView::Right:  return gp_Ax2(o, gp::DX(), gp::DY());
    }
    return gp_Ax2(o, gp::DZ(), gp::DX());
}

// Vrai si la forme a au moins une face avec une surface exacte (un maillage STL n'en a pas).
bool hasExactGeometry(const TopoDS_Shape& s) {
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) {
        TopLoc_Location loc;
        if (!BRep_Tool::Surface(TopoDS::Face(ex.Current()), loc).IsNull()) return true;
    }
    for (TopExp_Explorer ex(s, TopAbs_EDGE); ex.More(); ex.Next()) return true;
    return false;
}

int addEdges(const TopoDS_Shape& compound, const std::string& layer, Drawing& out) {
    if (compound.IsNull()) return 0;
    int n = 0;
    const gp_Trsf identity;   // les arêtes produites par HLR sont déjà dans le plan de la vue (z = 0)
    for (TopExp_Explorer ex(compound, TopAbs_EDGE); ex.More(); ex.Next()) {
        Entity2D e;
        if (edgeToEntity(TopoDS::Edge(ex.Current()), identity, layer, e)) {
            out.entities.push_back(std::move(e));
            ++n;
        }
    }
    return n;
}

double autoGap(const std::vector<Drawing>& ds) {
    double m = 0;
    for (const auto& d : ds) {
        const Bounds2D b = boundsOf(d);
        if (b.valid) m = std::max({m, b.xmax - b.xmin, b.ymax - b.ymin});
    }
    return std::max(10.0, std::round(m * 0.15));
}

void append(Drawing& dst, const Drawing& src) {
    dst.entities.insert(dst.entities.end(), src.entities.begin(), src.entities.end());
}

} // namespace

Frame3 viewFrame(ProjView v) {
    const gp_Ax2 a = viewAxes(v);
    const gp_Dir n = a.Direction(), x = a.XDirection();
    return Frame3{0, 0, 0, n.X(), n.Y(), n.Z(), x.X(), x.Y(), x.Z()};
}

const char* viewName(ProjView v) {
    switch (v) {
    case ProjView::Top: return GT_NOOP("vue de dessus");
    case ProjView::Bottom: return GT_NOOP("vue de dessous");
    case ProjView::Front: return GT_NOOP("vue de face");
    case ProjView::Back: return GT_NOOP("vue arrière");
    case ProjView::Left: return GT_NOOP("vue de gauche");
    case ProjView::Right: return GT_NOOP("vue de droite");
    }
    return "";
}

std::string dxfLayerName(const std::string& name) {
    std::string r;
    for (size_t i = 0; i < name.size() && r.size() < 31; ++i) {
        const unsigned char c = static_cast<unsigned char>(name[i]);
        if (std::isalnum(c) && c < 128) r += static_cast<char>(std::toupper(c));
        else if (c == '-' || c == '_') r += static_cast<char>(c);
        else if (c >= 0xC0 && c < 0xE0 && i + 1 < name.size()) {   // lettre accentuée UTF-8 sur 2 octets
            const unsigned code = ((c & 0x1Fu) << 6) | (static_cast<unsigned char>(name[i + 1]) & 0x3Fu);
            ++i;
            const char* map = nullptr;
            if (code >= 0xC0 && code <= 0xC5) map = "A"; else if (code >= 0xE0 && code <= 0xE5) map = "A";
            else if (code == 0xC7 || code == 0xE7) map = "C";
            else if ((code >= 0xC8 && code <= 0xCB) || (code >= 0xE8 && code <= 0xEB)) map = "E";
            else if ((code >= 0xCC && code <= 0xCF) || (code >= 0xEC && code <= 0xEF)) map = "I";
            else if ((code >= 0xD2 && code <= 0xD6) || (code >= 0xF2 && code <= 0xF6)) map = "O";
            else if ((code >= 0xD9 && code <= 0xDC) || (code >= 0xF9 && code <= 0xFC)) map = "U";
            else if (code == 0xD8 || code == 0xF8) map = "D";   // Ø -> D (diamètre)
            r += map ? map : "_";
        } else if (r.empty() || r.back() != '_') r += '_';
    }
    while (!r.empty() && r.back() == '_') r.pop_back();
    return r.empty() ? std::string("PIECE") : r;
}

namespace {

// Rectangle occupé par une pièce dans le plan d'une vue (à partir de sa boîte englobante 3D).
struct Rect2 {
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool overlaps(const Rect2& o, double eps) const {
        return x0 <= o.x1 + eps && o.x0 <= x1 + eps && y0 <= o.y1 + eps && o.y0 <= y1 + eps;
    }
};

Rect2 projectedRect(const TopoDS_Shape& s, const gp_Ax2& ax) {
    Bnd_Box b;
    BRepBndLib::Add(s, b);
    Rect2 r;
    if (b.IsVoid()) return r;
    double a[6];
    b.Get(a[0], a[1], a[2], a[3], a[4], a[5]);
    const gp_Dir X = ax.XDirection(), Y = ax.YDirection();
    bool first = true;
    for (int i = 0; i < 8; ++i) {
        const gp_XYZ p(a[(i & 1) ? 3 : 0], a[(i & 2) ? 4 : 1], a[(i & 4) ? 5 : 2]);
        const double x = p.Dot(X.XYZ()), y = p.Dot(Y.XYZ());
        if (first) { r = {x, y, x, y}; first = false; }
        r.x0 = std::min(r.x0, x); r.x1 = std::max(r.x1, x);
        r.y0 = std::min(r.y0, y); r.y1 = std::max(r.y1, y);
    }
    return r;
}

std::string occtMessage(const Standard_Failure& e) {
    return e.GetMessageString() ? std::string(e.GetMessageString()) : tr("inconnue");
}

// Arêtes de la pièce « self » (indice 1 de l'algorithme), masquée par elle-même et par ses voisines.
IoResult projectOne(const TopoDS_Shape& self, const std::vector<const TopoDS_Shape*>& occluders, ProjView view,
                    const ProjOptions& opt, const std::string& visibleLayer, Drawing& out, int& vis, int& hid) {
    out.entities.clear();
    vis = hid = 0;
    try {
        Handle(HLRBRep_Algo) algo = new HLRBRep_Algo();
        algo->Add(self);
        for (const TopoDS_Shape* o : occluders) algo->Add(*o);
        algo->Projector(HLRAlgo_Projector(viewAxes(view)));
        algo->Update();
        algo->Hide(1);   // la pièce par elle-même
        for (int k = 2; k <= static_cast<int>(occluders.size()) + 1; ++k) algo->Hide(1, k);   // puis par chaque voisine
        HLRBRep_HLRToShape h(algo);
        vis += addEdges(h.VCompound(self), visibleLayer, out);
        vis += addEdges(h.OutLineVCompound(self), visibleLayer, out);
        if (opt.tangentEdges) vis += addEdges(h.Rg1LineVCompound(self), visibleLayer, out);
        if (opt.hiddenLines) {
            hid += addEdges(h.HCompound(self), kHiddenLayer, out);
            hid += addEdges(h.OutLineHCompound(self), kHiddenLayer, out);
            if (opt.tangentEdges) hid += addEdges(h.Rg1LineHCompound(self), kHiddenLayer, out);
        }
        return {true, {}};
    } catch (const Standard_Failure& e) {
        return fail(trf("Erreur OpenCASCADE pendant la projection : %1", {occtMessage(e)}));
    } catch (const std::exception& e) {
        return fail(trf("Erreur pendant la projection : %1", {e.what()}));
    } catch (...) {
        return fail(tr("Erreur inconnue pendant la projection."));
    }
}

// Calcul global d'un groupe de pièces qui se recouvrent : un seul algorithme, pas de travail en double.
IoResult projectGroup(const std::vector<const TopoDS_Shape*>& shapes, const std::vector<std::string>& layers, ProjView view,
                      const ProjOptions& opt, std::vector<Drawing>& out, std::vector<int>& vis, std::vector<int>& hid) {
    const size_t m = shapes.size();
    out.assign(m, Drawing{});
    vis.assign(m, 0);
    hid.assign(m, 0);
    try {
        Handle(HLRBRep_Algo) algo = new HLRBRep_Algo();
        for (const TopoDS_Shape* s : shapes) algo->Add(*s);
        algo->Projector(HLRAlgo_Projector(viewAxes(view)));
        algo->Update();
        algo->Hide();
        HLRBRep_HLRToShape h(algo);
        for (size_t k = 0; k < m; ++k) {
            const TopoDS_Shape& self = *shapes[k];
            vis[k] += addEdges(h.VCompound(self), layers[k], out[k]);
            vis[k] += addEdges(h.OutLineVCompound(self), layers[k], out[k]);
            if (opt.tangentEdges) vis[k] += addEdges(h.Rg1LineVCompound(self), layers[k], out[k]);
            if (opt.hiddenLines) {
                hid[k] += addEdges(h.HCompound(self), kHiddenLayer, out[k]);
                hid[k] += addEdges(h.OutLineHCompound(self), kHiddenLayer, out[k]);
                if (opt.tangentEdges) hid[k] += addEdges(h.Rg1LineHCompound(self), kHiddenLayer, out[k]);
            }
        }
        return {true, {}};
    } catch (const Standard_Failure& e) {
        return fail(trf("Erreur OpenCASCADE pendant la projection : %1", {occtMessage(e)}));
    } catch (const std::exception& e) {
        return fail(trf("Erreur pendant la projection : %1", {e.what()}));
    } catch (...) {
        return fail(tr("Erreur inconnue pendant la projection."));
    }
}

// ---------- Mode rapide : algorithme sur maillage + reconstruction des courbes ----------

double sizeOf(const TopoDS_Shape& s) {
    Bnd_Box b;
    BRepBndLib::Add(s, b);
    if (b.IsVoid()) return 1.0;
    return std::max(1e-3, std::sqrt(b.SquareExtent()));
}

// Flèche de maillage utilisée pour la projection rapide d'une pièce (mm).
double polyDeflection(const TopoDS_Shape& s) { return std::clamp(0.001 * sizeOf(s), 0.005, 0.2); }

// Segments 2D d'un compound d'arêtes produit par l'algorithme sur maillage (arêtes droites, z = 0).
void collectSegments(const TopoDS_Shape& compound, std::vector<std::pair<Vec2, Vec2>>& segs) {
    if (compound.IsNull()) return;
    for (TopExp_Explorer ex(compound, TopAbs_EDGE); ex.More(); ex.Next()) {
        Entity2D e;
        if (!edgeToEntity(TopoDS::Edge(ex.Current()), gp_Trsf(), "", e)) continue;
        if (e.kind == EntityKind::Line) segs.push_back({e.a, e.b});
        else if (e.kind == EntityKind::Polyline)
            for (size_t k = 1; k < e.points.size(); ++k) segs.push_back({e.points[k - 1], e.points[k]});
    }
}

int addFitted(const std::vector<std::pair<Vec2, Vec2>>& segs, double size, double deflection,
              const std::string& layer, Drawing& out) {
    const double tight = std::max(1e-4, 1e-7 * size);
    const double loose = deflection * 1.5 + tight;
    int n = 0;
    for (const PointChain& c : chainSegments(segs, std::max(1e-6, 1e-9 * size))) {
        for (Entity2D& e : fitPolyline(c.points, c.closed, tight, loose, layer)) {
            out.entities.push_back(std::move(e));
            ++n;
        }
    }
    return n;
}

IoResult projectGroupPoly(const std::vector<const TopoDS_Shape*>& shapes, const std::vector<std::string>& layers,
                          ProjView view, const ProjOptions& opt, std::vector<Drawing>& out, std::vector<int>& vis,
                          std::vector<int>& hid) {
    const size_t m = shapes.size();
    out.assign(m, Drawing{});
    vis.assign(m, 0);
    hid.assign(m, 0);
    try {
        Handle(HLRBRep_PolyAlgo) algo = new HLRBRep_PolyAlgo();
        for (const TopoDS_Shape* s : shapes) algo->Load(*s);
        algo->Projector(HLRAlgo_Projector(viewAxes(view)));
        algo->Update();
        HLRBRep_PolyHLRToShape h;
        h.Update(algo);
        for (size_t k = 0; k < m; ++k) {
            const TopoDS_Shape& self = *shapes[k];
            const double size = sizeOf(self), defl = polyDeflection(self);
            std::vector<std::pair<Vec2, Vec2>> v, hd;
            collectSegments(h.VCompound(self), v);
            collectSegments(h.OutLineVCompound(self), v);
            if (opt.tangentEdges) collectSegments(h.Rg1LineVCompound(self), v);
            vis[k] = addFitted(v, size, defl, layers[k], out[k]);
            if (opt.hiddenLines) {
                collectSegments(h.HCompound(self), hd);
                collectSegments(h.OutLineHCompound(self), hd);
                if (opt.tangentEdges) collectSegments(h.Rg1LineHCompound(self), hd);
                hid[k] = addFitted(hd, size, defl, kHiddenLayer, out[k]);
            }
        }
        return {true, {}};
    } catch (const Standard_Failure& e) {
        return fail(trf("Erreur OpenCASCADE pendant la projection : %1", {occtMessage(e)}));
    } catch (const std::exception& e) {
        return fail(trf("Erreur pendant la projection : %1", {e.what()}));
    } catch (...) {
        return fail(tr("Erreur inconnue pendant la projection."));
    }
}

// Groupes de pièces dont les emprises à l'écran se touchent (de proche en proche).
std::vector<std::vector<int>> overlapGroups(const std::vector<std::vector<int>>& nb) {
    const int n = static_cast<int>(nb.size());
    std::vector<int> comp(n, -1);
    std::vector<std::vector<int>> groups;
    for (int i = 0; i < n; ++i) {
        if (comp[i] >= 0) continue;
        groups.emplace_back();
        std::vector<int> stack{i};
        comp[i] = static_cast<int>(groups.size()) - 1;
        while (!stack.empty()) {
            const int a = stack.back();
            stack.pop_back();
            groups.back().push_back(a);
            for (int b : nb[a])
                if (comp[b] < 0) { comp[b] = comp[i]; stack.push_back(b); }
        }
        std::sort(groups.back().begin(), groups.back().end());
    }
    return groups;
}

} // namespace

IoResult projectView(const TopoDS_Shape& shape, ProjView view, const ProjOptions& opt, Drawing& out,
                     const std::string& visibleLayer, ProjReport* report) {
    out.entities.clear();
    if (shape.IsNull()) return fail(tr("Aucune géométrie à projeter."));
    if (!hasExactGeometry(shape))
        return fail(tr("Cette pièce est un maillage (STL) : elle n'a pas d'arêtes exactes à projeter."));
    int vis = 0, hid = 0;
    IoResult r;
    if (opt.exact) {
        r = projectOne(shape, {}, view, opt, visibleLayer, out, vis, hid);
    } else {
        const TopoDS_Shape copy = BRepBuilderAPI_Copy(shape, true, false).Shape();   // maillage sur une copie
        BRepMesh_IncrementalMesh(copy, polyDeflection(copy), false, 0.25, false);
        std::vector<Drawing> ds;
        std::vector<int> vs, hs;
        r = projectGroupPoly({&copy}, {visibleLayer}, view, opt, ds, vs, hs);
        if (r.ok) { out = std::move(ds[0]); vis = vs[0]; hid = hs[0]; }
    }
    if (!r.ok) return r;
    if (report) { report->visible += vis; report->hidden += hid; }
    if (out.entities.empty()) return fail(tr("La projection n'a produit aucune arête."));
    return {true, {}};
}

IoResult projectParts(const std::vector<NamedShape>& parts, ProjView view, ProjLayout layout,
                      const ProjOptions& opt, Drawing& out, ProjReport* report, const ProjControl* ctl) {
    out.entities.clear();
    std::vector<NamedShape> usable;
    std::vector<int> usableIndex;   // indice dans « parts »
    for (size_t k = 0; k < parts.size(); ++k) {
        const auto& p = parts[k];
        if (p.shape.IsNull()) continue;
        if (!hasExactGeometry(p.shape)) {
            if (report) report->skipped.push_back(p.name);
            continue;
        }
        usable.push_back(p);
        usableIndex.push_back(static_cast<int>(k));
    }
    if (usable.empty()) return fail(tr("Aucune pièce projetable (les maillages STL n'ont pas d'arêtes exactes)."));
    const int n = static_cast<int>(usable.size());
    if (!opt.exact) {
        // Mode rapide : maillage de COPIES (des pièces placées plusieurs fois partagent leur géométrie ;
        // deux threads ne doivent jamais mailler la même), une pièce par cœur.
        parallelFor(n, [&](int i) {
            try {
                usable[static_cast<size_t>(i)].shape = BRepBuilderAPI_Copy(usable[static_cast<size_t>(i)].shape, true, false).Shape();
                const TopoDS_Shape& s = usable[static_cast<size_t>(i)].shape;
                BRepMesh_IncrementalMesh(s, polyDeflection(s), false, 0.25, false);
            } catch (...) {
            }
        }, ctl ? ctl->threads : 0, ctl ? ctl->cancel : nullptr);
        if (ctl && ctl->cancel && ctl->cancel->load()) return fail(tr("Projection annulée."));
    }

    std::vector<ProjView> views;
    if (layout == ProjLayout::ThreeViews) views = {ProjView::Front, ProjView::Top, ProjView::Left};
    else if (layout == ProjLayout::SixViews)
        views = {ProjView::Front, ProjView::Top, ProjView::Left, ProjView::Bottom, ProjView::Right, ProjView::Back};
    else views = {view};
    const bool mutualHiding = layout != ProjLayout::SideBySide;   // côte à côte : chaque pièce seule

    // Voisines de chaque pièce dans chaque vue : seules les pièces qui se recouvrent à l'écran se masquent.
    std::vector<std::vector<std::vector<int>>> neighbours(views.size(), std::vector<std::vector<int>>(n));
    if (mutualHiding) {
        for (size_t v = 0; v < views.size(); ++v) {
            const gp_Ax2 ax = viewAxes(views[v]);
            std::vector<Rect2> rects(n);
            for (int i = 0; i < n; ++i) rects[i] = projectedRect(usable[i].shape, ax);
            for (int i = 0; i < n; ++i)
                for (int j = 0; j < n; ++j)
                    if (i != j && rects[i].overlaps(rects[j], 1e-3)) neighbours[v][i].push_back(j);
        }
    }

    // Découpage du travail. Pour chaque vue, les groupes de pièces qui ne se recouvrent pas sont indépendants.
    // Un groupe est calculé d'un bloc (pas de travail en double), sauf s'il est assez gros et qu'il y a assez de
    // cœurs pour qu'un calcul pièce par pièce (chaque pièce masquée par ses seules voisines) soit plus rapide.
    // Modèle mesuré : préparer une pièce dans le calcul pièce par pièce coûte ~0,35 fois sa préparation globale.
    int threads = ctl && ctl->threads > 0 ? ctl->threads : static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
    struct Task { size_t view; std::vector<int> group; int self = -1; double cost = 0; };   // self >= 0 : pièce seule
    std::vector<Task> tasks;
    for (size_t v = 0; v < views.size(); ++v) {
        for (const auto& g : overlapGroups(neighbours[v])) {
            double splitWork = 0;
            for (int i : g) splitWork += 1.0 + static_cast<double>(neighbours[v][i].size());
            // Le mode rapide calcule toujours un groupe d'un bloc (rapide, et sans découpage possible).
            const bool split = opt.exact && g.size() > 1 && 0.35 * splitWork / threads < static_cast<double>(g.size());
            if (split) {
                for (int i : g) tasks.push_back({v, {}, i, 1.0 + static_cast<double>(neighbours[v][i].size())});
            } else {
                tasks.push_back({v, g, -1, static_cast<double>(g.size())});
            }
        }
    }
    // Les tâches les plus lourdes d'abord : meilleure répartition entre les cœurs.
    std::stable_sort(tasks.begin(), tasks.end(), [](const Task& a, const Task& b) { return a.cost > b.cost; });

    const int total = static_cast<int>(views.size()) * n;   // progression comptée en pièces projetées
    std::vector<Drawing> results(static_cast<size_t>(total));
    std::vector<int> visCount(static_cast<size_t>(total), 0), hidCount(static_cast<size_t>(total), 0);
    std::vector<IoResult> status(tasks.size(), IoResult{true, {}});
    std::atomic_int done{0};
    auto layerOf = [&](int i) {
        return layout == ProjLayout::SideBySide ? dxfLayerName(usable[i].name) : std::string(kVisibleLayer);
    };
    if (ctl && ctl->progress) ctl->progress(0, total);
    parallelFor(static_cast<int>(tasks.size()), [&](int t) {
        const Task& task = tasks[static_cast<size_t>(t)];
        const size_t v = task.view;
        int count = 1;
        if (task.self >= 0) {
            const int i = task.self;
            std::vector<const TopoDS_Shape*> occ;
            for (int j : neighbours[v][i]) occ.push_back(&usable[j].shape);
            const size_t slot = v * n + i;
            status[t] = projectOne(usable[i].shape, occ, views[v], opt, layerOf(i), results[slot], visCount[slot], hidCount[slot]);
            if (!status[t].ok) status[t].message = "« " + usable[i].name + " » : " + status[t].message;
        } else {
            std::vector<const TopoDS_Shape*> shapes;
            std::vector<std::string> layers;
            for (int i : task.group) { shapes.push_back(&usable[i].shape); layers.push_back(layerOf(i)); }
            std::vector<Drawing> ds;
            std::vector<int> vs, hs;
            status[t] = opt.exact ? projectGroup(shapes, layers, views[v], opt, ds, vs, hs)
                                  : projectGroupPoly(shapes, layers, views[v], opt, ds, vs, hs);
            for (size_t k = 0; k < task.group.size() && status[t].ok; ++k) {
                const size_t slot = v * n + task.group[k];
                results[slot] = std::move(ds[k]);
                visCount[slot] = vs[k];
                hidCount[slot] = hs[k];
            }
            count = static_cast<int>(task.group.size());
        }
        const int d = done += count;
        if (ctl && ctl->progress) ctl->progress(d, total);
    }, threads, ctl ? ctl->cancel : nullptr);

    if (ctl && ctl->cancel && ctl->cancel->load()) return fail(tr("Projection annulée."));
    for (const IoResult& st : status)
        if (!st.ok) return st;
    if (report)
        for (int t = 0; t < total; ++t) { report->visible += visCount[t]; report->hidden += hidCount[t]; }

    auto merged = [&](size_t v) {
        Drawing d;
        for (int i = 0; i < n; ++i) append(d, results[v * n + i]);
        return d;
    };

    // Place des vues sur le plan (cotation).
    auto place = [&](ProjView v, int part, double dx, double dy, const Drawing& d) {
        if (!report) return;
        const Bounds2D b = boundsOf(d);
        if (!b.valid) return;
        report->placements.push_back({v, part, dx, dy, b.xmin, b.ymin, b.xmax, b.ymax});
    };

    if (layout == ProjLayout::Together) {
        out = merged(0);
        if (out.entities.empty()) return fail(tr("La projection n'a produit aucune arête."));
        place(views[0], -1, 0, 0, out);
        return {true, {}};
    }

    if (layout == ProjLayout::SixViews) {
        Drawing front = merged(0), top = merged(1), left = merged(2), bottom = merged(3), right = merged(4), back = merged(5);
        const double gap = opt.gap > 0 ? opt.gap : autoGap({front, top, left, bottom, right, back});
        const Bounds2D bf = boundsOf(front), bt = boundsOf(top), bl = boundsOf(left);
        const Bounds2D bb = boundsOf(bottom), br = boundsOf(right), bk = boundsOf(back);
        // Méthode européenne (1er dièdre). Les vues restent alignées sur la vue de face.
        const double tTop = (bf.ymin - gap) - bt.ymax, tBottom = (bf.ymax + gap) - bb.ymin;
        const double tLeft = (bf.xmax + gap) - bl.xmin, tRight = (bf.xmin - gap) - br.xmax;
        translate(top, 0, tTop);        // vue de dessus : sous la face
        translate(bottom, 0, tBottom);  // vue de dessous : au-dessus
        translate(left, tLeft, 0);      // vue de gauche : à droite
        translate(right, tRight, 0);    // vue de droite : à gauche
        const Bounds2D bl2 = boundsOf(left);
        const double tBack = (bl2.xmax + gap) - bk.xmin;
        translate(back, tBack, 0);      // vue arrière : à droite de la vue de gauche
        for (Drawing* d : {&front, &top, &bottom, &left, &right, &back}) append(out, *d);
        const Bounds2D ball = boundsOf(out);
        const double gx = ball.valid ? -ball.xmin : 0, gy = ball.valid ? -ball.ymin : 0;
        if (ball.valid) translate(out, gx, gy);
        const std::pair<double, double> shift[6] = {{0, 0}, {0, tTop}, {tLeft, 0}, {0, tBottom}, {tRight, 0}, {tBack, 0}};
        Drawing* ds[6] = {&front, &top, &left, &bottom, &right, &back};
        for (int k = 0; k < 6; ++k) {
            translate(*ds[k], gx, gy);
            place(views[static_cast<size_t>(k)], -1, shift[k].first + gx, shift[k].second + gy, *ds[k]);
        }
        return {true, {}};
    }

    if (layout == ProjLayout::ThreeViews) {
        Drawing front = merged(0), top = merged(1), left = merged(2);
        const double gap = opt.gap > 0 ? opt.gap : autoGap({front, top, left});
        const Bounds2D bf = boundsOf(front), bt = boundsOf(top), bl = boundsOf(left);
        // Méthode européenne : vue de dessus SOUS la vue de face, vue de gauche À DROITE.
        // Les vues restent alignées (même X pour face / dessus, même Z pour face / gauche).
        const double tTop = (bf.ymin - gap) - bt.ymax, tLeft = (bf.xmax + gap) - bl.xmin;
        translate(top, 0, tTop);
        translate(left, tLeft, 0);
        append(out, front);
        append(out, top);
        append(out, left);
        const Bounds2D ball = boundsOf(out);
        const double gx = ball.valid ? -ball.xmin : 0, gy = ball.valid ? -ball.ymin : 0;
        if (ball.valid) translate(out, gx, gy);
        translate(front, gx, gy);
        translate(top, gx, gy);
        translate(left, gx, gy);
        place(ProjView::Front, -1, gx, gy, front);
        place(ProjView::Top, -1, gx, tTop + gy, top);
        place(ProjView::Left, -1, tLeft + gx, gy, left);
        return {true, {}};
    }

    // Côte à côte : une vue par pièce, calée en bas, un calque par pièce.
    const double gap = opt.gap > 0 ? opt.gap : autoGap(results);
    double cursor = 0;
    for (size_t i = 0; i < results.size(); ++i) {
        Drawing& d = results[i];
        const Bounds2D bd = boundsOf(d);
        if (!bd.valid) continue;
        const double dx = cursor - bd.xmin, dy = -bd.ymin;
        translate(d, dx, dy);
        cursor += (bd.xmax - bd.xmin) + gap;
        append(out, d);
        place(views[0], usableIndex[i], dx, dy, d);
    }
    return {true, {}};
}

} // namespace cao::geom
