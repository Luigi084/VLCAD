// Plugin « Blender » de VLCAD : programme indépendant, lancé par VLCAD (protocole : docs/PLUGINS.md).
//   vlcad-plugin-blend import <fichier> <sortie.vlmesh> [langue]
//   vlcad-plugin-blend export <entrée.vlmesh> <sortie.blend> [langue]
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

#include "Blend.h"
#include "BlendWrite.h"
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

} // namespace

int main(int argc, char** argv) {
    const std::vector<std::string> a = arguments(argc, argv);
    if (a.size() < 4 || (a[1] != "import" && a[1] != "export")) {
        std::fprintf(stderr, "vlcad-plugin-blend import <input> <output.vlmesh> [language]\n"
                             "vlcad-plugin-blend export <input.vlmesh> <output.blend> [language]\n");
        return 2;
    }
    if (a.size() > 4) blend::setLanguage(a[4]);
    const auto path = [](const std::string& s) { return std::filesystem::path(reinterpret_cast<const char8_t*>(s.c_str())); };
    const auto fail = [](const std::string& m) { std::fputs(m.c_str(), stderr); return 1; };
    std::string s;
    if (a[1] == "export") {
        std::ifstream in(path(a[2]), std::ios::binary);
        const std::string mesh((std::istreambuf_iterator<char>(in)), {});
        if (!in.good() && !in.eof()) return fail(blend::trf("Impossible de lire le fichier : %1", {a[2]}));
        if (const std::string why = blend::toBlend(mesh, s); !why.empty()) return fail(why);
    } else {
        std::vector<blend::Part> parts;
        const blend::Result r = blend::readBlend(a[2], parts);
        if (!r.ok) return fail(r.message);
        s = "VLMESH01";
        putText(s, r.message);
        put(s, uint32_t(parts.size()));
        for (const blend::Part& p : parts) {
            putText(s, p.name);
            put(s, uint32_t(p.assembly.size()));
            for (const std::string& g : p.assembly) putText(s, g);
            put(s, uint32_t(p.nodes.size()));
            for (const blend::Point& n : p.nodes)
                for (double c : n) put(s, c);
            put(s, uint32_t(p.triangles.size()));
            for (const auto& t : p.triangles)
                for (int i : t) put(s, uint32_t(i));
        }
    }
    std::ofstream f(path(a[3]), std::ios::binary);
    f.write(s.data(), std::streamsize(s.size()));
    f.close();
    return f ? 0 : fail(blend::trf("Impossible d'écrire le fichier : %1", {a[3]}));
}
