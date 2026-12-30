#include "Glb.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <vector>

#include "Text.h"

namespace glb {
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
    template <typename T>
    T get() {
        T v;
        std::memcpy(&v, bytes(sizeof(T)).data(), sizeof(T));
        return v;
    }
    std::string text() { return std::string(bytes(get<uint32_t>())); }
};

struct Mesh {
    std::string_view nodes, normals, triangles;   // 3 double, 3 float, 3 u32
    uint32_t nodeCount = 0, triangleCount = 0;
    std::string attributes;                       // accesseurs, écrits une fois
    std::vector<uint32_t> faceEnd;                // nombre de triangles après chaque face
    std::vector<std::string> indexAccessors;      // un par face, vide si elle n'a pas de triangle
};

struct Part {
    std::string name;
    std::vector<std::string> groups;
    uint32_t mesh = 0;
    std::array<double, 12> m{};   // 3 lignes de 4
    std::vector<uint32_t> slots;   // matières : une par face, ou une seule
};

std::string num(double v) {
    if (!std::isfinite(v)) throw Truncated{};
    char b[40];
    std::snprintf(b, sizeof b, "%.9g", v == 0 ? 0.0 : v);
    for (char& c : b) if (c == ',') c = '.';
    return b;
}

// Texte JSON ; les octets qui ne forment pas de l'UTF-8 valide deviennent « ? ».
std::string quoted(const std::string& s) {
    std::string r = "\"";
    for (size_t i = 0; i < s.size();) {
        const auto c = uint8_t(s[i]);
        if (c < 0x20 || c == '"' || c == '\\') {
            char b[8];
            std::snprintf(b, sizeof b, "\\u%04x", c);
            r += b;
            ++i;
            continue;
        }
        const size_t n = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
        bool good = n > 0 && i + n <= s.size();
        for (size_t k = 1; good && k < n; ++k) good = (uint8_t(s[i + k]) & 0xC0) == 0x80;
        if (good && n > 2) {   // formes trop longues, demi-codets, au-delà de U+10FFFF
            const auto d = uint8_t(s[i + 1]);
            good = !((c == 0xE0 && d < 0xA0) || (c == 0xED && d > 0x9F) || (c == 0xF0 && d < 0x90) || (c == 0xF4 && d > 0x8F));
        }
        if (good) r.append(s, i, n);
        else r += '?';
        i += good ? n : 1;
    }
    return r + '"';
}

template <typename T>
void put(std::string& s, T v) {
    char b[sizeof(T)];
    std::memcpy(b, &v, sizeof(T));
    s.append(b, sizeof(T));
}

std::string join(const std::vector<std::string>& v) {
    std::string s;
    for (const std::string& x : v) s += (s.empty() ? "" : ",") + x;
    return s;
}

// Placement d'une pièce, passé en mètres et Y vers le haut : translation et quaternion (que les moteurs de jeu
// préfèrent), ou matrice si ce n'est pas un simple déplacement.
std::string placement(const std::array<double, 12>& m) {
    // (x, y, z) mm -> (x, z, -y) m, à gauche et à droite.
    const auto at = [&](size_t r, size_t c) { return m[r * 4 + c]; };
    static constexpr size_t kAxis[3] = {0, 2, 1};
    static constexpr double kSign[3] = {1, 1, -1};
    double r[3][3], t[3];
    for (size_t i = 0; i < 3; ++i) {
        t[i] = kSign[i] * at(kAxis[i], 3) * 0.001;
        for (size_t j = 0; j < 3; ++j) r[i][j] = kSign[i] * kSign[j] * at(kAxis[i], kAxis[j]);
    }
    bool rigid = true, turned = false;
    for (size_t i = 0; i < 3; ++i)
        for (size_t j = 0; j < 3; ++j) {
            const double dot = r[0][i] * r[0][j] + r[1][i] * r[1][j] + r[2][i] * r[2][j];
            if (std::abs(dot - (i == j ? 1 : 0)) > 1e-6) rigid = false;
            if (std::abs(r[i][j] - (i == j ? 1 : 0)) > 1e-12) turned = true;
        }
    const double det = r[0][0] * (r[1][1] * r[2][2] - r[1][2] * r[2][1]) - r[0][1] * (r[1][0] * r[2][2] - r[1][2] * r[2][0]) +
                       r[0][2] * (r[1][0] * r[2][1] - r[1][1] * r[2][0]);
    if (!rigid || det < 0) {
        std::vector<std::string> v;
        for (size_t c = 0; c < 4; ++c)
            for (size_t l = 0; l < 4; ++l) v.push_back(num(l == 3 ? (c == 3 ? 1 : 0) : c == 3 ? t[l] : r[l][c]));
        return ",\"matrix\":[" + join(v) + "]";
    }
    std::string s;
    if (t[0] != 0 || t[1] != 0 || t[2] != 0) s += ",\"translation\":[" + num(t[0]) + "," + num(t[1]) + "," + num(t[2]) + "]";
    if (turned) {
        std::array<double, 4> q{};   // x, y, z, w ; par la plus grande composante, stable à 180°
        const double trace = r[0][0] + r[1][1] + r[2][2];
        if (trace > 0) {
            q = {r[2][1] - r[1][2], r[0][2] - r[2][0], r[1][0] - r[0][1], trace + 1};
        } else {
            const size_t i = r[0][0] >= r[1][1] && r[0][0] >= r[2][2] ? 0 : r[1][1] >= r[2][2] ? 1 : 2, j = (i + 1) % 3, k = (i + 2) % 3;
            q[i] = 1 + r[i][i] - r[j][j] - r[k][k];
            q[j] = r[j][i] + r[i][j];
            q[k] = r[k][i] + r[i][k];
            q[3] = r[k][j] - r[j][k];
        }
        const double n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
        s += ",\"rotation\":[" + num(q[0] / n) + "," + num(q[1] / n) + "," + num(q[2] / n) + "," + num(q[3] / n) + "]";
    }
    return s;
}

