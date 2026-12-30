// Modèles des jeux Forza : décompression LZX, .modelbin, .carbin et zip, sur des fichiers fabriqués ici d'après le
// format décrit par ForzaTech extraction tools (aucun fichier du jeu dans le dépôt).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>

#include "Forza.h"
#include "Lzx.h"
#include "Text.h"

using namespace forza;

#define CHECK(c) do { if (!(c)) { std::printf("ECHEC ligne %d : %s\n", __LINE__, #c); std::exit(1); } } while (0)

namespace {

template <typename T>
void put(std::string& s, T v) { char b[sizeof(T)]; std::memcpy(b, &v, sizeof(T)); s.append(b, sizeof(T)); }
void u8(std::string& s, unsigned v) { put(s, uint8_t(v)); }
void u16(std::string& s, unsigned v) { put(s, uint16_t(v)); }
void u32(std::string& s, uint32_t v) { put(s, v); }
void f32(std::string& s, float v) { put(s, v); }
void str(std::string& s, const std::string& v) { u32(s, uint32_t(v.size())); s += v; }
void zeros(std::string& s, size_t n) { s.append(n, '\0'); }
void matrix(std::string& s, float sx, float sz, float tx, float ty, float tz) {
    const float m[16] = {sx, 0, 0, 0, 0, 1, 0, 0, 0, 0, sz, 0, tx, ty, tz, 1};
    for (float v : m) f32(s, v);
}

// ---- LZX : petit encodeur (blocs « verbatim », « aligned » et non compressés, un bloc XMem par tranche de 32 Kio).
struct LzxWriter {
    std::string out;
    uint32_t word = 0;
    int n = 0;
    void bits(uint32_t v, int count) {
        for (int i = count - 1; i >= 0; --i) {
            word = (word << 1) | ((v >> i) & 1);
            if (++n == 16) { u16(out, word); word = 0; n = 0; }
        }
    }
    void align() { if (n) bits(0, 16 - n); }
};

std::string lzx(const std::string& d, int windowBits, int type, size_t blockSize) {
    const int nbSlots = windowBits * 2, symbols = 256 + nbSlots * 8;
    std::vector<uint32_t> base(size_t(nbSlots) + 1, 0), extra(size_t(nbSlots) + 1, 0);
    for (size_t i = 0; i <= size_t(nbSlots); ++i) {
        extra[i] = i < 4 ? 0 : std::min<uint32_t>(uint32_t(i) / 2 - 1, 17);
        if (i) base[i] = base[i - 1] + (1u << extra[i - 1]);
    }
    std::string res;
    LzxWriter w;
    bool firstTables = true;
    size_t blockLeft = 0;
    w.bits(0, 1);   // pas de traduction E8
    std::map<std::string, size_t> last;
    for (size_t at = 0; at < d.size();) {
        const size_t end = std::min(d.size(), at + 32768), size = end - at;
        while (at < end) {
            if (!blockLeft) {
                blockLeft = std::min(blockSize, d.size() - at);
                w.bits(uint32_t(type), 3);
                w.bits(uint32_t(blockLeft), 24);
                if (type == 3) {
                    w.n ? w.align() : w.bits(0, 16);
                    for (int i = 0; i < 3; ++i) u32(w.out, 1);
                } else {
                    if (type == 2) for (int i = 0; i < 8; ++i) w.bits(3, 3);
                    // Longueurs : 10 bits (table principale), 8 bits (table des longueurs), en écart à la table d'avant.
                    auto lengths = [&](int count, int value) {
                        const int delta = firstTables ? 17 - value : 0;
                        const int other = delta ? 0 : 1;
                        for (int i = 0; i < 20; ++i) w.bits(i == delta || i == other ? 1 : 0, 4);
                        for (int i = 0; i < count; ++i) w.bits(delta > other ? 1 : 0, 1);
                    };
                    lengths(256, 10);
                    lengths(symbols - 256, 10);
                    lengths(249, 8);
                    firstTables = false;
                }
            }
            const size_t room = std::min(blockLeft, end - at);
            if (type == 3) {
                w.out.append(d, at, room);
                at += room;
                blockLeft -= room;
                continue;
            }
            size_t len = 0, dist = 0;
            if (at + 4 <= d.size()) {
                const std::string key = d.substr(at, 4);
                if (const auto it = last.find(key); it != last.end() && at - it->second < (size_t(1) << windowBits) - 300) {
                    dist = at - it->second;
                    while (len < std::min<size_t>(room, 257) && d[at + len] == d[at + len - dist]) ++len;
                }
                last[key] = at;
            }
            if (len < 3) {
                w.bits(uint8_t(d[at++]), 10);
                --blockLeft;
                continue;
            }
            const uint32_t v = uint32_t(dist) + 2;
            size_t slot = 3;
            while (base[slot + 1] <= v) ++slot;
            const size_t h = std::min<size_t>(len - 2, 7);
            w.bits(uint32_t(256 + slot * 8 + h), 10);
            if (h == 7) w.bits(uint32_t(len - 9), 8);
            const uint32_t foot = v - base[slot];
            const int e = int(extra[slot]);
            w.bits(foot, e);   // aligned : les 3 derniers bits par un code de 3 bits = la valeur elle-même
            at += len;
            blockLeft -= len;
        }
        w.align();
        auto be = [&](size_t v) { res += char(v >> 8); res += char(v & 0xFF); };
        if (size != 32768) { res += char(0xFF); be(size); }
        be(w.out.size());
        res += w.out;
        w.out.clear();
    }
    return res;
}

// ---- fichiers du jeu
struct BlobSpec {
    const char* tag;
    int major, minor;
    std::string data;
    std::vector<std::pair<const char*, std::string>> meta;
};
void putTag(std::string& s, const char* t) { for (int i = 3; i >= 0; --i) s += t[i]; }

std::string bundle(const std::vector<BlobSpec>& blobs) {
    std::string head, body;
    putTag(head, "Grub");
    u8(head, 1); u8(head, 1); u16(head, 0); zeros(head, 8); u32(head, uint32_t(blobs.size()));
    const size_t start = head.size() + blobs.size() * 24;
    for (const BlobSpec& b : blobs) {
        const size_t metaAt = start + body.size();
        std::string meta, values;
        for (const auto& [t, v] : b.meta) {
            putTag(meta, t);
            u16(meta, unsigned(v.size() << 4));
            u16(meta, unsigned(b.meta.size() * 8 - (meta.size() - 6) + values.size()));
            values += v;
        }
        body += meta + values;
        putTag(head, b.tag);
        u8(head, unsigned(b.major)); u8(head, unsigned(b.minor)); u16(head, unsigned(b.meta.size()));
        u32(head, uint32_t(metaAt)); u32(head, uint32_t(start + body.size())); u32(head, uint32_t(b.data.size())); u32(head, 0);
        body += b.data;
    }
    return head + body;
}

std::string buffer(unsigned count, unsigned stride, unsigned format, const std::string& data) {
    std::string s;
    u32(s, count); u32(s, uint32_t(data.size())); u16(s, stride); u16(s, 1); u32(s, format);
    return s + data;
}
std::string id(int v) { std::string s; put(s, int32_t(v)); return s; }

// Maillage « Mesh » de version 1.minor.
std::string meshBlob(int minor, unsigned lods, unsigned pass, int first, unsigned count, int morphs, int bone) {
    std::string s;
    if (minor >= 13) zeros(s, 4);
    u16(s, 0);
    if (minor >= 9) { u16(s, 0); zeros(s, 4); }
    u16(s, unsigned(bone)); u16(s, lods); u16(s, 0); u16(s, pass); u8(s, 0);
    if (minor >= 2) { u8(s, 0); if (minor >= 10) u32(s, uint32_t(morphs)); else u8(s, unsigned(morphs)); }
    if (minor >= 3) u8(s, 0);
    zeros(s, 3); u32(s, 0); zeros(s, 4);
    u32(s, uint32_t(first)); u32(s, 0); u32(s, count); zeros(s, 4);
    if (minor >= 6) { zeros(s, 8); if (minor >= 11) { u32(s, 2); zeros(s, 8); } }
    u32(s, 0); u32(s, 2);
    for (int k = 1; k >= 0; --k) { u32(s, uint32_t(k)); u32(s, uint32_t(k)); u32(s, 8); u32(s, 0); if (minor >= 12) zeros(s, 4); }
    if (minor >= 4) { u32(s, 0); u32(s, 0xFFFFFFFFu); }
    u32(s, 0);
    if (minor >= 1) zeros(s, 4);
    if (minor >= 5) zeros(s, 80);
    if (minor >= 8) for (float v : {1.0f, 2.0f, 4.0f, 1.0f, 0.5f, 0.0f, 0.0f, 0.0f}) f32(s, v);
    return s;
}

// Tétraèdre rectangle : sommets (0,0,0), (1,0,0), (0,1,0), (0,0,1) dans le repère du fichier, échelle 1 x 2 x 4 et
// décalage 0,5 en x ; os décalé de 1 m en y. Second maillage : une ombre, à ignorer.
std::string modelbin(int minor, bool morph = false, unsigned lods = 1, const std::string& material = {}) {
    std::string skel;
    u16(skel, 2);
    str(skel, "root"); u16(skel, 0xFFFF); u16(skel, 0); u16(skel, 0); matrix(skel, 1, 1, 0, 0.25f, 0);
    str(skel, "bone"); u16(skel, 0); u16(skel, 0); u16(skel, 0); matrix(skel, 1, 1, 0, 0.75f, 0);
    std::string lay;
    u16(lay, 3); str(lay, "TEXCOORD"); str(lay, "POSITION"); str(lay, "NORMAL");
    u16(lay, 3);
    auto elem = [&](unsigned name, unsigned slot, unsigned fmt) { u16(lay, name); u16(lay, 0); u16(lay, slot); u16(lay, 0); u32(lay, fmt); zeros(lay, 8); };
    elem(0, 1, 35);   // texture avant la position, dans l'autre flux
    elem(1, 0, 13);
    elem(2, 1, 37);
    zeros(lay, 12);
    std::string pos, other, idx, mor;
    const int p[4][3] = {{0, 0, 0}, {32767, 0, 0}, {0, 32767, 0}, {0, 0, 32767}};
    for (const auto& v : p) { for (int c : v) put(pos, int16_t(c)); put(pos, int16_t(32767)); zeros(other, 8); }
    for (int i : {0, 1, 2, 0, 3, 1, 0, 2, 3, 1, 3, 2, /* ombre */ 0, 1, 2}) u16(idx, unsigned(i));
    for (int v = 0; v < 4; ++v) {   // déformation 0 : +1 en z sur tous les sommets
        for (unsigned h : {0u, 0u, 0x3C00u, 0u}) u16(mor, h);
        zeros(mor, 8);
    }
    std::string modl;
    for (unsigned v : {2u, 2u, 1u, 1u}) u16(modl, v);
    zeros(modl, 4); u16(modl, lods); zeros(modl, 4);
    std::vector<BlobSpec> b = {
        {"Modl", 1, 2, modl, {}},
        {"Skel", 1, 0, skel, {}},
        {"MatI", 1, 0, material, {{"Name", "paint"}, {"Id  ", id(0)}}},
        {"Mesh", 1, minor, meshBlob(minor, lods, 0x10, 0, 12, morph ? 1 : 0, 1), {{"Name", "hood"}, {"BBox", std::string(24, '\0')}}},
        {"Mesh", 1, minor, meshBlob(minor, lods, 0x08, 12, 3, 0, 1), {{"Name", "shadow"}, {"BBox", std::string(24, '\0')}}},
        {"IndB", 1, 0, buffer(15, 2, 57, idx), {{"Id  ", id(0)}}},
        {"VLay", 1, 1, lay, {{"Id  ", id(0)}}},
        {"VerB", 1, 0, buffer(4, 8, 13, pos), {{"Id  ", id(0)}}},
        {"VerB", 1, 0, buffer(4, 8, 35, other), {{"Id  ", id(1)}}},
    };
    if (morph) b.push_back({"MBuf", 1, 0, buffer(4, 16, 10, mor), {{"Id  ", id(0)}}});
    return bundle(b);
}

struct Kind { int scene, part, upgradable, upgrade, model; bool horizon; };

std::string carModel(const Kind& k, const std::string& path, float tx, const std::string& bone, int groups) {
    const int v = k.model;
    std::string s;
    u16(s, unsigned(v)); str(s, path); matrix(s, 1, 1, tx, 0, 0);
    u16(s, 127); str(s, bone); u16(s, 1); u8(s, 0); u32(s, uint32_t(groups));
    u32(s, 1); str(s, "mat"); u32(s, 5); s += "burG!";
    u32(s, 1); str(s, "idx"); zeros(s, (k.horizon ? v >= 20 : v >= 21) ? 8 : 4);
    u8(s, 1); zeros(s, 8); zeros(s, 4);
    u32(s, 1); u16(s, 3); str(s, "ao"); zeros(s, 8 + 16 + 1 + 2);
    u8(s, 0); zeros(s, 18); str(s, "Hood"); zeros(s, 16); zeros(s, 20);
    if (k.horizon) {
        if (v >= 15) zeros(s, 4);
        if (v >= 16) { u32(s, 1); zeros(s, 16); }
        if (v >= 17) zeros(s, 1);
        if (v >= 18) zeros(s, 4);
        if (v >= 19) { zeros(s, 4); str(s, "x"); }
    } else {
        if (v >= 15) { u32(s, 1); zeros(s, 16); }
        if (v >= 16) zeros(s, 4);
        if (v >= 17) zeros(s, 1);
        if (v >= 18) str(s, "a");
        if (v >= 19) str(s, "b");
        if (v >= 20) zeros(s, 11);
    }
    return s;
}

const std::string kCar = "Game:\\Media\\Cars\\TST_Car_26\\Scene\\";

std::string carbin(const Kind& k) {
    std::string s;
    u16(s, unsigned(k.scene)); zeros(s, 16); zeros(s, 1); u32(s, 42); str(s, "TST_Car_26"); str(s, kCar + "_skeleton.modelbin"); zeros(s, 2);
    u32(s, 2);
    auto part = [&](unsigned type, const std::vector<std::string>& models) {
        u8(s, type); u16(s, unsigned(k.part)); u32(s, type); u32(s, uint32_t(models.size()));
        for (const std::string& m : models) s += m;
        zeros(s, 32);
    };
    const unsigned body = 2, wheels = k.part >= 3 ? 44 : 43;
    part(body, {carModel(k, kCar + "Exterior\\Platform\\body_a.modelbin", 9, "platform", 1),
                carModel(k, kCar + "Interior\\Dash\\dash_a.modelbin", 0, "platform", 2)});
    part(wheels, {carModel(k, "Game:\\Media\\Cars\\_library\\scene\\wheels\\TST_Rim\\TST_Rim_wheelLF.modelbin", -3, "spindleLF", 1)});
    u32(s, 1);
    u16(s, unsigned(k.upgradable)); u32(s, 36); u32(s, 2);
    for (int i = 0; i < 2; ++i) {
        u16(s, unsigned(k.upgrade)); u8(s, unsigned(i)); u8(s, i == 0); u32(s, uint32_t(100 + i)); u32(s, 0xFFFFFFFFu); u8(s, 1); zeros(s, 32);
    }
    u32(s, 2);
    u32(s, 1); u32(s, 100); s += carModel(k, kCar + "Exterior\\Hood\\hood_a.modelbin", 0, "hood", 1);
    u32(s, 1); u32(s, 101); s += carModel(k, kCar + "Exterior\\Hood\\hood_b.modelbin", 0, "hood", 1);
    return s;
}

struct ZipFile { std::string name, data; int method = 0; };

std::string makeZip(const std::vector<ZipFile>& files) {
    std::string out, central;
    for (const ZipFile& f : files) {
        const std::string comp = f.method == 21 ? lzx(f.data, 17, 1, 40000) : f.data;
        const uint32_t crc = crc32(f.data);
        const size_t offset = out.size();
        auto common = [&](std::string& s) {
            u16(s, 0); u16(s, unsigned(f.method)); u32(s, 0); u32(s, crc); u32(s, uint32_t(comp.size())); u32(s, uint32_t(f.data.size()));
            u16(s, unsigned(f.name.size())); u16(s, 0);
        };
        out += "PK\x03\x04"; u16(out, 20); common(out); out += f.name + comp;
        central += "PK\x01\x02"; u16(central, 20); u16(central, 20); common(central); zeros(central, 10); u32(central, uint32_t(offset)); central += f.name;
    }
    const size_t at = out.size();
    out += central + "PK\x05\x06";
    zeros(out, 4); u16(out, unsigned(files.size())); u16(out, unsigned(files.size())); u32(out, uint32_t(central.size())); u32(out, uint32_t(at)); u16(out, 0);
    return out;
}

std::array<double, 6> box(const Part& p) {
    std::array<double, 6> b{1e9, 1e9, 1e9, -1e9, -1e9, -1e9};
    for (const Point& n : p.nodes) {
        const double c[3] = {n.x, n.y, n.z};
        for (size_t i = 0; i < 3; ++i) { b[i] = std::min(b[i], c[i]); b[i + 3] = std::max(b[i + 3], c[i]); }
    }
    return b;
}

double volume(const Part& p) {   // positif : faces orientées vers l'extérieur
    double v = 0;
    for (const auto& t : p.triangles) {
        const Point &a = p.nodes[size_t(t[0])], &b = p.nodes[size_t(t[1])], &c = p.nodes[size_t(t[2])];
        v += (a.x * (b.y * c.z - b.z * c.y) + a.y * (b.z * c.x - b.x * c.z) + a.z * (b.x * c.y - b.y * c.x)) / 6.0;
    }
    return v;
}

bool sameBox(const std::array<double, 6>& a, const std::array<double, 6>& b) {
    for (size_t i = 0; i < 6; ++i) if (std::abs(a[i] - b[i]) > 0.01) return false;
    return true;
}

} // namespace

