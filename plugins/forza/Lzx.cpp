#include "Lzx.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

// Écrit d'après la description publique du format LZX (Microsoft, [MS-PATCH]). Deux particularités de XMemCompress :
// la lecture des bits repart à zéro à chaque bloc de 32 Kio, et un bloc non compressé de taille impaire n'est pas
// suivi d'un octet de bourrage.
namespace forza {
namespace {

struct LzxError {};

constexpr size_t kFrame = 32768;

// Mots de 16 bits petit-boutistes, bits lus du poids fort au poids faible.
class Bits {
public:
    explicit Bits(std::string_view d) : m_d(d) {}
    uint32_t peek(int n) {   // n <= 16
        while (m_n < n) {
            uint32_t w = 0;
            if (m_pos < m_d.size()) w = uint8_t(m_d[m_pos]);
            if (m_pos + 1 < m_d.size()) w |= uint32_t(uint8_t(m_d[m_pos + 1])) << 8;
            m_pos += 2;
            m_buf = (m_buf << 16) | w;
            m_n += 16;
        }
        return n ? uint32_t(m_buf >> (m_n - n)) & ((1u << n) - 1) : 0;
    }
    void drop(int n) {
        m_n -= n;
        // Anticiper après la fin est permis (zéros), consommer non.
        if (m_pos * 8 - size_t(m_n) > ((m_d.size() - m_origin + 1) / 2 * 2 + m_origin) * 8) throw LzxError{};
    }
    uint32_t get(int n) {
        if (n > 16) {
            const uint32_t hi = get(n - 16);
            return (hi << 16) | get(16);
        }
        const uint32_t v = peek(n);
        drop(n);
        return v;
    }
    // Passage aux octets bruts : 1 à 16 bits de bourrage jusqu'au mot suivant.
    void toBytes() {
        const size_t used = (m_pos - m_origin) * 8 - size_t(m_n);
        m_pos = m_origin + (used / 16 + 1) * 2;
        restart();
    }
    void restart() { m_origin = m_pos; m_n = 0; m_buf = 0; }
    std::string_view bytes(size_t n) {
        if (m_pos > m_d.size() || n > m_d.size() - m_pos) throw LzxError{};
        const auto s = m_d.substr(m_pos, n);
        m_pos += n;
        return s;
    }

private:
    std::string_view m_d;
    size_t m_pos = 0, m_origin = 0;
    uint64_t m_buf = 0;
    int m_n = 0;
};

class Huffman {
public:
    explicit Huffman(size_t n) : len(n, 0) {}
    std::vector<uint8_t> len;

    void build() {
        m_count.fill(0);
        for (uint8_t l : len) ++m_count[l];
        m_count[0] = 0;
        std::array<int, 18> offs{};
        int left = 1;
        for (int l = 1; l <= 16; ++l) {
            left = left * 2 - m_count[size_t(l)];
            if (left < 0) throw LzxError{};
            offs[size_t(l) + 1] = offs[size_t(l)] + m_count[size_t(l)];
        }
        m_sorted.assign(size_t(offs[17]), 0);
        for (size_t s = 0; s < len.size(); ++s)
            if (len[s]) m_sorted[size_t(offs[len[s]]++)] = uint16_t(s);
        // Table directe pour les codes courts (symbole * 32 + longueur ; 0 = code long ou invalide).
        m_fast.assign(size_t(1) << kFast, 0);
        size_t code = 0, k = 0;
        for (int l = 1; l <= kFast; ++l, code <<= 1)
            for (int i = 0; i < m_count[size_t(l)]; ++i, ++code, ++k)
                std::fill_n(m_fast.begin() + std::ptrdiff_t(code << (kFast - l)), size_t(1) << (kFast - l),
                            uint16_t(m_sorted[k] * 32 + l));
    }

