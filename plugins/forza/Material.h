#pragma once
#include <array>
#include <string>
#include <vector>

namespace forza {

struct Material {   // aspect au sens de glTF 2.0
    std::string name;
    std::array<float, 4> color{0.5f, 0.5f, 0.5f, 1};   // linéaire ; opacité
    float metallic = 0, roughness = 0.5f, clearcoat = 0;
    bool operator==(const Material&) const = default;
};

// Teinte lue dans les réglages d'une matière du jeu (couleur linéaire), par rôle.
struct Tint {
    bool found = false;
    std::array<float, 3> color{};
};

// Aspect d'une matière du jeu d'après son modèle (« …\Glass\Glass_Windshield.materialbin ») et son nom dans la pièce
// (« gls_window|glassf_a »). base : teinte de base ; glass : teinte du verre ; paint : peinture de la voiture.
Material describe(const std::string& path, const std::string& name, const Tint& base, const Tint& glass, const Material& paint);

// Peinture de carrosserie ; file : nom du modèle de peinture (« …solid… », « …met… »).
Material carPaint(const std::string& file, const std::array<float, 3>& linear);

} // namespace forza
