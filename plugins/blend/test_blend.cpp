// Import Blender sur de vrais fichiers. Les valeurs attendues viennent de Blender (maillages évalués, versions 2.48 à 5.3).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>

#include "Blend.h"
#include "BlendWrite.h"
#include "Text.h"

using namespace blend;

#define CHECK(c) do { if (!(c)) { std::printf("ECHEC ligne %d (%s) : %s\n", __LINE__, current.c_str(), #c); std::exit(1); } } while (0)

namespace {

std::string dir, current;

std::string load(const std::string& name) {
    current = name;
    std::ifstream f(dir + "/" + name, std::ios::binary);
    std::string d((std::istreambuf_iterator<char>(f)), {});
    CHECK(!d.empty());
    return d;
}

double volume(const Part& p) {   // positif : faces orientées vers l'extérieur
    double v = 0;
    for (const auto& t : p.triangles) {
        const Point &a = p.nodes[size_t(t[0])], &b = p.nodes[size_t(t[1])], &c = p.nodes[size_t(t[2])];
        v += (a[0] * (b[1] * c[2] - b[2] * c[1]) + a[1] * (b[2] * c[0] - b[0] * c[2]) + a[2] * (b[0] * c[1] - b[1] * c[0])) / 6;
    }
    return v;
}

bool box(const Part& p, const std::array<double, 6>& want) {
    for (size_t k = 0; k < 3; ++k) {
        double lo = 1e9, hi = -1e9;
        for (const auto& t : p.triangles)
            for (const int i : t) { lo = std::min(lo, p.nodes[size_t(i)][k]); hi = std::max(hi, p.nodes[size_t(i)][k]); }
        if (std::abs(lo - want[k]) > 1e-3 || std::abs(hi - want[k + 3]) > 1e-3) return false;
    }
    return true;
}

void cube(const std::string& file) {
    std::vector<Part> parts;
    const Result r = readBlendData(load(file), parts);
    CHECK(r.ok);
    CHECK(parts.size() == 1 && parts[0].name == "Cube" && parts[0].triangles.size() == 12);
    CHECK(box(parts[0], {-1, -1, -1, 1, 1, 1}) && std::abs(volume(parts[0]) - 8) < 1e-6);
    CHECK(r.message.find("sans unité") != std::string::npos);
}

void scene(const std::string& file, bool constraintKnown) {
    std::vector<Part> parts;
    const Result r = readBlendData(load(file), parts);
    CHECK(r.ok);
    CHECK(parts.size() == 22);
    std::map<std::string, const Part*> by;
    for (const Part& p : parts) {
        by[p.name] = &p;
        CHECK((volume(p) > 0) == (p.name != "crochet"));   // même avec une échelle négative ; « crochet » est dessiné à l'envers
    }
    for (const char* hidden : {"exclu", "collmasq", "oeil", "viewport", "fil"}) CHECK(!by.count(hidden));
    CHECK(box(*by["rotAXIS_ANGLE"], {8.5512, 3.7858, 1.7060, 11.9659, 7.0462, 5.5669}));
    CHECK(box(*by["rotXZY"], {29.4447, 3.3362, -0.3987, 32.5482, 6.2527, 2.0000}));
    CHECK(box(*by["rotYZX"], {50.0000, 1.7724, 1.1989, 53.9999, 6.0834, 4.5273}));
    CHECK(box(*by["rotZYX"], {70.0000, 3.4749, 0.5434, 73.7225, 6.5813, 4.4134}));
    CHECK(box(*by["étoile"], {-0.8758, 46.9953, -2.8662, 1.8366, 52.9000, 2.9322}));
    CHECK(box(*by["crochet"], {20.0000, 49.0000, 0.0000, 26.0000, 50.0000, 6.0000}));
    CHECK(box(*by["rotQUATERNION"], {0.0000, 2.6413, 1.0660, 4.0900, 6.7510, 3.5116}));
    CHECK(box(*by["rotXYZ"], {20.0000, 1.3641, 1.3025, 23.5693, 5.6469, 4.9957}));
    CHECK(box(*by["rotYXZ"], {40.0000, 1.6231, 1.3791, 43.4056, 5.9711, 5.3111}));
    CHECK(box(*by["rotZXY"], {60.0000, 3.1046, 0.4161, 64.0838, 6.1884, 4.3904}));
    CHECK(box(*by["parent"], {-1.4769, 29.2229, 0.0000, 2.2909, 32.6313, 3.5916}));
    CHECK(box(*by["enfant"], {5.0000, 30.0000, 0.1585, 8.0647, 32.0000, 2.6209}));
    CHECK(box(*by["petit-enfant"], {8.3659, 30.0000, 2.3197, 11.4306, 32.0000, 4.7821}));
    CHECK(box(*by["miroirX"], {29.0000, 48.0000, 0.0000, 31.0000, 52.0000, 3.0000}));
    CHECK(box(*by["miroirObj"], {37.2176, 47.1149, -0.0998, 44.3282, 51.9601, 3.3209}));
    CHECK(box(*by["biseau"], {60.0000, 50.0000, 0.0000, 61.0000, 52.0000, 3.0000}));
    CHECK(box(*by["biseau-off"], {64.0000, 50.0000, 0.0000, 65.0000, 52.0000, 3.0000}));
    CHECK(std::abs(volume(*by["crochet"]) + 17) < 1e-3);   // face concave
    CHECK((by["rotXYZ"]->assembly == std::vector<std::string>{"Moteur"}));
    CHECK((by["rotXZY"]->assembly == std::vector<std::string>{"Moteur", "Carter"}));
    CHECK((by["vis"]->assembly == std::vector<std::string>{"Moteur", "inst1"}));
    CHECK(r.message.find("biseau (Biseau)") != std::string::npos && r.message.find("biseau-off") == std::string::npos);
    CHECK(r.message.find("texte") != std::string::npos);
    CHECK((r.message.find("contraint") == std::string::npos) == constraintKnown);
}

void damaged(const std::string& file) {   // tronqué ou abîmé : un message, jamais un plantage
    const std::string good = load(file);
    std::vector<Part> parts;
    uint32_t s = 5;
    for (int i = 0; i < 150; ++i) {
        std::string bad = i % 3 ? good : good.substr(0, size_t(i) * good.size() / 150);
        for (int k = 0; k < 12 && !bad.empty(); ++k) { s = s * 1103515245u + 12345u; bad[(s >> 3) % bad.size()] = char(s >> 24); }
        const Result r = readBlendData(std::move(bad), parts);
        CHECK(r.ok || !r.message.empty());
    }
    CHECK(!readBlendData("bonjour", parts).ok);
}

template <typename T>
void put(std::string& s, T v) { char b[sizeof(T)]; std::memcpy(b, &v, sizeof(T)); s.append(b, sizeof(T)); }
void text(std::string& s, const std::string& v) { put(s, uint32_t(v.size())); s += v; }

// Écriture puis relecture : places, noms, collections, exemplaires, miroir, faces en double.
void written() {
    current = "écriture";
    std::string in = "VLMESH02";
    put(in, uint32_t(2));
    text(in, "Peinture"); for (float v : {0.5f, 0.f, 0.f, 1.f, 0.f, 0.5f, 1.f}) put(in, v);
    text(in, "Verre"); for (float v : {0.9f, 0.9f, 0.9f, 0.25f, 0.f, 0.02f, 0.f}) put(in, v);
    put(in, uint32_t(2));
    // Pavé 30 x 20 x 10 mm, normales par face ; second maillage sans triangle.
    static const int quads[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
    static const float normals[6][3] = {{0, 0, -1}, {0, 0, 1}, {0, -1, 0}, {0, 1, 0}, {-1, 0, 0}, {1, 0, 0}};
    put(in, uint32_t(24));
    for (const auto& q : quads) for (int c : q) { put(in, c & 1 ? 30.0 : 0.0); put(in, c & 2 ? 20.0 : 0.0); put(in, c & 4 ? 10.0 : 0.0); }
    for (const auto& n : normals) for (int i = 0; i < 4; ++i) for (float v : n) put(in, v);
    put(in, uint32_t(13));   // le premier triangle deux fois
    for (uint32_t v : {0u, 1u, 2u}) put(in, v);
    for (uint32_t f = 0; f < 6; ++f) for (uint32_t v : {0u, 1u, 2u, 0u, 2u, 3u}) put(in, f * 4 + v);
    put(in, uint32_t(2)); put(in, uint32_t(7)); put(in, uint32_t(13));   // deux faces : deux matières
    put(in, uint32_t(0));
    put(in, uint32_t(0));
    put(in, uint32_t(0));
    const std::string geometry = in;
    struct P { std::string name; std::vector<std::string> groups; uint32_t mesh; std::array<double, 12> m; std::vector<uint32_t> slots; };
    const std::string longName = "Pièce au nom beaucoup trop long pour Blender, qui s'arrête à soixante-trois octets";
    const std::vector<P> list = {
        {"bloc", {"Voiture", "Châssis"}, 0, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}, {0, 1}},
        {"bloc", {"Voiture"}, 0, {0, -1, 0, 100, 1, 0, 0, 200, 0, 0, 1, 300}, {1}},
        {"retourné", {"Voiture", "Roue"}, 0, {-1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1, 0}, {0}},
        {"miroir", {}, 0, {-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}, {0}},
        {"vide", {}, 1, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}, {0}},
        {longName, {"Autre", "Roue"}, 0, {1, 0, 0, 5, 0, 1, 0, 0, 0, 0, 1, 0}, {0}}};
    put(in, uint32_t(list.size()));
    for (const P& p : list) {
        text(in, p.name);
        put(in, uint32_t(p.groups.size()));
        for (const auto& g : p.groups) text(in, g);
        put(in, p.mesh);
        for (double v : p.m) put(in, v);
        put(in, uint32_t(p.slots.size()));
        for (uint32_t k : p.slots) put(in, k);
    }
    std::string out;
    CHECK(toBlend(in, out).empty());
    CHECK(out.compare(0, 12, "BLENDER-v400") == 0);
    std::vector<Part> parts;
    const Result r = readBlendData(out, parts);
    CHECK(r.ok && r.message.empty());
    CHECK(parts.size() == 5);
    std::map<std::string, const Part*> by;
    for (const Part& p : parts) {
        by[p.name] = &p;
        CHECK(p.triangles.size() == 12 && p.nodes.size() == 8);
        CHECK(std::abs(volume(p) - 6000) < 0.01);   // faces vers l'extérieur, miroir compris
    }
    CHECK(by.count("bloc") && by.count("bloc.001") && by.count("retourné") && by.count("miroir"));
    CHECK(box(*by["bloc"], {0, 0, 0, 30, 20, 10}));
    CHECK(box(*by["bloc.001"], {80, 200, 300, 100, 230, 310}));
    CHECK(box(*by["retourné"], {-30, -20, 0, 0, 0, 10}));
    CHECK(box(*by["miroir"], {-30, 0, 0, 0, 20, 10}));
    CHECK((by["bloc"]->assembly == std::vector<std::string>{"Voiture", "Châssis"}));
    CHECK((by["bloc.001"]->assembly == std::vector<std::string>{"Voiture"}));
    CHECK(by["miroir"]->assembly.empty());
    CHECK(by["retourné"]->assembly.size() == 2 && by["retourné"]->assembly[1] == "Roue");
    size_t shortened = 0;
    for (const auto& [name, p] : by) if (longName.compare(0, name.size(), name) == 0) shortened = name.size();
    CHECK(shortened >= 60 && shortened <= 63);

    // Données abîmées ou vides : un message, aucun fichier.
    for (size_t n = 0; n < in.size(); n += 7) CHECK(!toBlend(std::string_view(in).substr(0, n), out).empty() && out.empty());
    std::string none = geometry;
    put(none, uint32_t(0));
    CHECK(!toBlend(none, out).empty());
}

} // namespace

int main(int argc, char** argv) {
    dir = argc > 1 ? argv[1] : "tests";
    setLanguage("fr");
    cube("cube-2.48.blend");
    cube("cube-2.50.blend");
    scene("scene-4.0.blend", true);
    scene("scene-4.5.blend", false);
    scene("scene-5.3.blend", false);
    written();
    damaged("cube-2.48.blend");
    damaged("cube-2.50.blend");
    std::puts("OK");
    return 0;
}
