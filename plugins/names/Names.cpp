#include "Names.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <map>
#include <set>

#include "Dictionary.h"

namespace names {
namespace {

using Words = std::vector<std::string>;

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> v;
    for (size_t i = 0;;) {
        const size_t e = s.find(sep, i);
        v.push_back(s.substr(i, e == std::string::npos ? e : e - i));
        if (e == std::string::npos) return v;
        i = e + 1;
    }
}

// Lettres latines accentuées (UTF-8, U+00C0 à U+017F) ramenées à leur base, en minuscules, pour comparer.
std::string plain(const std::string& s) {
    static const std::map<unsigned, const char*> kBase = [] {
        std::map<unsigned, const char*> m;
        const std::pair<const char*, const char*> rows[] = {
            {"àáâãäåÀÁÂÃÄÅ", "a"}, {"çÇ", "c"}, {"èéêëÈÉÊË", "e"}, {"ìíîïÌÍÎÏ", "i"}, {"ñÑ", "n"},
            {"òóôõöÒÓÔÕÖ", "o"}, {"ùúûüÙÚÛÜ", "u"}, {"ÿý", "y"}, {"ß", "ss"}, {"œŒ", "oe"}};
        for (const auto& [chars, base] : rows)
            for (const char* p = chars; *p; p += 2) m[unsigned(uint8_t(p[0]) & 31) << 6 | (uint8_t(p[1]) & 63)] = base;
        return m;
    }();
    std::string r;
    for (size_t i = 0; i < s.size(); ++i) {
        const auto c = uint8_t(s[i]);
        if (c < 128) {
            r += char(std::tolower(c));
        } else if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
            const auto it = kBase.find(unsigned(c & 31) << 6 | (uint8_t(s[i + 1]) & 63));
            if (it != kBase.end()) r += it->second;
            else r += s.substr(i, 2);
            ++i;
        } else {
            r += s[i];
        }
    }
    return r;
}

struct Word {
    std::string raw, key;
    bool glued = false;   // suit le mot précédent sans séparateur (« bumperF »)
};

// « HON_caliperLF_005 » -> HON, caliper, LF, 005.
std::vector<Word> words(const std::string& s) {
    std::vector<Word> v;
    enum Kind { None, Lower, Upper, Digit } last = None;
    bool glued = false;
    std::string cur;
    const auto flush = [&] {
        if (!cur.empty()) v.push_back({cur, plain(cur), glued});
        cur.clear();
    };
    for (size_t i = 0; i < s.size();) {
        const auto c = uint8_t(s[i]);
        const size_t n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        const std::string ch = s.substr(i, n);
        i += n;
        if (n == 1 && !std::isalnum(c)) {
            flush();
            last = None;
            glued = false;
            continue;
        }
        // Capitales accentuées latines : U+00C0 à U+00DE.
        const Kind k = n == 1 ? (std::isdigit(c) ? Digit : std::isupper(c) ? Upper : Lower) : (c == 0xC3 && uint8_t(ch[1]) < 0x9F ? Upper : Lower);
        if (last != None && k != last) {
            if (last == Upper && k == Lower) {   // « LFInt » : la dernière capitale commence le mot suivant
                size_t start = cur.size() - 1;
                while (start > 0 && (uint8_t(cur[start]) & 0xC0) == 0x80) --start;
                const std::string head = cur.substr(0, start), tail = cur.substr(start);
                if (!head.empty()) {
                    cur = head;
                    flush();
                    glued = true;
                    cur = tail;
                }
            } else {
                flush();
                glued = true;
            }
        }
        cur += ch;
        last = k;
    }
    flush();
    return v;
}

struct Noun {
    std::array<std::string, 5> text;
    std::array<char, 5> gender{'m', 'm', 'm', 'm', 'm'};
    bool rearLetter = false;   // R seul : arrière
};
struct Qualifier {
    std::array<std::array<std::string, 4>, 5> form;   // m, f, M, F
};

