// Conversion VLMESH02 -> GLB : structure du fichier, axes, unités, placements, exemplaires, couleurs.
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "Glb.h"
#include "GlbRead.h"
#include "Text.h"

#define CHECK(c) do { if (!(c)) { std::printf("ECHEC ligne %d : %s\n", __LINE__, #c); std::exit(1); } } while (0)

namespace {

template <typename T>
void put(std::string& s, T v) { char b[sizeof(T)]; std::memcpy(b, &v, sizeof(T)); s.append(b, sizeof(T)); }
void text(std::string& s, const std::string& v) { put(s, uint32_t(v.size())); s += v; }
template <typename T>
T at(const std::string& s, size_t p) { T v; CHECK(p + sizeof(T) <= s.size()); std::memcpy(&v, s.data() + p, sizeof(T)); return v; }
bool has(const std::string& s, const std::string& what) { return s.find(what) != std::string::npos; }

using Move = std::array<double, 12>;
const Move kIdentity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};

void part(std::string& s, const std::string& name, const std::vector<std::string>& groups, uint32_t mesh, const Move& m, uint32_t material) {
    text(s, name);
    put(s, uint32_t(groups.size()));
    for (const auto& g : groups) text(s, g);
    put(s, mesh);
    for (double v : m) put(s, v);
    put(s, uint32_t(1));
    put(s, material);
}

// Un triangle : (0,0,0), (1000,0,0), (0,2000,3000) mm.
std::string triangle(uint32_t last = 2) {
    std::string s = "VLMESH02";
    put(s, uint32_t(3));   // rouge verni, gris, verre
    text(s, "rouge"); for (float v : {1.f, 0.f, 0.f, 1.f, 0.f, 0.5f, 1.f}) put(s, v);
    text(s, "gris"); for (float v : {0.2158605f, 0.2158605f, 0.2158605f, 1.f, 1.f, 0.35f, 0.f}) put(s, v);
    text(s, "verre"); for (float v : {0.9f, 0.9f, 0.9f, 0.25f, 0.f, 0.02f, 0.f}) put(s, v);
    put(s, uint32_t(1));
    put(s, uint32_t(3));
    for (double v : {0., 0., 0., 1000., 0., 0., 0., 2000., 3000.}) put(s, v);
    for (int i = 0; i < 3; ++i) for (float v : {0.f, 0.f, 2.f}) put(s, v);
    put(s, uint32_t(1));
    put(s, uint32_t(0)); put(s, uint32_t(1)); put(s, last);
    put(s, uint32_t(1)); put(s, uint32_t(1));   // une face, un triangle
    return s;
}

} // namespace

