#include "MeshFacet.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <map>
#include <unordered_map>

#include <BRepBndLib.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <Geom_Line.hxx>
#include <Geom_Plane.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Solid.hxx>
#include <TopoDS_TShape.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Dir.hxx>
#include <gp_Vec.hxx>

#include "MeshIO.h"
#include "Parallel.h"
#include "meshoptimizer/meshoptimizer.h"

namespace cao::geom {
namespace {

constexpr double kTol = 1e-7;

using Triangle = std::array<unsigned, 3>;
using EdgeKey = std::pair<unsigned, unsigned>;

struct Welded {   // sommets confondus réunis
    std::vector<gp_Pnt> nodes;
    std::vector<unsigned> index;   // 3 par triangle
};

Welded weld(const TopoDS_Shape& shape) {
    Welded w;
    std::map<std::array<float, 3>, unsigned> known;
    for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face face = TopoDS::Face(ex.Current());
        if (!isMeshFace(face)) continue;
        TopLoc_Location loc;
        const auto t = BRep_Tool::Triangulation(face, loc);
        const gp_Trsf move = loc.Transformation();
        const bool reversed = (face.Orientation() == TopAbs_REVERSED) != move.IsNegative();
        std::vector<unsigned> of(size_t(t->NbNodes()) + 1);
        for (int i = 1; i <= t->NbNodes(); ++i) {
            const gp_Pnt p = t->Node(i).Transformed(move);
            const auto [it, fresh] = known.try_emplace({float(p.X()) + 0.f, float(p.Y()) + 0.f, float(p.Z()) + 0.f}, unsigned(w.nodes.size()));
            if (fresh) w.nodes.push_back(p);
            of[size_t(i)] = it->second;
        }
        for (int i = 1; i <= t->NbTriangles(); ++i) {
            int a = 0, b = 0, c = 0;
            t->Triangle(i).Get(a, b, c);
            if (reversed) std::swap(b, c);
            const Triangle k{of[size_t(a)], of[size_t(b)], of[size_t(c)]};
            if (k[0] != k[1] && k[1] != k[2] && k[2] != k[0]) w.index.insert(w.index.end(), k.begin(), k.end());
        }
    }
    return w;
}

// Volume fermé : chaque arête sert à deux triangles exactement, une fois dans chaque sens.
bool closed(const std::vector<unsigned>& index) {
    std::vector<EdgeKey> edges;
    edges.reserve(index.size());
    for (size_t i = 0; i + 2 < index.size(); i += 3)
        for (size_t j = 0; j < 3; ++j) edges.emplace_back(index[i + j], index[i + (j + 1) % 3]);
    std::sort(edges.begin(), edges.end());
    if (std::adjacent_find(edges.begin(), edges.end()) != edges.end()) return false;
    return std::all_of(edges.begin(), edges.end(), [&](const EdgeKey& e) { return std::binary_search(edges.begin(), edges.end(), EdgeKey(e.second, e.first)); });
}

std::vector<unsigned> reduced(const Welded& w, double tolerance) {
    if (!(tolerance > 0) || w.index.empty()) return w.index;
    std::vector<float> xyz;   // autour du premier sommet : float suffit même loin de l'origine
    xyz.reserve(w.nodes.size() * 3);
    for (const gp_Pnt& p : w.nodes)
        for (int c = 1; c <= 3; ++c) xyz.push_back(float(p.Coord(c) - w.nodes.front().Coord(c)));
    const bool solid = closed(w.index);
    std::vector<unsigned> out;
    for (int attempt = 0; attempt < 8; ++attempt, tolerance *= 0.7) {
        out.resize(w.index.size());
        out.resize(meshopt_simplify(out.data(), w.index.data(), w.index.size(), xyz.data(), w.nodes.size(), 3 * sizeof(float), 0,
                                    float(tolerance), meshopt_SimplifyErrorAbsolute | meshopt_SimplifyLockBorder, nullptr));
        // Plus petit que la tolérance, ou surface pincée : un volume fermé doit le rester, on réduit moins.
        if (!out.empty() && (!solid || closed(out))) return out;
    }
    return w.index;
}

struct Piece {   // morceau d'un seul tenant
    TopoDS_Shell shell;
    double volume = 0;
    bool closed = true;
};

TopoDS_Shape facet(const Welded& w, const std::vector<unsigned>& index) {
    BRep_Builder b;
    std::vector<Triangle> tris;
    std::vector<gp_Dir> normals;
    for (size_t i = 0; i + 2 < index.size(); i += 3) {
        const Triangle k{index[i], index[i + 1], index[i + 2]};
        const gp_Vec u(w.nodes[k[0]], w.nodes[k[1]]), v(w.nodes[k[0]], w.nodes[k[2]]), n = u.Crossed(v);
        const double longest = std::max({u.Magnitude(), v.Magnitude(), w.nodes[k[1]].Distance(w.nodes[k[2]])});
        if (n.Magnitude() <= longest * 10 * kTol) continue;   // aiguille sans surface
        tris.push_back(k);
        normals.emplace_back(n);
    }
    std::map<EdgeKey, std::vector<size_t>> around;   // triangles de chaque arête
    const auto keyOf = [&](size_t t, size_t j) { return EdgeKey(std::minmax(tris[t][j], tris[t][(j + 1) % 3])); };
    for (size_t t = 0; t < tris.size(); ++t)
        for (size_t j = 0; j < 3; ++j) around[keyOf(t, j)].push_back(t);

    std::vector<Piece> pieces;
    std::vector<char> seen(tris.size(), 0);
    for (size_t first = 0; first < tris.size(); ++first) {
        if (seen[first]) continue;
        // Voisins par une arête commune à deux triangles exactement et parcourue en sens contraires.
        std::vector<size_t> group{first};
        seen[first] = 1;
        Piece piece;
        for (size_t h = 0; h < group.size(); ++h)
            for (size_t j = 0; j < 3; ++j) {
                const auto& two = around[keyOf(group[h], j)];
                size_t other = tris.size();
                if (two.size() == 2) {
                    const size_t o = two[0] == group[h] ? two[1] : two[0];
                    for (size_t k = 0; k < 3; ++k)
                        if (tris[o][k] == tris[group[h]][(j + 1) % 3] && tris[o][(k + 1) % 3] == tris[group[h]][j]) other = o;
                }
                if (other == tris.size()) piece.closed = false;
                else if (!seen[other]) { seen[other] = 1; group.push_back(other); }
            }
        b.MakeShell(piece.shell);
        std::unordered_map<unsigned, TopoDS_Vertex> vertices;
        std::map<EdgeKey, TopoDS_Edge> edges;
        const auto vertex = [&](unsigned i) -> const TopoDS_Vertex& {
            TopoDS_Vertex& v = vertices[i];
            if (v.IsNull()) b.MakeVertex(v, w.nodes[i], kTol);
            return v;
        };
        const gp_XYZ origin = w.nodes[tris[first][0]].XYZ();
        for (const size_t t : group) {
            const Triangle& k = tris[t];
            piece.volume += (w.nodes[k[0]].XYZ() - origin).Dot((w.nodes[k[1]].XYZ() - origin).Crossed(w.nodes[k[2]].XYZ() - origin));
            TopoDS_Face face;
            b.MakeFace(face, new Geom_Plane(w.nodes[k[0]], normals[t]), kTol);
            TopoDS_Wire wire;
            b.MakeWire(wire);
            for (size_t j = 0; j < 3; ++j) {
                const unsigned from = k[j], to = k[(j + 1) % 3];
                const EdgeKey key = keyOf(t, j);
                const auto& two = around[key];
                const auto build = [&](TopoDS_Edge& e) {
                    const gp_Vec d(w.nodes[key.first], w.nodes[key.second]);
                    b.MakeEdge(e, new Geom_Line(w.nodes[key.first], gp_Dir(d)), kTol);
                    b.Add(e, vertex(key.first).Oriented(TopAbs_FORWARD));
                    b.Add(e, vertex(key.second).Oriented(TopAbs_REVERSED));
                    b.Range(e, 0, d.Magnitude());
                };
                // Plus de deux triangles sur l'arête : chacun la sienne, une coque n'en accepte que deux.
                TopoDS_Edge own;
                TopoDS_Edge& edge = two.size() > 2 ? own : edges[key];
                if (edge.IsNull()) build(edge);
                b.Add(wire, edge.Oriented(from > to ? TopAbs_REVERSED : TopAbs_FORWARD));
            }
            wire.Closed(true);
            b.Add(face, wire);
            b.Add(piece.shell, face);
        }
        piece.shell.Closed(piece.closed);
        pieces.push_back(std::move(piece));
    }
    if (pieces.empty()) return {};

    std::vector<TopoDS_Shape> out;
    const bool solid = std::all_of(pieces.begin(), pieces.end(), [](const Piece& p) { return p.closed; });
    const size_t inward = size_t(std::count_if(pieces.begin(), pieces.end(), [](const Piece& p) { return p.volume < 0; }));
    if (solid && (inward == 0 || inward == pieces.size())) {
        for (const Piece& p : pieces) {   // tout à l'envers : retourné
            TopoDS_Solid s;
            b.MakeSolid(s);
            b.Add(s, inward ? p.shell.Reversed() : TopoDS_Shape(p.shell));
            out.push_back(s);
        }
    } else if (solid && inward + 1 == pieces.size()) {   // une peau et ses cavités
        TopoDS_Solid s;
        b.MakeSolid(s);
        for (const bool cavity : {false, true})
            for (const Piece& p : pieces) if ((p.volume < 0) == cavity) b.Add(s, p.shell);
        out.push_back(s);
    } else {
        for (const Piece& p : pieces) out.push_back(p.shell);
    }
    if (out.size() == 1) return out.front();
    TopoDS_Compound c;
    b.MakeCompound(c);
    for (const TopoDS_Shape& s : out) b.Add(c, s);
    return c;
}

// Géométries en maillage distinctes, sans placement.
std::map<const void*, TopoDS_Shape> meshShapes(const std::vector<NamedShape>& parts) {
    std::map<const void*, TopoDS_Shape> m;
    for (const NamedShape& p : parts)
        if (!p.shape.IsNull() && !m.count(p.shape.TShape().get()) && containsMesh(p.shape))
            m.emplace(p.shape.TShape().get(), p.shape.Located(TopLoc_Location()).Oriented(TopAbs_FORWARD));
    return m;
}

} // namespace

