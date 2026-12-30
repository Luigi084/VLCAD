#pragma once
#include <array>
#include <string>
#include <vector>

namespace cao::geom {

// Aspect d'une matière, au sens des moteurs de jeu (glTF 2.0) : gardé de l'ouverture d'un modèle à son export.
struct Surface {
    std::string name;
    std::array<float, 4> color{0.46f, 0.49f, 0.54f, 1.0f};   // rouge, vert, bleu linéaires (pas sRGB), opacité
    float metallic = 0, roughness = 0.5f;                    // 0 à 1
    float clearcoat = 0;                                     // vernis (peinture de carrosserie), 0 à 1
    bool operator==(const Surface&) const = default;
};

float srgbToLinear(double v);   // 0 à 1
double linearToSrgb(double v);
// Couleur 0xRRGGBB (sRGB) posée sur un aspect ; l'opacité ne change pas.
void setSurfaceColor(Surface& s, int rgb);

} // namespace cao::geom