    int read(Bits& in) const {
        const uint32_t w = in.peek(16);
        if (const uint16_t f = m_fast[w >> (16 - kFast)]) {
            in.drop(f & 31);
            return f >> 5;
        }
        int code = 0, first = 0, index = 0;
        for (int l = 1; l <= 16; ++l) {
            code |= int(w >> (16 - l)) & 1;
            const int c = m_count[size_t(l)];
            if (code - first < c) {
                in.drop(l);
                return m_sorted[size_t(index + code - first)];
            }
            index += c;
            first = (first + c) << 1;
            code <<= 1;
        }
        throw LzxError{};
    }

private:
    static constexpr int kFast = 10;
    std::array<int, 17> m_count{};
    std::vector<uint16_t> m_sorted, m_fast;
};

void readLengths(Bits& in, Huffman& h, size_t from, size_t to) {
    Huffman pre(20);
    for (uint8_t& l : pre.len) l = uint8_t(in.get(4));
    pre.build();
    for (size_t i = from; i < to;) {
        const int s = pre.read(in);
        size_t run = 1;
        int value = 0;
        if (s == 17) run = in.get(4) + 4;
        else if (s == 18) run = in.get(5) + 20;
        else {
            int d = s;
            if (s == 19) {
                run = in.get(1) + 4;
                d = pre.read(in);
            }
            if (d > 16) throw LzxError{};
            value = (h.len[i] + 17 - d) % 17;
        }
        if (run > to - i) throw LzxError{};
        std::fill_n(h.len.begin() + std::ptrdiff_t(i), run, uint8_t(value));
        i += run;
    }
}

// Adresses des instructions x86 « call » rendues relatives (traduction E8 du format).
void undoE8(std::string& d, int32_t fileSize) {
    for (size_t frame = 0, base = 0; base < d.size() && frame < 32768; ++frame, base += kFrame) {
        const size_t size = std::min(kFrame, d.size() - base);
        if (size <= 10) break;
        for (size_t i = 0; i < size - 10; ++i) {
            if (uint8_t(d[base + i]) != 0xE8) continue;
            uint32_t u = 0;
            for (size_t k = 0; k < 4; ++k) u |= uint32_t(uint8_t(d[base + i + 1 + k])) << (8 * k);
            const int64_t a = int32_t(u), pos = int64_t(base + i);
            if (a >= -pos && a < fileSize) {
                const uint32_t r = uint32_t(a >= 0 ? a - pos : a + fileSize);
                for (size_t k = 0; k < 4; ++k) d[base + i + 1 + k] = char(r >> (8 * k));
            }
            i += 4;
        }
    }
}

void decode(std::string_view in, size_t expected, int windowBits, std::string& out) {
    const size_t window = size_t(1) << windowBits;
    const int slots = windowBits == 21 ? 50 : windowBits == 20 ? 42 : windowBits * 2;
    std::array<uint32_t, 52> base{}, extra{};
    for (size_t i = 0; i < 52; ++i) {
        extra[i] = i < 4 ? 0 : std::min<uint32_t>(uint32_t(i) / 2 - 1, 17);
        if (i) base[i] = base[i - 1] + (1u << extra[i - 1]);
    }
    Huffman mainTree(size_t(256 + slots * 8)), lengthTree(249), aligned(8);
    uint32_t r0 = 1, r1 = 1, r2 = 1;
    int type = 0;
    size_t left = 0;   // reste du bloc LZX courant (peut continuer dans le bloc XMem suivant)
    bool first = true;
    int32_t e8Size = 0;

    size_t p = 0;
    auto be16 = [&](size_t at) {
        if (at + 2 > in.size()) throw LzxError{};
        return size_t(uint8_t(in[at])) << 8 | uint8_t(in[at + 1]);
    };
    while (out.size() < expected) {
        if (p >= in.size()) throw LzxError{};
        size_t outSize = std::min(kFrame, expected - out.size()), inSize = 0;
        if (uint8_t(in[p]) == 0xFF) {
            outSize = be16(p + 1);
            inSize = be16(p + 3);
            p += 5;
        } else {
            inSize = be16(p);
            p += 2;
        }
        if (!outSize || !inSize || outSize > kFrame || outSize > expected - out.size() || inSize > in.size() - p) throw LzxError{};
        Bits b(in.substr(p, inSize));
        p += inSize;
        if (first) {
            first = false;
            if (b.get(1)) {
                const uint32_t hi = b.get(16);
                e8Size = int32_t(hi << 16 | b.get(16));
            }
        }
        const size_t end = out.size() + outSize;
        while (out.size() < end) {
            if (!left) {
                type = int(b.get(3));
                left = b.get(24);
                if (!left) throw LzxError{};
                if (type == 3) {
                    b.toBytes();
                    const std::string_view r = b.bytes(12);
                    auto le = [&](size_t at) {
                        uint32_t v = 0;
                        for (size_t k = 0; k < 4; ++k) v |= uint32_t(uint8_t(r[at + k])) << (8 * k);
                        return v;
                    };
                    r0 = le(0); r1 = le(4); r2 = le(8);
                } else if (type == 1 || type == 2) {
                    if (type == 2) {
                        for (uint8_t& l : aligned.len) l = uint8_t(b.get(3));
                        aligned.build();
                    }
                    readLengths(b, mainTree, 0, 256);
                    readLengths(b, mainTree, 256, mainTree.len.size());
                    mainTree.build();
                    readLengths(b, lengthTree, 0, 249);
                    lengthTree.build();
                } else throw LzxError{};
            }
            if (type == 3) {
                const size_t n = std::min(left, end - out.size());
                out.append(b.bytes(n));
                left -= n;
                if (!left) b.restart();
                continue;
            }
            const int s = mainTree.read(b);
            if (s < 256) {
                out += char(s);
                --left;
                continue;
            }
            size_t length = size_t(s - 256) & 7;
            const size_t slot = size_t(s - 256) >> 3;
            if (length == 7) length += size_t(lengthTree.read(b));
            length += 2;
            uint32_t dist;
            if (slot == 0) dist = r0;
            else if (slot == 1) { dist = r1; r1 = r0; r0 = dist; }
            else if (slot == 2) { dist = r2; r2 = r0; r0 = dist; }
            else {
                const int e = int(extra[slot]);
                dist = base[slot] - 2;
                if (type == 2 && e >= 3) {
                    if (e > 3) dist += b.get(e - 3) << 3;
                    dist += uint32_t(aligned.read(b));
                } else if (e) dist += b.get(e);
                r2 = r1; r1 = r0; r0 = dist;
            }
            if (!dist || dist > out.size() || dist > window || length > left || length > end - out.size()) throw LzxError{};
            for (size_t from = out.size() - dist, k = 0; k < length; ++k) out += out[from + k];
            left -= length;
        }
    }
    if (e8Size > 0) undoE8(out, e8Size);
}

} // namespace

bool lzxDecompress(std::string_view in, size_t expectedSize, int windowBits, std::string& out) {
    out.clear();
    if (windowBits < 15 || windowBits > 21) return false;
    try {
        out.reserve(std::min(expectedSize, in.size() * 64));   // taille annoncée non vérifiée : pas de réservation démesurée
        decode(in, expectedSize, windowBits, out);
        return true;
    } catch (const LzxError&) {
        return false;
    }
}

} // namespace forza
