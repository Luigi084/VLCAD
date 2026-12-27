#pragma once
// Contraintes d'assemblage (bêta 0.2) : coïncidence et distance entre faces planes, concentricité entre faces de
// révolution (cylindres, cônes), entre pièces différentes. Le solveur déplace les pièces libres (mouvement rigide).
#include <string>
#include <utility>
#include <vector>
#include <gp_Trsf.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Pnt.hxx>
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
    Tangent = 5,      // cylindre tangent à un plan (côté extérieur de la face, ou intérieur si flip), ou deux
                      // cylindres tangents (extérieurement, ou intérieurement si flip)
    // bêta 0.16 : contraintes mécaniques, qui lient des mouvements (pas des positions) : à partir de la position
    // actuelle, une rotation de la pièce a entraîne celle de la pièce b.
    Gear = 6,         // engrenage : axes a et b (faces cylindriques ou coniques, arêtes circulaires) ; b tourne de
                      // « value » fois l'angle de a, en sens inverse (même sens si flip : courroie, couronne)
    RackPinion = 7    // pignon et crémaillère : axe du pignon (a) et arête droite de la crémaillère (b) ; b avance de
                      // « value » mm (rayon primitif) par radian de rotation de a (sens inverse si flip)
};

// Élément désigné d'une pièce : identifiant stable de la pièce, élément retrouvé par sa signature (coordonnées
// absolues, mises à jour quand la pièce bouge). Bêta 0.14 : arêtes et sommets en plus des faces ; pour une arête,
// « face » porte la signature de l'arête : droite (type 1 : milieu, longueur dans area, direction) ou cercle / arc
// (type 2 : centre du cercle, longueur, normale) ; pour un sommet : son point (center).
enum class MateRefKind { Face = 0, Edge = 1, Vertex = 2 };
struct MateRef {
    unsigned part = 0;
    FaceRef face;
    MateRefKind kind = MateRefKind::Face;
};

struct Mate {
    MateType type = MateType::Coincident;
    MateRef a, b;
    double value = 0;     // Distance : écart en mm ; Angle : degrés
    bool flip = false;    // Coïncidence, Distance : normales de même sens (faces alignées) au lieu d'opposées ;
                          // Tangence : tangence intérieure (autre côté du plan, ou cylindre dans l'autre)
    std::string name;     // « Coïncidence 1 »…
    // bêta 0.14 : distance ou angle entre deux bornes (charnière, coulisseau) : la contrainte ne joue qu'en dehors
    // de [min, max] ; « value » est alors sans effet.
    bool limited = false;
    double min = 0, max = 0;
};

constexpr int kMateTypeCount = 8;

// « Coïncidence », « Distance », « Concentricité »… (texte français, à traduire à l'affichage).
const char* mateTypeName(MateType t);

// La face convient-elle au type de contrainte (plane ; cylindre ou cône…) ? Message clair sinon.
IoResult checkMateFace(MateType t, const TopoDS_Face& face);
// Bêta 0.14 : signatures d'arête et de sommet, et recherche dans une forme (null si introuvable).
FaceRef mateEdgeRef(const TopoDS_Edge& edge);
FaceRef mateVertexRef(const TopoDS_Vertex& v);
TopoDS_Shape findMateElement(const TopoDS_Shape& shape, const MateRef& ref);
// L'élément (face, arête droite ou circulaire, sommet) convient-il au type ? Et la paire ?
IoResult checkMateElement(MateType t, const TopoDS_Shape& element);
IoResult checkMateElements(MateType t, const TopoDS_Shape& a, const TopoDS_Shape& b);
// Rayon d'une face cylindrique ou d'une arête circulaire (0 sinon) : rapport d'engrenage proposé (bêta 0.16).
double mateElementRadius(const TopoDS_Shape& element);
// Signature d'un élément choisi (face, arête ou sommet), avec son genre.
MateRef mateRefOf(unsigned part, const TopoDS_Shape& element);
// Valeur actuelle (distance en mm, signée pour deux plans ; angle en degrés) mesurée par une contrainte de distance ou
// d'angle ; faux si les éléments sont introuvables ou si la contrainte n'est ni une distance ni un angle.
bool currentMateValue(const std::vector<Part>& parts, const Mate& m, double& out);
// Contraintes de la bêta 0.14 (arête, sommet, bornes) : perdues ou fausses avant, format de fichier 13.
bool usesMatesBeta14(const std::vector<Mate>& mates);
// Bêta 0.16 : engrenage, pignon-crémaillère ?
bool usesMatesBeta16(const std::vector<Mate>& mates);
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

// Bêta 0.14 : glisser une pièce en respectant les contraintes. Le point « grab » de la pièce d'indice dragPart est
// amené au plus près de « target » sans défaire aucune contrainte (la pièce ne bouge que selon ce qui lui reste
// libre, et entraîne les pièces qui lui sont liées) ; dragPart n'est jamais la référence de son groupe. Échec si la
// pièce est fixe ou si les contraintes ne sont plus satisfaites.
IoResult dragWithMates(const std::vector<Part>& parts, const std::vector<Mate>& mates, int dragPart, const gp_Pnt& grab,
                       const gp_Pnt& target, MateSolve& out);

// Bêta 0.14 : degrés de liberté qui restent à chaque pièce, d'après les contraintes (dans leur position actuelle,
// supposée satisfaite). rotations : nombre de rotations libres ; translations : translations pures libres (dof =
// rotations + translations). Référence de groupe et pièce fixe : 0 (immobiles). redundantMates : contraintes
// redondantes (indices dans « mates ») : compatibles, mais elles ne retirent aucun mouvement que les autres ne
// retirent déjà ; redundant : leur nombre.
struct PartDof {
    int part = -1;          // indice de la pièce
    int dof = 6, rotations = 3, translations = 3;
    bool fixed = false, reference = false, constrained = false;   // constrained : citée par une contrainte
};
struct DofReport {
    std::vector<PartDof> parts;
    std::vector<int> redundantMates;
    int redundant = 0;
};
IoResult mateDof(const std::vector<Part>& parts, const std::vector<Mate>& mates, DofReport& out);

} // namespace cao::geom
