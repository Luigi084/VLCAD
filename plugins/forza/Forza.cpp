// Lecture des modèles ForzaTech (.carbin, .modelbin).
//
// Les structures de fichiers viennent de « ForzaTech extraction tools » de Doliman100 (GNU GPL v3),
// https://github.com/Doliman100/ForzaTech-extraction-tools (scripts/carbin_importer.py, modelbin_importer.py),
// portées en C++ en décembre 2026. Ce plugin est donc une œuvre dérivée sous GNU GPL v3 : il ne peut pas être distribué
// sous une autre licence sans l'accord de Doliman100.
#include "Forza.h"
#include "Text.h"

#include <algorithm>
#include <atomic>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string_view>
#include <thread>
#include <unordered_map>

namespace forza {
namespace {

namespace fs = std::filesystem;

struct FormatError {
    std::string what;
};

// ---------------------------------------------------------------- lecture binaire (petit-boutiste)

class Reader {
public:
    explicit Reader(std::string_view d) : m_d(d) {}
    void skip(uint64_t n) { m_pos += n; }   // la prochaine lecture vérifie les limites
    std::string_view bytes(uint64_t n) {
        if (m_pos > m_d.size() || n > m_d.size() - m_pos) throw FormatError{tr("données tronquées")};
        const auto s = m_d.substr(size_t(m_pos), size_t(n));
        m_pos += n;
        return s;
    }
    template <typename T>
    T get() {
        const std::string_view s = bytes(sizeof(T));
        std::array<char, sizeof(T)> raw{};
        std::copy(s.begin(), s.end(), raw.begin());
        T v;
        std::memcpy(&v, raw.data(), sizeof(T));   // x86-64 et ARM64 : petit-boutistes
        return v;
    }
    uint8_t u8() { return get<uint8_t>(); }
    uint16_t u16() { return get<uint16_t>(); }
    int16_t s16() { return get<int16_t>(); }
    uint32_t u32() { return get<uint32_t>(); }
    int32_t s32() { return get<int32_t>(); }
    float f32() { return get<float>(); }
    std::string str() { return std::string(bytes(u32())); }

private:
    std::string_view m_d;
    uint64_t m_pos = 0;
};

std::string_view slice(std::string_view d, uint64_t from, uint64_t n) {
    if (from > d.size() || n > d.size() - from) throw FormatError{tr("données tronquées")};
    return d.substr(size_t(from), size_t(n));
}

float half(uint16_t h) {
    const int e = (h >> 10) & 31, m = h & 1023;
    const float v = e == 0 ? std::ldexp(float(m), -24) : e == 31 ? 0.0f : std::ldexp(float(m + 1024), e - 25);
    return h & 0x8000 ? -v : v;
}

// ---------------------------------------------------------------- matrices (vecteur ligne : p' = p · M)

using Matrix = std::array<std::array<double, 4>, 4>;

Matrix identity() {
    Matrix m{};
    for (size_t i = 0; i < 4; ++i) m[i][i] = 1;
    return m;
}

Matrix multiply(const Matrix& a, const Matrix& b) {
    Matrix c{};
    for (size_t i = 0; i < 4; ++i)
        for (size_t j = 0; j < 4; ++j)
            for (size_t k = 0; k < 4; ++k) c[i][j] += a[i][k] * b[k][j];
    return c;
}

double determinant(const Matrix& m) {
    return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
           m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
}

Matrix readMatrix(Reader& r) {
    Matrix m{};
    for (auto& row : m)
        for (double& v : row) v = double(r.f32());
    return m;
}

// ---------------------------------------------------------------- .modelbin

constexpr uint32_t tag(const char (&s)[5]) {
    return uint32_t(uint8_t(s[0])) << 24 | uint32_t(uint8_t(s[1])) << 16 | uint32_t(uint8_t(s[2])) << 8 | uint8_t(s[3]);
}

struct Blob {
    int major = 0, minor = 0;
    std::map<uint32_t, std::string_view> metadata;
    std::string_view data;
    bool atLeast(int a, int b) const { return major > a || (major == a && minor >= b); }
    int32_t id() const {
        const auto it = metadata.find(tag("Id  "));
        if (it == metadata.end()) throw FormatError{tr("tampon sans identifiant")};
        return Reader(it->second).s32();
    }
};

std::map<uint32_t, std::vector<Blob>> readBundle(std::string_view d) {
    Reader r(d);
    if (d.size() < 4 || r.u32() != tag("Grub")) throw FormatError{tr("ce n'est pas un modèle ForzaTech")};
    const int major = r.u8(), minor = r.u8();
    uint32_t count = r.u16();
    r.skip(8);
    if (major > 1 || (major == 1 && minor >= 1)) count = r.u32();
    std::map<uint32_t, std::vector<Blob>> blobs;
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t t = r.u32();
        Blob b;
        b.major = r.u8();
        b.minor = r.u8();
        const uint32_t nbMeta = r.u16();
        const uint64_t metaAt = r.u32();
        const uint64_t dataAt = r.u32();
        const uint64_t dataSize = r.u32();
        r.skip(4);
        for (uint32_t k = 0; k < nbMeta; ++k) {
            const uint64_t at = metaAt + k * 8;
            Reader m(slice(d, at, 8));
            const uint32_t mt = m.u32();
            const uint32_t size = m.u16() >> 4;   // 4 bits de version, 12 de taille
            const uint32_t off = m.u16();         // compté depuis cette entrée
            b.metadata[mt] = slice(d, at + off, size);
        }
        b.data = slice(d, dataAt, dataSize);
        blobs[t].push_back(std::move(b));
    }
    return blobs;
}

struct Buffer {
    uint32_t stride = 0, format = 0;
    std::string_view data;
};

Buffer readBuffer(const Blob& b) {
    Reader r(b.data);
    Buffer v;
    r.skip(4);
    const uint32_t size = r.u32();
    v.stride = r.u16();
    r.skip(2);
    if (b.atLeast(1, 0)) {
        v.format = r.u32();
        v.data = slice(b.data, 16, size);
    } else {
        v.data = slice(b.data, 12, size);
    }
    return v;
}

struct Element {
    std::string semantic;
    uint32_t index = 0, slot = 0, format = 0;
};

std::vector<Element> readLayout(const Blob& b) {
    Reader r(b.data);
    std::vector<std::string> names(r.u16());
    for (std::string& n : names) n = r.str();
    std::vector<Element> v(r.u16());
    for (Element& e : v) {
        const size_t k = r.u16();
        if (k >= names.size()) throw FormatError{tr("description des sommets invalide")};
        e.semantic = names[k];
        e.index = r.u16();
        e.slot = r.u16();
        r.skip(2);
        e.format = r.u32();
        r.skip(8);
    }
    return v;
}

// Taille d'un élément de sommet (codes DXGI_FORMAT).
uint32_t formatSize(uint32_t f) {
    switch (f) {
        case 2: return 16;
        case 6: return 12;
        case 10: case 11: case 13: case 16: return 8;
        case 24: case 28: case 30: case 31: case 34: case 35: case 37: case 41: case 42: return 4;
        default: throw FormatError{trf("format de sommet inconnu (%1)", {std::to_string(f)})};
    }
}

struct VertexStream {
    int32_t buffer = 0, slot = 0, offset = 0;
};

struct Mesh {
    int16_t bone = 0, material = -1;
    uint16_t lods = 0, pass = 0;
    uint32_t morphs = 0;
    int32_t firstIndex = 0, baseVertex = 0, morphBuffer = -1;
    uint32_t indexCount = 0, layout = 0;
    std::vector<VertexStream> streams;
    std::array<double, 3> scale{1, 1, 1}, translate{0, 0, 0};
};

Mesh readMesh(const Blob& b) {
    Reader r(b.data);
    Mesh m;
    if (b.atLeast(1, 13)) r.skip(4);
    m.material = r.s16();
    if (b.atLeast(1, 9)) {
        m.material = r.s16();
        r.skip(4);
    }
    m.bone = r.s16();
    m.lods = r.u16();
    r.skip(2);
    m.pass = r.u16();
    r.skip(1);
    if (b.atLeast(1, 2)) {
        r.skip(1);
        m.morphs = b.atLeast(1, 10) ? r.u32() : r.u8();
    }
    if (b.atLeast(1, 3)) r.skip(1);
    r.skip(3 + 4 + 4);                  // … tampon d'indices (un seul par fichier)
    m.firstIndex = r.s32();
    m.baseVertex = r.s32();
    m.indexCount = r.u32();
    r.skip(4);
    if (b.atLeast(1, 6)) {
        r.skip(8);
        if (b.atLeast(1, 11)) r.skip(4 * uint64_t(r.u32()));
    }
    m.layout = r.u32();
    const uint32_t nbStreams = r.u32();
    for (uint32_t i = 0; i < nbStreams; ++i) {
        VertexStream s;
        s.buffer = r.s32();
        s.slot = r.s32();
        r.skip(4);
        s.offset = r.s32();
        if (b.atLeast(1, 12)) r.skip(4);
        m.streams.push_back(s);
    }
    if (b.atLeast(1, 4)) {
        m.morphBuffer = r.s32();
        r.skip(4);
    }
    r.skip(4);          // nombre de tampons de constantes (toujours 0)
    if (b.atLeast(1, 1)) r.skip(4);
    if (b.atLeast(1, 5)) r.skip(5 * 16);   // coordonnées de texture
    if (b.atLeast(1, 8)) {
        for (double& v : m.scale) v = double(r.f32());
        r.skip(4);
        for (double& v : m.translate) v = double(r.f32());
    }
    return m;
}

std::vector<Matrix> readSkeleton(const Blob& b, std::vector<std::string>* names = nullptr) {
    Reader r(b.data);
    std::vector<Matrix> bones;
    const uint32_t n = r.u16();
    for (uint32_t i = 0; i < n; ++i) {
        const std::string name = r.str();
        if (names) names->push_back(name);
        const int parent = r.s16();
        r.skip(4);
        Matrix m = readMatrix(r);
        if (parent >= int(i)) throw FormatError{tr("squelette invalide")};
        if (parent >= 0) m = multiply(m, bones[size_t(parent)]);
        bones.push_back(m);
    }
    return bones;
}

// Texte précédé de sa longueur par groupes de 7 bits.
std::string shortText(Reader& r) {
    uint64_t n = 0;
    for (int shift = 0; shift < 35; shift += 7) {
        const uint8_t c = r.u8();
        n |= uint64_t(c & 127) << shift;
        if (c < 128) return std::string(r.bytes(n));
    }
    throw FormatError{tr("données tronquées")};
}

// Teintes gardées parmi les réglages d'une matière (empreintes des noms du jeu ; PaintColor : outil de Doliman100).
constexpr uint32_t kBaseColor = 0x53A946B6, kGlassColor = 0x1925D9BF, kPaintColor = 0xC0CB2820, kLabelColor = 0x44B87FB1, kLabelColor2 = 0x21EC1E4D;

void readTints(const Blob& b, Tint& base, Tint& glass) {
    if (!b.atLeast(2, 0) || b.data.empty()) return;
    Reader r(b.data);
    const uint32_t n = b.atLeast(2, 1) ? r.u16() : r.u8();
    for (uint32_t i = 0; i < n; ++i) {
        const int major = r.u8(), minor = r.u8();
        const auto atLeast = [&](int a, int c) { return major > a || (major == a && minor >= c); };
        const uint32_t name = r.u32();
        if (atLeast(3, 1) && r.u8() != 0) r.skip(4);
        const int type = r.u8();
        if (atLeast(3, 0)) r.skip(16);
        switch (type) {
        case 1: {
            Tint t;
            t.found = true;
            for (float& c : t.color) {
                c = r.f32();
                if (!(c >= 0)) c = 0;
                c = std::min(c, 1.0f);
            }
            r.skip(4);
            if (name == kGlassColor) glass = t;
            else if (name == kBaseColor || name == kPaintColor || ((name == kLabelColor || name == kLabelColor2) && !base.found)) base = t;
            break;
        }
        case 0: case 5: case 9: r.skip(16); break;
        case 2: case 3: case 4: r.skip(4); break;
        case 6: shortText(r); r.skip(4); break;
        case 7: r.skip(atLeast(1, 1) ? 12 : 8); break;
        case 8: r.skip(4 * uint64_t(r.u32())); break;
        case 11: r.skip(atLeast(2, 0) ? 8 : 16); break;
        default: return;   // type inconnu : la suite n'est pas lisible
        }
    }
}

// Matière d'une pièce : modèle du jeu et teintes. Illisible : seul le nom sert.
Material readMaterial(const Blob& b, const Material& paint) {
    std::string name, path;
    if (const auto it = b.metadata.find(tag("Name")); it != b.metadata.end()) name = std::string(it->second.substr(0, it->second.find('\0')));
    Tint base, glass;
    try {
        const auto blobs = readBundle(b.data);
        for (const char* t : {"MATL", "MATI"}) {
            const auto it = blobs.find(uint32_t(uint8_t(t[0])) << 24 | uint32_t(uint8_t(t[1])) << 16 | uint32_t(uint8_t(t[2])) << 8 | uint8_t(t[3]));
            if (it == blobs.end()) continue;
            Reader r(it->second.front().data);
            path = shortText(r);
        }
        if (const auto it = blobs.find(tag("MTPR")); it != blobs.end()) readTints(it->second.front(), base, glass);
    } catch (const FormatError&) {
    }
    return describe(path, name, base, glass, paint);
}

// Première teinte constructeur (ManufacturerColors.bin) : celle d'origine de la voiture. Gris clair si absente.
Material readPaint(std::string_view data) {
    try {
        const auto blobs = readBundle(data);
        const auto it = blobs.find(tag("MNCL"));
        if (it != blobs.end()) {
            Reader r(it->second.front().data);
            if (r.u8() > 0) {
                r.skip(1);
                for (uint32_t i = 0, n = r.u32(); i < n; ++i) shortText(r);
                std::array<float, 3> c{};
                for (float& v : c) {
                    v = r.f32();
                    if (!(v >= 0 && v <= 1)) throw FormatError{};
                    v = v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
                }
                return carPaint(shortText(r), c);
            }
        }
    } catch (const FormatError&) {
    }
    return carPaint({}, {0.6f, 0.6f, 0.6f});
}

constexpr uint16_t kPassMain = 0x10, kPassTransparent = 0x4;

struct ModelOptions {
    Matrix transform = identity();
    bool skipTransparent = false;      // jantes : disque flou de la roue en rotation
    std::vector<double> morphWeights;  // jantes : diamètre et largeur
    Material paint = carPaint({}, {0.6f, 0.6f, 0.6f});
    bool anyLod = false;               // sans le plus haut niveau de détail, prendre le meilleur présent
};

// Sommets confondus réunis (les jeux les dédoublent aux coutures de texture), pour un ombrage continu.
struct Welder {
    struct Hash {
        size_t operator()(const std::array<float, 3>& p) const {
            size_t h = 0;
            for (const float v : p) h = h * 1000003u ^ std::hash<float>{}(v);
            return h;
        }
    };
    std::unordered_map<std::array<float, 3>, int, Hash> ids;
    int add(Part& m, double x, double y, double z) {
        const std::array<float, 3> key{float(x), float(y), float(z)};
        const auto [it, fresh] = ids.try_emplace(key, int(m.nodes.size()));
        if (fresh) m.nodes.push_back({x, y, z});
        return it->second;
    }
};

void appendMesh(const Mesh& m, const std::vector<Element>& layout, const Buffer& indices,
                const std::map<int32_t, Buffer>& buffers, const std::map<int32_t, Buffer>& morphBuffers,
                const std::vector<Matrix>& bones, const ModelOptions& opt, int material, Part& out, Welder& weld) {
    if (m.indexCount < 3) return;
    if (indices.stride != 2 && indices.stride != 4) throw FormatError{tr("indices de triangles invalides")};
    if (m.firstIndex < 0) throw FormatError{tr("indices de triangles invalides")};
    const std::string_view idx = slice(indices.data, uint64_t(m.firstIndex) * indices.stride, uint64_t(m.indexCount) * indices.stride);
    auto indexAt = [&](size_t i) -> uint32_t {
        const auto* p = reinterpret_cast<const unsigned char*>(idx.data()) + i * indices.stride;
        const uint32_t v = uint32_t(p[0]) | uint32_t(p[1]) << 8;
        return indices.stride == 2 ? v : v | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
    };

    // Position dans le sommet : les éléments d'un même flux se suivent dans l'ordre de la description.
    std::map<uint32_t, uint64_t> offsets;
    const Element* pos = nullptr;
    for (const Element& e : layout) {
        if (e.semantic == "POSITION" && e.index == 0) { pos = &e; break; }
        offsets[e.slot] += formatSize(e.format);
    }
    if (!pos || (pos->format != 6 && pos->format != 13)) throw FormatError{tr("position des sommets introuvable")};
    const auto st = std::find_if(m.streams.begin(), m.streams.end(), [&](const VertexStream& s) { return uint32_t(s.slot) == pos->slot; });
    if (st == m.streams.end() || !buffers.count(st->buffer)) throw FormatError{tr("tampon de sommets introuvable")};
    const Buffer& vb = buffers.at(st->buffer);

    const Buffer* morph = nullptr;
    uint64_t morphStride = 0;
    if (m.morphs > 0 && m.morphs < 64 && !opt.morphWeights.empty()) {
        if (const auto it = morphBuffers.find(m.morphBuffer); it != morphBuffers.end() && it->second.format == 10) {
            morph = &it->second;
            morphStride = std::max<uint64_t>(morph->stride, 16u * m.morphs);
        }
    }
    if (m.bone < 0 || size_t(m.bone) >= bones.size()) throw FormatError{tr("squelette invalide")};
    const Matrix x = multiply(opt.transform, bones[size_t(m.bone)]);
    const bool mirrored = determinant(x) < 0;

    std::unordered_map<uint32_t, int> local;
    auto node = [&](uint32_t i) {
        if (const auto it = local.find(i); it != local.end()) return it->second;
        const int64_t vertex = int64_t(i) + m.baseVertex;
        if (vertex < 0 || st->offset < 0) throw FormatError{tr("données tronquées")};
        Reader r(slice(vb.data, uint64_t(st->offset) + uint64_t(vertex) * vb.stride + offsets[pos->slot], formatSize(pos->format)));
        std::array<double, 3> v{};
        for (size_t k = 0; k < 3; ++k)
            v[k] = pos->format == 13 ? r.s16() / 32767.0 * m.scale[k] + m.translate[k] : double(r.f32());
        if (morph) {
            Reader mr(slice(morph->data, uint64_t(vertex) * morphStride, 8u * m.morphs));
            for (uint32_t k = 0; k < m.morphs; ++k) {
                std::array<double, 3> d{};
                for (double& c : d) c = double(half(mr.u16()));
                const float which = half(mr.u16());
                const double w = which >= 0 && size_t(which) < opt.morphWeights.size() ? opt.morphWeights[size_t(which)] : 0.0;
                for (size_t c = 0; c < 3; ++c) v[c] += d[c] * w;
            }
        }
        std::array<double, 3> p{};
        for (size_t c = 0; c < 3; ++c) {
            p[c] = v[0] * x[0][c] + v[1] * x[1][c] + v[2] * x[2][c] + x[3][c];
            if (!std::isfinite(p[c]) || std::abs(p[c]) > 1e6) throw FormatError{tr("coordonnées invalides")};
        }
        // Mètres, Y vers le haut, repère gauche -> mm, Z vers le haut, repère droit.
        const int id = weld.add(out, -p[0] * 1000.0, -p[2] * 1000.0, p[1] * 1000.0);
        local.emplace(i, id);
        return id;
    };
    for (size_t t = 0; t + 2 < m.indexCount; t += 3) {
        const int a = node(indexAt(t)), b = node(indexAt(t + 1)), c = node(indexAt(t + 2));
        if (a == b || b == c || a == c) continue;
        out.material.push_back(material);
        if (mirrored) out.triangles.push_back({a, b, c});
        else out.triangles.push_back({a, c, b});   // changement de repère : sens inversé
    }
}

// Maillage d'un .modelbin ; vide si le modèle n'a rien à afficher (ombre, niveau de détail éloigné…).
Part readModelbin(std::string_view data, const ModelOptions& opt) {
    const auto blobs = readBundle(data);
    auto all = [&](uint32_t t) -> const std::vector<Blob>& {
        static const std::vector<Blob> none;
        const auto it = blobs.find(t);
        return it == blobs.end() ? none : it->second;
    };
    Part out;
    if (all(tag("Mesh")).empty() || all(tag("IndB")).empty()) return out;
    std::vector<Matrix> bones;
    if (!all(tag("Skel")).empty()) bones = readSkeleton(all(tag("Skel")).front());
    if (bones.empty()) bones.push_back(identity());
    std::vector<std::vector<Element>> layouts;
    for (const Blob& b : all(tag("VLay"))) layouts.push_back(readLayout(b));
    const Buffer indices = readBuffer(all(tag("IndB")).front());
    std::map<int32_t, Buffer> buffers, morphBuffers;
    for (const Blob& b : all(tag("VerB"))) buffers[b.id()] = readBuffer(b);
    for (const Blob& b : all(tag("MBuf"))) morphBuffers[b.id()] = readBuffer(b);
    std::vector<Mesh> meshes;
    uint16_t lods = 0;
    for (const Blob& b : all(tag("Mesh"))) {
        meshes.push_back(readMesh(b));
        lods |= meshes.back().lods;
    }
    uint16_t lod = 1;
    if (!(lods & 1) && opt.anyLod) lod = uint16_t(lods & (~lods + 1));   // bit le plus bas : le plus détaillé
    // Les maillages d'ombre n'ont pas la passe principale ; vieux fichiers où aucun ne l'a : tout garder.
    const bool usePass = std::any_of(meshes.begin(), meshes.end(), [&](const Mesh& m) { return (m.lods & lod) && (m.pass & kPassMain); });
    std::map<int32_t, Material> known;
    for (const Blob& b : all(tag("MatI")))
        if (b.metadata.count(tag("Id  "))) known.emplace(b.id(), readMaterial(b, opt.paint));
    const auto materialOf = [&](int id) {
        const auto it = known.find(id);
        const Material m = it == known.end() ? Material{"Forza"} : it->second;
        const auto at = std::find(out.materials.begin(), out.materials.end(), m);
        if (at != out.materials.end()) return int(at - out.materials.begin());
        out.materials.push_back(m);
        return int(out.materials.size()) - 1;
    };
    Welder weld;
    for (const Mesh& m : meshes) {
        if (!(m.lods & lod) || (usePass && !(m.pass & kPassMain))) continue;
        if (opt.skipTransparent && (m.pass & kPassTransparent)) continue;
        if (m.layout >= layouts.size()) throw FormatError{tr("description des sommets invalide")};
        appendMesh(m, layouts[m.layout], indices, buffers, morphBuffers, bones, opt, materialOf(m.material), out, weld);
    }
    return out;
}

// Abscisse d'un os dans son fichier (points d'accroche de la suspension).
std::optional<double> boneX(std::string_view data, std::string_view bone) {
    try {
        const auto blobs = readBundle(data);
        const auto it = blobs.find(tag("Skel"));
        if (it == blobs.end()) return std::nullopt;
        std::vector<std::string> names;
        const std::vector<Matrix> bones = readSkeleton(it->second.front(), &names);
        for (size_t i = 0; i < bones.size(); ++i)
            if (names[i] == bone) return bones[i][3][0];
    } catch (const FormatError&) {   // l'erreur sera signalée à la lecture de la pièce
    }
    return std::nullopt;
}

// ---------------------------------------------------------------- .carbin (assemblage d'une voiture)

enum PartType { kCarBody = 2, kBrakes = 4, kWheels = 44 };
constexpr int32_t kExterior = 1;

struct CarModel {
    std::string path, boneName;
    Matrix transform{};
    uint32_t lods = 0;
    int32_t drawGroups = 0;
    int partType = 0;
};

// Format commun aux deux séries jusqu'à la version 14, différent ensuite selon la série.
class CarbinReader {
public:
    explicit CarbinReader(std::string_view d) : r(d) {}
    std::vector<CarModel> models;   // pièces d'origine seulement

