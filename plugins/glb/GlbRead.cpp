#include "GlbRead.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <unordered_map>

#include "Text.h"

namespace glb {
namespace {

struct Damaged {};

// ---------------------------------------------------------------- JSON

struct Json {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    double number = 0;
    std::string text;
    std::vector<Json> items;                 // tableau ; objet : valeurs, dans l'ordre de keys
    std::vector<std::string> keys;

    static const Json& none() { static const Json j; return j; }
    const Json& operator[](std::string_view key) const {
        for (size_t i = 0; i < keys.size(); ++i) if (keys[i] == key) return items[i];
        return none();
    }
    const Json& at(size_t i) const { return type == Array && i < items.size() ? items[i] : none(); }
    size_t size() const { return type == Array ? items.size() : 0; }
    bool has() const { return type != Null; }
    double real(double fallback) const { return type == Number ? number : fallback; }
    // Rang ou taille ; SIZE_MAX si absent, erreur si négatif ou non entier.
    size_t index(size_t fallback = SIZE_MAX) const {
        if (type == Null) return fallback;
        if (type != Number || !(number >= 0) || number > 4e15 || number != std::floor(number)) throw Damaged{};
        return size_t(number);
    }
};

class Parser {
public:
    explicit Parser(std::string_view s) : m_s(s) {}
    Json document() {
        Json j = value(0);
        space();
        if (m_at < m_s.size() && m_s[m_at] != '\0') throw Damaged{};
        return j;
    }

private:
    std::string_view m_s;
    size_t m_at = 0;

