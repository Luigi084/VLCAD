#include "DisplayMesh.h"
#include "Parallel.h"

#include <algorithm>
#include <set>
#include <unordered_map>
#include <unordered_set>

#include <BRepBndLib.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <Bnd_Box.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_TShape.hxx>

namespace cao::geom {

namespace {

void meshOne(const TopoDS_Shape& s, bool parallel = false) {
    try {
        bool exact = false;
        for (TopExp_Explorer ex(s, TopAbs_EDGE); ex.More() && !exact; ex.Next()) exact = true;
        if (!exact) return;   // maillage STL : déjà triangulé
        Bnd_Box b;
        BRepBndLib::Add(s, b);
        if (b.IsVoid()) return;
        double x0, y0, z0, x1, y1, z1;
        b.Get(x0, y0, z0, x1, y1, z1);
        const double defl = std::max({x1 - x0, y1 - y0, z1 - z0}) * 0.001 * 4.0;   // = Prs3d::GetDeflection
        BRepMesh_IncrementalMesh(s, defl, false, 0.3490658503988659 /* 20° */, parallel);
    } catch (...) {
        // en cas d'échec, la vue 3D maillera elle-même la pièce
    }
}

} // namespace

void prepareDisplayMesh(const std::vector<TopoDS_Shape>& shapes, int threads) {
    // 1. Une seule occurrence par géométrie (les instances d'un assemblage partagent leur TShape).
    std::vector<TopoDS_Shape> unique;
    std::unordered_set<const void*> seenShape;
    for (const TopoDS_Shape& s : shapes)
        if (!s.IsNull() && seenShape.insert(s.TShape().get()).second) unique.push_back(s);

    // 2. Faces (et arêtes) partagées entre géométries différentes : ces pièces sont maillées à part, une par une.
    std::unordered_map<const void*, int> owner;
    std::vector<char> conflict(unique.size(), 0);
    for (size_t i = 0; i < unique.size(); ++i) {
        for (TopAbs_ShapeEnum type : {TopAbs_FACE, TopAbs_EDGE}) {
            std::unordered_set<const void*> mine;
            for (TopExp_Explorer ex(unique[i], type); ex.More(); ex.Next()) mine.insert(ex.Current().TShape().get());
            for (const void* t : mine) {
                auto [it, inserted] = owner.emplace(t, static_cast<int>(i));
                if (!inserted && it->second != static_cast<int>(i)) {
                    conflict[i] = 1;
                    conflict[static_cast<size_t>(it->second)] = 1;
                }
            }
        }
    }
    std::vector<TopoDS_Shape> independent, shared;
    for (size_t i = 0; i < unique.size(); ++i) (conflict[i] ? shared : independent).push_back(unique[i]);

    // Une seule pièce : ses faces sont maillées en parallèle (gros filetages : des centaines de faces).
    if (independent.size() == 1) meshOne(independent.front(), true);
    else parallelFor(static_cast<int>(independent.size()), [&](int i) { meshOne(independent[static_cast<size_t>(i)]); }, threads);
    for (const TopoDS_Shape& s : shared) meshOne(s, true);   // une par une : parallèle à l'intérieur
}

} // namespace cao::geom
