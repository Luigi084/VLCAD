#include "MeshExport.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>

#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_TShape.hxx>

#include "Materials.h"
#include "MeshIO.h"
#include "Parallel.h"
#include "Text.h"

namespace cao::geom {
namespace {

struct Mesh {
    std::vector<gp_XYZ> nodes;
    std::vector<gp_XYZ> normals;
    std::vector<std::array<uint32_t, 3>> triangles;
    std::vector<uint32_t> faceEnd;   // nombre de triangles après chaque face
};

template <typename T>
void put(std::string& s, T v) {
    char b[sizeof(T)];
    std::memcpy(b, &v, sizeof(T));
    s.append(b, sizeof(T));
}
void putText(std::string& s, const std::string& v) { put(s, uint32_t(v.size())); s += v; }

// Écart de forme : 1/2000e de la pièce, entre 0,01 et 1 mm ; 20° entre deux facettes.
void tessellate(const TopoDS_Shape& s) {
    bool exact = false;
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More() && !exact; ex.Next()) exact = !isMeshFace(TopoDS::Face(ex.Current()));
    if (!exact) return;   // maillage importé : déjà en triangles
    Bnd_Box b;
    BRepBndLib::Add(s, b);
    if (b.IsVoid()) return;
    const gp_XYZ e = b.CornerMax().XYZ() - b.CornerMin().XYZ();
    BRepMesh_IncrementalMesh(s, std::clamp(std::max({e.X(), e.Y(), e.Z()}) * 0.0005, 0.01, 1.0), false, 0.35, false);
}

void appendFace(const TopoDS_Face& face, Mesh& m) {
    TopLoc_Location loc;
    const auto t = BRep_Tool::Triangulation(face, loc);
    if (t.IsNull()) return;
    const gp_Trsf move = loc.Transformation();
    const bool reversed = (face.Orientation() == TopAbs_REVERSED) != move.IsNegative();
    const uint32_t base = uint32_t(m.nodes.size());
    for (int i = 1; i <= t->NbNodes(); ++i) m.nodes.push_back(t->Node(i).Transformed(move).XYZ());
    m.normals.resize(m.nodes.size(), gp_XYZ(0, 0, 0));
    for (int i = 1; i <= t->NbTriangles(); ++i) {
        int a = 0, b = 0, c = 0;
        t->Triangle(i).Get(a, b, c);
        if (reversed) std::swap(b, c);
        const uint32_t k[3] = {base + uint32_t(a) - 1, base + uint32_t(b) - 1, base + uint32_t(c) - 1};
        const gp_XYZ n = (m.nodes[k[1]] - m.nodes[k[0]]).Crossed(m.nodes[k[2]] - m.nodes[k[0]]);   // longueur : aire
        if (n.Modulus() < 1e-14) continue;
        for (uint32_t j : k) m.normals[j] += n;
        m.triangles.push_back({k[0], k[1], k[2]});
    }
    // Normales exactes de la surface : les arrondis restent continus d'une face à l'autre.
    if (!t->HasUVNodes() || isMeshFace(face)) return;
    const BRepAdaptor_Surface surface(face);
    for (int i = 1; i <= t->NbNodes(); ++i) {
        const gp_Pnt2d uv = t->UVNode(i);
        BRepLProp_SLProps p(surface, uv.X(), uv.Y(), 1, 1e-9);
        if (!p.IsNormalDefined()) continue;
        gp_XYZ n = p.Normal().XYZ();
        gp_XYZ& facets = m.normals[base + uint32_t(i) - 1];
        if (n.Dot(facets) < 0) n.Reverse();   // sens donné par les triangles
        if (facets.Modulus() > 0) facets = n;
    }
}

// Maillage découpé par matière : normales communes de part et d'autre de la coupure, sauf arête vive (30°).
void smoothSeams(const TopoDS_Shape& s, Mesh& m) {
    if (m.faceEnd.size() < 2 || !containsMesh(s)) return;
    std::map<std::array<double, 3>, std::vector<size_t>> same;
    for (size_t i = 0; i < m.nodes.size(); ++i) same[{m.nodes[i].X(), m.nodes[i].Y(), m.nodes[i].Z()}].push_back(i);
    const std::vector<gp_XYZ> before = m.normals;
    for (const auto& [at, ids] : same)
        for (size_t i : ids)
            for (size_t j : ids) {
                const double l = before[i].Modulus() * before[j].Modulus();
                if (i != j && l > 0 && before[i].Dot(before[j]) / l > 0.866) m.normals[i] += before[j];
            }
}

// Matières d'une pièce : une par face, ou une seule pour toute la pièce.
std::vector<Surface> surfacesOf(const ExportPart& p, size_t faces) {
    if (const IndustrialMaterial* m = findMaterial(p.material)) return {materialSurface(*m, p.color)};
    if (!p.shape.surfaces.empty() && p.shape.surfaces.size() == faces) {
        std::vector<Surface> v = p.shape.surfaces;
        if (p.color >= 0) for (Surface& s : v) setSurfaceColor(s, p.color);
        return v;
    }
    const int rgb = p.color < 0 ? 0xB4BAC2 : p.color & 0xFFFFFF;
    char name[16];
    std::snprintf(name, sizeof name, "VLCAD_%06X", unsigned(rgb));
    Surface s;
    s.name = name;
    s.roughness = 0.6f;
    setSurfaceColor(s, rgb);
    return {s};
}

} // namespace

