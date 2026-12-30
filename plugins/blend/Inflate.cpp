#include "Inflate.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace blend {
namespace {

struct InflateError {};

class BitReader {
public:
    explicit BitReader(std::string_view d) : m_d(d) {}
    uint32_t bits(int n) {   // poids faible d'abord
        while (m_n < n) {
            if (m_pos >= m_d.size()) throw InflateError{};
            m_buf |= uint32_t(uint8_t(m_d[m_pos++])) << m_n;
            m_n += 8;
        }
        const uint32_t v = m_buf & ((1u << n) - 1);
        m_buf >>= n;
        m_n -= n;
        return v;
    }
    std::string_view stored() {
        m_buf = 0;
        m_n = 0;   // au plus 7 bits d'avance : jamais un octet entier
        if (m_d.size() - m_pos < 4) throw InflateError{};
        auto le = [&](size_t at) { return uint32_t(uint8_t(m_d[at])) | uint32_t(uint8_t(m_d[at + 1])) << 8; };
        const uint32_t n = le(m_pos), inv = le(m_pos + 2);
        m_pos += 4;
        if ((n ^ inv) != 0xFFFF || n > m_d.size() - m_pos) throw InflateError{};
        const auto s = m_d.substr(m_pos, n);
        m_pos += n;
        return s;
    }

private:
    std::string_view m_d;
    size_t m_pos = 0;
    uint32_t m_buf = 0;
    int m_n = 0;
};

struct Codes {
    std::array<int, 16> count{};
    std::vector<int> symbols;
    explicit Codes(const std::vector<uint8_t>& len) {
        for (uint8_t l : len) ++count[l];
        count[0] = 0;
        int left = 1;
        std::array<int, 17> at{};
        for (size_t l = 1; l < 16; ++l) {
            left = left * 2 - count[l];
            if (left < 0) throw InflateError{};
            at[l + 1] = at[l] + count[l];
        }
        symbols.resize(size_t(at[16]));
        for (size_t s = 0; s < len.size(); ++s)
            if (len[s]) symbols[size_t(at[len[s]]++)] = int(s);
    }
    int read(BitReader& in) const {
        int code = 0, first = 0, index = 0;
        for (size_t l = 1; l < 16; ++l) {
            code |= int(in.bits(1));
            if (code - first < count[l]) return symbols[size_t(index + code - first)];
            index += count[l];
            first = (first + count[l]) << 1;
            code <<= 1;
        }
        throw InflateError{};
    }
};

void inflateBlocks(std::string_view data, size_t limit, std::string& out) {
    static constexpr int kLen[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static constexpr int kLenBits[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static constexpr int kDist[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static constexpr int kDistBits[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    static constexpr int kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    BitReader in(data);
    for (bool last = false; !last;) {
        last = in.bits(1) != 0;
        const uint32_t type = in.bits(2);
        if (type == 0) {
            const auto s = in.stored();
            if (s.size() > limit - out.size()) throw InflateError{};
            out.append(s);
            continue;
        }
        std::vector<uint8_t> lit, dist;
        if (type == 1) {
            lit.assign(288, 8);
            std::fill(lit.begin() + 144, lit.begin() + 256, uint8_t(9));
            std::fill(lit.begin() + 256, lit.begin() + 280, uint8_t(7));
            dist.assign(30, 5);
        } else if (type == 2) {
            const size_t nLit = in.bits(5) + 257, nDist = in.bits(5) + 1, nCode = in.bits(4) + 4;
            std::vector<uint8_t> cl(19, 0);
            for (size_t i = 0; i < nCode; ++i) cl[size_t(kOrder[i])] = uint8_t(in.bits(3));
            const Codes codes(cl);
            std::vector<uint8_t> all;
            while (all.size() < nLit + nDist) {
                const int s = codes.read(in);
                size_t run = 1;
                uint8_t v = uint8_t(s);
                if (s == 16) {
                    if (all.empty()) throw InflateError{};
                    v = all.back();
                    run = 3 + in.bits(2);
                } else if (s > 16) {
                    v = 0;
                    run = s == 17 ? 3 + in.bits(3) : 11 + in.bits(7);
                }
                all.insert(all.end(), run, v);
            }
            if (all.size() != nLit + nDist) throw InflateError{};
            lit.assign(all.begin(), all.begin() + std::ptrdiff_t(nLit));
            dist.assign(all.begin() + std::ptrdiff_t(nLit), all.end());
        } else throw InflateError{};
        const Codes litCodes(lit), distCodes(dist);
        for (;;) {
            const int s = litCodes.read(in);
            if (s == 256) break;
            if (s < 256) {
                if (out.size() >= limit) throw InflateError{};
                out += char(s);
                continue;
            }
            if (s > 285) throw InflateError{};
            const size_t n = size_t(kLen[s - 257]) + in.bits(kLenBits[s - 257]);
            const int d = distCodes.read(in);
            if (d > 29) throw InflateError{};
            const size_t back = size_t(kDist[d]) + in.bits(kDistBits[d]);
            if (back > out.size() || n > limit - out.size()) throw InflateError{};
            for (size_t from = out.size() - back, k = 0; k < n; ++k) out += out[from + k];
        }
    }
}

} // namespace

bool inflate(std::string_view in, size_t limit, std::string& out) {
    out.clear();
    try {
        inflateBlocks(in, limit, out);
        return true;
    } catch (const InflateError&) {
        return false;
    }
}

} // namespace blend
