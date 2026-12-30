#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace blend {

struct FormatError {
    std::string what;
};

// Un fichier .blend est une suite de blocs mémoire copiés tels quels, suivie de la description (« DNA ») de toutes les
// structures C de la version de Blender qui l'a écrit : les champs se retrouvent par leur nom, quelle que soit la
// version, la taille des pointeurs et l'ordre des octets.
class BlendFile {
public:
    struct Field {
        std::string type;        // sans « * »
        bool pointer = false;
        size_t offset = 0, count = 1;   // count : nombre d'éléments du tableau
    };
    struct Struct {
        std::string name;
        size_t size = 0;
        std::unordered_map<std::string, Field> fields;
    };
    struct Block {
        uint32_t code = 0;       // « OB », « ME », « DATA »…
        uint64_t address = 0;    // adresse d'origine : valeur des pointeurs
        const Struct* type = nullptr;
        size_t count = 0, owner = 0;   // owner : rang du bloc principal (objet, maillage…) auquel il appartient
        std::string_view data;
    };

    // Vue sur une structure ; un champ absent de cette version vaut 0 / vide.
    class View {
    public:
        View() = default;
        View(const BlendFile* f, const Struct* t, std::string_view d, size_t owner) : m_f(f), m_t(t), m_d(d), m_owner(owner) {}
        explicit operator bool() const { return m_t != nullptr; }
        bool has(const std::string& field) const { return m_t && m_t->fields.count(field) > 0; }
        double number(const std::string& field, size_t index = 0) const;
        int64_t integer(const std::string& field, size_t index = 0) const { return int64_t(number(field, index)); }
        uint64_t pointer(const std::string& field) const;
        std::string text(const std::string& field) const;
        View sub(const std::string& field) const;            // structure incluse
        View follow(const std::string& field) const;         // structure pointée
        const Block* target(const std::string& field) const; // bloc pointé
        size_t owner() const { return m_owner; }
        const Struct* type() const { return m_t; }

    private:
        const Field* find(const std::string& field) const;
        const BlendFile* m_f = nullptr;
        const Struct* m_t = nullptr;
        std::string_view m_d;
        size_t m_owner = 0;
    };

    explicit BlendFile(std::string data);   // décompressé au besoin ; FormatError si illisible
    BlendFile(const BlendFile&) = delete;
    BlendFile& operator=(const BlendFile&) = delete;

    size_t size() const { return m_data.size(); }
    int version() const { return m_version; }   // 279, 402, 503…
    const std::vector<Block>& blocks() const { return m_blocks; }
    // Bloc à cette adresse : d'abord parmi les données du même propriétaire, une adresse pouvant resservir ailleurs.
    const Block* find(uint64_t address, size_t owner) const;
    View view(const Block& b, size_t index = 0) const;
    // Même bloc lu comme une autre structure (blocs sans type déclaré).
    View viewAs(const Block& b, const std::string& type, size_t index = 0) const;
    size_t sizeOf(const std::string& type) const;
    const Struct* structure(const std::string& type) const;   // description, nulle si inconnue
    const Struct* structure(size_t index) const { return index < m_structs.size() ? &m_structs[index] : nullptr; }
    double read(std::string_view d, size_t at, const std::string& type) const;   // nombre brut

private:
    uint64_t raw(std::string_view d, size_t at, size_t bytes) const;
    void readDna(std::string_view d);

    std::string m_data;
    bool m_big = false;
    size_t m_ptr = 8;
    int m_version = 0;
    std::map<std::string, size_t> m_sizes;
    std::vector<Struct> m_structs;
    std::unordered_map<std::string, const Struct*> m_byName;
    std::vector<Block> m_blocks;
    std::unordered_multimap<uint64_t, size_t> m_byAddress;
};

} // namespace blend