    void read() {
        m_scene = r.u16();
        if (m_scene < 1 || m_scene > 11) throw FormatError{trf("version de .carbin inconnue (%1)", {std::to_string(m_scene)})};
        if (m_scene >= 10) { m_series = Motorsport; m_guess = true; }
        if (m_scene >= 3) r.skip(16);
        if (m_scene >= 5) r.skip(1);
        r.skip(4);
        r.str();   // nom (en minuscules : celui du fichier est plus lisible)
        r.str();   // squelette
        if (m_scene >= 2) r.skip(2);
        const uint32_t parts = r.u32();
        for (uint32_t i = 0; i < parts; ++i) {
            if (m_scene >= 4) r.skip(1);
            const int version = r.u16();
            const int type = partType(version < 3);
            const uint32_t n = r.u32();
            for (uint32_t k = 0; k < n; ++k) {
                CarModel m = readModel();
                m.partType = type;
                models.push_back(std::move(m));
            }
            if (version >= 2) r.skip(32);
        }
        const uint32_t upgradable = r.u32();
        for (uint32_t i = 0; i < upgradable; ++i) readUpgradable();
    }

private:
    enum Series { Unknown, Motorsport, Horizon };
    Reader r;
    int m_scene = 0;
    Series m_series = Unknown;
    bool m_guess = false;

