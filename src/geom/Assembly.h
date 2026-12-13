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
    Concentric = 2,   // axes de deux faces de révolution (cylindre, cône) confondus
    // bêta 0.3
    Parallel = 3,     // deux plans (normales), deux axes, ou un axe parallèle à un plan
    Angle = 4,        // angle « value » (degrés, 0 à 180) entre deux normales de plans ou entre deux axes
    Tangent = 5       // cylindre tangent à un plan (côté extérieur de la face, ou intérieur si flip), ou deux
                      // cylindres tangents (extérieurement, ou intérieurement si flip)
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
    double value = 0;     // Distance : écart en mm ; Angle : degrés
    bool flip = false;    // Coïncidence, Distance : normales de même sens (faces alignées) au lieu d'opposées ;
                          // Tangence : tangence intérieure (autre côté du plan, ou cylindre dans l'autre)
    std::string name;     // « Coïncidence 1 »…
};

constexpr int kMateTypeCount = 6;

// « Coïncidence », « Distance », « Concentricité »… (texte français, à traduire à l'affichage).
const char* mateTypeName(MateType t);

// La face convient-elle au type de contrainte (plane ; cylindre ou cône…) ? Message clair sinon.
IoResult checkMateFace(MateType t, const TopoDS_Face& face);
// Les deux faces forment-elles une paire valable (angle : deux plans ou deux axes ; tangence : au moins un cylindre) ?
IoResult checkMatePair(MateType t, const TopoDS_Face& a, const TopoDS_Face& b);
// Angle actuel (degrés) entre les normales ou les axes des deux faces ; -1 si illisible.
double currentMateAngle(const TopoDS_Face& a, const TopoDS_Face& b);

// Après une modification de pièce : chaque référence retrouvée est remplacée par la signature de la face actuelle
// (centre, aire), pour que les modifications suivantes la retrouvent encore. Renvoie le nombre de références mises à jour.
int refreshMateRefs(const std::vector<Part>& parts, std::vector<Mate>& mates);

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
