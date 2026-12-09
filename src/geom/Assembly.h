#pragma once
// Contraintes d'assemblage (bêta 0.2) : coïncidence et distance entre faces planes, concentricité entre faces de
// révolution (cylindres, cônes), entre pièces différentes. Le solveur déplace les pièces libres (mouvement rigide).
#include <string>
#include <utility>
#include <vector>
#include <gp_Trsf.hxx>
#include <TopoDS_Face.hxx>
#include "IoResult.h"
#include "Pattern.h"

namespace cao::geom {

struct Part;

enum class MateType {
    Coincident = 0,   // faces planes plaquées : plans confondus, normales opposées (ou de même sens si flip)
    Distance = 1,     // faces planes parallèles à « value » mm (le long de la normale de la face a)
    Concentric = 2    // axes de deux faces de révolution (cylindre, cône) confondus
};

// Face désignée d'une pièce : identifiant stable de la pièce, face retrouvée par sa signature (coordonnées absolues,
// mises à jour quand la pièce bouge).
struct MateRef {
    unsigned part = 0;
    FaceRef face;
};

struct Mate {
    MateType type = MateType::Coincident;
    MateRef a, b;
    double value = 0;     // Distance : écart en mm
    bool flip = false;    // plans : normales de même sens (faces alignées côte à côte) au lieu d'opposées
    std::string name;     // « Coïncidence 1 »…
};

// « Coïncidence », « Distance », « Concentricité » (texte français, à traduire à l'affichage).
const char* mateTypeName(MateType t);

// La face convient-elle au type de contrainte (plane ; cylindre ou cône) ? Message clair sinon.
IoResult checkMateFace(MateType t, const TopoDS_Face& face);

FaceRef transformedRef(const FaceRef& r, const gp_Trsf& t);
// La pièce « partId » a bougé de t : ses références suivent.
void transformMateRefs(std::vector<Mate>& mates, unsigned partId, const gp_Trsf& t);
// Retire les contraintes qui citent la pièce ; renvoie leur nombre.
int dropMatesOf(std::vector<Mate>& mates, unsigned partId);

// Écart d'une contrainte dans la position actuelle des pièces (mm ; l'écart d'orientation est compté en mm sur la
// taille de l'ensemble). -1 si une pièce ou une face est introuvable.
double mateError(const std::vector<Part>& parts, const Mate& m);

struct MateSolve {
    std::vector<std::pair<int, gp_Trsf>> moves;   // indice de pièce -> mouvement rigide à appliquer
    std::vector<int> broken;                       // contraintes dont une face (ou la pièce) est introuvable
    std::vector<int> unsatisfied;                  // contraintes encore non satisfaites (échec)
    double maxError = 0;                           // écart maximal restant (mm)
    int iterations = 0;
};

// Résout toutes les contraintes : dans chaque groupe de pièces reliées, les pièces fixées (Part::fixed) ne bougent
// pas ; sans pièce fixée, la première du groupe sert de référence. Les autres bougent le moins possible.
// Les contraintes « broken » sont ignorées. Échec si les contraintes sont incompatibles (out.unsatisfied).
IoResult solveMates(const std::vector<Part>& parts, const std::vector<Mate>& mates, MateSolve& out);

} // namespace cao::geom