    int partType(bool oldNumbers) {
        const uint32_t t = r.u32();
        return int(m_series != Motorsport || oldNumbers ? (t >= 42 ? t + 1 : t) : t);
    }

    void readUpgradable() {
        const int version = r.u16();
        const int type = partType(version < 4);
        std::set<int32_t> stock;
        const uint32_t n = r.u32();
        for (uint32_t i = 0; i < n; ++i) {
            const int v = r.u16();
            r.skip(1);
            const bool isStock = r.u8() != 0;
            const int32_t id = r.s32();
            r.skip(4);
            const bool parentStock = r.u8() != 0;
            if (v >= 2) r.skip(32);
            if (isStock && parentStock) stock.insert(id);
        }
        if (version < 3) return;
        const uint32_t nbModels = r.u32();
        for (uint32_t i = 0; i < nbModels; ++i) {
            bool use = false;
            const uint32_t ids = r.u32();
            for (uint32_t k = 0; k < ids; ++k) use = stock.count(r.s32()) > 0 || use;
            CarModel m = readModel();
            m.partType = type;
            if (use) models.push_back(std::move(m));
        }
    }

    CarModel readModel() {
        const int v = r.u16();
        if (v < 1 || v > 21) throw FormatError{trf("version de .carbin inconnue (%1)", {std::to_string(v)})};
        if (m_series == Unknown || m_guess) {
            m_series = v == 18 || v == 15 || v == 16 || (v == 21 && m_scene == 7) ? Horizon : Motorsport;
            m_guess = false;
        }
        const bool horizon = m_series == Horizon;
        CarModel m;
        m.path = r.str();
        m.transform = readMatrix(r);
        m.lods = v > 5 ? r.u16() : r.u32();
        m.boneName = r.str();
        r.skip(2 + 1);
        m.drawGroups = r.s32();
        if (v < 9) r.str();
        if (v >= 2)
            for (uint32_t i = 0, n = r.u32(); i < n; ++i) { r.str(); r.skip(r.u32()); }
        if (v >= 3)
            for (uint32_t i = 0, n = r.u32(); i < n; ++i) { r.str(); r.skip((horizon ? v >= 20 : v >= 21) ? 8 : 4); }
        if (v >= 6 && r.u8()) r.skip(8);
        if (v >= 8) r.skip(4);
        if (v >= 9)
            for (uint32_t i = 0, n = r.u32(); i < n; ++i) {
                const int a = r.u16();
                r.str();
                r.skip(8 + (a >= 2 ? 16 : 3) + 1 + (a >= 3 ? 2 : 0));
            }
        if (v >= 10) r.skip(1);
        if (v >= 11) r.skip(2 + 16);
        if (v >= 12) r.str();
        if (v >= 13) r.skip(16);
        if (v >= 14) r.skip(16 + 4);
        if (horizon && v >= 15) r.skip(4);
        if (horizon ? v >= 16 : v >= 15) r.skip(16 * uint64_t(r.u32()));
        if (horizon) {
            if (v >= 17) r.skip(1);
            if (v >= 18) r.skip(4);
            if (v >= 19) { r.skip(4); r.str(); }
        } else {
            if (v >= 16) r.skip(4);
            if (v >= 17) r.skip(1);
            if (v >= 18) r.str();
            if (v >= 19) r.str();
            if (v >= 20) r.skip(1 + 8 + 2);
        }
        return m;
    }
};

// ---------------------------------------------------------------- recherche des fichiers

std::string lower(std::string s) {
    for (char& c : s) c = c == '\\' ? '/' : char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

fs::path utf8Path(const std::string& s) { return fs::path(reinterpret_cast<const char8_t*>(s.c_str())); }

std::string utf8(const fs::path& p) {
    const auto s = p.u8string();
    return std::string(reinterpret_cast<const char*>(s.data()), s.size());
}

std::vector<std::string> split(const std::string& s) {
    std::vector<std::string> v;
    for (size_t i = 0; i <= s.size();) {
        const size_t e = std::min(s.find('/', i), s.size());
        if (e > i) v.push_back(s.substr(i, e - i));
        i = e + 1;
    }
    return v;
}

std::string join(const std::vector<std::string>& v, size_t from) {
    std::string s;
    for (size_t i = from; i < v.size(); ++i) s += (i > from ? "/" : "") + v[i];
    return s;
}

std::string stemOf(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    const std::string f = slash == std::string::npos ? path : path.substr(slash + 1);
    return f.substr(0, f.find_last_of('.'));
}

bool endsWith(const std::string& s, std::string_view e) { return s.size() >= e.size() && s.compare(s.size() - e.size(), e.size(), e) == 0; }

bool readDisk(const fs::path& p, std::string& out) { return readWholeFile(utf8(p), out); }

struct Archive {
    ZipArchive zip;
    std::map<std::string, std::string> byLower;
};

// Retrouve les fichiers cités par un .carbin (« Game:\Media\Cars\… ») dans l'archive ouverte, puis à côté d'elle sur
// le disque (dossiers extraits ou zips du jeu), sans tenir compte de la casse et sans sortir des dossiers du jeu.
class Library {
public:
    Result openZip(const std::string& path) {
        auto a = std::make_shared<Archive>();
        if (Result r = a->zip.open(path); !r.ok) return r;
        for (const std::string& n : a->zip.names()) a->byLower.emplace(lower(n), n);
        main = std::move(a);
        return {true, {}};
    }

    // Dossier « cars » du jeu : les jeux récents répartissent les voitures entre deux dossiers.
    void addCarsDir(const fs::path& cars) {
        m_roots.push_back(cars);
        const fs::path media = cars.parent_path().parent_path();
        for (const char* other : {"Base", "PCFamily"})
            if (const auto d = child(media, lower(other)))
                if (const auto c = child(*d, "cars")) m_roots.push_back(*c);
    }

    // name : nom réel du fichier (les chemins des .carbin sont parfois tout en minuscules).
    Result read(const std::string& internal, std::string& out, std::string& name) {
        std::vector<std::string> p = split(lower(internal));
        if (!p.empty() && endsWith(p.front(), ":")) p.erase(p.begin());
        if (p.empty() || std::find(p.begin(), p.end(), "..") != p.end()) return {false, trf("chemin invalide : %1", {internal})};
        const auto cars = std::find(p.begin(), p.end(), "cars");
        const size_t c = cars == p.end() ? 0 : size_t(cars - p.begin()) + 1;   // après « cars/ »
        if (main) {
            for (const size_t from : {size_t(0), size_t(1), c, c + 1}) {
                if (from >= p.size()) continue;
                const auto it = main->byLower.find(join(p, from));
                if (it != main->byLower.end()) {
                    name = stemOf(it->second);
                    return main->zip.read(it->second, out);
                }
            }
        }
        for (const fs::path& root : m_roots) {
            Result r;
            if (onDisk(root, p, c, out, name, r)) return r;
        }
        return {false, trf("fichier introuvable : %1", {internal})};
    }

    std::shared_ptr<Archive> main;

private:
    std::vector<fs::path> m_roots;
    std::map<std::string, std::shared_ptr<Archive>> m_zips;

    static std::optional<fs::path> child(const fs::path& dir, const std::string& nameLower) {
        std::error_code ec;
        const fs::path direct = dir / utf8Path(nameLower);
        if (fs::exists(direct, ec)) return direct;
        for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec))
            if (lower(utf8(it->path().filename())) == nameLower) return it->path();
        return std::nullopt;
    }