void facetMeshes(std::vector<NamedShape>& parts, double tolerance) {
    std::vector<std::pair<const void*, TopoDS_Shape>> work;
    for (const auto& [key, shape] : meshShapes(parts)) work.emplace_back(key, shape);
    std::vector<TopoDS_Shape> done(work.size());
    std::atomic_bool failed{false};
    parallelFor(int(work.size()), [&](int i) { try {
        const TopoDS_Shape& source = work[size_t(i)].second;
        const Welded w = weld(source);
        TopoDS_Shape s = facet(w, reduced(w, tolerance));
        // Faces exactes mêlées au maillage : gardées à côté.
        BRep_Builder b;
        TopoDS_Compound c;
        b.MakeCompound(c);
        bool mixed = false;
        for (TopExp_Explorer ex(source, TopAbs_SOLID); ex.More(); ex.Next())
            if (!containsMesh(ex.Current())) { b.Add(c, ex.Current()); mixed = true; }
        for (TopExp_Explorer ex(source, TopAbs_FACE, TopAbs_SOLID); ex.More(); ex.Next())
            if (!isMeshFace(TopoDS::Face(ex.Current()))) { b.Add(c, ex.Current()); mixed = true; }
        if (mixed) {
            if (!s.IsNull()) b.Add(c, s);
            s = c;
        }
        done[size_t(i)] = s;
    } catch (...) { failed = true; } });
    if (failed) throw Standard_Failure("facetMeshes");
    std::map<const void*, TopoDS_Shape> by;
    for (size_t i = 0; i < work.size(); ++i) by.emplace(work[i].first, done[i]);
    std::vector<NamedShape> out;
    for (NamedShape& p : parts) {
        if (!p.shape.IsNull()) {
            const auto it = by.find(p.shape.TShape().get());
            if (it != by.end()) {
                if (it->second.IsNull()) continue;   // aucun triangle exploitable
                p.shape = it->second.Oriented(p.shape.Orientation()).Located(p.shape.Location());
            }
        }
        out.push_back(std::move(p));
    }
    parts = std::move(out);
}