std::filesystem::path tempDir() {
    static const auto d = std::filesystem::temp_directory_path() / "vlcad_test_forza";
    return d;
}

std::string write(const std::string& name, const std::string& data) {
    const std::filesystem::path p = tempDir() / name;
    std::filesystem::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary).write(data.data(), std::streamsize(data.size()));
    return p.string();
}

const std::array<double, 6>& expected() {
    // x : -(0,5 à 1,5) ; profondeur : -(0 à 4) ; hauteur : 1 à 3 m.
    static const std::array<double, 6> b{-1500, -4000, 1000, -500, 0, 3000};
    return b;
}

void lzxRoundTrip() {
    std::string d;
    uint32_t r = 7;
    while (d.size() < 150001) {
        r = r * 1103515245u + 12345u;
        d += (r >> 16) % 3 ? "forza " + std::to_string((r >> 18) % 90) : std::string(1 + (r >> 20) % 40, char(r >> 24));
    }
    for (int type : {1, 2, 3})
        for (int window : {15, 16, 17, 18})
            for (size_t n : {size_t(1), size_t(777), size_t(32768), size_t(32769), d.size()})
                for (size_t block : {size_t(9001), size_t(50000)}) {
                    const std::string s = d.substr(0, n);
                    std::string out;
                    CHECK(lzxDecompress(lzx(s, window, type, block), n, window, out));
                    CHECK(out == s);
                }
    // Données abîmées ou tronquées : refus ou résultat faux, jamais de plantage.
    const std::string good = lzx(d, 17, 1, 50000);
    std::string out;
    CHECK(!lzxDecompress(good.substr(0, good.size() / 2), d.size(), 17, out));
    for (int i = 0; i < 300; ++i) {
        std::string bad = good;
        for (int k = 0; k < 4; ++k) { r = r * 1103515245u + 12345u; bad[(r >> 4) % bad.size()] = char(r >> 24); }
        lzxDecompress(bad, d.size(), 17, out);
    }
}

