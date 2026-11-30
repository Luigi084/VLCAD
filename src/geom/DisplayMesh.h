#pragma once
#include <vector>
#include <TopoDS_Shape.hxx>

namespace cao::geom {

// Calcule à l'avance, en parallèle, le maillage d'affichage des pièces (précision identique à celle de la vue 3D,
// qui le réutilise). Les pièces placées plusieurs fois dans un assemblage partagent la même géométrie : chaque
// géométrie n'est maillée qu'une fois, et deux pièces qui partagent des faces ne sont jamais maillées en même
// temps (deux threads écrivant le même maillage corrompent la mémoire).
void prepareDisplayMesh(const std::vector<TopoDS_Shape>& shapes, int threads = 0);

} // namespace cao::geom