    void space() { while (m_at < m_s.size() && (m_s[m_at] == ' ' || m_s[m_at] == '\n' || m_s[m_at] == '\r' || m_s[m_at] == '\t')) ++m_at; }
    char peek() { space(); return m_at < m_s.size() ? m_s[m_at] : '\0'; }
    void expect(char c) { if (peek() != c) throw Damaged{}; ++m_at; }
    bool word(std::string_view w) {
        if (m_s.substr(m_at, w.size()) != w) return false;
        m_at += w.size();
        return true;
    }
    unsigned hex4() {
        if (m_at + 4 > m_s.size()) throw Damaged{};
        unsigned v = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = m_s[m_at++];
            const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (d < 0) throw Damaged{};
            v = v << 4 | unsigned(d);
        }
        return v;
    }
    std::string string() {
        expect('"');
        std::string r;
        for (;;) {
            if (m_at >= m_s.size()) throw Damaged{};
            const char c = m_s[m_at++];
            if (c == '"') return r;
            if (c != '\\') { r += c; continue; }
            if (m_at >= m_s.size()) throw Damaged{};
            const char e = m_s[m_at++];
            switch (e) {
            case 'b': r += '\b'; break;
            case 'f': r += '\f'; break;
            case 'n': r += '\n'; break;
            case 'r': r += '\r'; break;
            case 't': r += '\t'; break;
            case 'u': {
                unsigned u = hex4();
                if (u >= 0xD800 && u < 0xDC00 && m_s.substr(m_at, 2) == "\\u") {
                    m_at += 2;
                    const unsigned low = hex4();
                    u = low >= 0xDC00 && low < 0xE000 ? 0x10000 + ((u - 0xD800) << 10) + (low - 0xDC00) : 0xFFFD;
                }
                if (u >= 0xD800 && u < 0xE000) u = 0xFFFD;
                if (u < 0x80) r += char(u);
                else if (u < 0x800) { r += char(0xC0 | u >> 6); r += char(0x80 | (u & 63)); }
                else if (u < 0x10000) { r += char(0xE0 | u >> 12); r += char(0x80 | (u >> 6 & 63)); r += char(0x80 | (u & 63)); }
                else { r += char(0xF0 | u >> 18); r += char(0x80 | (u >> 12 & 63)); r += char(0x80 | (u >> 6 & 63)); r += char(0x80 | (u & 63)); }
                break;
            }
            default: r += e;
            }
        }
    }
    // Indépendant de la langue du système (strtod suit la virgule locale).
    double number() {
        const auto digit = [&] { return m_at < m_s.size() && m_s[m_at] >= '0' && m_s[m_at] <= '9'; };
        bool negative = false;
        if (m_s[m_at] == '-') { negative = true; ++m_at; }
        if (!digit()) throw Damaged{};
        double mantissa = 0;
        int exponent = 0;
        while (digit()) mantissa = mantissa * 10 + (m_s[m_at++] - '0');
        if (m_at < m_s.size() && m_s[m_at] == '.') {
            ++m_at;
            for (; digit(); ++m_at)
                if (exponent > -40) { mantissa = mantissa * 10 + (m_s[m_at] - '0'); --exponent; }
        }
        if (m_at < m_s.size() && (m_s[m_at] == 'e' || m_s[m_at] == 'E')) {
            ++m_at;
            bool minus = false;
            if (m_at < m_s.size() && (m_s[m_at] == '+' || m_s[m_at] == '-')) minus = m_s[m_at++] == '-';
            if (!digit()) throw Damaged{};
            int e = 0;
            for (; digit(); ++m_at) e = std::min(e * 10 + (m_s[m_at] - '0'), 1000);
            exponent += minus ? -e : e;
        }
        const double v = exponent < 0 ? mantissa / std::pow(10.0, -exponent) : mantissa * std::pow(10.0, exponent);
        return negative ? -v : v;
    }
    Json value(int depth) {
        if (depth > 200) throw Damaged{};
        Json j;
        const char c = peek();
        if (c == '{') {
            ++m_at;
            j.type = Json::Object;
            if (peek() == '}') { ++m_at; return j; }
            for (;;) {
                space();
                j.keys.push_back(string());
                expect(':');
                j.items.push_back(value(depth + 1));
                if (peek() == ',') { ++m_at; continue; }
                expect('}');
                return j;
            }
        }
        if (c == '[') {
            ++m_at;
            j.type = Json::Array;
            if (peek() == ']') { ++m_at; return j; }
            for (;;) {
                j.items.push_back(value(depth + 1));
                if (peek() == ',') { ++m_at; continue; }
                expect(']');
                return j;
            }
        }
        if (c == '"') { j.type = Json::String; j.text = string(); return j; }
        if (word("true")) { j.type = Json::Bool; j.number = 1; return j; }
        if (word("false")) { j.type = Json::Bool; return j; }
        if (word("null")) return j;
        if (c == '-' || (c >= '0' && c <= '9')) { j.type = Json::Number; j.number = number(); return j; }
        throw Damaged{};
    }
};

// ---------------------------------------------------------------- données

uint32_t u32(std::string_view d, size_t at) {
    if (at > d.size() || d.size() - at < 4) throw Damaged{};
    uint32_t v;
    std::memcpy(&v, d.data() + at, 4);   // x86-64 et ARM64 : petit-boutistes
    return v;
}

std::string base64(std::string_view s) {
    std::string r;
    uint32_t bits = 0;
    int n = 0;
    for (const char c : s) {
        const int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (v < 0) { if (c == '=') break; throw Damaged{}; }
        bits = bits << 6 | uint32_t(v);
        if ((n += 6) >= 8) r += char(bits >> (n -= 8) & 255);
    }
    return r;
}

std::string percent(const std::string& s) {   // « %20 » -> espace
    std::string r;
    const auto hex = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && hex(s[i + 1]) >= 0 && hex(s[i + 2]) >= 0) { r += char(hex(s[i + 1]) * 16 + hex(s[i + 2])); i += 2; }
        else r += s[i];
    }
    return r;
}

using Matrix = std::array<double, 16>;   // par colonnes, comme dans glTF

