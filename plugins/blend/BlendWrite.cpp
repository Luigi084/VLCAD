#include "BlendWrite.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>

#include "BlendFile.h"
#include "Inflate.h"
#include "Template.h"
#include "Text.h"

namespace blend {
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

template <typename T>
void put(std::string& s, T v) {
    char b[sizeof(T)];
    std::memcpy(b, &v, sizeof(T));
    s.append(b, sizeof(T));
}
template <typename T>
void set(std::string& s, size_t at, T v) {
    if (at + sizeof(T) > s.size()) throw FormatError{"set"};
    std::memcpy(s.data() + at, &v, sizeof(T));
}

using Vec = std::array<double, 3>;
Vec minus(const Vec& a, const Vec& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
Vec cross(const Vec& a, const Vec& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
double dot(const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Vec unit(const Vec& v) {
    const double l = std::sqrt(dot(v, v));
    return l > 0 && std::isfinite(l) ? Vec{v[0] / l, v[1] / l, v[2] / l} : Vec{0, 0, 0};
}

struct Source {   // maillage reçu
    std::string_view nodes, normals, triangles;   // 3 double, 3 float, 3 u32
    uint32_t nodeCount = 0, triangleCount = 0;
    std::vector<uint32_t> faceEnd;                // nombre de triangles après chaque face
};
struct Material {
    std::string name;
    std::array<float, 7> v{};                     // rouge, vert, bleu linéaires, opacité, métal, rugosité, vernis
};
struct Part {
    std::string name;
    std::vector<std::string> groups;
    uint32_t mesh = 0;
    std::array<double, 12> m{};   // 3 lignes de 4
    std::vector<uint32_t> slots;   // matières : une par face, ou une seule
};

// Bloc du fichier en cours d'écriture.
struct Block {
    uint32_t code = 0;
    uint64_t address = 0;
    uint32_t type = 0, count = 1;
    std::string data;
};

constexpr uint32_t code(char a, char b, char c = 0, char d = 0) {   // dans l'ordre du fichier, lu en petit-boutiste
    return uint32_t(uint8_t(a)) | uint32_t(uint8_t(b)) << 8 | uint32_t(uint8_t(c)) << 16 | uint32_t(uint8_t(d)) << 24;
}
constexpr uint32_t kData = code('D', 'A', 'T', 'A'), kEnd = code('E', 'N', 'D', 'B');

std::string templateData() {
    std::string s;
    if (!inflate({reinterpret_cast<const char*>(kTemplate), kTemplatePacked}, kTemplateSize, s) || s.size() != kTemplateSize)
        throw FormatError{"template"};
    return s;
}

// Écrit en partant de la scène vide : les éléments du modèle sont recopiés avec toutes leurs valeurs d'origine, seuls
// quelques champs changent.
class Writer {
public:
    Writer() : m_raw(templateData()), m_file(m_raw) {
        // Le lecteur ne garde ni les types bruts ni la description des structures : relus ici.
        size_t p = 12;
        std::vector<Block>* group = nullptr;
        while (p + 24 <= m_raw.size()) {
            Block b;
            uint32_t length = 0;
            std::memcpy(&b.code, m_raw.data() + p, 4);
            std::memcpy(&length, m_raw.data() + p + 4, 4);
            std::memcpy(&b.address, m_raw.data() + p + 8, 8);
            std::memcpy(&b.type, m_raw.data() + p + 16, 4);
            std::memcpy(&b.count, m_raw.data() + p + 20, 4);
            b.data = m_raw.substr(p + 24, length);
            p += 24 + length;
            // Les WS et SN se suivent sous la même clé ; des deux collections modèles, seule la première sert.
            if (b.code != kData) group = &m_model[b.code == code('G', 'R') && m_model.count(b.code) ? code('G', 'R', '2') : b.code];
            group->push_back(std::move(b));
        }
        for (const uint32_t c : {code('G', 'L', 'O', 'B'), code('W', 'M'), code('W', 'S'), code('S', 'N'), code('S', 'C'), code('G', 'R'), code('O', 'B'), code('M', 'E'), code('M', 'A'), code('D', 'N', 'A', '1')})
            if (!m_model.count(c)) throw FormatError{"template"};
    }

    // Copie d'un élément du modèle et de ses données, à de nouvelles adresses.
    std::vector<Block> clone(uint32_t c) {
        std::vector<Block> g = m_model.at(c);
        std::unordered_map<uint64_t, uint64_t> moved;
        for (Block& b : g) {
            const uint64_t to = address();
            moved[b.address] = to;
            b.address = to;
        }
        for (Block& b : g)
            for (size_t i = 0; i + 8 <= b.data.size(); i += 8) {
                uint64_t v;
                std::memcpy(&v, b.data.data() + i, 8);
                if (const auto it = moved.find(v); v && it != moved.end()) set(b.data, i, it->second);
            }
        return g;
    }
    uint64_t address() { return m_next += 32; }

    // Position d'un champ, « id.name » pour un champ d'une structure incluse.
    size_t offset(const std::string& type, const std::string& path) const {
        const size_t dot = path.find('.');
        const BlendFile::Struct* s = m_file.structure(type);
        if (!s) throw FormatError{type};
        const auto it = s->fields.find(path.substr(0, dot));
        if (it == s->fields.end()) throw FormatError{type + "." + path};
        return it->second.offset + (dot == std::string::npos ? 0 : offset(it->second.type, path.substr(dot + 1)));
    }
    size_t sizeOf(const std::string& type) const { return m_file.sizeOf(type); }
    uint32_t typeOf(const std::string& type) const {   // rang de la structure
        for (uint32_t i = 0; m_file.structure(size_t(i)); ++i) if (m_file.structure(size_t(i))->name == type) return i;
        throw FormatError{type};
    }
    size_t elementSize(uint32_t type) const { return m_file.structure(size_t(type)) ? m_file.structure(size_t(type))->size : 0; }

    void name(Block& b, const std::string& text) const {
        const size_t at = offset("ID", "name") + 2;
        b.data.replace(at, 64, 64, '\0');
        b.data.replace(at, text.size(), text);
        const size_t flag = offset("ID", "flag");   // plus d'« utilisateur fictif »
        int16_t f;
        std::memcpy(&f, b.data.data() + flag, 2);
        set(b.data, flag, int16_t(f & ~512));
    }

    static const Block& pointed(const std::vector<Block>& g, uint64_t address) {
        for (const Block& b : g) if (b.address == address) return b;
        throw FormatError{"pointer"};
    }
    static Block& pointed(std::vector<Block>& g, uint64_t address) { return const_cast<Block&>(pointed(std::as_const(g), address)); }
    static uint64_t pointer(const Block& b, size_t at) {
        uint64_t v;
        if (at + 8 > b.data.size()) throw FormatError{"pointer"};
        std::memcpy(&v, b.data.data() + at, 8);
        return v;
    }

    const std::vector<Block>& model(uint32_t c) const { return m_model.at(c); }

    static void write(std::string& out, const Block& b) {
        if (b.data.size() > 0x7FFFFFFF) throw std::string(tr("Modèle trop gros pour un fichier Blender."));
        put(out, b.code);
        put(out, uint32_t(b.data.size()));
        put(out, b.address);
        put(out, b.type);
        put(out, b.count);
        out += b.data;
    }

private:
    std::string m_raw;
    BlendFile m_file;
    std::map<uint32_t, std::vector<Block>> m_model;
    uint64_t m_next = 0x100000000;
};

// Noms d'éléments : UTF-8 valide, 63 octets au plus, uniques par sorte (« Vis », « Vis.001 »…).
class Names {
public:
    std::string unique(const std::string& wanted) {
        std::string base = clean(wanted, 63);
        if (base.empty()) base = "VLCAD";
        if (m_used.insert(base).second) return base;
        for (int& n = m_next[base];;) {
            char suffix[16];
            std::snprintf(suffix, sizeof suffix, ".%03d", ++n);
            const std::string s = clean(base, 63 - std::strlen(suffix)) + suffix;
            if (m_used.insert(s).second) return s;
        }
    }

private:
    static std::string clean(const std::string& s, size_t limit) {
        std::string r;
        for (size_t i = 0; i < s.size();) {
            const auto c = uint8_t(s[i]);
            const size_t n = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
            bool good = n > 0 && c >= 0x20 && i + n <= s.size();
            for (size_t k = 1; good && k < n; ++k) good = (uint8_t(s[i + k]) & 0xC0) == 0x80;
            if (good && n > 2) {   // formes trop longues, demi-codets, au-delà de U+10FFFF
                const auto d = uint8_t(s[i + 1]);
                good = !((c == 0xE0 && d < 0xA0) || (c == 0xED && d > 0x9F) || (c == 0xF0 && d < 0x90) || (c == 0xF4 && d > 0x8F));
            }
            if (r.size() + (good ? n : 1) > limit) break;
            if (good) r.append(s, i, n);
            else r += '?';
            i += good ? n : 1;
        }
        return r;
    }
    std::set<std::string> m_used;
    std::map<std::string, int> m_next;
};

struct Geometry {
    std::vector<float> positions;                    // 3 par sommet, en mètres
    std::vector<std::array<int32_t, 2>> edges;
    std::vector<int32_t> cornerVert, cornerEdge;     // 3 par triangle
    std::string sharp;                               // 1 octet par arête
    std::vector<int32_t> material;                   // par triangle : rang dans les matières de l'objet
    Vec lo{1e30, 1e30, 1e30}, hi{-1e30, -1e30, -1e30};
};

// Sommets confondus réunis ; arête vive là où les normales de VLCAD diffèrent d'une face à l'autre, ou entre une face
// plane et un arrondi (sinon Blender ombre la face plane de travers).
Geometry geometry(const Source& s, const std::array<double, 12>& bake) {
    Geometry g;
    std::vector<int32_t> welded(s.nodeCount);
    std::map<std::array<float, 3>, int32_t> known;
    const auto at = [&](size_t l, size_t c) { return bake[l * 4 + c]; };
    std::vector<Vec> points;
    for (size_t i = 0; i < s.nodeCount; ++i) {
        double p[3];
        std::memcpy(p, s.nodes.data() + i * 24, 24);
        std::array<float, 3> q;
        for (size_t k = 0; k < 3; ++k) {
            q[k] = float((at(k, 0) * p[0] + at(k, 1) * p[1] + at(k, 2) * p[2] + at(k, 3)) * 0.001) + 0.f;
            if (!std::isfinite(q[k])) throw Truncated{};
        }
        const auto [it, fresh] = known.try_emplace(q, int32_t(points.size()));
        if (fresh) {
            points.push_back({double(q[0]), double(q[1]), double(q[2])});
            g.positions.insert(g.positions.end(), q.begin(), q.end());
            for (size_t k = 0; k < 3; ++k) {
                g.lo[k] = std::min(g.lo[k], double(q[k]));
                g.hi[k] = std::max(g.hi[k], double(q[k]));
            }
        }
        welded[i] = it->second;
    }
    const double det = dot({at(0, 0), at(1, 0), at(2, 0)}, cross({at(0, 1), at(1, 1), at(2, 1)}, {at(0, 2), at(1, 2), at(2, 2)}));
    std::vector<Vec> normals;                        // par coin
    std::vector<Vec> flat;                           // par triangle
    std::set<std::array<int32_t, 3>> faces;
    size_t face = 0;
    for (size_t t = 0; t < s.triangleCount; ++t) {
        while (face + 1 < s.faceEnd.size() && t >= s.faceEnd[face]) ++face;
        uint32_t k[3];
        std::memcpy(k, s.triangles.data() + t * 12, 12);
        for (uint32_t v : k) if (v >= s.nodeCount) throw Truncated{};
        if (det < 0) std::swap(k[1], k[2]);
        const int32_t v[3] = {welded[k[0]], welded[k[1]], welded[k[2]]};
        if (v[0] == v[1] || v[1] == v[2] || v[2] == v[0]) continue;
        std::array<int32_t, 3> same{v[0], v[1], v[2]};   // Blender n'admet pas deux faces sur les mêmes sommets
        std::sort(same.begin(), same.end());
        if (!faces.insert(same).second) continue;
        g.material.push_back(int32_t(face));
        for (size_t j = 0; j < 3; ++j) {
            g.cornerVert.push_back(v[j]);
            float n[3];
            std::memcpy(n, s.normals.data() + size_t(k[j]) * 12, 12);
            const Vec d{double(n[0]), double(n[1]), double(n[2])};
            // Rotation ou miroir : une matrice orthogonale tourne aussi les normales (les autres : approché).
            normals.push_back(unit({at(0, 0) * d[0] + at(0, 1) * d[1] + at(0, 2) * d[2], at(1, 0) * d[0] + at(1, 1) * d[1] + at(1, 2) * d[2],
                                    at(2, 0) * d[0] + at(2, 1) * d[1] + at(2, 2) * d[2]}));
        }
        flat.push_back(unit(cross(minus(points[size_t(v[1])], points[size_t(v[0])]), minus(points[size_t(v[2])], points[size_t(v[0])]))));
    }
    const size_t corners = g.cornerVert.size();
    if (corners > 0x7FFFFFFF / 4) throw std::string(tr("Modèle trop gros pour un fichier Blender."));
    const auto next = [](size_t c) { return c % 3 == 2 ? c - 2 : c + 1; };
    std::vector<std::array<int32_t, 3>> half(corners);   // petit sommet, grand sommet, coin de départ
    for (size_t c = 0; c < corners; ++c) {
        const auto [a, b] = std::minmax(g.cornerVert[c], g.cornerVert[next(c)]);
        half[c] = {a, b, int32_t(c)};
    }
    std::sort(half.begin(), half.end());
    g.cornerEdge.resize(corners);
    const auto normalAt = [&](size_t c, int32_t vertex) { return normals[g.cornerVert[c] == vertex ? c : next(c)]; };
    for (size_t i = 0; i < corners;) {
        size_t e = i;
        while (e < corners && half[e][0] == half[i][0] && half[e][1] == half[i][1]) g.cornerEdge[size_t(half[e++][2])] = int32_t(g.edges.size());
        bool sharp = false;
        for (size_t j = i + 1; j < e && !sharp; ++j) {
            const auto c = size_t(half[i][2]), d = size_t(half[j][2]);
            bool flatC = true, flatD = true;
            for (const int32_t vertex : {half[i][0], half[i][1]}) {
                const Vec m = normalAt(c, vertex), n = normalAt(d, vertex);
                sharp = sharp || dot(m, n) < 0.9998;               // plus de 1°
                flatC = flatC && dot(m, flat[c / 3]) > 0.99998;    // moins de 0,4°
                flatD = flatD && dot(n, flat[d / 3]) > 0.99998;
            }
            sharp = sharp || flatC != flatD;
        }
        g.sharp += char(sharp);
        g.edges.push_back({half[i][0], half[i][1]});
        i = e;
    }
    return g;
}

template <typename T>
std::string raw(const std::vector<T>& v) { return {reinterpret_cast<const char*>(v.data()), v.size() * sizeof(T)}; }

// Maillage : couches du modèle, avec nos données.
std::vector<Block> meshBlocks(Writer& w, const Geometry& g, size_t slots, const std::string& name) {
    std::vector<Block> all = w.clone(code('M', 'E'));
    Block& me = all.front();
    w.name(me, name);
    const size_t faces = g.cornerVert.size() / 3;
    const auto at = [&](const std::string& f) { return w.offset("Mesh", f); };
    set(me.data, at("totvert"), int32_t(g.positions.size() / 3));
    set(me.data, at("totedge"), int32_t(g.edges.size()));
    set(me.data, at("totpoly"), int32_t(faces));
    set(me.data, at("totloop"), int32_t(g.cornerVert.size()));
    std::vector<uint64_t> kept{me.address, Writer::pointer(me, at("mat")), Writer::pointer(me, at("poly_offset_indices"))};
    Writer::pointed(all, kept[1]).data.assign(slots * 8, '\0');   // matières portées par les objets
    set(me.data, at("totcol"), int16_t(slots));
    std::vector<int32_t> starts(faces + 1);
    for (size_t i = 0; i <= faces; ++i) starts[i] = int32_t(i * 3);
    Writer::pointed(all, kept[2]).data = raw(starts);

    const std::map<std::string, std::string> content = {{"position", raw(g.positions)}, {".edge_verts", raw(g.edges)}, {"sharp_edge", g.sharp},
                                                        {".corner_vert", raw(g.cornerVert)}, {".corner_edge", raw(g.cornerEdge)}, {"material_index", raw(g.material)}};
    const size_t layer = w.sizeOf("CustomDataLayer");
    size_t found = 0;
    for (const char* domain : {"vdata", "edata", "ldata", "pdata"}) {
        const size_t list = at(domain) + w.offset("CustomData", "layers");
        const uint64_t address = Writer::pointer(me, list);
        std::string layers;
        if (address) {
            Block& b = Writer::pointed(all, address);
            for (size_t i = 0; i + layer <= b.data.size(); i += layer) {
                const std::string one = b.data.substr(i, layer);
                const auto it = content.find(one.c_str() + w.offset("CustomDataLayer", "name"));
                if (it == content.end()) continue;
                Block view;
                view.data = one;
                const uint64_t values = Writer::pointer(view, w.offset("CustomDataLayer", "data"));
                Writer::pointed(all, values).data = it->second;
                kept.push_back(values);
                layers += one;
                ++found;
            }
            if (!layers.empty()) {
                kept.push_back(address);
                b.data = layers;
                b.count = uint32_t(layers.size() / layer);
            }
        }
        if (layers.empty()) set(me.data, list, uint64_t(0));
        set(me.data, at(domain) + w.offset("CustomData", "totlayer"), int32_t(layers.size() / layer));
        set(me.data, at(domain) + w.offset("CustomData", "maxlayer"), int32_t(layers.size() / layer));
    }
    if (found != content.size()) throw FormatError{"mesh"};
    std::vector<Block> out;
    for (Block& b : all) {
        if (std::find(kept.begin(), kept.end(), b.address) == kept.end()) continue;
        if (b.code == kData && b.count > 1) {   // nombre d'éléments : celui des nouvelles données
            const size_t size = w.elementSize(b.type);
            b.count = uint32_t(size ? b.data.size() / size : 1);
        }
        out.push_back(std::move(b));
    }
    return out;
}

// Matière : nœud « Principled BSDF » du modèle ; ses réglages sont repérés par leur valeur d'origine.
std::vector<Block> materialBlocks(Writer& w, const Material& m, const std::string& name) {
    std::vector<Block> all = w.clone(code('M', 'A'));
    Block& ma = all.front();
    w.name(ma, name);
    const auto at = [&](const std::string& f) { return w.offset("Material", f); };
    for (size_t k = 0; k < 3; ++k) set(ma.data, at(std::string(1, "rgb"[k])), m.v[k]);   // vue « solide »
    set(ma.data, at("metallic"), m.v[4]);
    set(ma.data, at("roughness"), m.v[5]);
    if (m.v[3] < 1) {
        set(ma.data, at("alpha"), m.v[3]);
        set(ma.data, at("blend_method"), uint8_t(5));   // mélange alpha (Eevee)
    }
    int found = 0;
    const float mark[3] = {0.123f, 0.234f, 0.345f};
    const std::pair<float, float> values[] = {{0.4111f, m.v[4]}, {0.6111f, m.v[5]}, {0.8111f, m.v[3]}, {0.1111f, m.v[6]}};
    for (Block& b : all) {
        if (b.data.size() != 16) continue;
        if (std::memcmp(b.data.data(), mark, 12) == 0) {
            std::memcpy(b.data.data(), m.v.data(), 12);
            ++found;
            continue;
        }
        float v;
        std::memcpy(&v, b.data.data() + 4, 4);
        for (const auto& [from, to] : values)
            if (v == from) {
                set(b.data, 4, to);
                ++found;
                break;
            }
    }
    if (found != 5) throw FormatError{"material"};
    return all;
}

// Déplacement sans déformation : translation (m) et quaternion (w, x, y, z). Faux sinon.
bool rigid(const std::array<double, 12>& m, std::array<float, 3>& t, std::array<float, 4>& q) {
    double r[3][3];
    for (size_t i = 0; i < 3; ++i) {
        t[i] = float(m[i * 4 + 3] * 0.001);
        for (size_t j = 0; j < 3; ++j) r[i][j] = m[i * 4 + j];
    }
    for (size_t i = 0; i < 3; ++i)
        for (size_t j = 0; j < 3; ++j) {
            const double d = r[0][i] * r[0][j] + r[1][i] * r[1][j] + r[2][i] * r[2][j];
            if (!(std::abs(d - (i == j ? 1 : 0)) < 1e-6)) return false;
        }
    if (dot({r[0][0], r[1][0], r[2][0]}, cross({r[0][1], r[1][1], r[2][1]}, {r[0][2], r[1][2], r[2][2]})) < 0) return false;
    std::array<double, 4> v{};   // x, y, z, w ; par la plus grande composante, stable à 180°
    const double trace = r[0][0] + r[1][1] + r[2][2];
    if (trace > 0) {
        v = {r[2][1] - r[1][2], r[0][2] - r[2][0], r[1][0] - r[0][1], trace + 1};
    } else {
        const size_t i = r[0][0] >= r[1][1] && r[0][0] >= r[2][2] ? 0 : r[1][1] >= r[2][2] ? 1 : 2, j = (i + 1) % 3, k = (i + 2) % 3;
        v[i] = 1 + r[i][i] - r[j][j] - r[k][k];
        v[j] = r[j][i] + r[i][j];
        v[k] = r[k][i] + r[i][k];
        v[3] = r[k][j] - r[j][k];
    }
    const double n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + v[3] * v[3]);
    q = {float(v[3] / n), float(v[0] / n), float(v[1] / n), float(v[2] / n)};
    return true;
}

struct Group {   // collection
    std::string name;
    uint64_t address = 0;
    std::vector<uint64_t> objects, children;
};

// Liste chaînée d'éléments CollectionObject / CollectionChild ; les deux commencent par next, prev, puis l'élément.
std::vector<Block> links(Writer& w, Block& owner, const std::string& type, const std::string& field, const Block& model, const std::vector<uint64_t>& items) {
    std::vector<Block> out;
    for (const uint64_t item : items) {
        Block b = model;
        b.address = w.address();
        b.data.assign(b.data.size(), '\0');
        set(b.data, w.offset(type, type == "CollectionObject" ? "ob" : "collection"), item);
        out.push_back(std::move(b));
    }
    for (size_t i = 0; i < out.size(); ++i) {
        set(out[i].data, 0, i + 1 < out.size() ? out[i + 1].address : uint64_t(0));
        set(out[i].data, 8, i ? out[i - 1].address : uint64_t(0));
    }
    const size_t at = w.offset("Collection", field);
    set(owner.data, at, out.empty() ? uint64_t(0) : out.front().address);
    set(owner.data, at + 8, out.empty() ? uint64_t(0) : out.back().address);
    return out;
}

void convert(std::string_view data, std::string& out) {
    if (data.substr(0, 8) != "VLMESH02") throw Truncated{};
    Cursor c{data, 8};
    std::vector<Material> looks;
    for (uint32_t i = 0, n = c.get<uint32_t>(); i < n; ++i) {
        Material m;
        m.name = c.text();
        for (float& v : m.v) {
            v = c.get<float>();
            if (!std::isfinite(v)) throw Truncated{};
        }
        looks.push_back(std::move(m));
    }
    std::vector<Source> meshes;
    for (uint32_t i = 0, n = c.get<uint32_t>(); i < n; ++i) {
        Source m;
        m.nodeCount = c.get<uint32_t>();
        m.nodes = c.bytes(uint64_t(m.nodeCount) * 24);
        m.normals = c.bytes(uint64_t(m.nodeCount) * 12);
        m.triangleCount = c.get<uint32_t>();
        m.triangles = c.bytes(uint64_t(m.triangleCount) * 12);
        for (uint32_t k = 0, faces = c.get<uint32_t>(); k < faces; ++k) m.faceEnd.push_back(c.get<uint32_t>());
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
            if (p.slots.back() >= looks.size()) throw Truncated{};
        }
        if (p.mesh >= meshes.size() || (p.slots.size() != 1 && p.slots.size() != meshes[p.mesh].faceEnd.size())) throw Truncated{};
        parts.push_back(std::move(p));
    }

    // Une seule matière pour toutes les faces d'une pièce exacte. Un maillage utilisé des deux façons est écrit deux fois.
    std::vector<Source> plain = meshes;
    for (Source& m : plain) m.faceEnd = {m.triangleCount};

    Writer w;
    Names objectNames, meshNames, groupNames, materialNames;
    using Element = std::pair<std::string, std::vector<Block>>;   // nom et blocs
    std::vector<Element> objects, geometries, materials;
    struct Placed { uint64_t address = 0; Vec lo{}, hi{}; };   // adresse 0 : maillage sans triangle
    std::map<std::pair<uint32_t, bool>, Placed> meshOf;
    Vec lo{1e30, 1e30, 1e30}, hi{-1e30, -1e30, -1e30};         // encombrement de l'ensemble, en mètres
    std::map<uint32_t, uint64_t> materialOf;
    std::vector<Group> groups(1);              // 0 : racine de la scène
    std::map<std::vector<std::string>, size_t> groupOf{{{}, 0}};
    static constexpr std::array<double, 12> kIdentity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    for (const Part& p : parts) {
        const auto addMesh = [&](const std::array<double, 12>& bake) {
            const Geometry g = geometry((p.slots.size() == 1 ? plain : meshes)[p.mesh], bake);
            if (g.cornerVert.empty()) return Placed{};
            const std::string name = meshNames.unique(p.name);
            geometries.emplace_back(name, meshBlocks(w, g, p.slots.size(), name));
            return Placed{geometries.back().second.front().address, g.lo, g.hi};
        };
        std::array<float, 3> t{};
        std::array<float, 4> q{1, 0, 0, 0};
        Placed mesh;
        std::array<double, 12> move = p.m;
        if (rigid(p.m, t, q)) {
            const std::pair<uint32_t, bool> key{p.mesh, p.slots.size() == 1};
            const auto it = meshOf.find(key);
            mesh = it != meshOf.end() ? it->second : meshOf[key] = addMesh(kIdentity);
        } else {   // miroir, échelle : dans la géométrie, l'objet reste simple
            t = {};
            q = {1, 0, 0, 0};
            mesh = addMesh(p.m);
            move = kIdentity;
        }
        if (!mesh.address) continue;
        for (int corner = 0; corner < 8; ++corner)
            for (size_t k = 0; k < 3; ++k) {
                double v = move[k * 4 + 3] * 0.001;
                for (size_t a = 0; a < 3; ++a) v += move[k * 4 + a] * (corner >> a & 1 ? mesh.hi : mesh.lo)[a];
                lo[k] = std::min(lo[k], v);
                hi[k] = std::max(hi[k], v);
            }
        std::string slots;
        for (const uint32_t k : p.slots) {
            uint64_t& material = materialOf[k];
            if (!material) {
                const std::string name = materialNames.unique(looks[k].name);
                std::vector<Block> b = materialBlocks(w, looks[k], name);
                material = b.front().address;
                materials.emplace_back(name, std::move(b));
            }
            put(slots, material);
        }
        const std::string name = objectNames.unique(p.name);
        std::vector<Block> all = w.clone(code('O', 'B'));
        Block& ob = all.front();
        w.name(ob, name);
        const auto at = [&](const char* f) { return w.offset("Object", f); };
        set(ob.data, at("data"), mesh.address);
        for (size_t k = 0; k < 3; ++k) set(ob.data, at("loc") + k * 4, t[k]);
        for (size_t k = 0; k < 4; ++k) set(ob.data, at("quat") + k * 4, q[k]);
        // Matrice calculée (par colonnes) : Blender la refait, d'autres lecteurs s'y fient.
        for (size_t l = 0; l < 3; ++l)
            for (size_t k = 0; k < 4; ++k) set(ob.data, at("obmat") + (k * 4 + l) * 4, float(move[l * 4 + k] * (k == 3 ? 0.001 : 1)));
        Block& mat = Writer::pointed(all, Writer::pointer(ob, at("mat")));
        mat.data = slots;
        mat.count = uint32_t(slots.size() / w.elementSize(mat.type));
        Block& bits = Writer::pointed(all, Writer::pointer(ob, at("matbits")));
        bits.data.assign((p.slots.size() + 3) / 4 * 4, '\1');   // matière de l'objet, pas du maillage
        bits.count = 1;
        set(ob.data, at("totcol"), int32_t(p.slots.size()));
        set(ob.data, at("actcol"), int32_t(1));
        std::vector<std::string> path;
        size_t group = 0;
        for (const std::string& g : p.groups) {
            path.push_back(g);
            const auto [it, fresh] = groupOf.try_emplace(path, groups.size());
            if (fresh) {
                Group n;
                n.name = groupNames.unique(g);
                n.address = w.address();
                groups[group].children.push_back(n.address);
                groups.push_back(std::move(n));
            }
            group = it->second;
        }
        groups[group].objects.push_back(ob.address);
        objects.emplace_back(name, std::move(all));
    }
    if (objects.empty()) throw std::string(tr("Aucune géométrie à exporter."));

    // Modèles de liens : une collection du modèle contient un objet et une sous-collection.
    const std::vector<Block>& model = w.model(code('G', 'R'));
    const Block& objectLink = Writer::pointed(model, Writer::pointer(model.front(), w.offset("Collection", "gobject")));
    const Block& childLink = Writer::pointed(model, Writer::pointer(model.front(), w.offset("Collection", "children")));

    out = "BLENDER-v400";
    const auto write = [&](const std::vector<Block>& g) { for (const Block& b : g) Writer::write(out, b); };
    write(w.model(code('G', 'L', 'O', 'B')));
    write(w.model(code('W', 'M')));
    write(w.model(code('W', 'S')));
    // Vues 3D centrées sur l'ensemble : une petite pièce serait sinon un point invisible dans une scène en mètres.
    std::vector<Block> screens = w.model(code('S', 'N'));
    const Vec size = minus(hi, lo);
    const double distance = std::max(1.5 * std::sqrt(dot(size, size)), 1e-4);
    const uint32_t view = w.typeOf("View3D"), region = w.typeOf("RegionView3D");
    for (Block& b : screens) {
        if (b.type == view) {
            set(b.data, w.offset("View3D", "near"), float(std::min(0.01, distance / 1000)));
            set(b.data, w.offset("View3D", "far"), float(std::max(1000.0, distance * 100)));
        } else if (b.type == region) {
            for (size_t k = 0; k < 3; ++k) set(b.data, w.offset("RegionView3D", "ofs") + k * 4, float(-(lo[k] + hi[k]) / 2));
            set(b.data, w.offset("RegionView3D", "dist"), float(distance));
        }
    }
    write(screens);
    std::vector<Block> scene = w.model(code('S', 'C'));
    Block& root = Writer::pointed(scene, Writer::pointer(scene.front(), w.offset("Scene", "master_collection")));
    std::vector<Block> rootLinks = links(w, root, "CollectionObject", "gobject", objectLink, groups[0].objects);
    const std::vector<Block> rootChildren = links(w, root, "CollectionChild", "children", childLink, groups[0].children);
    write(scene);
    write(rootLinks);
    write(rootChildren);
    std::sort(groups.begin() + 1, groups.end(), [](const Group& a, const Group& b) { return a.name < b.name; });
    for (size_t i = 1; i < groups.size(); ++i) {
        Block b = model.front();
        b.address = groups[i].address;
        w.name(b, groups[i].name);
        const std::vector<Block> o = links(w, b, "CollectionObject", "gobject", objectLink, groups[i].objects);
        const std::vector<Block> k = links(w, b, "CollectionChild", "children", childLink, groups[i].children);
        Writer::write(out, b);
        write(o);
        write(k);
    }
    for (std::vector<Element>* list : {&objects, &geometries, &materials}) {   // Blender range ses éléments par nom
        std::sort(list->begin(), list->end(), [](const Element& a, const Element& b) { return a.first < b.first; });
        for (const Element& e : *list) write(e.second);
    }
    write(w.model(code('D', 'N', 'A', '1')));
    write(w.model(kEnd));
}

} // namespace

std::string toBlend(std::string_view mesh, std::string& out) {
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
    } catch (const FormatError& e) {   // modèle interne abîmé : ne doit pas arriver
        out.clear();
        return e.what;
    } catch (const std::exception& e) {
        out.clear();
        return e.what();
    }
}

} // namespace blend
