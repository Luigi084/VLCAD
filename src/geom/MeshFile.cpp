#include "MeshFile.h"

#include <cstdint>
#include <cstring>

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
    if (data.substr(0, 8) != "VLMESH01") return bad;
    std::vector<TriMesh> meshes;
    std::vector<std::vector<std::string>> groups;
    std::string warning;
    try {
        Cursor c{data, 8};
        warning = c.text();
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
            meshes.push_back(std::move(m));
            groups.push_back(std::move(g));
        }
    } catch (const Truncated&) {
        return bad;
    }
    std::vector<NamedShape> parts(meshes.size());
    parallelFor(int(meshes.size()), [&](int i) { parts[size_t(i)].shape = meshToShape(meshes[size_t(i)]); });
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