Matrix multiply(const Matrix& a, const Matrix& b) {
    Matrix m{};
    for (size_t c = 0; c < 4; ++c)
        for (size_t r = 0; r < 4; ++r)
            for (size_t k = 0; k < 4; ++k) m[c * 4 + r] += a[k * 4 + r] * b[c * 4 + k];
    return m;
}

Matrix placement(const Json& node) {
    Matrix m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (const Json& j = node["matrix"]; j.size() == 16) {
        for (size_t i = 0; i < 16; ++i) m[i] = j.at(i).real(0);
        return m;
    }
    const Json &t = node["translation"], &q = node["rotation"], &s = node["scale"];
    double x = q.at(0).real(0), y = q.at(1).real(0), z = q.at(2).real(0), w = q.at(3).real(1);
    const double n = std::sqrt(x * x + y * y + z * z + w * w);
    if (n > 0) { x /= n; y /= n; z /= n; w /= n; }
    const double r[9] = {1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 2 * (x * y - z * w), 1 - 2 * (x * x + z * z),
                         2 * (y * z + x * w), 2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)};
    for (size_t c = 0; c < 3; ++c) {
        for (size_t l = 0; l < 3; ++l) m[c * 4 + l] = r[c * 3 + l] * s.at(c).real(1);
        m[12 + c] = t.at(c).real(0);
    }
    return m;
}

constexpr Matrix kIdentity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

class Reader {
public:
    Reader(const Json& root, std::string_view chunk, const std::function<bool(const std::string&, std::string&)>& load, Scene& out)
        : m_root(root), m_chunk(chunk), m_load(load), m_out(out) {}

    void read() {
        const std::string version = m_root["asset"]["version"].text;
        if (version.empty() || version[0] != '2') throw std::string(trf("Version de glTF non lue (%1) : seule la 2.0 l'est.", {version.empty() ? "?" : version}));
        for (const Json& e : m_root["extensionsRequired"].items)
            if (e.text == "KHR_draco_mesh_compression" || e.text == "EXT_meshopt_compression" || e.text == "KHR_meshopt_compression")
                throw std::string(trf("Fichier compressé (%1), non lu : ouvrez-le dans Blender et réexportez-le sans compression.", {e.text}));
        for (const Json& b : m_root["buffers"].items) m_buffers.push_back(buffer(b));
        m_names = names();
        m_world.assign(m_root["nodes"].size(), kIdentity);
        for (const Json& m : m_root["materials"].items) m_out.looks.push_back(look(m));
        const Json& scenes = m_root["scenes"];
        const Json& nodes = m_root["nodes"];
        if (scenes.size()) {
            for (const Json& n : scenes.at(m_root["scene"].index(0))["nodes"].items) node(n.index(), kIdentity, {}, 0);
        } else {   // sans scène : tous les nœuds qui ne sont l'enfant d'aucun autre
            std::set<size_t> children;
            for (const Json& n : nodes.items) for (const Json& c : n["children"].items) children.insert(c.index());
            for (size_t i = 0; i < nodes.size(); ++i) if (!children.count(i)) node(i, kIdentity, {}, 0);
        }
        // Maillages articulés : après la mise en place de tous les os.
        for (const auto& [i, path] : m_skinned) mesh(m_root["meshes"].at(m_root["nodes"].at(i)["mesh"].index()), kIdentity, m_names[i], path, bones(m_root["nodes"].at(i)["skin"].index()));
        if (m_out.pieces.empty()) throw std::string(tr("Aucune géométrie dans ce fichier glTF."));
        const auto note = [&](bool on, const char* text) { if (on) m_out.warning += (m_out.warning.empty() ? "" : " ") + tr(text); };
        note(m_root["textures"].size() > 0, "Textures non chargées : couleurs et matières seulement.");
        note(m_root["skins"].size() > 0, "Personnage articulé : affiché dans sa pose de départ.");
        note(m_skipped, "Points et lignes ignorés.");
    }

private:
    const Json& m_root;
    std::string_view m_chunk;
    const std::function<bool(const std::string&, std::string&)>& m_load;
    Scene& m_out;
    std::vector<std::string> m_buffers;
    std::vector<std::string> m_names;
    std::set<size_t> m_seen;
    std::vector<Matrix> m_world;   // position de chaque nœud dans la scène
    std::vector<std::pair<size_t, std::vector<std::string>>> m_skinned;
    bool m_skipped = false;
    size_t m_default = SIZE_MAX;