void modelbinVersions() {
    for (int minor : {0, 1, 2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13}) {
        std::vector<Part> parts;
        const Result r = readForza(write("m.modelbin", modelbin(minor)), parts);
        CHECK(r.ok);
        CHECK(parts.size() == (size_t(1)));
        CHECK(parts[0].name == (std::string("m")));
        if (minor >= 8) {
            CHECK(sameBox(box(parts[0]), expected()));
            CHECK(std::abs(std::abs(volume(parts[0])) - 8e9 / 6) < 1e5);   // fermé, orientation cohérente
        }
    }
}

void lowestDetailOnly() {
    std::vector<Part> parts;
    CHECK(readForza(write("far.modelbin", modelbin(12, false, 4 | 8)), parts).ok);
    CHECK(parts.size() == (size_t(1)));
}

void car(const std::string& game, const Kind& k) {
    const std::string dir = game + "/media/Cars/";
    const std::vector<ZipFile> files = {
        {"TST_Car_26.carbin", carbin(k), 21},
        {"scene\\exterior\\platform\\Body_A.modelbin", modelbin(12), 21},   // casse différente du .carbin
        {"scene/Interior/Dash/dash_a.modelbin", modelbin(12), 0},
        {"scene/Exterior/Hood/hood_a.modelbin", modelbin(12), 21},
        {"scene/Exterior/Hood/hood_b.modelbin", modelbin(12), 0},
    };
    const std::string zip = write(dir + "TST_Car_26.zip", makeZip(files));
    std::vector<Part> parts;
    Result r = readForza(zip, parts);
    CHECK(r.ok);
    CHECK(parts.size() == (size_t(2)));   // jante absente ; tableau de bord et capot « b » écartés
    CHECK(r.message.find("TST_Rim_wheelLF") != std::string::npos);
    CHECK(parts[0].name == (std::string("Body_A")));   // nom réel du fichier
    CHECK(parts[1].name == (std::string("hood_a")));
    CHECK(parts[1].assembly == ((std::vector<std::string>{"TST_Car_26", "Exterior"})));
    CHECK(sameBox(box(parts[0]), expected()));   // déjà en place : décalage du .carbin non appliqué

    // Jante dans un zip de la bibliothèque du jeu, à côté des voitures ; placée par le .carbin, déformée.
    write(dir + "_library/Scene/Wheels/TST_Rim.zip", makeZip({{"TST_Rim_wheelLF.modelbin", modelbin(12, true), 0}}));
    r = readForza(zip, parts);
    CHECK(r.ok && r.message.empty());
    CHECK(parts.size() == (size_t(3)));
    const double z = 1000.0 * 8.0 / 14.0;
    CHECK(sameBox(box(parts[1]), {1500, -4000 - z, 1000, 2500, -z, 3000}));
    CHECK(parts[1].assembly.back() == (std::string("Wheels")));
    CHECK(parts[1].name == (std::string("wheelLF")));

    // Voiture extraite dans son dossier.
    for (const ZipFile& f : files) {
        std::string n = f.name;
        std::replace(n.begin(), n.end(), '\\', '/');
        write(dir + "TST_Car_26/" + n, f.data);
    }
    r = readForza((tempDir() / (dir + "TST_Car_26/TST_Car_26.carbin")).string(), parts);
    CHECK(r.ok);
    CHECK(parts.size() == (size_t(3)));
}