IoResult buildMeshFile(const std::vector<ExportPart>& parts, std::string& out) {
    out.clear();
    std::vector<TopoDS_Shape> unique;                      // sans placement
    std::map<std::pair<const void*, int>, uint32_t> index;
    std::vector<uint32_t> meshOf;
    for (const ExportPart& p : parts) {
        const TopoDS_Shape& s = p.shape.shape;
        if (s.IsNull()) return {false, tr("Aucune geometrie a exporter.")};
        const auto [it, fresh] = index.try_emplace({s.TShape().get(), int(s.Orientation())}, uint32_t(unique.size()));
        if (fresh) unique.push_back(s.Located(TopLoc_Location()));
        meshOf.push_back(it->second);
    }
    std::vector<Mesh> meshes(unique.size());
    std::vector<char> failed(unique.size(), 0);
    parallelFor(int(unique.size()), [&](int i) {
        try {
            tessellate(unique[size_t(i)]);
            for (TopExp_Explorer ex(unique[size_t(i)], TopAbs_FACE); ex.More(); ex.Next()) {
                appendFace(TopoDS::Face(ex.Current()), meshes[size_t(i)]);
                meshes[size_t(i)].faceEnd.push_back(uint32_t(meshes[size_t(i)].triangles.size()));
            }
            smoothSeams(unique[size_t(i)], meshes[size_t(i)]);
        } catch (const Standard_Failure&) {
            failed[size_t(i)] = 1;
        }
    });
    if (std::count(failed.begin(), failed.end(), 1)) return {false, tr("Echec du maillage de la geometrie.")};

    std::vector<Surface> materials;
    std::vector<std::vector<uint32_t>> slots;   // par pièce : ses matières
    for (size_t i = 0; i < parts.size(); ++i) {
        slots.emplace_back();
        for (const Surface& s : surfacesOf(parts[i], meshes[meshOf[i]].faceEnd.size())) {
            const auto it = std::find(materials.begin(), materials.end(), s);
            slots.back().push_back(uint32_t(it - materials.begin()));
            if (it == materials.end()) materials.push_back(s);
        }
    }
    out = "VLMESH02";
    put(out, uint32_t(materials.size()));
    for (const Surface& s : materials) {
        putText(out, s.name);
        for (const float v : s.color) put(out, v);
        for (const float v : {s.metallic, s.roughness, s.clearcoat}) put(out, v);
    }
    put(out, uint32_t(meshes.size()));
    for (const Mesh& m : meshes) {
        put(out, uint32_t(m.nodes.size()));
        for (const gp_XYZ& p : m.nodes) { put(out, p.X()); put(out, p.Y()); put(out, p.Z()); }
        for (gp_XYZ n : m.normals) {
            const double l = n.Modulus();
            n = l > 0 ? n / l : gp_XYZ(0, 0, 1);
            put(out, float(n.X())); put(out, float(n.Y())); put(out, float(n.Z()));
        }
        put(out, uint32_t(m.triangles.size()));
        for (const auto& t : m.triangles) for (uint32_t k : t) put(out, k);
        put(out, uint32_t(m.faceEnd.size()));
        for (const uint32_t e : m.faceEnd) put(out, e);
    }
    put(out, uint32_t(parts.size()));
    for (size_t i = 0; i < parts.size(); ++i) {
        const NamedShape& s = parts[i].shape;
        putText(out, s.name);
        put(out, uint32_t(s.assembly.size()));
        for (const std::string& g : s.assembly) putText(out, g);
        put(out, meshOf[i]);
        const gp_Trsf t = s.shape.Location().Transformation();
        for (int r = 1; r <= 3; ++r) for (int c = 1; c <= 4; ++c) put(out, t.Value(r, c));
        put(out, uint32_t(slots[i].size()));
        for (const uint32_t k : slots[i]) put(out, k);
    }
    return {true, {}};
}

} // namespace cao::geom
