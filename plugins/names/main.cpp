// Plugin « Traduction de l'arborescence » de VLCAD : programme indépendant, lancé par VLCAD (protocole : docs/PLUGINS.md).
//   vlcad-plugin-names names <entrée.txt> <sortie.txt> [langue]
// Un nom par ligne, en UTF-8 ; la sortie a le même nombre de lignes, dans le même ordre.
// Code 0 : sortie écrite. Sinon : message d'erreur en UTF-8 sur la sortie d'erreur.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#endif

#include "Names.h"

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
    if (a.size() < 4 || a[1] != "names") {
        std::fprintf(stderr, "vlcad-plugin-names names <input.txt> <output.txt> [language]\n");
        return 2;
    }
    const auto path = [](const std::string& s) { return std::filesystem::path(reinterpret_cast<const char8_t*>(s.c_str())); };
    std::ifstream in(path(a[2]), std::ios::binary);
    if (!in) {
        std::fprintf(stderr, "%s ?", a[2].c_str());
        return 1;
    }
    std::vector<std::string> list;
    for (std::string line; std::getline(in, line);) list.push_back(line);
    std::ofstream f(path(a[3]), std::ios::binary);
    for (const std::string& n : names::translate(list, a.size() > 4 ? a[4] : "en")) f << n << '\n';
    f.close();
    return f ? 0 : 1;
}