    // Vrai si le fichier existe (r : résultat de sa lecture).
    bool onDisk(fs::path dir, const std::vector<std::string>& p, size_t from, std::string& out, std::string& name, Result& r) {
        for (size_t i = from; i < p.size(); ++i) {
            if (i + 1 < p.size()) {
                if (const auto z = child(dir, p[i] + ".zip")) {
                    auto& a = m_zips[utf8(*z)];
                    if (!a) {
                        a = std::make_shared<Archive>();
                        if (a->zip.open(utf8(*z)).ok)
                            for (const std::string& n : a->zip.names()) a->byLower.emplace(lower(n), n);
                    }
                    for (const size_t k : {i + 1, i})
                        if (const auto it = a->byLower.find(join(p, k)); it != a->byLower.end()) {
                            name = stemOf(it->second);
                            r = a->zip.read(it->second, out);
                            return true;
                        }
                }
            }
            const auto next = child(dir, p[i]);
            if (!next) return false;
            dir = *next;
        }
        std::error_code ec;
        if (!fs::is_regular_file(dir, ec)) return false;
        name = utf8(dir.stem());
        r.ok = readDisk(dir, out);
        if (!r.ok) r.message = trf("Impossible de lire le fichier : %1", {utf8(dir)});
        return true;
    }
};

