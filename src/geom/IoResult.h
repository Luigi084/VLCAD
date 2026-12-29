#pragma once
#include <string>

namespace cao::geom {

struct IoResult {
    bool ok = false;
    std::string message;   // message d'erreur lisible ; si ok : vide, ou avertissement (lecture partielle)
};

} // namespace cao::geom