struct Dictionary {
    std::vector<Noun> nouns;
    std::vector<Qualifier> qualifiers;
    std::vector<std::array<std::string, 5>> notes;
    std::map<Words, size_t> noun, carNoun, qualifier;
    std::map<std::string, size_t> note;
    std::set<std::string> single;   // mots seuls connus, pour découper « bumperf »
    size_t longest = 1;

    static Words keyOf(const std::string& s) {
        Words k;
        for (const Word& w : words(s)) k.push_back(w.key);
        return k;
    }

    Dictionary() {
        std::vector<std::pair<Words, size_t>> later;   // clés tirées des traductions : l'anglais passe d'abord
        for (size_t i = 0; i < kDictionarySize; ++i) {
            std::vector<std::string> c = split(kDictionary[i], '|');
            c.resize(6);
            Noun n;
            bool car = false;
            for (; !c[0].empty() && (c[0][0] == '@' || c[0][0] == '~'); c[0].erase(0, 1)) (c[0][0] == '@' ? car : n.rearLetter) = true;
            for (size_t l = 0; l < 5; ++l) {
                const size_t slash = c[l + 1].rfind('/');
                n.text[l] = c[l + 1].substr(0, slash);
                if (slash != std::string::npos) n.gender[l] = c[l + 1][slash + 1];
                later.emplace_back(keyOf(n.text[l]), nouns.size());
            }
            for (const std::string& k : split(c[0], ';')) {
                const Words w = keyOf(k);
                (car ? carNoun : noun).emplace(w, nouns.size());
                longest = std::max(longest, w.size());
                for (const std::string& x : w) if (x.size() > 2) single.insert(x);
            }
            nouns.push_back(std::move(n));
        }
        for (const auto& [k, i] : later) {
            noun.emplace(k, i);
            longest = std::max(longest, k.size());
        }
        later.clear();
        for (size_t i = 0; i < kQualifiersSize; ++i) {
            std::vector<std::string> c = split(kQualifiers[i], '|');
            c.resize(6);
            Qualifier q;
            for (size_t l = 0; l < 5; ++l) {
                const std::vector<std::string> f = split(c[l + 1], ',');
                for (size_t g = 0; g < 4; ++g) {
                    q.form[l][g] = f.size() == 4 ? f[g] : f[0];
                    later.emplace_back(keyOf(q.form[l][g]), i);
                }
            }
            for (const std::string& k : split(c[0], ';')) qualifier.emplace(keyOf(k), i);
            qualifiers.push_back(std::move(q));
        }
        for (const auto& [k, i] : later) if (!noun.count(k)) qualifier.emplace(k, i);
        for (size_t i = 0; i < kNotesSize; ++i) {
            const std::vector<std::string> c = split(kNotes[i], '|');
            std::array<std::string, 5> t;
            for (size_t l = 0; l < 5; ++l) t[l] = c.at(l + 1);
            for (const std::string& k : split(c[0], ';')) note.emplace(k, i);
            for (const std::string& x : t) note.emplace(plain(x), i);
            notes.push_back(std::move(t));
        }
    }
};

const Dictionary& dictionary() {
    static const Dictionary d;
    return d;
}