    std::string_view data(size_t i) const {
        if (i >= m_buffers.size()) throw Damaged{};
        return m_root["buffers"].at(i)["uri"].has() ? std::string_view(m_buffers[i]) : m_chunk;
    }

    std::string buffer(const Json& b) const {
        const std::string& uri = b["uri"].text;
        if (uri.empty()) return {};
        if (uri.compare(0, 5, "data:") == 0) {
            const size_t comma = uri.find(";base64,");
            if (comma == std::string::npos) throw Damaged{};
            return base64(std::string_view(uri).substr(comma + 8));
        }
        // Fichier à côté du .gltf seulement : ni chemin absolu, ni remontée, ni adresse internet.
        const std::string file = percent(uri);
        std::string d;
        if (file.find(':') != std::string::npos || file[0] == '/' || file[0] == '\\' || file.find("..") != std::string::npos || !m_load(file, d))
            throw std::string(trf("Fichier « %1 » introuvable à côté du .gltf.", {file}));
        return d;
    }

    // Noms des nœuds : celui du nœud, sinon de son maillage.
    std::vector<std::string> names() const {
        std::vector<std::string> v;
        const Json& nodes = m_root["nodes"];
        for (size_t i = 0; i < nodes.size(); ++i) {
            const Json& n = nodes.at(i);
            std::string s = n["name"].text;
            if (s.empty() && n["mesh"].has()) s = m_root["meshes"].at(n["mesh"].index())["name"].text;
            v.push_back(s.empty() ? tr("Objet") + " " + std::to_string(i + 1) : s);
        }
        return v;
    }

    static Look look(const Json& m) {
        const Json& p = m["pbrMetallicRoughness"];
        const Json& e = m["extensions"];
        const auto unit = [](double v) { return float(v >= 0 ? std::min(v, 1.0) : 0.0); };
        Look l;
        l.name = m["name"].text.empty() ? "glTF" : m["name"].text;
        for (size_t k = 0; k < 4; ++k) l.v[k] = unit(p["baseColorFactor"].at(k).real(1));
        l.v[4] = unit(p["metallicFactor"].real(1));
        l.v[5] = unit(p["roughnessFactor"].real(1));
        // Métal et rugosité donnés par une texture, non lue : une valeur moyenne plutôt que « tout métal ».
        if (p["metallicRoughnessTexture"].has()) { l.v[4] = std::min(l.v[4], 0.0f); l.v[5] = std::min(l.v[5], 0.6f); }
        if (m["alphaMode"].text != "BLEND") l.v[3] = 1;
        if (const double t = e["KHR_materials_transmission"]["transmissionFactor"].real(0); t > 0) l.v[3] = std::min(l.v[3], unit(1 - 0.75 * t));   // verre
        l.v[6] = unit(e["KHR_materials_clearcoat"]["clearcoatFactor"].real(0));
        return l;
    }

    size_t materialOf(const Json& primitive) {
        const size_t i = primitive["material"].index();
        if (i < m_root["materials"].size()) return i;
        if (m_default == SIZE_MAX) {
            m_default = m_out.looks.size();
            m_out.looks.push_back({"glTF", {0.46f, 0.49f, 0.54f, 1, 0, 0.6f, 0}});
        }
        return m_default;
    }

    struct Accessor {
        std::string_view d;
        size_t count = 0, stride = 0, at = 0, type = 0;
        bool normalized = false;
    };

