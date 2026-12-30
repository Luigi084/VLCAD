// Plugin « Forza » de VLCAD : programme indépendant, lancé par VLCAD (protocole : docs/PLUGINS.md).
//   vlcad-plugin-forza import <fichier> <sortie.vlmesh> [langue]
// Code 0 : sortie écrite. Sinon : message d'erreur en UTF-8 sur la sortie d'erreur.
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#endif

#include "Forza.h"
#include "Text.h"

namespace {

std::vector<std::string> arguments(int argc, char** argv) {
#ifdef _WIN32
    // Chemins accentués : la ligne de commande Unicode, pas argv (page de code locale).
    (void)argc; (void)argv;
    int n = 0;
    std::vector<std::string> v;
    if (LPWSTR* w = CommandLineToArgvW(GetCommandLineW(), &n)) {
        for (int i = 0; i < n; ++i) {
            std::string s(size_t(WideCharToMultiByte(CP_UTF8, 0, w[i], -1, nullptr, 0, nullptr, nullptr)), '\0');
            WideCharToMultiByte(CP_UTF8, 0, w[i], -1, s.data(), int(s.size()), nullptr, nullptr);
            s.resize(std::strlen(s.c_str()));
            v.push_back(std::move(s));
        }
        LocalFree(w);
    }
    return v;
#else
    return {argv, argv + argc};
#endif
}

template <typename T>
void put(std::string& s, T v) { char b[sizeof(T)]; std::memcpy(b, &v, sizeof(T)); s.append(b, sizeof(T)); }
void putText(std::string& s, const std::string& v) { put(s, uint32_t(v.size())); s += v; }

bool same(const forza::Material& a, const forza::Material& b) {   // « Steel » et « steel » : la même
    return a.color == b.color && a.metallic == b.metallic && a.roughness == b.roughness && a.clearcoat == b.clearcoat && a.name.size() == b.name.size() &&
           std::equal(a.name.begin(), a.name.end(), b.name.begin(), [](unsigned char x, unsigned char y) { return std::tolower(x) == std::tolower(y); });
}

} // namespace

int main(int argc, char** argv) {
    const std::vector<std::string> a = arguments(argc, argv);
    if (a.size() < 4 || a[1] != "import") {
        std::fprintf(stderr, "vlcad-plugin-forza import <input> <output.vlmesh> [language]\n");
        return 2;
    }
    if (a.size() > 4) forza::setLanguage(a[4]);
    std::vector<forza::Part> parts;
    const forza::Result r = forza::readForza(a[2], parts);
    if (!r.ok) {
        std::fputs(r.message.c_str(), stderr);
        return 1;
    }
    // Triangles rangés par matière ; matières communes à toutes les pièces.
    std::vector<forza::Material> materials;
    std::string body;
    for (const forza::Part& p : parts) {
        putText(body, p.name);
        put(body, uint32_t(p.assembly.size()));
        for (const std::string& g : p.assembly) putText(body, g);
        put(body, uint32_t(p.nodes.size()));
        for (const forza::Point& n : p.nodes) { put(body, n.x); put(body, n.y); put(body, n.z); }
        put(body, uint32_t(p.triangles.size()));
        std::vector<uint32_t> count(p.materials.size(), 0);
        for (size_t m = 0; m < p.materials.size(); ++m)
            for (size_t t = 0; t < p.triangles.size(); ++t) {
                if (p.material[t] != int(m)) continue;
                for (int i : p.triangles[t]) put(body, uint32_t(i));
                ++count[m];
            }
        put(body, uint32_t(p.materials.size()));
        for (size_t m = 0; m < p.materials.size(); ++m) {
            const auto it = std::find_if(materials.begin(), materials.end(), [&](const forza::Material& k) { return same(k, p.materials[m]); });
            put(body, uint32_t(it - materials.begin()));
            put(body, count[m]);
            if (it == materials.end()) materials.push_back(p.materials[m]);
        }
    }
    // Un nom par matière : « Plastic », « Plastic_2 »… pour les autres teintes du même modèle.
    std::map<std::string, int> used;
    for (forza::Material& m : materials) {
        std::string key = m.name;
        for (char& c : key) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (const int n = ++used[key]; n > 1) m.name += "_" + std::to_string(n);
    }
    std::string s = "VLMESH03";
    putText(s, r.message);
    put(s, uint32_t(materials.size()));
    for (const forza::Material& m : materials) {
        putText(s, m.name);
        for (float v : m.color) put(s, v);
        for (float v : {m.metallic, m.roughness, m.clearcoat}) put(s, v);
    }
    put(s, uint32_t(parts.size()));
    s += body;
    std::ofstream f(std::filesystem::path(reinterpret_cast<const char8_t*>(a[3].c_str())), std::ios::binary);
    f.write(s.data(), std::streamsize(s.size()));
    f.close();
    if (!f) {
        std::fputs(forza::trf("Impossible d'écrire le fichier : %1", {a[3]}).c_str(), stderr);
        return 1;
    }
    return 0;
}