// ---------------------------------------------------------------- pièces

struct Job {
    std::string name, group, source;   // source : chemin affiché en cas d'erreur
    std::string data;
    ModelOptions options;
    Part part;
    std::string error;
};

// Sous-ensemble : dossier qui suit « scene » (Exterior, Interior…).
std::string groupOf(const std::string& path) {
    std::string norm = path;
    std::replace(norm.begin(), norm.end(), '\\', '/');
    const std::vector<std::string> p = split(norm);
    std::string g;
    for (size_t i = 0; i + 2 < p.size(); ++i)
        if (lower(p[i]) == "scene" && lower(p[i + 1]) != "_library") g = p[i + 1];
    if (!g.empty()) g[0] = char(std::toupper(static_cast<unsigned char>(g[0])));
    return g;
}

void convert(std::vector<Job>& jobs) {
    auto convertOne = [](Job& j) {
        if (!j.error.empty()) return;
        try {
            j.part = readModelbin(j.data, j.options);
        } catch (const FormatError& e) {
            j.error = e.what;
        } catch (const std::exception& e) {
            j.error = e.what();
        }
        std::string().swap(j.data);
    };
    std::atomic_size_t next{0};
    auto worker = [&] {
        for (size_t i = next++; i < jobs.size(); i = next++) convertOne(jobs[i]);
    };
    std::vector<std::thread> pool;
    for (size_t t = 1; t < std::min<size_t>(jobs.size(), std::max(1u, std::thread::hardware_concurrency())); ++t) pool.emplace_back(worker);
    worker();
    for (std::thread& t : pool) t.join();
}