    std::string_view view(const Json& v) const {
        const std::string_view d = data(v["buffer"].index());
        const size_t from = v["byteOffset"].index(0), n = v["byteLength"].index();
        if (from > d.size() || n > d.size() - from) throw Damaged{};
        return d.substr(from, n);
    }

    static size_t sizeOf(size_t type) {
        switch (type) {
        case 5120: case 5121: return 1;
        case 5122: case 5123: return 2;
        case 5125: case 5126: return 4;
        default: throw Damaged{};
        }
    }

    Accessor accessor(size_t i, size_t components) const {
        const Json& a = m_root["accessors"].at(i);
        if (!a.has() || a["type"].text != (components == 1 ? "SCALAR" : components == 3 ? "VEC3" : components == 4 ? "VEC4" : "MAT4")) throw Damaged{};
        if (a["sparse"].has()) throw std::string(tr("Données glTF « sparse » non lues."));
        const Json& v = m_root["bufferViews"].at(a["bufferView"].index());
        if (!v.has()) throw Damaged{};
        Accessor r;
        r.d = view(v);
        r.count = a["count"].index(0);
        r.type = a["componentType"].index();
        r.normalized = a["normalized"].number != 0;
        const size_t element = sizeOf(r.type) * components;
        r.stride = v["byteStride"].index(element);
        r.at = a["byteOffset"].index(0);
        if (r.stride < element) throw Damaged{};
        if (r.count && (r.at > r.d.size() || r.d.size() - r.at < element || (r.d.size() - r.at - element) / r.stride < r.count - 1)) throw Damaged{};
        return r;
    }

    static double component(const Accessor& a, size_t i, size_t c) {
        const char* p = a.d.data() + a.at + i * a.stride + c * sizeOf(a.type);
        const auto get = [&](auto v) { std::memcpy(&v, p, sizeof v); return double(v); };
        switch (a.type) {
        case 5120: { const double v = get(int8_t{}); return a.normalized ? std::max(v / 127, -1.0) : v; }
        case 5121: { const double v = get(uint8_t{}); return a.normalized ? v / 255 : v; }
        case 5122: { const double v = get(int16_t{}); return a.normalized ? std::max(v / 32767, -1.0) : v; }
        case 5123: { const double v = get(uint16_t{}); return a.normalized ? v / 65535 : v; }
        case 5125: return get(uint32_t{});
        default: return get(float{});
        }
    }

    void node(size_t i, const Matrix& parent, const std::vector<std::string>& path, int depth) {
        const Json& n = m_root["nodes"].at(i);
        if (!n.has() || depth > 500 || !m_seen.insert(i).second) throw Damaged{};
        const Matrix m = multiply(parent, placement(n));
        m_world[i] = m;
        if (n["mesh"].has() && n["skin"].has()) m_skinned.emplace_back(i, path);
        else if (n["mesh"].has()) mesh(m_root["meshes"].at(n["mesh"].index()), m, m_names[i], path, {});
        const Json& children = n["children"];
        if (!children.size()) return;
        std::vector<std::string> inner = path;
        inner.push_back(m_names[i]);
        for (const Json& c : children.items) node(c.index(), m, inner, depth + 1);
    }

    // Déplacement donné par chaque os, dans la pose de départ.
    std::vector<Matrix> bones(size_t skin) const {
        const Json& s = m_root["skins"].at(skin);
        std::vector<Matrix> v;
        for (const Json& j : s["joints"].items) {
            if (j.index() >= m_world.size()) throw Damaged{};
            v.push_back(m_world[j.index()]);
        }
        if (s["inverseBindMatrices"].has()) {
            const Accessor a = accessor(s["inverseBindMatrices"].index(), 16);
            if (a.count < v.size()) throw Damaged{};
            for (size_t i = 0; i < v.size(); ++i) {
                Matrix b;
                for (size_t c = 0; c < 16; ++c) b[c] = component(a, i, c);
                v[i] = multiply(v[i], b);
            }
        }
        return v;
    }

