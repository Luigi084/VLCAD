#pragma once
#include <string>

namespace cao::geom {

struct IoResult {
    bool ok = false;
    std::string message;   // message d'erreur lisible (vide si ok)
};

} // namespace cao::geom