Result finish(std::vector<Job>& jobs, const std::string& car, std::string note, const std::string& colors, std::vector<Part>& out) {
    const Material paint = readPaint(colors);
    for (Job& j : jobs) j.options.paint = paint;
    convert(jobs);
    std::map<std::string, int> used;
    std::vector<std::string> failed;
    for (Job& j : jobs) {
        if (!j.error.empty()) { failed.push_back(stemOf(j.source) + " (" + j.error + ")"); continue; }
        if (j.part.triangles.empty()) continue;
        const int n = ++used[j.name];
        Part ns = std::move(j.part);
        ns.name = n > 1 ? j.name + " (" + std::to_string(n) + ")" : j.name;
        if (!car.empty()) {
            ns.assembly.push_back(car);
            if (!j.group.empty()) ns.assembly.push_back(j.group);
        }
        out.push_back(std::move(ns));
    }
    if (!failed.empty()) {
        std::string list;
        for (size_t i = 0; i < std::min<size_t>(failed.size(), 5); ++i) list += (i ? ", " : "") + failed[i];
        if (failed.size() > 5) list += "…";
        note += (note.empty() ? "" : " ") + trf("%1 modèle(s) Forza non chargé(s) : %2.", {std::to_string(failed.size()), list});
    }
    if (out.empty()) return {false, note.empty() ? tr("Aucune géométrie à afficher dans ce fichier Forza.") : note};
    return {true, note};
}