    void mesh(const Json& j, const Matrix& m, const std::string& name, const std::vector<std::string>& path, const std::vector<Matrix>& skin) {
        const bool mirrored = m[0] * (m[5] * m[10] - m[6] * m[9]) - m[4] * (m[1] * m[10] - m[2] * m[9]) + m[8] * (m[1] * m[6] - m[2] * m[5]) < 0;
        Piece piece;
        piece.name = name;
        piece.assembly = path;
        // Sommets confondus réunis : glTF les dédouble aux arêtes vives et aux coutures de texture.
        struct Hash {
            size_t operator()(const std::array<float, 3>& p) const {
                size_t h = 0;
                for (const float v : p) h = h * 1000003u ^ std::hash<float>{}(v);
                return h;
            }
        };
        std::unordered_map<std::array<float, 3>, int, Hash> welded;
        std::map<size_t, std::vector<std::array<int, 3>>> byLook;
        for (const Json& p : j["primitives"].items) {
            const size_t mode = p["mode"].index(4);
            if (mode < 4) { m_skipped = true; continue; }
            if (mode > 6) throw Damaged{};
            if (p["extensions"]["KHR_draco_mesh_compression"].has() && !m_root["accessors"].at(p["attributes"]["POSITION"].index())["bufferView"].has())
                throw std::string(trf("Fichier compressé (%1), non lu : ouvrez-le dans Blender et réexportez-le sans compression.", {"KHR_draco_mesh_compression"}));
            const Accessor a = accessor(p["attributes"]["POSITION"].index(), 3);
            std::vector<int> id(a.count);
            Accessor joints, weights;
            const bool skinned = !skin.empty() && p["attributes"]["JOINTS_0"].has() && p["attributes"]["WEIGHTS_0"].has();
            if (skinned) {
                joints = accessor(p["attributes"]["JOINTS_0"].index(), 4);
                weights = accessor(p["attributes"]["WEIGHTS_0"].index(), 4);
                if (joints.count < a.count || weights.count < a.count) throw Damaged{};
            }
            for (size_t i = 0; i < a.count; ++i) {
                double x = component(a, i, 0), y = component(a, i, 1), z = component(a, i, 2);
                if (skinned) {
                    double moved[3]{}, total = 0;
                    for (size_t k = 0; k < 4; ++k) {
                        const double w = component(weights, i, k), bone = component(joints, i, k);
                        if (!(w > 0)) continue;
                        if (!(bone >= 0) || size_t(bone) >= skin.size()) throw Damaged{};
                        const Matrix& b = skin[size_t(bone)];
                        for (size_t r = 0; r < 3; ++r) moved[r] += w * (b[r] * x + b[4 + r] * y + b[8 + r] * z + b[12 + r]);
                        total += w;
                    }
                    if (total > 0) { x = moved[0] / total; y = moved[1] / total; z = moved[2] / total; }
                }
                const auto row = [&](size_t r) { return (m[r] * x + m[4 + r] * y + m[8 + r] * z + m[12 + r]) * 1000; };
                const std::array<double, 3> q{row(0), -row(2), row(1)};   // m, Y vers le haut -> mm, Z vers le haut
                for (const double v : q) if (!std::isfinite(v) || std::abs(v) > 1e12) throw Damaged{};
                const auto [it, fresh] = welded.try_emplace({float(q[0]) + 0.f, float(q[1]) + 0.f, float(q[2]) + 0.f}, int(piece.nodes.size()));
                if (fresh) piece.nodes.push_back(q);
                id[i] = it->second;
            }
            std::vector<int> order;
            if (p["indices"].has()) {
                const Accessor k = accessor(p["indices"].index(), 1);
                if (k.type == 5126) throw Damaged{};
                order.reserve(k.count);
                for (size_t i = 0; i < k.count; ++i) {
                    const double v = component(k, i, 0);
                    if (!(v >= 0) || size_t(v) >= id.size()) throw Damaged{};
                    order.push_back(id[size_t(v)]);
                }
            } else {
                order = id;
            }
            auto& out = byLook[materialOf(p)];
            const auto add = [&](int t0, int t1, int t2) {
                if (t0 == t1 || t1 == t2 || t2 == t0) return;
                if (mirrored) std::swap(t1, t2);
                out.push_back({t0, t1, t2});
            };
            if (mode == 4) for (size_t i = 0; i + 2 < order.size(); i += 3) add(order[i], order[i + 1], order[i + 2]);
            else if (mode == 5) for (size_t i = 0; i + 2 < order.size(); ++i) add(order[i], order[i + 1 + i % 2], order[i + 2 - i % 2]);
            else for (size_t i = 1; i + 1 < order.size(); ++i) add(order[0], order[i], order[i + 1]);
        }
        for (auto& [look, tris] : byLook) {
            if (tris.empty()) continue;
            piece.runs.emplace_back(look, tris.size());
            piece.triangles.insert(piece.triangles.end(), tris.begin(), tris.end());
        }
        if (!piece.triangles.empty()) m_out.pieces.push_back(std::move(piece));
    }
};

