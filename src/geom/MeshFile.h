#pragma once
#include <string>
#include <string_view>
#include <vector>
#include "IoResult.h"
#include "ShapeIO.h"

namespace cao::geom {

// Fichier « .vlmesh » produit par un plugin d'import (format : docs/PLUGINS.md) : pièces maillées nommées, rangées par
// sous-ensemble. Si la lecture réussit, le message contient l'avertissement éventuel du plugin.
IoResult parseMeshFile(std::string_view data, std::vector<NamedShape>& out);

} // namespace cao::geom