void unreadableAssemblyFallsBack() {
    std::vector<Part> parts;
    const Result r = readForza(write("x/OLD.zip", makeZip({{"OLD.carbin", std::string(64, '\x7F'), 0},
        {"scene/a/hood_a.modelbin", modelbin(12), 0}, {"scene/a/hood_b.modelbin", modelbin(12), 0}})), parts);
    CHECK(r.ok && !r.message.empty());
    CHECK(parts.size() == (size_t(1)));
}

void refused() {
    std::vector<Part> parts;
    Result r = readForza(write("docs.zip", makeZip({{"readme.txt", "bonjour", 0}})), parts);
    CHECK(!r.ok && r.message.find("Forza") != std::string::npos);
    r = readForza(write("FH5.zip", makeZip({{"FH5.carbin", "xxxx", 22}})), parts);
    CHECK(!r.ok && r.message.find("chiffré") != std::string::npos);
    r = readForza(write("bad.modelbin", "n'importe quoi"), parts);
    CHECK(!r.ok && !r.message.empty());
    const std::string good = modelbin(12, true);
    uint32_t s = 3;
    for (size_t i = 0; i < 1500; ++i) {   // fichiers abîmés ou tronqués : jamais de plantage
        std::string bad = i % 3 ? good : good.substr(0, i * good.size() / 1500);
        for (int k = 0; k < 3 && !bad.empty(); ++k) { s = s * 1103515245u + 12345u; bad[(s >> 4) % bad.size()] = char(s >> 24); }
        readForza(write("fuzz.modelbin", bad), parts);
    }
}