std::vector<size_t> facetCounts(const std::vector<NamedShape>& parts, const std::vector<double>& tolerances) {
    std::vector<TopoDS_Shape> work;
    for (const auto& [key, shape] : meshShapes(parts)) work.push_back(shape);
    std::vector<std::vector<size_t>> each(work.size());
    parallelFor(int(work.size()), [&](int i) {
        const Welded w = weld(work[size_t(i)]);
        for (const double t : tolerances) each[size_t(i)].push_back(reduced(w, t).size() / 3);
    });
    std::vector<size_t> sum(tolerances.size(), 0);
    for (const auto& e : each)
        for (size_t k = 0; k < sum.size(); ++k) sum[k] += e[k];
    return sum;
}

double facetTolerance(const std::vector<NamedShape>& parts) {
    if (facetCounts(parts, {0}).front() <= kFacetLimit) return 0;
    Bnd_Box box;
    for (const NamedShape& p : parts) if (!p.shape.IsNull()) BRepBndLib::Add(p.shape, box);
    if (box.IsVoid()) return 0;
    const double size = box.CornerMin().Distance(box.CornerMax());
    std::vector<double> steps;
    for (double t = size / 4000; t < size / 500; t *= 1.4) steps.push_back(t);
    const std::vector<size_t> counts = facetCounts(parts, steps);
    for (size_t i = 0; i < steps.size(); ++i) if (counts[i] <= 80000) return steps[i];
    return steps.back();
}

} // namespace cao::geom
