#include "PartColors.h"
#include "ShapeProps.h"
#include "MeshIO.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <tuple>
#include <BRepGProp.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>

namespace cao::geom {

namespace {

// Surface et volume (signé, divergence) d'une face de maillage, à partir de ses triangles.
void meshFaceProps(const TopoDS_Face& f, double& area, double& volume, int& triangles) {
    TopLoc_Location loc;
    const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(f, loc);
    if (tri.IsNull()) return;
    triangles += tri->NbTriangles();
    const gp_Trsf t = loc.Transformation();
    const bool rev = f.Orientation() == TopAbs_REVERSED;
    for (Standard_Integer i = 1; i <= tri->NbTriangles(); ++i) {
        Standard_Integer a, b, c;
        tri->Triangle(i).Get(a, b, c);
        if (rev) std::swap(b, c);
        const gp_XYZ p = tri->Node(a).Transformed(t).XYZ(), q = tri->Node(b).Transformed(t).XYZ(), r = tri->Node(c).Transformed(t).XYZ();
        area += 0.5 * (q - p).Crossed(r - p).Modulus();
        volume += p.Dot(q.Crossed(r)) / 6.0;
    }
}

bool close(double a, double b, double rel) { return std::abs(a - b) <= rel * std::max({std::abs(a), std::abs(b), 1.0}); }

} // namespace

namespace {

ShapeSignature topology(const TopoDS_Shape& s) {
    ShapeSignature sig;
    if (s.IsNull()) return sig;
    sig.tshape = s.TShape().get();
    TopTools_IndexedMapOfShape m;
    TopExp::MapShapes(s, TopAbs_FACE, m);
    sig.faces = m.Extent();
    m.Clear();
    TopExp::MapShapes(s, TopAbs_EDGE, m);
    sig.edges = m.Extent();
    m.Clear();
    TopExp::MapShapes(s, TopAbs_VERTEX, m);
    sig.vertices = m.Extent();
    return sig;
}

void measure(const TopoDS_Shape& s, ShapeSignature& sig) {
    try {
        double meshArea = 0, meshVol = 0;
        bool exact = false;
        for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) {
            const TopoDS_Face f = TopoDS::Face(ex.Current());
            if (isMeshFace(f)) meshFaceProps(f, meshArea, meshVol, sig.triangles);
            else exact = true;
        }
        sig.mesh = !exact && sig.triangles > 0;
        if (exact) {
            GProp_GProps a, v;
            surfaceProperties(s, a);
            sig.area = a.Mass();
            volumeProperties(s, v);
            sig.volume = std::abs(v.Mass());
        }
        sig.area += meshArea;
        sig.volume += std::abs(meshVol);
    } catch (const Standard_Failure&) {
    }
}

} // namespace

ShapeSignature shapeSignature(const TopoDS_Shape& s) {
    ShapeSignature sig = topology(s);
    if (!s.IsNull()) measure(s, sig);
    return sig;
}

std::vector<ShapeSignature> shapeSignatures(const std::vector<TopoDS_Shape>& shapes) {
    std::vector<ShapeSignature> sigs;
    sigs.reserve(shapes.size());
    for (const auto& s : shapes) sigs.push_back(topology(s));
    std::map<std::tuple<int, int, int>, std::set<const void*>> geoms;
    for (const auto& g : sigs) geoms[{g.faces, g.edges, g.vertices}].insert(g.tshape);
    for (size_t i = 0; i < shapes.size(); ++i)
        if (geoms[{sigs[i].faces, sigs[i].edges, sigs[i].vertices}].size() > 1) measure(shapes[i], sigs[i]);
    return sigs;
}

bool identical(const ShapeSignature& a, const ShapeSignature& b) {
    if (a.tshape && a.tshape == b.tshape) return true;
    if (a.faces != b.faces || a.edges != b.edges || a.vertices != b.vertices || a.faces == 0) return false;
    if (a.mesh != b.mesh || a.triangles != b.triangles) return false;
    const double rel = a.mesh ? 1e-4 : 1e-6;
    return close(a.area, b.area, rel) && close(a.volume, b.volume, rel);
}

std::vector<int> identicalGroups(const std::vector<ShapeSignature>& sigs) {
    std::vector<int> group(sigs.size(), -1);
    std::map<const void*, int> byShape;
    std::map<std::tuple<int, int, int>, std::vector<size_t>> byTopo;   // représentants de chaque groupe
    int next = 0;
    for (size_t i = 0; i < sigs.size(); ++i) {
        const ShapeSignature& s = sigs[i];
        if (s.tshape) {
            const auto it = byShape.find(s.tshape);
            if (it != byShape.end()) { group[i] = it->second; continue; }
        }
        auto& reps = byTopo[{s.faces, s.edges, s.vertices}];
        for (size_t r : reps)
            if (identical(sigs[r], s)) { group[i] = group[r]; break; }
        if (group[i] < 0) {
            group[i] = next++;
            reps.push_back(i);
        }
        if (s.tshape) byShape.emplace(s.tshape, group[i]);
    }
    return group;
}

int paletteColor(int i) {
    // 16 teintes franches mais pas criardes, alternées pour que deux voisines de la liste se distinguent bien.
    static const int pal[] = {0x4C8BF5, 0xF28C28, 0x3FB950, 0xE5534B, 0xA371F7, 0x2EC4B6, 0xD4A72C, 0xDB61A2,
                              0x8FA3B8, 0x9C6B3C, 0x7EE787, 0x5B6CC9, 0xFF7B72, 0x56D4DD, 0xB4A06E, 0xC297FF};
    const int n = int(sizeof(pal) / sizeof(pal[0]));
    return pal[((i % n) + n) % n];
}

int autoColor(const std::vector<ShapeSignature>& sigs, std::vector<int>& colors, const std::vector<bool>* mayChange) {
    if (colors.size() != sigs.size() || (mayChange && mayChange->size() != sigs.size())) return 0;
    const std::vector<int> g = identicalGroups(sigs);
    std::map<int, int> groupColor;
    std::set<int> used;
    for (size_t i = 0; i < g.size(); ++i)
        if (colors[i] != kNoColor) {
            groupColor.emplace(g[i], colors[i]);
            used.insert(colors[i]);
        }
    int k = 0, done = 0;
    for (size_t i = 0; i < g.size(); ++i) {
        if (colors[i] != kNoColor || (mayChange && !(*mayChange)[i])) continue;
        auto it = groupColor.find(g[i]);
        if (it == groupColor.end()) {
            // prochaine couleur de la palette non utilisée (après 16 couleurs, la palette recommence)
            int c = paletteColor(k);
            for (int tries = 0; tries < 16 && used.count(c); ++tries) c = paletteColor(++k);
            ++k;
            used.insert(c);
            it = groupColor.emplace(g[i], c).first;
        }
        colors[i] = it->second;
        ++done;
    }
    return done;
}

} // namespace cao::geom
