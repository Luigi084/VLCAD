#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace forza {

struct Result {
    bool ok = false;
    std::string message;   // erreur ; si ok : vide, ou avertissement (lecture partielle)
};

uint32_t crc32(std::string_view d);
// Décompression « deflate » (RFC 1951). Faux si les données sont invalides ou n'ont pas la taille annoncée.
bool inflate(std::string_view in, size_t expectedSize, std::string& out);

// Archive zip des jeux Forza : méthodes « stockée », « deflate » et 21 (LZX), sans zip64.
class ZipArchive {
public:
    Result open(const std::string& path);   // chemin UTF-8
    Result openData(std::string data);
    Result read(const std::string& name, std::string& out) const;
    std::vector<std::string> names() const;   // séparateurs « / »

private:
    struct Entry {
        std::string name;
        unsigned method = 0, flags = 0;
        uint32_t crc = 0;
        uint64_t compSize = 0, size = 0, localOffset = 0;
    };
    std::string m_data;
    std::vector<Entry> m_entries;
};

bool readWholeFile(const std::string& path, std::string& out);

} // namespace forza
