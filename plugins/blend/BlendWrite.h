#pragma once
#include <string>
#include <string_view>

namespace blend {

// Convertit un « VLMESH02 » de VLCAD (docs/PLUGINS.md) en fichier .blend au format de Blender 4.0 (lu par 4.0 et
// suivants) : mètres, un objet par pièce, sous-ensembles en collections, exemplaires identiques partageant leur maillage,
// une matière par couleur, arêtes vives marquées. Vide si tout va bien, sinon message d'erreur traduit.
std::string toBlend(std::string_view mesh, std::string& out);

} // namespace blend
