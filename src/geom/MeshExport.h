#pragma once
#include <string>
#include <vector>
#include "IoResult.h"
#include "ShapeIO.h"

namespace cao::geom {

struct ExportPart {
    NamedShape shape;
    int color = -1;   // 0xRRGGBB, -1 : couleur par défaut
};

// Fichier « VLMESH02 » donné aux plugins d'export (format : docs/PLUGINS.md) : maillages avec normales, puis pièces
// placées ; les exemplaires d'une même géométrie partagent leur maillage. Modifie le maillage des formes : donner des
// copies si elles sont affichées.
IoResult buildMeshFile(const std::vector<ExportPart>& parts, std::string& out);

} // namespace cao::geom