int main() {
    glb::setLanguage("fr");
    std::string in = triangle(), out;
    put(in, uint32_t(5));
    part(in, "a", {"Groupe", "Sous \"é\""}, 0, kIdentity, 0);
    part(in, "b", {"Groupe"}, 0, {1, 0, 0, 10, 0, 1, 0, 20, 0, 0, 1, 30}, 0);
    part(in, "c", {}, 0, {0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0}, 1);      // 90° autour de Z
    part(in, "d", {}, 0, {-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}, 2);           // miroir : matrice
    part(in, "\xFF\n", {}, 0, {-1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1, 0}, 2);     // 180° ; nom invalide
    CHECK(glb::toGlb(in, out).empty());

    CHECK(out.substr(0, 4) == "glTF" && at<uint32_t>(out, 4) == 2 && at<uint32_t>(out, 8) == out.size());
    const uint32_t jsonSize = at<uint32_t>(out, 12);
    CHECK(jsonSize % 4 == 0 && out.substr(16, 4) == "JSON");
    const std::string json = out.substr(20, jsonSize);
    const size_t bin = 20 + jsonSize;
    CHECK(at<uint32_t>(out, bin) + bin + 8 == out.size() && out.substr(bin + 4, 4) == std::string("BIN\0", 4));

    // Z vers le haut, mm -> Y vers le haut, m : (0, 2000, 3000) devient (0, 3, -2).
    const float want[9] = {0, 0, 0, 1, 0, 0, 0, 3, -2};
    for (size_t i = 0; i < 9; ++i) CHECK(at<float>(out, bin + 8 + i * 4) == want[i]);
    CHECK(at<float>(out, bin + 8 + 36 + 4) == 1.0f);   // normale +Z -> +Y, normée
    CHECK(has(json, "\"min\":[0,0,-2],\"max\":[1,3,0]"));
    CHECK(at<uint16_t>(out, bin + 8 + 72 + 4) == 2);

    CHECK(has(json, "\"name\":\"Sous \\u0022é\\u0022\"") && has(json, "\"name\":\"?\\u000a\""));
    CHECK(has(json, "\"name\":\"b\",\"mesh\":0,\"translation\":[0.01,0.03,-0.02]"));
    CHECK(has(json, "\"name\":\"c\",\"mesh\":1,\"rotation\":[0,0.707106781,0,0.707106781]"));
    CHECK(has(json, "\"name\":\"d\",\"mesh\":2,\"matrix\":[-1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1]"));
    CHECK(has(json, "\"mesh\":2,\"rotation\":[0,1,0,0]"));
    CHECK(has(json, "\"baseColorFactor\":[1,0,0,1]") && has(json, "0.215861") && has(json, "\"alphaMode\":\"BLEND\"") && has(json, "\"clearcoatFactor\":1") && has(json, "\"metallicFactor\":1"));
    CHECK(!has(json, "\"mesh\":3"));   // 5 pièces, 3 matières : 3 maillages
    CHECK(json.find("\"name\":\"Groupe\"") == json.rfind("\"name\":\"Groupe\""));

    // Deux matières sur une pièce : une primitive par matière ; une seule matière : faces réunies.
    std::string two = triangle();
    two.resize(two.size() - 4 * 6);
    put(two, uint32_t(2));
    for (int i = 0; i < 2; ++i) for (uint32_t v : {0u, 1u, 2u}) put(two, v);
    put(two, uint32_t(2)); put(two, uint32_t(1)); put(two, uint32_t(2));
    put(two, uint32_t(2));
    text(two, "vitre"); put(two, uint32_t(0)); put(two, uint32_t(0));
    for (double v : kIdentity) put(two, v);
    put(two, uint32_t(2)); put(two, uint32_t(1)); put(two, uint32_t(2));
    part(two, "unie", {}, 0, kIdentity, 0);
    CHECK(glb::toGlb(two, out).empty());
    CHECK(has(out, "\"indices\":2,\"material\":1}") && has(out, "\"indices\":3,\"material\":2}") && has(out, "\"indices\":2,\"material\":0}"));

    // Relecture de l'export : places, noms, sous-ensembles, matières.
    glb::Scene scene;
    const auto nothing = [](const std::string&, std::string&) { return false; };
    CHECK(glb::toGlb(in, out).empty() && glb::readGltf(out, nothing, scene).empty());
    CHECK(scene.pieces.size() == 5 && scene.warning.empty());
    const auto near = [](const std::array<double, 3>& p, double x, double y, double z) { return std::abs(p[0] - x) + std::abs(p[1] - y) + std::abs(p[2] - z) < 1e-2; };
    for (const glb::Piece& p : scene.pieces) {
        CHECK(p.triangles.size() == 1 && p.nodes.size() == 3 && p.runs.size() == 1);
        if (p.name == "a") CHECK((p.assembly == std::vector<std::string>{"Groupe", "Sous \"é\""}) && near(p.nodes[2], 0, 2000, 3000) && scene.looks[p.runs[0].first].name == "rouge");
        if (p.name == "b") CHECK(p.assembly.size() == 1 && near(p.nodes[1], 1010, 20, 30));
        if (p.name == "c") CHECK(near(p.nodes[1], 0, 1000, 0) && scene.looks[p.runs[0].first].v[4] == 1);
        if (p.name == "d") CHECK(near(p.nodes[1], -1000, 0, 0) && p.triangles[0][1] == 2 && std::abs(scene.looks[p.runs[0].first].v[3] - 0.25f) < 1e-6f);
    }
    CHECK(glb::toMesh(scene).substr(0, 8) == "VLMESH03");
    const std::string good = out;
    for (size_t n = 0; n < good.size(); n += 3) CHECK(!glb::readGltf(std::string_view(good).substr(0, n), nothing, scene).empty() && scene.pieces.empty());
    uint32_t seed = 7;
    for (int i = 0; i < 4000; ++i) {   // octets abîmés : lu ou refusé, jamais un plantage
        std::string hurt = good;
        for (int k = 0; k < 4; ++k) { seed = seed * 1103515245u + 12345u; hurt[(seed >> 4) % hurt.size()] = char(seed >> 24); }
        glb::readGltf(hurt, nothing, scene);
    }

    // .gltf : tampon en base64 ou dans un fichier voisin, bandes de triangles, positions sur 16 bits, chiffres en exposant.
    const auto gltf = [](const std::string& uri, const std::string& extra = "") {
        return "{\"asset\":{\"version\":\"2.0\"},\"nodes\":[{\"mesh\":0,\"scale\":[1e-1,0.1,1E-1]}],\"meshes\":[{\"name\":\"carr\\u00e9\",\"primitives\":[{\"mode\":5,"
               "\"attributes\":{\"POSITION\":0}}]}],\"accessors\":[{\"bufferView\":0,\"componentType\":5122,\"count\":4,\"type\":\"VEC3\"}],"
               "\"bufferViews\":[{\"buffer\":0,\"byteLength\":32,\"byteStride\":8}],\"buffers\":[{\"byteLength\":32,\"uri\":\"" + uri + "\"}]" + extra + "}";
    };
    std::string square;
    for (const auto& p : {std::array<int, 3>{0, 0, 0}, {10, 0, 0}, {0, 10, 0}, {10, 10, 0}}) { for (int v : p) put(square, int16_t(v)); put(square, int16_t(0)); }
    std::string asked;
    const auto beside = [&](const std::string& name, std::string& d) { asked = name; d = square; return true; };
    CHECK(glb::readGltf(gltf("un%20carr%C3%A9.bin"), beside, scene).empty() && asked == "un carré.bin");
    CHECK(scene.pieces.size() == 1 && scene.pieces[0].name == "carré" && scene.pieces[0].triangles.size() == 2 && near(scene.pieces[0].nodes[3], 1000, 0, 1000));
    CHECK(scene.pieces[0].triangles[0] == (std::array<int, 3>{0, 1, 2}) && scene.pieces[0].triangles[1] == (std::array<int, 3>{1, 3, 2}));
    CHECK(glb::readGltf(gltf("data:application/octet-stream;base64,AAAAAAAAAAAKAAAAAAAAAAAACgAAAAAACgAKAAAAAAA="), nothing, scene).empty() && scene.pieces[0].triangles.size() == 2);
    asked.clear();
    for (const char* bad : {"../x.bin", "/etc/passwd", "C:/x.bin", "https://example.org/x.bin"}) CHECK(!glb::readGltf(gltf(bad), beside, scene).empty() && asked.empty());
    CHECK(has(glb::readGltf(gltf("x.bin", ",\"extensionsRequired\":[\"KHR_draco_mesh_compression\"]"), beside, scene), "Blender"));
    CHECK(!glb::readGltf("bonjour", nothing, scene).empty());

    // Données abîmées ou vides : un message, aucun fichier.
    for (size_t n = 0; n < in.size(); ++n) CHECK(!glb::toGlb(std::string_view(in).substr(0, n), out).empty() && out.empty());
    std::string bad = triangle(3);
    put(bad, uint32_t(1));
    part(bad, "a", {}, 0, kIdentity, 0);
    CHECK(!glb::toGlb(bad, out).empty());
    std::string none = "VLMESH02";
    put(none, uint32_t(0)); put(none, uint32_t(0)); put(none, uint32_t(0));
    CHECK(glb::toGlb(none, out) == "Aucune géométrie à exporter.");
    std::puts("OK");
    return 0;
}