// Matières : modèle, teinte (après une texture au chemin long), peinture constructeur, données abîmées.
void materials() {
    const auto text7 = [](std::string& s, const std::string& t) {
        size_t n = t.size();
        while (n > 127) { u8(s, unsigned(n & 127) | 128); n >>= 7; }
        u8(s, unsigned(n));
        s += t;
    };
    const auto param = [](std::string& s, uint32_t name, unsigned type) { u8(s, 3); u8(s, 0); u32(s, name); u8(s, type); zeros(s, 16); };
    const auto real = [](std::string& s, float v) { put(s, v); };
    Tint none, red;
    red.found = true;
    red.color = {0.6f, 0.01f, 0.01f};
    const Material paint = carPaint("x\\abarthred_solid_fia.materialbin", {0.5f, 0, 0});
    CHECK(paint.metallic == 0 && paint.clearcoat == 1 && carPaint("midnightblack_met_min.materialbin", {}).metallic > 0);
    const Material body = describe("Game:\\Media\\cars\\_library\\materials\\CarPaint_Default\\carPaint.materialbin", "carpaint|hood_a", none, none, paint);
    CHECK(body.color == paint.color && body.clearcoat == 1 && body.name == "carPaint");
    const Material screen = describe("Glass/Glass_Windshield.materialbin", "gls_window", red, none, paint);
    CHECK(screen.color[3] < 0.5f && screen.color[0] < 0.5f && screen.metallic == 0);
    const Material lamp = describe("Glass/Glass.materialbin", "gls_clear", none, red, paint);
    CHECK(lamp.color[0] == 0.6f && lamp.color[3] < 1);
    CHECK(describe("Metal/Chrome.materialbin", "x", none, none, paint).metallic == 1);
    CHECK(describe("Plastic/Plastic.materialbin", "blk", red, none, paint).color[0] == 0.6f);
    CHECK(describe("", "", none, none, paint).name == "Forza");

    std::string path, tints;
    text7(path, "Game:\\Media\\cars\\_library\\materials\\Leather\\Leather.materialbin");
    u8(tints, 3);
    param(tints, 1, 6); text7(tints, std::string(200, 'a')); u32(tints, 0);
    param(tints, 2, 2); real(tints, 5);
    param(tints, 0x53A946B6, 1); for (float v : {0.25f, 0.5f, 0.75f, 1.f}) real(tints, v);
    std::string colors;
    u8(colors, 1); u8(colors, 1); u32(colors, 1); text7(colors, "Body");
    for (float v : {1.f, 0.f, 0.f}) real(colors, v);
    text7(colors, "red_met.materialbin");
    const std::string material = bundle({{"MATI", 1, 0, path, {{"Name", "Leather"}}}, {"MTPR", 2, 0, tints, {}}});
    const auto load = [&](const std::string& m, const std::string& paints) {
        std::vector<ZipFile> files = {{"hood_a.modelbin", modelbin(12, false, 1, m), 0}};
        if (!paints.empty()) files.push_back({"ManufacturerColors.bin", paints, 0});
        std::vector<Part> parts;
        CHECK(readForza(write("mat.zip", makeZip(files)), parts).ok);
        CHECK(parts.size() == 1 && parts[0].material.size() == parts[0].triangles.size());
        for (int k : parts[0].material) CHECK(k >= 0 && size_t(k) < parts[0].materials.size());
        return parts[0].materials.at(size_t(parts[0].material.at(0)));
    };
    const Material leather = load(material, {});
    CHECK(leather.name == "Leather" && leather.color == (std::array<float, 4>{0.25f, 0.5f, 0.75f, 1}) && leather.roughness > 0.5f);
    path.clear();
    text7(path, "CarPaint.materialbin");
    const std::string painted = bundle({{"MATI", 1, 0, path, {}}}), chart = bundle({{"MNCL", 2, 0, colors, {}}});
    const Material red2 = load(painted, chart);
    CHECK(red2.color == (std::array<float, 4>{1, 0, 0, 1}) && red2.metallic > 0 && red2.clearcoat == 1);
    CHECK(load(painted, {}).clearcoat == 1);
    for (size_t n = 0; n < material.size(); n += 5) load(material.substr(0, n), chart.substr(0, n % chart.size()));
}

int main() {
    std::filesystem::remove_all(tempDir());
    setLanguage("fr");
    lzxRoundTrip();
    modelbinVersions();
    lowestDetailOnly();
    materials();
    car("Horizon 4", {5, 2, 3, 3, 16, true});
    car("Horizon 5", {6, 2, 3, 3, 18, true});
    car("Motorsport 7", {5, 2, 3, 3, 17, false});
    car("Motorsport 2023", {11, 3, 4, 4, 21, false});
    unreadableAssemblyFallsBack();
    refused();
    std::filesystem::remove_all(tempDir());
    std::puts("OK");
    return 0;
}
