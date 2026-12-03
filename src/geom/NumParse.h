#pragma once
#include <string>
#include <Standard_CString.hxx>

namespace cao::geom {

// Lecture d'un nombre décimal indépendante de la langue du système (point décimal, jamais de virgule), sur
// [first, last). Remplace std::from_chars(double), absent de la bibliothèque C++ d'Apple (libc++ de macOS).
// Retourne la position après le nombre (first si rien n'a été lu).
inline const char* parseDecimal(const char* first, const char* last, double& v) {
    if (first >= last) return first;
    const std::string tmp(first, last);   // Strtod attend une chaîne terminée par un zéro
    char* end = nullptr;
    const double r = Strtod(tmp.c_str(), &end);   // Strtod d'OpenCASCADE : toujours en « C » (point décimal)
    if (end == tmp.c_str()) return first;
    v = r;
    return first + (end - tmp.c_str());
}

} // namespace cao::geom
