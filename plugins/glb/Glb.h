#pragma once
#include <string>
#include <string_view>

namespace glb {

// Convertit un « VLMESH02 » de VLCAD (docs/PLUGINS.md) en glTF 2.0 binaire (.glb) : mètres, Y vers le haut, une pièce
// par nœud rangée dans ses sous-ensembles, exemplaires identiques partageant leur maillage, une matière par couleur.
// Vide si tout va bien, sinon message d'erreur traduit.
std::string toGlb(std::string_view mesh, std::string& out);

} // namespace glb