void convert(std::string_view data, std::string& out) {
    if (data.substr(0, 8) != "VLMESH02") throw Truncated{};
    Cursor c{data, 8};
    std::vector<std::string> materials;
    bool clearcoat = false;
    for (uint32_t i = 0, n = c.get<uint32_t>(); i < n; ++i) {
        const std::string name = c.text();
        std::array<float, 7> v{};   // rouge, vert, bleu linéaires, opacité, métal, rugosité, vernis
        for (float& x : v) x = c.get<float>();
        const auto f = [&](size_t k) { return num(std::round(double(v[k]) * 1e6) / 1e6); };
        std::string m = "{\"name\":" + quoted(name) + ",\"pbrMetallicRoughness\":{\"baseColorFactor\":[" + f(0) + "," + f(1) + "," + f(2) + "," + f(3) +
                        "],\"metallicFactor\":" + f(4) + ",\"roughnessFactor\":" + f(5) + "}";
        if (v[3] < 1) m += ",\"alphaMode\":\"BLEND\",\"doubleSided\":true";   // verre : visible aussi de l'intérieur
        if (v[6] > 0) {
            m += ",\"extensions\":{\"KHR_materials_clearcoat\":{\"clearcoatFactor\":" + f(6) + ",\"clearcoatRoughnessFactor\":0.05}}";
            clearcoat = true;
        }
        materials.push_back(m + "}");
    }
    std::vector<Mesh> meshes;
    for (uint32_t i = 0, n = c.get<uint32_t>(); i < n; ++i) {
        Mesh m;
        m.nodeCount = c.get<uint32_t>();
        m.nodes = c.bytes(uint64_t(m.nodeCount) * 24);
        m.normals = c.bytes(uint64_t(m.nodeCount) * 12);
        m.triangleCount = c.get<uint32_t>();
        m.triangles = c.bytes(uint64_t(m.triangleCount) * 12);
        for (uint32_t k = 0, faces = c.get<uint32_t>(); k < faces; ++k) {
            m.faceEnd.push_back(c.get<uint32_t>());
            if (m.faceEnd.back() > m.triangleCount || (k && m.faceEnd[k - 1] > m.faceEnd[k])) throw Truncated{};
        }
        if (m.triangleCount && (m.faceEnd.empty() || m.faceEnd.back() != m.triangleCount)) throw Truncated{};
        meshes.push_back(m);
    }
    std::vector<Part> parts;
    for (uint32_t i = 0, n = c.get<uint32_t>(); i < n; ++i) {
        Part p;
        p.name = c.text();
        for (uint32_t k = 0, g = c.get<uint32_t>(); k < g; ++k) p.groups.push_back(c.text());
        p.mesh = c.get<uint32_t>();
        for (double& v : p.m) v = c.get<double>();
        for (uint32_t k = 0, slots = c.get<uint32_t>(); k < slots; ++k) {
            p.slots.push_back(c.get<uint32_t>());
            if (p.slots.back() >= materials.size()) throw Truncated{};
        }
        if (p.mesh >= meshes.size() || (p.slots.size() != 1 && p.slots.size() != meshes[p.mesh].faceEnd.size())) throw Truncated{};
        parts.push_back(std::move(p));
    }

    // Pièces exactes (une matière pour des centaines de faces) : une seule face suffit.
    std::vector<char> split(meshes.size(), 0);
    for (const Part& p : parts) if (p.slots.size() > 1) split[p.mesh] = 1;
    for (size_t i = 0; i < meshes.size(); ++i) if (!split[i] && meshes[i].triangleCount) meshes[i].faceEnd = {meshes[i].triangleCount};

    // Données binaires : positions, normales, puis indices.
    std::string bin, indices;
    std::vector<std::string> accessors;
    for (Mesh& m : meshes) {
        if (!m.triangleCount) continue;
        std::array<float, 3> lo, hi;
        lo.fill(std::numeric_limits<float>::max());
        hi.fill(std::numeric_limits<float>::lowest());
        const size_t at = bin.size();
        for (size_t i = 0; i < m.nodeCount; ++i) {
            double p[3];
            std::memcpy(p, m.nodes.data() + i * 24, 24);
            const float q[3] = {float(p[0] * 0.001), float(p[2] * 0.001), float(-p[1] * 0.001)};
            for (size_t k = 0; k < 3; ++k) {
                if (!std::isfinite(q[k])) throw Truncated{};
                lo[k] = std::min(lo[k], q[k]);
                hi[k] = std::max(hi[k], q[k]);
                put(bin, q[k]);
            }
        }
        const auto vec = [](const std::array<float, 3>& v) { return "[" + num(double(v[0])) + "," + num(double(v[1])) + "," + num(double(v[2])) + "]"; };
        const std::string count = std::to_string(m.nodeCount);
        m.attributes = "\"POSITION\":" + std::to_string(accessors.size());
        accessors.push_back("{\"bufferView\":0,\"byteOffset\":" + std::to_string(at) + ",\"componentType\":5126,\"count\":" + count +
                            ",\"type\":\"VEC3\",\"min\":" + vec(lo) + ",\"max\":" + vec(hi) + "}");
        m.attributes += ",\"NORMAL\":" + std::to_string(accessors.size());
        accessors.push_back("{\"bufferView\":1,\"byteOffset\":" + std::to_string(at) + ",\"componentType\":5126,\"count\":" + count + ",\"type\":\"VEC3\"}");
        // Indices sur 16 bits quand ils suffisent (65535 est réservé).
        const bool small = m.nodeCount <= 65535;
        // Un accesseur par face, donc par matière.
        uint32_t begin = 0;
        for (const uint32_t end : m.faceEnd) {
            m.indexAccessors.emplace_back();
            if (end == begin) continue;
            while (indices.size() % 4) indices += '\0';
            const size_t first = indices.size();
            for (size_t i = size_t(begin) * 3; i < size_t(end) * 3; ++i) {
                uint32_t k;
                std::memcpy(&k, m.triangles.data() + i * 4, 4);
                if (k >= m.nodeCount) throw Truncated{};
                if (small) put(indices, uint16_t(k));
                else put(indices, k);
            }
            m.indexAccessors.back() = std::to_string(accessors.size());
            accessors.push_back("{\"bufferView\":2,\"byteOffset\":" + std::to_string(first) + ",\"componentType\":" + (small ? "5123" : "5125") +
                                ",\"count\":" + std::to_string(uint64_t(end - begin) * 3) + ",\"type\":\"SCALAR\"}");
            begin = end;
        }
    }
    const size_t vectors = bin.size();
    if (!vectors) throw std::string(tr("Aucune géométrie à exporter."));
    for (const Mesh& m : meshes) {
        if (!m.triangleCount) continue;
        for (size_t i = 0; i < m.nodeCount; ++i) {
            float n[3];
            std::memcpy(n, m.normals.data() + i * 12, 12);
            double l = std::sqrt(double(n[0]) * double(n[0]) + double(n[1]) * double(n[1]) + double(n[2]) * double(n[2]));
            if (!(l > 1e-9) || !std::isfinite(l)) { n[0] = n[1] = 0; n[2] = 1; l = 1; }
            put(bin, float(double(n[0]) / l));
            put(bin, float(double(n[2]) / l));
            put(bin, float(-double(n[1]) / l));
        }
    }
    const size_t indexSize = indices.size();
    bin += indices;
    while (bin.size() % 4) bin += '\0';

    // Maillages glTF (géométrie et matières), nœuds.
    std::map<std::pair<uint32_t, std::vector<uint32_t>>, size_t> meshOf;
    std::vector<std::string> gltfMeshes;
    struct Node { std::string json; std::vector<size_t> children; };
    std::vector<Node> nodes;
    std::vector<size_t> roots;
    std::map<std::vector<std::string>, size_t> groups;
    for (const Part& p : parts) {
        const Mesh& m = meshes[p.mesh];
        if (!m.triangleCount) continue;
        const auto [me, newMesh] = meshOf.try_emplace({p.mesh, p.slots}, gltfMeshes.size());
        if (newMesh) {
            std::vector<std::string> primitives;
            for (size_t k = 0; k < m.indexAccessors.size(); ++k)
                if (!m.indexAccessors[k].empty())
                    primitives.push_back("{\"attributes\":{" + m.attributes + "},\"indices\":" + m.indexAccessors[k] + ",\"material\":" +
                                         std::to_string(p.slots[p.slots.size() == 1 ? 0 : k]) + "}");
            gltfMeshes.push_back("{\"name\":" + quoted(p.name) + ",\"primitives\":[" + join(primitives) + "]}");
        }
        // Sous-ensembles : un nœud vide chacun.
        std::vector<std::string> path;
        size_t parent = SIZE_MAX;
        const auto attach = [&](size_t n) { (parent == SIZE_MAX ? roots : nodes[parent].children).push_back(n); };
        for (const std::string& g : p.groups) {
            path.push_back(g);
            const auto [it, fresh] = groups.try_emplace(path, nodes.size());
            if (fresh) {
                attach(nodes.size());
                nodes.push_back({"\"name\":" + quoted(g), {}});
            }
            parent = it->second;
        }
        attach(nodes.size());
        nodes.push_back({"\"name\":" + quoted(p.name) + ",\"mesh\":" + std::to_string(me->second) + placement(p.m), {}});
    }

    const auto list = [](const std::vector<size_t>& v) {
        std::string s;
        for (size_t i : v) s += (s.empty() ? "" : ",") + std::to_string(i);
        return s;
    };
    std::vector<std::string> nodeJson;
    for (const Node& n : nodes) nodeJson.push_back("{" + n.json + (n.children.empty() ? "" : ",\"children\":[" + list(n.children) + "]") + "}");
    std::string json = "{\"asset\":{\"version\":\"2.0\",\"generator\":\"VLCAD\"}," + std::string(clearcoat ? "\"extensionsUsed\":[\"KHR_materials_clearcoat\"]," : "") + "\"scene\":0,\"scenes\":[{\"nodes\":[" + list(roots) + "]}],\"nodes\":[" +
                       join(nodeJson) + "],\"meshes\":[" + join(gltfMeshes) + "],\"materials\":[" + join(materials) + "],\"accessors\":[" + join(accessors) +
                       "],\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":" + std::to_string(vectors) +
                       ",\"byteStride\":12,\"target\":34962},{\"buffer\":0,\"byteOffset\":" + std::to_string(vectors) + ",\"byteLength\":" +
                       std::to_string(vectors) + ",\"byteStride\":12,\"target\":34962},{\"buffer\":0,\"byteOffset\":" + std::to_string(vectors * 2) +
                       ",\"byteLength\":" + std::to_string(indexSize) + ",\"target\":34963}],\"buffers\":[{\"byteLength\":" + std::to_string(bin.size()) + "}]}";
    while (json.size() % 4) json += ' ';
    const uint64_t total = 12 + 8 + uint64_t(json.size()) + 8 + bin.size();
    if (total > 0xFFFFFFFFu) throw std::string(tr("Modèle trop gros pour un fichier GLB (4 Go au plus)."));
    out = "glTF";
    put(out, uint32_t(2));
    put(out, uint32_t(total));
    put(out, uint32_t(json.size()));
    out += "JSON" + json;
    put(out, uint32_t(bin.size()));
    out.append("BIN\0", 4);
    out += bin;
}

} // namespace

std::string toGlb(std::string_view mesh, std::string& out) {
    out.clear();
    try {
        convert(mesh, out);
        return {};
    } catch (const Truncated&) {
        out.clear();
        return tr("Données reçues de VLCAD illisibles.");
    } catch (const std::string& message) {
        out.clear();
        return message;
    } catch (const std::exception& e) {
        out.clear();
        return e.what();
    }
}

} // namespace glb