// Roue désignée par la fin du nom de l'os : LF, RF, LR, RR (LM, RM : essieu du milieu).
std::string wheelOf(const std::string& boneName) {
    return boneName.size() < 2 ? std::string() : boneName.substr(boneName.size() - 2);
}

void addCar(Library& lib, const CarbinReader& car, std::vector<Job>& jobs) {
    struct Hub {
        std::array<double, 4> at{};
        double spindle = 0, arm = 0.3048;   // 12 pouces par défaut, comme le jeu
        bool placed = false;
    };
    std::map<std::string, Hub> hubs;
    std::vector<std::pair<size_t, std::string>> arms;
    for (const CarModel& m : car.models) {
        if (!(m.drawGroups & kExterior) || !(m.lods & 1)) continue;
        Job j;
        j.source = m.path;
        j.name = stemOf(m.path);
        j.group = m.partType == kWheels ? "Wheels" : m.partType == kBrakes ? "Brakes" : groupOf(m.path);
        // Roues et freins : placés par le .carbin (les autres pièces sont déjà en place dans leur fichier).
        const bool placed = m.partType == kWheels || m.partType == kBrakes;
        if (placed && std::abs(determinant(m.transform)) > 1e-9) j.options.transform = m.transform;
        if (m.partType == kWheels) {
            // Dimensions dans la base de données du jeu, chiffrée : taille courante, jante de 18 pouces, largeur 245 mm.
            j.options.morphWeights = {(18.0 - 10.0) / 14.0, (1.0 - 0.245) / 0.9};
            j.options.skipTransparent = true;
        }
        if (const Result r = lib.read(m.path, j.data, j.name); !r.ok) j.error = r.message;
        const std::string wheel = wheelOf(m.boneName);
        if (m.partType == kWheels) {   // le même fichier sert souvent aux quatre roues
            j.name = "wheel" + wheel;
            hubs[wheel].at = m.transform[3];
            hubs[wheel].spindle = boneX(j.data, "spindle").value_or(0.0);
            hubs[wheel].placed = true;
        } else if (m.partType == kBrakes && lower(m.boneName).rfind("spindle", 0) == 0) {
            if (const auto x = boneX(j.data, "controlArm")) hubs[wheel].arm = *x;
        } else if (lower(m.boneName).rfind("controlarm", 0) == 0) {
            arms.emplace_back(jobs.size(), wheel);
        }
        jobs.push_back(std::move(j));
    }
    // Bras de suspension : le .carbin les laisse à l'origine, le jeu les accroche au moyeu, vers l'intérieur.
    for (const auto& [index, wheel] : arms) {
        const auto h = hubs.find(wheel);
        if (h == hubs.end() || !h->second.placed) continue;
        Matrix t = identity();
        for (size_t c = 0; c < 3; ++c) t[3][c] = h->second.at[c];
        t[3][0] += (wheel[0] == 'R' ? -1.0 : 1.0) * (h->second.spindle + h->second.arm);
        jobs[index].options.transform = t;
    }
}

