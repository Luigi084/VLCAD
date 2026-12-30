#pragma once
#include <string>
#include <vector>
#include <TopoDS_Shape.hxx>
#include "IoResult.h"
#include "Surface.h"

namespace cao::geom {

IoResult readStep(const std::string& path, TopoDS_Shape& out);
IoResult writeStep(const std::string& path, const TopoDS_Shape& shape);
IoResult readStl(const std::string& path, TopoDS_Shape& out);
// Le maillage est calcule en parallele. linDeflection en mm, angDeflection en radians.
IoResult writeStl(const std::string& path, const TopoDS_Shape& shape,
                  double linDeflection = 0.05, double angDeflection = 0.3);
// Choix du format selon l'extension (.step .stp .stl).
IoResult readFile(const std::string& path, TopoDS_Shape& out);

// Pièce nommée issue d'un fichier (assemblage éclaté).
struct NamedShape {
    std::string name;
    TopoDS_Shape shape;
    // bêta 0.8 : sous-ensembles qui contiennent la pièce (de la racine vers elle) et nom de la pièce-type (produit
    // STEP) dont elle est un exemplaire. Vides : à la racine, produit = name.
    std::vector<std::string> assembly;
    std::string product;
    // bêta 0.18 : matières d'un maillage importé, une par face de shape (dans l'ordre) ; vide : aucune.
    std::vector<Surface> surfaces;
};

// Lit un STEP en le décomposant en pièces : une entrée par pièce de l'assemblage (positions appliquées), et une
// entrée par corps si une pièce contient plusieurs solides. L'arborescence est gardée dans assembly (noms des
// sous-ensembles, deux exemplaires d'un même sous-ensemble numérotés) ; nom de la pièce : nom de l'exemplaire s'il
// en a un, sinon de la pièce-type ; les exemplaires d'une même pièce partagent la géométrie.
IoResult readStepParts(const std::string& path, std::vector<NamedShape>& out);
// Comme readFile, mais décompose les STEP (voir readStepParts). Un STL donne une seule entrée.
IoResult readFileParts(const std::string& path, std::vector<NamedShape>& out);
// Écrit un STEP contenant une pièce par entrée, avec son nom, dans l'arborescence de ses sous-ensembles. Les entrées
// qui partagent la même géométrie (exemplaires, à une position près) deviennent des exemplaires d'une seule pièce-type.
// Les maillages importés y sont écrits en petites faces planes (voir MeshFacet.h) : meshTolerance = écart permis en mm
// pour réduire leur nombre, négatif : choisi selon la taille de l'ensemble.
IoResult writeStepParts(const std::string& path, const std::vector<NamedShape>& parts, double meshTolerance = -1);

// Décompose une forme en solides. Les éléments non solides (surfaces, filaires) restent groupés
// dans une entrée supplémentaire. Renvoie une seule entrée si la forme ne contient qu'un solide.
std::vector<NamedShape> splitSolids(const TopoDS_Shape& shape, const std::string& baseName);

} // namespace cao::geom
