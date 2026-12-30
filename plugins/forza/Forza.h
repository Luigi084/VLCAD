#pragma once
#include <array>
#include <string>
#include <vector>

#include "Material.h"
#include "Zip.h"

namespace forza {

struct Point { double x, y, z; };   // mm, Z vers le haut

struct Part {
    std::string name;
    std::vector<std::string> assembly;   // sous-ensembles, de la racine vers la pièce
    std::vector<Point> nodes;
    std::vector<std::array<int, 3>> triangles;
    std::vector<Material> materials;
    std::vector<int> material;   // rang dans materials de chaque triangle
};

// Modèles 3D des jeux Forza (moteur ForzaTech : Motorsport 5 à 2023, Horizon 2 à 5), en maillage :
//  - .zip d'une voiture (media/cars/XXX.zip) ou de tout autre objet du jeu ;
//  - .carbin (voiture extraite dans son dossier) ;
//  - .modelbin (une pièce).
// Une entrée par .modelbin, au plus haut niveau de détail. Voiture : configuration d'origine, vue extérieure ; jantes
// et pièces partagées cherchées aussi dans le dossier « _library » du jeu, à côté du zip.
Result readForza(const std::string& path, std::vector<Part>& out);

} // namespace forza
