#include "Text.h"

#include <utility>
#include <vector>

namespace cao::geom {

namespace {
Translator& translator() {
    static Translator t;
    return t;
}
} // namespace

void setTranslator(Translator t) { translator() = std::move(t); }

std::string tr(const char* fr) {
    const Translator& t = translator();
    return t ? t(fr) : std::string(fr);
}

std::string trf(const char* fr, std::initializer_list<std::string> args) {
    const std::string s = tr(fr);
    const std::vector<std::string> a(args);
    std::string out;
    out.reserve(s.size() + 16);
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 1 < s.size() && s[i + 1] >= '1' && s[i + 1] <= '9') {
            // %1 … %99 ; le plus long numéro valide d'abord (%10 avant %1).
            size_t j = i + 1, n = 0;
            while (j < s.size() && s[j] >= '0' && s[j] <= '9' && n * 10 + size_t(s[j] - '0') <= a.size()) {
                n = n * 10 + size_t(s[j] - '0');
                ++j;
            }
            if (n >= 1 && n <= a.size()) {
                out += a[n - 1];
                i = j - 1;
                continue;
            }
        }
        out += s[i];
    }
    return out;
}

} // namespace cao::geom