// Nom tout en minuscules sans séparateur (« bumperfbadge ») : découpé en mots connus, positions comprises.
std::vector<Word> unglue(const std::vector<Word>& in) {
    const Dictionary& d = dictionary();
    std::vector<Word> out;
    for (const Word& w : in) {
        const std::string& s = w.key;
        if (s.size() < 5 || s != w.raw || d.single.count(s) || d.noun.count({s}) || d.carNoun.count({s}) || d.note.count(s)) { out.push_back(w); continue; }
        // best[i] : plus petit nombre de morceaux pour couvrir les i premières lettres.
        std::vector<int> best(s.size() + 1, -1), from(s.size() + 1, 0);
        best[0] = 0;
        for (size_t i = 0; i < s.size(); ++i) {
            if (best[i] < 0) continue;
            for (size_t n = 1; i + n <= s.size(); ++n) {
                const std::string part = s.substr(i, n);
                static const std::set<std::string> kPositions{"l", "r", "f", "c", "lf", "rf", "lr", "rr", "lm", "rm", "int", "chmsl", "lhl", "rhl", "ltl", "rtl", "ctl"};
                if (!d.single.count(part) && !(i > 0 && kPositions.count(part))) continue;
                const int cost = best[i] + 1;
                if (best[i + n] < 0 || cost < best[i + n]) { best[i + n] = cost; from[i + n] = int(i); }
            }
        }
        if (best[s.size()] < 0) { out.push_back(w); continue; }
        std::vector<Word> parts;
        for (size_t e = s.size(); e > 0; e = size_t(from[e])) parts.push_back({s.substr(size_t(from[e]), e - size_t(from[e])), s.substr(size_t(from[e]), e - size_t(from[e])), true});
        std::reverse(parts.begin(), parts.end());
        parts.front().glued = w.glued;
        out.insert(out.end(), parts.begin(), parts.end());
    }
    return out;
}

std::string capital(std::string s) {
    if (s.empty()) return s;
    if (uint8_t(s[0]) < 128) s[0] = char(std::toupper(uint8_t(s[0])));
    else if (uint8_t(s[0]) == 0xC3 && s.size() > 1 && uint8_t(s[1]) >= 0xA0 && uint8_t(s[1]) != 0xB7) s[1] = char(uint8_t(s[1]) - 0x20);
    return s;
}
std::string small(std::string s) {
    if (s.empty()) return s;
    if (uint8_t(s[0]) < 128) s[0] = char(std::tolower(uint8_t(s[0])));
    else if (uint8_t(s[0]) == 0xC3 && s.size() > 1 && uint8_t(s[1]) >= 0x80 && uint8_t(s[1]) < 0x9F) s[1] = char(uint8_t(s[1]) + 0x20);
    return s;
}

struct Group {   // un nom et ses positions
    size_t noun = 0;
    std::vector<size_t> qualifiers;
};

std::string phrase(const Group& g, size_t language) {
    const Dictionary& d = dictionary();
    const Noun& n = d.nouns[g.noun];
    const size_t form = std::string("mfMF").find(n.gender[language]) % 4;
    std::string text = n.text[language];
    for (const size_t q : g.qualifiers) {
        const std::string& f = d.qualifiers[q].form[language][form];
        if (plain(text).find(plain(f)) != std::string::npos) continue;   // « Feu arrière » + arrière
        text = language == 1 ? capital(f) + " " + small(text) : text + " " + f;
    }
    return text;
}