template <typename T>
void put(std::string& s, T v) {
    char b[sizeof(T)];
    std::memcpy(b, &v, sizeof(T));
    s.append(b, sizeof(T));
}
void putText(std::string& s, const std::string& v) { put(s, uint32_t(v.size())); s += v; }

} // namespace

std::string readGltf(std::string_view d, const std::function<bool(const std::string&, std::string&)>& load, Scene& out) {
    out = {};
    try {
        std::string_view json = d, chunk;
        if (d.substr(0, 4) == "glTF") {
            if (u32(d, 4) != 2) throw std::string(trf("Version de glTF non lue (%1) : seule la 2.0 l'est.", {std::to_string(u32(d, 4))}));
            json = {};
            for (size_t p = 12; p + 8 <= d.size();) {
                const size_t n = u32(d, p);
                const uint32_t type = u32(d, p + 4);
                p += 8;
                if (n > d.size() - p) throw Damaged{};
                if (type == 0x4E4F534A && json.empty()) json = d.substr(p, n);
                else if (type == 0x004E4942 && chunk.empty()) chunk = d.substr(p, n);
                p += n;
            }
        } else if (d.substr(0, 3) == "\xEF\xBB\xBF") {
            json = d.substr(3);
        }
        const Json root = Parser(json).document();
        if (root.type != Json::Object) throw Damaged{};
        Reader(root, chunk, load, out).read();
        return {};
    } catch (const Damaged&) {
        out = {};
        return tr("Fichier glTF illisible ou abîmé.");
    } catch (const std::string& message) {
        out = {};
        return message;
    } catch (const std::exception& e) {
        out = {};
        return e.what();
    }
}

std::string toMesh(const Scene& scene) {
    std::string s = "VLMESH03";
    putText(s, scene.warning);
    put(s, uint32_t(scene.looks.size()));
    for (const Look& l : scene.looks) {
        putText(s, l.name);
        for (const float v : l.v) put(s, v);
    }
    put(s, uint32_t(scene.pieces.size()));
    for (const Piece& p : scene.pieces) {
        putText(s, p.name);
        put(s, uint32_t(p.assembly.size()));
        for (const std::string& g : p.assembly) putText(s, g);
        put(s, uint32_t(p.nodes.size()));
        for (const auto& n : p.nodes) for (const double c : n) put(s, c);
        put(s, uint32_t(p.triangles.size()));
        for (const auto& t : p.triangles) for (const int i : t) put(s, uint32_t(i));
        put(s, uint32_t(p.runs.size()));
        for (const auto& [look, n] : p.runs) { put(s, uint32_t(look)); put(s, uint32_t(n)); }
    }
    return s;
}

} // namespace glb
