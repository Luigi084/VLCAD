#include "Interference.h"
#include "ShapeProps.h"
#include "geom/MeshIO.h"
#include "geom/Text.h"

#include <algorithm>

#include <BRepAlgoAPI_Common.hxx>
#include <BRepBndLib.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepGProp.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>

namespace cao::geom {

namespace {

// Pièce vérifiable : au moins un solide, faces exactes (pas un maillage importé).
bool checkable(const TopoDS_Shape& s) {
    if (s.IsNull()) return false;
    TopExp_Explorer solids(s, TopAbs_SOLID);
    if (!solids.More()) return false;
    TopExp_Explorer faces(s, TopAbs_FACE);
    return faces.More() && !isMeshFace(TopoDS::Face(faces.Current()));
}

double volumeOf(const TopoDS_Shape& s) {
    GProp_GProps p;
    volumeProperties(s, p);
    return std::abs(p.Mass());
}

} // namespace

IoResult findInterferences(const std::vector<TopoDS_Shape>& parts, InterferenceReport& out) {
    out = InterferenceReport{};
    std::vector<int> ok;
    std::vector<Bnd_Box> boxes(parts.size());
    for (size_t i = 0; i < parts.size(); ++i) {
        if (!checkable(parts[i])) {
            if (!parts[i].IsNull()) out.skipped.push_back(int(i));
            continue;
        }
        BRepBndLib::Add(parts[i], boxes[i]);
        boxes[i].Enlarge(1e-6);
        ok.push_back(int(i));
    }
    if (ok.size() < 2) return {false, tr("Il faut au moins deux pièces solides visibles pour chercher des interférences.")};
    for (size_t x = 0; x < ok.size(); ++x) {
        for (size_t y = x + 1; y < ok.size(); ++y) {
            const int a = ok[x], b = ok[y];
            if (boxes[size_t(a)].IsOut(boxes[size_t(b)])) continue;
            ++out.pairsTested;
            try {
                BRepAlgoAPI_Common common(parts[size_t(a)], parts[size_t(b)]);
                common.SetRunParallel(Standard_True);
                common.Build();
                if (!common.IsDone() || common.HasErrors()) {
                    out.failed.push_back({a, b});
                    continue;
                }
                const TopoDS_Shape c = common.Shape();
                const double v = c.IsNull() ? 0.0 : volumeOf(c);
                if (v > kInterferenceMinVolume) {
                    out.interferences.push_back({a, b, v, c});
                    continue;
                }
                BRepExtrema_DistShapeShape dist(parts[size_t(a)], parts[size_t(b)]);
                if (dist.IsDone() && dist.Value() <= 1e-6) out.contacts.push_back({a, b});
            } catch (const Standard_Failure&) {
                out.failed.push_back({a, b});
            }
        }
    }
    std::sort(out.interferences.begin(), out.interferences.end(),
              [](const InterferenceReport::Pair& p, const InterferenceReport::Pair& q) { return p.volume > q.volume; });
    return {true, {}};
}

} // namespace cao::geom