// Variantes d'amélioration (hood_b…) quand la pièce d'origine (hood_a) existe, et modèles simplifiés.
bool isVariant(const std::string& nameLower, const std::map<std::string, std::string>& all) {
    const std::string base = nameLower.substr(0, nameLower.size() - std::string_view(".modelbin").size());
    if (endsWith(base, "_skeleton") || base.find("__slod") != std::string::npos) return true;
    if (base.size() < 3 || base[base.size() - 2] != '_' || base.back() <= 'a' || base.back() > 'z') return false;
    return all.count(base.substr(0, base.size() - 1) + "a.modelbin") > 0;
}

Result readZip(const std::string& path, std::vector<Part>& out) {
    Library lib;
    if (Result r = lib.openZip(path); !r.ok) return r;
    const fs::path file = utf8Path(path);
    lib.addCarsDir(file.parent_path());
    std::string carbin;
    std::vector<std::string> models;
    const std::string stem = lower(utf8(file.stem()));
    for (const auto& [low, name] : lib.main->byLower) {
        if (endsWith(low, ".carbin") && (carbin.empty() || lower(stemOf(name)) == stem)) carbin = name;
        if (endsWith(low, ".modelbin") && !isVariant(low, lib.main->byLower)) models.push_back(name);
    }
    if (carbin.empty() && models.empty())
        return {false, tr("Cette archive zip ne contient pas de modèle Forza lisible (.carbin ou .modelbin, jeux Forza à partir de 2013).")};

    std::vector<Job> jobs;
    std::string note, colors;   // colors : teintes constructeur
    for (const auto& [low, name] : lib.main->byLower)
        if (endsWith(low, "manufacturercolors.bin") && !lib.main->zip.read(name, colors).ok) colors.clear();
    if (!carbin.empty()) {
        std::string data;
        if (Result r = lib.main->zip.read(carbin, data); !r.ok) return r;
        try {
            CarbinReader car(data);
            car.read();
            addCar(lib, car, jobs);
            if (std::any_of(jobs.begin(), jobs.end(), [](const Job& j) { return j.error.empty(); }))
                return finish(jobs, stemOf(carbin), {}, colors, out);
        } catch (const FormatError& e) {
            note = trf("Assemblage de la voiture illisible (%1) : pièces de l'archive chargées sans lui.", {e.what});
        }
        jobs.clear();
    }
    for (const std::string& name : models) {
        Job j;
        j.source = name;
        j.name = stemOf(name);
        j.group = groupOf(name);
        j.options.anyLod = carbin.empty();
        if (const Result r = lib.main->zip.read(name, j.data); !r.ok) j.error = r.message;
        jobs.push_back(std::move(j));
    }
    return finish(jobs, models.size() > 1 ? utf8(file.stem()) : std::string(), note, colors, out);
}

} // namespace

Result readForza(const std::string& path, std::vector<Part>& out) {
    out.clear();
    try {
        const std::string low = lower(path);
        if (endsWith(low, ".zip")) return readZip(path, out);
        const fs::path file = utf8Path(path);
        std::string data;
        if (!readDisk(file, data)) return {false, trf("Impossible de lire le fichier : %1", {path})};
        std::vector<Job> jobs;
        if (endsWith(low, ".carbin")) {
            Library lib;
            lib.addCarsDir(file.parent_path().parent_path());
            CarbinReader car(data);
            car.read();
            addCar(lib, car, jobs);
            std::string colors;
            if (!readDisk(file.parent_path() / "ManufacturerColors.bin", colors)) colors.clear();
            return finish(jobs, stemOf(path), {}, colors, out);
        }
        Job j;
        j.source = path;
        j.name = stemOf(path);
        j.data = std::move(data);
        j.options.anyLod = true;
        jobs.push_back(std::move(j));
        return finish(jobs, {}, {}, {}, out);
    } catch (const FormatError& e) {
        return {false, trf("Fichier Forza illisible : %1.", {e.what})};
    } catch (const std::exception& e) {
        return {false, trf("Fichier Forza illisible : %1.", {e.what()})};
    }
}

} // namespace forza
