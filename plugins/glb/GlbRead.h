#pragma once
#include <array>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace glb {

struct Look {   // matière, au sens de glTF
    std::string name;
    std::array<float, 7> v{1, 1, 1, 1, 1, 1, 0};   // rouge, vert, bleu linéaires, opacité, métal, rugosité, vernis
};
struct Piece {
    std::string name;
    std::vector<std::string> assembly;             // de la racine vers la pièce
    std::vector<std::array<double, 3>> nodes;      // mm, Z vers le haut
    std::vector<std::array<int, 3>> triangles;     // rangés par matière
    std::vector<std::pair<size_t, size_t>> runs;   // matière, nombre de triangles
};
struct Scene {
    std::vector<Look> looks;
    std::vector<Piece> pieces;
    std::string warning;
};

// Lit un .glb ou un .gltf (2.0). load : contenu d'un fichier cité par le .gltf, à côté de lui ; faux s'il manque.
// Vide si tout va bien, sinon message d'erreur traduit.
std::string readGltf(std::string_view data, const std::function<bool(const std::string&, std::string&)>& load, Scene& out);

// Scène au format « VLMESH03 » attendu par VLCAD (docs/PLUGINS.md).
std::string toMesh(const Scene& scene);

} // namespace glb