std::string translateOne(const std::string& name, size_t language, bool car) {
    const Dictionary& d = dictionary();
    // Numéro d'exemplaire gardé tel quel : « (2) » de VLCAD, « .001 » de Blender.
    std::string body = name, copy;
    if (body.size() > 3 && body.back() == ')') {
        const size_t open = body.rfind(" (");
        if (open != std::string::npos && open > 0 && open + 2 < body.size() - 1 &&
            std::all_of(body.begin() + std::ptrdiff_t(open) + 2, body.end() - 1, [](unsigned char c) { return std::isdigit(c); })) {
            copy = body.substr(open);
            body.resize(open);
        }
    } else if (body.size() > 4 && body[body.size() - 4] == '.' && std::all_of(body.end() - 3, body.end(), [](unsigned char c) { return std::isdigit(c); })) {
        copy = body.substr(body.size() - 4);
        body.resize(body.size() - 4);
    }
    // Parenthèses (nom déjà traduit, ou précision de l'utilisateur) : chaque partie à part, sans changer l'ordre.
    if (const size_t open = body.find(" ("); open != std::string::npos && open > 0 && body.back() == ')') {
        std::string text = translateOne(body.substr(0, open), language, car);
        for (size_t at = open; at != std::string::npos;) {
            const size_t next = body.find(" (", at + 2);
            const std::string part = body.substr(at + 2, (next == std::string::npos ? body.size() : next) - at - 3);
            const auto note = d.note.find(plain(part));
            const std::string t = note != d.note.end() ? d.notes[note->second][language] : translateOne(part, language, car);
            text += " (" + (t == part || language == 2 ? t : small(t)) + ")";
            at = next;
        }
        return text + copy;
    }
    const std::vector<Word> w = unglue(words(body));
    std::vector<Group> groups;
    std::vector<size_t> before;            // positions avant le premier nom (« front left wheel »)
    std::vector<std::string> notes, rest;
    size_t lastRest = SIZE_MAX;            // rang du dernier mot inconnu
    for (size_t i = 0; i < w.size();) {
        bool done = false;
        for (size_t n = std::min(d.longest, w.size() - i); n > 0 && !done; --n) {
            Words k;
            for (size_t j = 0; j < n; ++j) k.push_back(w[i + j].key);
            const auto add = [&](size_t noun) {
                groups.push_back({noun, {}});
                groups.back().qualifiers.swap(before);
                i += n;
                done = true;
            };
            if (car)
                if (const auto it = d.carNoun.find(k); it != d.carNoun.end()) { add(it->second); break; }
            if (const auto it = d.noun.find(k); it != d.noun.end()) { add(it->second); break; }
            // Lettres isolées : une position si elles sont collées à un nom, une variante sinon (« hood_c »).
            const bool letter = n == 1 && w[i].key.size() == 1;
            if (letter && (groups.empty() || !w[i].glued)) continue;
            size_t q = SIZE_MAX;
            if (const auto it = d.qualifier.find(k); it != d.qualifier.end()) q = it->second;
            else if (letter && w[i].key == "r") q = d.qualifier.at({d.nouns[groups.back().noun].rearLetter && groups.back().qualifiers.empty() ? "rear" : "right"});
            if (q == SIZE_MAX) continue;
            (groups.empty() ? before : groups.back().qualifiers).push_back(q);
            i += n;
            done = true;
        }
        if (done) continue;
        const Word& x = w[i++];
        if (const auto it = d.note.find(x.key); it != d.note.end()) notes.push_back(d.notes[it->second][language]);
        else if (x.key.size() == 1 && !x.glued && x.key[0] >= 'a' && x.key[0] <= 'h' && !groups.empty()) {
            if (x.key != "a") notes.push_back(x.key);   // « _a » : pièce d'origine
        } else {
            if (x.glued && lastRest == i - 2) rest.back() += x.raw;   // « M8x20 » reste d'un seul tenant
            else rest.push_back(x.raw);
            lastRest = i - 1;
        }
    }
    if (groups.empty()) return name;
    // Le dernier nom est la pièce, les précédents disent de quoi : « bumperFBadge » -> « Logo (pare-chocs avant) ».
    std::string text = capital(phrase(groups.back(), language));
    for (size_t i = groups.size() - 1; i > 0; --i) {
        const std::string of = phrase(groups[i - 1], language);
        text += " (" + (language == 2 ? of : small(of)) + ")";
    }
    for (const std::string& r : rest) text += " " + r;
    for (const std::string& n : notes) text += " (" + n + ")";
    return text + copy;
}

} // namespace

std::vector<std::string> translate(const std::vector<std::string>& names, const std::string& language) {
    static const char* const kLanguages[] = {"fr", "en", "de", "es", "it"};
    size_t l = 1;
    for (size_t i = 0; i < 5; ++i) if (language.substr(0, 2) == kLanguages[i]) l = i;
    // « body », « wing » : le sens dépend de ce que contient le modèle.
    static const std::set<std::string> kCar{"bumper", "hood", "fender", "fenders", "windshield", "taillight", "headlight", "wheel", "wheels", "trunk",
                                            "undercarriage", "dashboard", "chassis", "tire", "tyre", "seatbelt"};
    bool car = false;
    for (const std::string& n : names)
        for (const Word& w : unglue(words(n))) car = car || kCar.count(w.key);
    std::vector<std::string> out;
    for (const std::string& n : names) out.push_back(translateOne(n, l, car));
    return out;
}

} // namespace names
