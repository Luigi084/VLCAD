#pragma once
// Assistant de perçage (bêta 0.2) : trous simples, taraudés, lamés et fraisés aux dimensions normalisées,
// placés aux centres des cercles d'une esquisse.
#include <string>
#include <vector>
#include <TopoDS_Shape.hxx>
#include "Entity2D.h"
#include "IoResult.h"

namespace cao::geom {

enum class HoleType {
    Simple = 0,        // trou lisse (passage ou Ø libre)
    Tapped = 1,        // taraudé : perçage au Ø de taraudage ; filet modélisé si threadModeled (bêta 0.5),
                       // sinon cosmétique (information seule)
    Counterbore = 2,   // lamé pour vis à tête cylindrique à six pans creux (ISO 4762)
    Countersink = 3    // fraisé pour vis à tête fraisée à six pans creux (ISO 10642), 90°
};

// Série des trous de passage ISO 273.
enum class HoleFit { Fine = 0, Medium = 1 };

// Dimensions normalisées d'une taille de filetage métrique ISO à pas gros (mm).
struct MetricSize {
    const char* name;      // « M6 »
    double d;              // diamètre nominal
    double pitch;          // pas gros (ISO 261)
    double tapDrill;       // foret de taraudage usuel (ISO 2306, ≈ d − P)
    double clearFine;      // passage série fine (ISO 273)
    double clearMedium;    // passage série moyenne (ISO 273)
    double cboreDiameter;  // Ø de lamage, DIN 974-1 rangée 1 (ISO 4762 sans rondelle)
    double cboreDepth;     // profondeur de lamage = hauteur de tête k max d'ISO 4762 (= d) : tête affleurante
    double cskDiameter;    // Ø de fraisure = dk théorique max d'ISO 10642 : tête affleurante
};

// M3 à M20 (M14 compris).
const std::vector<MetricSize>& metricSizes();
const MetricSize* metricSize(const std::string& name);

struct HoleSpec {
    HoleType type = HoleType::Simple;
    std::string size;               // « M6 » ; vide = trou simple de Ø libre
    HoleFit fit = HoleFit::Medium;  // série de passage (simple de passage, lamé, fraisé)
    double diameter = 6.6;          // Ø de perçage (passage, ou Ø de taraudage)
    bool through = true;            // débouchant (à travers tout)
    double depth = 20;              // borgne : profondeur de la partie cylindrique, depuis la face
    double tipAngle = 118;          // borgne : angle de pointe du foret, 0 = fond plat
    double cboreDiameter = 11, cboreDepth = 6;
    double cskDiameter = 13.44, cskAngle = 90;
    double threadPitch = 1, threadDepth = 9;   // taraudé : pas et longueur filetée
    bool threadModeled = false;                // bêta 0.5 : filet hélicoïdal réel (sinon cosmétique)
    bool threadLeftHand = false;               // bêta 0.5 : filet à gauche (filet modélisé)
};

// Taraudage modélisé : filetage correspondant (diamètre nominal de la taille, pas, longueur, à gauche) ;
// throughLength : profondeur utilisée pour un trou débouchant.
struct ThreadSpec;
bool holeThreadSpec(const HoleSpec& spec, double throughLength, ThreadSpec& out);

// Valeurs normalisées pour un type et une taille ; size vide ou inconnue : spec par défaut du type.
// Borgne par défaut pour un taraudé (profondeur 2·d, filetage 1,5·d), débouchant sinon.
HoleSpec standardHole(HoleType type, const std::string& size, HoleFit fit = HoleFit::Medium);

// Contrôle des valeurs (diamètres, profondeurs, angles cohérents) ; message clair sinon.
IoResult validateHole(const HoleSpec& spec);

// Outil d'enlèvement d'un trou, axe Z : la face est en z = 0, la matière en z < 0 (rien au-dessus du plan).
// throughLength : profondeur utilisée pour un trou débouchant.
IoResult holeTool(const HoleSpec& spec, double throughLength, TopoDS_Shape& out);

// Volume exact enlevé par un trou dans une matière pleine d'épaisseur « thickness » (tests, contrôle), sans le filet
// modélisé d'un taraudage (voir threadToolVolume).
double holeVolume(const HoleSpec& spec, double thickness);

// Centres des cercles de l'esquisse (doublons fusionnés) : positions des trous.
std::vector<Vec2> holeCenters(const Drawing& d, double tolerance = 1e-6);

// « Lamé M6 (ISO 4762) — Ø 6,6 / Ø 11 × 6, débouchant »…
std::string holeDescription(const HoleSpec& spec);

} // namespace cao::geom
