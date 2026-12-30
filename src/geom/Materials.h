#pragma once
#include <string>
#include <vector>
#include "Surface.h"

namespace cao::geom {

// Aspect d'affichage d'un matériau (vue 3D).
// Glass, ClearPlastic : transparents ; Translucent : laisse passer la lumière sans qu'on voie au travers.
enum class MaterialFinish { Metal, Plastic, Wood, Rubber, Glass, ClearPlastic, Translucent };
// Opacité à l'affichage et à l'export, 0 à 1.
double finishOpacity(MaterialFinish f);

// Matériau de la bibliothèque industrielle : nom usuel, désignation normalisée, famille, masse volumique et aspect.
// Masses volumiques : valeurs nominales usuelles (normes EN et fiches des fabricants), à 20 °C.
struct IndustrialMaterial {
    std::string name;          // nom affiché et enregistré dans le projet (unique), ex. « Acier S235JR »
    std::string designation;   // désignation normalisée, ex. « EN 10025-2 — 1.0038 »
    std::string family;        // Aciers, Aciers inoxydables, Fontes, Aluminiums, Cuivreux, Titane, Autres métaux,
                               // Plastiques techniques, Plastiques transparents, Verres, Impression 3D, Bois et dérivés, Élastomères
    double density = 0;        // g/cm³
    int rgb = 0xB4BAC2;        // couleur d'affichage 0xRRGGBB (sRGB)
    MaterialFinish finish = MaterialFinish::Metal;
    std::string tariff;        // matière équivalente des tarifs du devis (vide : aucune)
};

// Bibliothèque complète, dans l'ordre d'affichage (familles groupées).
const std::vector<IndustrialMaterial>& materialLibrary();

// Matériau par son nom (nul si absent : projet ancien ou matière des tarifs).
const IndustrialMaterial* findMaterial(const std::string& name);

// Aspect à l'export (GLB, Blender) ; rgb : couleur de la pièce, -1 : celle du matériau.
Surface materialSurface(const IndustrialMaterial& m, int rgb = -1);

// Masse en kg d'un volume en mm³ pour une masse volumique en g/cm³.
inline double massKg(double volumeMm3, double densityGcm3) { return volumeMm3 * 1e-3 * densityGcm3 * 1e-3; }

} // namespace cao::geom
