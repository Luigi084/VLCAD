// Plugin « GLB » de VLCAD : programme indépendant, lancé par VLCAD (protocole : docs/PLUGINS.md).
//   vlcad-plugin-glb import <fichier.glb ou .gltf> <sortie.vlmesh> [langue]
//   vlcad-plugin-glb export <entrée.vlmesh> <sortie.glb> [langue]
// Code 0 : sortie écrite. Sinon : message d'erreur en UTF-8 sur la sortie d'erreur.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#endif

#include "Glb.h"
#include "GlbRead.h"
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

} // namespace

int main(int argc, char** argv) {
    const std::vector<std::string> a = arguments(argc, argv);
    if (a.size() < 4 || (a[1] != "export" && a[1] != "import")) {
        std::fprintf(stderr, "vlcad-plugin-glb import <input.glb> <output.vlmesh> [language]\n"
                             "vlcad-plugin-glb export <input.vlmesh> <output.glb> [language]\n");
        return 2;
    }
    if (a.size() > 4) glb::setLanguage(a[4]);
    const auto path = [](const std::string& s) { return std::filesystem::path(reinterpret_cast<const char8_t*>(s.c_str())); };
    const auto fail = [](const std::string& m) { std::fputs(m.c_str(), stderr); return 1; };
    const auto read = [](const std::filesystem::path& p, std::string& d) {
        std::ifstream in(p, std::ios::binary);
        if (!in) return false;
        d.assign((std::istreambuf_iterator<char>(in)), {});
        return true;
    };
    std::string in, out;
    if (!read(path(a[2]), in)) return fail(glb::trf("Impossible de lire le fichier : %1", {a[2]}));
    if (a[1] == "export") {
        if (const std::string why = glb::toGlb(in, out); !why.empty()) return fail(why);
    } else {
        const std::filesystem::path folder = path(a[2]).parent_path();
        glb::Scene scene;
        const auto load = [&](const std::string& name, std::string& d) { return read(folder / path(name), d); };
        if (const std::string why = glb::readGltf(in, load, scene); !why.empty()) return fail(why);
        out = glb::toMesh(scene);
    }
    std::ofstream f(path(a[3]), std::ios::binary);
    f.write(out.data(), std::streamsize(out.size()));
    f.close();
    return f ? 0 : fail(glb::trf("Impossible d'écrire le fichier : %1", {a[3]}));
}
