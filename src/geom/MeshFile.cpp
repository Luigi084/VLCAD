#include "MeshFile.h"

#include <cstdint>
#include <cstring>

#include <algorithm>

#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>

#include "MeshIO.h"
#include "Parallel.h"
#include "Text.h"

namespace cao::geom {
namespace {

struct Truncated {};

struct Cursor {
    std::string_view d;
    size_t pos = 0;
    std::string_view bytes(uint64_t n) {
        if (n > d.size() - pos) throw Truncated{};
        const auto s = d.substr(pos, size_t(n));
        pos += size_t(n);
        return s;
    }
    uint32_t u32() {
        uint32_t v;
        std::memcpy(&v, bytes(4).data(), 4);
        return v;
    }
    std::string text() { return std::string(bytes(u32())); }
};

} // namespace

IoResult parseMeshFile(std::string_view data, std::vector<NamedShape>& out) {
    out.clear();
    const IoResult bad{false, tr("Le plugin a rendu un fichier illisible.")};
    const bool withMaterials = data.substr(0, 8) == "VLMESH03";
    if (!withMaterials && data.substr(0, 8) != "VLMESH01") return bad;
    std::vector<TriMesh> meshes;
    std::vector<std::vector<std::string>> groups;
    std::string warning;
    std::vector<Surface> materials;
    std::vector<std::vector<std::pair<uint32_t, uint32_t>>> runs;   // par pièce : matière, nombre de triangles
    try {
        Cursor c{data, 8};
        warning = c.text();
        if (withMaterials)
            for (uint32_t i = 0, n = c.u32(); i < n; ++i) {
                Surface s;
                s.name = c.text();
                float v[7];
                std::memcpy(v, c.bytes(28).data(), 28);
                for (float& x : v) x = x >= 0 ? std::min(x, 1.0f) : 0.0f;   // NaN : 0
                std::copy(v, v + 4, s.color.begin());
                s.metallic = v[4];
                s.roughness = v[5];
                s.clearcoat = v[6];
                materials.push_back(std::move(s));
            }
        const uint32_t count = c.u32();
        for (uint32_t i = 0; i < count; ++i) {
            TriMesh m;
            m.name = c.text();
            std::vector<std::string> g;
            for (uint32_t k = 0, n = c.u32(); k < n; ++k) g.push_back(c.text());
            const uint32_t nodes = c.u32();
            const std::string_view p = c.bytes(uint64_t(nodes) * 24);
            m.nodes.reserve(nodes);
            for (size_t k = 0; k < nodes; ++k) {
                double v[3];
                std::memcpy(v, p.data() + k * 24, 24);
                m.nodes.emplace_back(v[0], v[1], v[2]);
            }
            const uint32_t tris = c.u32();
            const std::string_view t = c.bytes(uint64_t(tris) * 12);
            m.triangles.resize(tris);
            if (tris) std::memcpy(m.triangles.data(), t.data(), t.size());   // indices vérifiés par meshToShape
            runs.emplace_back();
            if (withMaterials) {
                uint64_t sum = 0;
                for (uint32_t k = 0, n = c.u32(); k < n; ++k) {
                    const uint32_t material = c.u32(), size = c.u32();
                    if (material >= materials.size()) return bad;
                    runs.back().emplace_back(material, size);
                    sum += size;
                }
                if (!runs.back().empty() && sum != tris) return bad;
            }
            meshes.push_back(std::move(m));
            groups.push_back(std::move(g));
        }
    } catch (const Truncated&) {
        return bad;
    }
    std::vector<NamedShape> parts(meshes.size());
    parallelFor(int(meshes.size()), [&](int i) {
        NamedShape& part = parts[size_t(i)];
        TriMesh& m = meshes[size_t(i)];
        const auto& run = runs[size_t(i)];
        if (run.size() < 2) {
            part.shape = meshToShape(m);
            if (!run.empty()) part.surfaces = {materials[run.front().first]};
            return;
        }
        // Une face par matière, dans un ensemble.
        BRep_Builder b;
        TopoDS_Compound all;
        b.MakeCompound(all);
        TriMesh piece;
        piece.nodes = std::move(m.nodes);
        size_t at = 0;
        for (const auto& [material, size] : run) {
            piece.triangles.assign(m.triangles.begin() + std::ptrdiff_t(at), m.triangles.begin() + std::ptrdiff_t(at + size));
            at += size;
            const TopoDS_Shape face = meshToShape(piece);
            if (face.IsNull()) continue;
            b.Add(all, face);
            part.surfaces.push_back(materials[material]);
        }
        if (!part.surfaces.empty()) part.shape = all;
    });
    for (size_t i = 0; i < parts.size(); ++i) {
        if (parts[i].shape.IsNull()) continue;
        parts[i].name = meshes[i].name;
        parts[i].assembly = std::move(groups[i]);
        out.push_back(std::move(parts[i]));
    }
    if (out.empty()) return {false, warning.empty() ? tr("Ce fichier ne contient aucune géométrie.") : warning};
    return {true, warning};
}

} // namespace cao::geom
