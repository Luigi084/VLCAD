#pragma once
#include <cstddef>
#include <string>
#include <string_view>

namespace blend {

// Décompression « deflate » (RFC 1951), limit octets au plus. Faux si les données sont invalides ou trop grosses.
bool inflate(std::string_view in, size_t limit, std::string& out);

} // namespace blend
