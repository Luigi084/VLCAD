#pragma once
// Nombres -> texte, indépendant de la langue du système.
// snprintf("%f") suit LC_NUMERIC : sous Linux en français (Qt appelle setlocale), il écrit « 10,000 ».
// Les cotes et messages de VLCAD utilisent toujours le point décimal, quel que soit le système.
#include <charconv>
#include <string>

namespace cao::geom {

inline std::string fixedNumber(double v, int decimals) {
    char buf[64];
    const auto r = std::to_chars(buf, buf + sizeof(buf), v, std::chars_format::fixed, decimals);
    if (r.ec != std::errc()) return "?";
    std::string out(buf, r.ptr);
    // « -0.000 » -> « 0.000 »
    if (out.size() > 1 && out[0] == '-' && out.find_first_not_of("0.", 1) == std::string::npos) out.erase(0, 1);
    return out;
}

} // namespace cao::geom
