#pragma once
#include <array>
#include <string>
#include <vector>

namespace blend {

struct Result {
    bool ok = false;
    std::string message;   // erreur ; si ok : vide, ou avertissement (lecture partielle)
};

using Point = std::array<double, 3>;   // mm, Z vers le haut

struct Part {
    std::string name;
    std::vector<std::string> assembly;   // collections, de la racine vers l'objet
    std::vector<Point> nodes;
    std::vector<std::array<int, 3>> triangles;
};

// Objets maillés visibles de la scène courante d'un fichier .blend (Blender 2.4 à 5.x, compressé ou non), sans
// Blender : une entrée par objet, à sa place, modificateur Miroir appliqué. Les autres modificateurs sont signalés.
Result readBlend(const std::string& path, std::vector<Part>& out);
Result readBlendData(std::string data, std::vector<Part>& out);

} // namespace blend
