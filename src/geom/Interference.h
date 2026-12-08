#pragma once
#include <utility>
#include <vector>
#include <TopoDS_Shape.hxx>
#include "IoResult.h"

namespace cao::geom {

// Détection d'interférences entre pièces (alpha 0.37) : volume commun de chaque paire de pièces solides.
// Les pièces dont les boîtes englobantes sont disjointes ne sont pas calculées. Un volume commun nul avec des faces
// qui se touchent est un contact (assemblage normal), pas une interférence.
struct InterferenceReport {
    struct Pair {
        int a = -1, b = -1;        // indices dans la liste donnée (a < b)
        double volume = 0;         // mm³
        TopoDS_Shape common;       // volume commun (pour l'afficher)
    };
    std::vector<Pair> interferences;            // du plus gros volume au plus petit
    std::vector<std::pair<int, int>> contacts;  // pièces qui se touchent sans s'interpénétrer
    std::vector<std::pair<int, int>> failed;    // calcul impossible (forme invalide…)
    std::vector<int> skipped;                   // pièces sans solide exact (maillage STL / OBJ, surfaces) : non vérifiées
    int pairsTested = 0;                        // paires dont les boîtes se recouvrent (booléen calculé)
};

// Volume en dessous duquel un volume commun est considéré comme nul (bruit numérique des faces confondues).
constexpr double kInterferenceMinVolume = 1e-4;   // mm³

IoResult findInterferences(const std::vector<TopoDS_Shape>& parts, InterferenceReport& out);

} // namespace cao::geom
