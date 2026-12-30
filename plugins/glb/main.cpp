// Plugin « GLB » de VLCAD : programme indépendant, lancé par VLCAD (protocole : docs/PLUGINS.md).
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
    if (a.size() < 4 || a[1] != "export") {
        std::fprintf(stderr, "vlcad-plugin-glb export <input.vlmesh> <output.glb> [language]\n");
        return 2;
    }
    if (a.size() > 4) glb::setLanguage(a[4]);
    const auto path = [](const std::string& s) { return std::filesystem::path(reinterpret_cast<const char8_t*>(s.c_str())); };
    const auto fail = [](const std::string& m) { std::fputs(m.c_str(), stderr); return 1; };
    std::ifstream in(path(a[2]), std::ios::binary);
    const std::string mesh((std::istreambuf_iterator<char>(in)), {});
    if (!in.good() && !in.eof()) return fail(glb::trf("Impossible de lire le fichier : %1", {a[2]}));
    std::string out;
    if (const std::string why = glb::toGlb(mesh, out); !why.empty()) return fail(why);
    std::ofstream f(path(a[3]), std::ios::binary);
    f.write(out.data(), std::streamsize(out.size()));
    f.close();
    return f ? 0 : fail(glb::trf("Impossible d'écrire le fichier : %1", {a[3]}));
}
