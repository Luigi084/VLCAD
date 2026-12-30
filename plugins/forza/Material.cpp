#include "Material.h"

#include <algorithm>
#include <cctype>

namespace forza {
namespace {

// Familles reconnues dans le nom du modèle de matière, puis dans celui de la matière ; la première trouvée l'emporte.
// Les textures ne sont pas lues : teintes et brillances usuelles, remplacées par la teinte du fichier quand il y en a une.
struct Family {
    const char* key;
    float r, g, b, alpha, metallic, roughness, clearcoat;
};
constexpr Family kFamilies[] = {
    {"windshield", 0.10f, 0.13f, 0.12f, 0.22f, 0, 0.02f, 0},
    {"window", 0.05f, 0.07f, 0.065f, 0.35f, 0, 0.02f, 0},
    {"glass", 0.95f, 0.95f, 0.95f, 0.18f, 0, 0.05f, 0},
    {"mirror", 0.90f, 0.90f, 0.90f, 1, 1, 0.02f, 0},
    {"carbon", 0.02f, 0.02f, 0.02f, 1, 0, 0.35f, 1},
    {"wheelpaint", 0.36f, 0.35f, 0.35f, 1, 0.8f, 0.35f, 0.5f},
    {"wheel_badge", 0.60f, 0.60f, 0.60f, 1, 1, 0.25f, 0},
    {"badge", 0.75f, 0.75f, 0.75f, 1, 1, 0.20f, 0},
    {"metalpowder", 0.10f, 0.10f, 0.10f, 1, 0, 0.55f, 0},
    {"paintedmetal", 0.10f, 0.10f, 0.10f, 1, 0, 0.40f, 0},
    {"anodized", 0.13f, 0.13f, 0.13f, 1, 1, 0.35f, 0},
    {"gunmetal", 0.10f, 0.10f, 0.11f, 1, 1, 0.35f, 0},
    {"chrome", 0.55f, 0.56f, 0.56f, 1, 1, 0.05f, 0},
    {"titanium", 0.54f, 0.50f, 0.45f, 1, 1, 0.30f, 0},
    {"alum", 0.80f, 0.81f, 0.82f, 1, 1, 0.30f, 0},
    {"steel", 0.45f, 0.45f, 0.46f, 1, 1, 0.40f, 0},
    {"rotor", 0.35f, 0.35f, 0.36f, 1, 1, 0.35f, 0},
    {"emitter", 0.80f, 0.80f, 0.80f, 1, 1, 0.10f, 0},   // réflecteurs des feux
    {"screw_metallic", 0.60f, 0.60f, 0.60f, 1, 1, 0.35f, 0},
    {"metallic", 0.50f, 0.50f, 0.50f, 1, 1, 0.40f, 0},
    {"screw", 0.15f, 0.15f, 0.15f, 1, 1, 0.40f, 0},
    {"rubber", 0.012f, 0.012f, 0.012f, 1, 0, 0.85f, 0},
    {"tire", 0.012f, 0.012f, 0.012f, 1, 0, 0.90f, 0},
    {"leather", 0.012f, 0.012f, 0.012f, 1, 0, 0.60f, 0},
    {"alcantara", 0.02f, 0.02f, 0.02f, 1, 0, 0.95f, 0},
    {"suede", 0.02f, 0.02f, 0.02f, 1, 0, 0.95f, 0},
    {"fabric", 0.05f, 0.05f, 0.05f, 1, 0, 0.95f, 0},
    {"cloth", 0.05f, 0.05f, 0.05f, 1, 0, 0.95f, 0},
    {"carpet", 0.02f, 0.02f, 0.02f, 1, 0, 1.00f, 0},
    {"nylon", 0.02f, 0.02f, 0.02f, 1, 0, 0.80f, 0},
    {"stitch", 0.03f, 0.03f, 0.03f, 1, 0, 0.85f, 0},
    {"grille", 0.008f, 0.008f, 0.008f, 1, 0, 0.50f, 0},
    {"plate", 0.60f, 0.60f, 0.60f, 1, 0, 0.45f, 0},
    {"blackhole", 0.002f, 0.002f, 0.002f, 1, 0, 1.00f, 0},
    {"blackframe", 0.004f, 0.004f, 0.004f, 1, 0, 0.25f, 0},
    {"digital", 0.006f, 0.006f, 0.008f, 1, 0, 0.15f, 0},
    {"screen", 0.006f, 0.006f, 0.008f, 1, 0, 0.15f, 0},
    {"needle", 0.55f, 0.01f, 0.005f, 1, 0, 0.50f, 0},
    {"gauge", 0.01f, 0.01f, 0.01f, 1, 0, 0.60f, 0},
    {"undercarriage", 0.04f, 0.04f, 0.04f, 1, 0, 0.85f, 0},
    {"engine", 0.08f, 0.08f, 0.08f, 1, 0.5f, 0.60f, 0},
    {"interior", 0.03f, 0.03f, 0.03f, 1, 0, 0.70f, 0},
    {"plastic", 0.012f, 0.012f, 0.012f, 1, 0, 0.50f, 0},
    {"metal", 0.40f, 0.40f, 0.41f, 1, 1, 0.40f, 0},
    {"label", 0.40f, 0.40f, 0.40f, 1, 0, 0.60f, 0},
    {"detail", 0.03f, 0.03f, 0.03f, 1, 0, 0.60f, 0},
};

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string stem(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    const std::string f = slash == std::string::npos ? path : path.substr(slash + 1);
    return f.substr(0, f.find_last_of('.'));
}

} // namespace

Material carPaint(const std::string& file, const std::array<float, 3>& linear) {
    const std::string f = lower(stem(file));
    const bool flakes = f.find("_met") != std::string::npos || f.find("pearl") != std::string::npos || f.find("_mica") != std::string::npos;
    return {"CarPaint", {linear[0], linear[1], linear[2], 1}, flakes ? 0.5f : 0.0f, flakes ? 0.4f : 0.5f, 1};
}

Material describe(const std::string& path, const std::string& name, const Tint& base, const Tint& glass, const Material& paint) {
    const std::string model = stem(path), own = name.substr(0, name.find('|'));
    Material m;
    // Nom du modèle, commun à toutes les pièces : peu de matières, et on y lit de quoi il s'agit.
    m.name = !model.empty() ? model : !own.empty() ? own : "Forza";
    if (lower(model).find("carpaint") != std::string::npos || (model.empty() && lower(own).find("carpaint") != std::string::npos)) {
        const std::string n = m.name;
        m = paint;
        m.name = n;
        return m;
    }
    const Family* family = nullptr;
    for (const std::string& where : {lower(model), lower(own)})
        for (const Family& f : kFamilies)
            if (!family && where.find(f.key) != std::string::npos) family = &f;
    if (family) {
        m.color = {family->r, family->g, family->b, family->alpha};
        m.metallic = family->metallic;
        m.roughness = family->roughness;
        m.clearcoat = family->clearcoat;
    }
    if (m.color[3] < 1) {
        if (glass.found) {
            const auto& c = glass.color;
            std::copy(c.begin(), c.end(), m.color.begin());
            const float hi = std::max({c[0], c[1], c[2]}), lo = std::min({c[0], c[1], c[2]});
            if (hi - lo > 0.2f) m.color[3] = 0.65f;   // feux rouges et orange : couleur bien visible
        }
        if (lower(own).find("opaque") != std::string::npos) m.color[3] = 1;
    } else if (base.found) {
        std::copy(base.color.begin(), base.color.end(), m.color.begin());
    }
    return m;
}

} // namespace forza
