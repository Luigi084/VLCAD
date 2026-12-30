#include "Surface.h"

#include <algorithm>
#include <cmath>

namespace cao::geom {

float srgbToLinear(double v) {
    v = std::clamp(v, 0.0, 1.0);
    return float(v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4));
}

double linearToSrgb(double v) {
    v = std::clamp(v, 0.0, 1.0);
    return v <= 0.0031308 ? v * 12.92 : 1.055 * std::pow(v, 1 / 2.4) - 0.055;
}

void setSurfaceColor(Surface& s, int rgb) {
    for (size_t k = 0; k < 3; ++k) s.color[k] = srgbToLinear((rgb >> (16 - 8 * int(k)) & 255) / 255.0);
}

} // namespace cao::geom
