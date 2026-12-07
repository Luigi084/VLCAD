#include "Svg.h"
#include "geom/Text.h"
#include "NumParse.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>
#include <string_view>
#include <unordered_map>

namespace cao::geom {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kPxToMm = 25.4 / 96.0;   // 1 px CSS = 1/96 pouce

// ---------------------------------------------------------------- XML minimal

struct Node {
    std::string name;                        // nom local (préfixe d'espace de noms retiré)
    std::map<std::string, std::string> attrs;
    std::vector<std::unique_ptr<Node>> children;
    std::string text;                        // contenu texte direct (pour <style>, ignoré)

    const std::string* attr(const std::string& k) const {
        auto it = attrs.find(k);
        return it == attrs.end() ? nullptr : &it->second;
    }
};

std::string localName(std::string_view n) {
    const auto p = n.rfind(':');
    return std::string(p == std::string_view::npos ? n : n.substr(p + 1));
}

std::string decodeEntities(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '&') { out += s[i]; continue; }
        const size_t semi = s.find(';', i);
        if (semi == std::string_view::npos || semi - i > 10) { out += s[i]; continue; }
        const std::string_view ent = s.substr(i + 1, semi - i - 1);
        if (ent == "amp") out += '&';
        else if (ent == "lt") out += '<';
        else if (ent == "gt") out += '>';
        else if (ent == "quot") out += '"';
        else if (ent == "apos") out += '\'';
        else if (!ent.empty() && ent[0] == '#') {
            long code = (ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X'))
                ? std::strtol(std::string(ent.substr(2)).c_str(), nullptr, 16)
                : std::strtol(std::string(ent.substr(1)).c_str(), nullptr, 10);
            out += (code > 0 && code < 128) ? static_cast<char>(code) : ' ';
        } else { out.append(s.substr(i, semi - i + 1)); }
        i = semi;
    }
    return out;
}

// Analyse XML tolérante : commentaires, <?...?>, DOCTYPE (avec sous-ensemble interne), CDATA.
std::unique_ptr<Node> parseXml(const std::string& s) {
    auto root = std::make_unique<Node>();
    root->name = "#document";
    std::vector<Node*> stack{root.get()};
    size_t i = 0;
    const size_t n = s.size();
    auto startsWith = [&](size_t p, std::string_view t) { return s.compare(p, t.size(), t) == 0; };
    while (i < n) {
        if (s[i] != '<') {
            const size_t lt = s.find('<', i);
            const size_t end = lt == std::string::npos ? n : lt;
            stack.back()->text.append(s, i, end - i);
            i = end;
            continue;
        }
        if (startsWith(i, "<!--")) {
            const size_t e = s.find("-->", i + 4);
            i = e == std::string::npos ? n : e + 3;
        } else if (startsWith(i, "<![CDATA[")) {
            const size_t e = s.find("]]>", i + 9);
            i = e == std::string::npos ? n : e + 3;
        } else if (startsWith(i, "<?")) {
            const size_t e = s.find("?>", i + 2);
            i = e == std::string::npos ? n : e + 2;
        } else if (startsWith(i, "<!")) {   // DOCTYPE et sous-ensemble interne [ ... ]
            int depth = 0;
            size_t j = i + 2;
            for (; j < n; ++j) {
                if (s[j] == '[') ++depth;
                else if (s[j] == ']') --depth;
                else if (s[j] == '>' && depth <= 0) break;
            }
            i = j + 1;
        } else if (startsWith(i, "</")) {
            const size_t e = s.find('>', i);
            const std::string nm = localName(std::string_view(s).substr(i + 2, (e == std::string::npos ? n : e) - i - 2));
            std::string name = nm;
            name.erase(std::remove_if(name.begin(), name.end(), [](unsigned char c) { return std::isspace(c); }), name.end());
            // dépile jusqu'à l'élément correspondant (tolère les balises mal fermées)
            for (size_t k = stack.size(); k-- > 1;) {
                if (stack[k]->name == name) { stack.resize(k); break; }
            }
            i = e == std::string::npos ? n : e + 1;
        } else {
            size_t j = i + 1;
            while (j < n && !std::isspace(static_cast<unsigned char>(s[j])) && s[j] != '>' && s[j] != '/') ++j;
            auto node = std::make_unique<Node>();
            node->name = localName(std::string_view(s).substr(i + 1, j - i - 1));
            bool selfClosing = false;
            while (j < n) {
                while (j < n && std::isspace(static_cast<unsigned char>(s[j]))) ++j;
                if (j >= n) break;
                if (s[j] == '>') { ++j; break; }
                if (s[j] == '/') { selfClosing = true; ++j; continue; }
                const size_t k0 = j;
                while (j < n && s[j] != '=' && s[j] != '>' && s[j] != '/' && !std::isspace(static_cast<unsigned char>(s[j]))) ++j;
                std::string key = s.substr(k0, j - k0);
                while (j < n && std::isspace(static_cast<unsigned char>(s[j]))) ++j;
                std::string value;
                if (j < n && s[j] == '=') {
                    ++j;
                    while (j < n && std::isspace(static_cast<unsigned char>(s[j]))) ++j;
                    if (j < n && (s[j] == '"' || s[j] == '\'')) {
                        const char q = s[j++];
                        const size_t e = s.find(q, j);
                        value = decodeEntities(std::string_view(s).substr(j, (e == std::string::npos ? n : e) - j));
                        j = e == std::string::npos ? n : e + 1;
                    } else {
                        const size_t v0 = j;
                        while (j < n && !std::isspace(static_cast<unsigned char>(s[j])) && s[j] != '>') ++j;
                        value = s.substr(v0, j - v0);
                    }
                }
                if (key.empty()) { ++j; continue; }
                // xlink:href et href : même clé ; autres préfixes retirés (inkscape:label -> label, sans effet)
                node->attrs[key == "xlink:href" ? "href" : key] = value;
            }
            Node* raw = node.get();
            stack.back()->children.push_back(std::move(node));
            if (!selfClosing) stack.push_back(raw);
            i = j;
        }
    }
    return root;
}

// ---------------------------------------------------------------- géométrie

struct Pt { double x = 0, y = 0; };
Pt operator+(Pt a, Pt b) { return {a.x + b.x, a.y + b.y}; }
Pt operator-(Pt a, Pt b) { return {a.x - b.x, a.y - b.y}; }
Pt operator*(Pt a, double k) { return {a.x * k, a.y * k}; }

// x' = a x + c y + e ; y' = b x + d y + f (notation SVG)
struct Affine {
    double a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;
    Pt apply(Pt p) const { return {a * p.x + c * p.y + e, b * p.x + d * p.y + f}; }
    Affine operator*(const Affine& o) const {   // this ∘ o (o appliqué en premier)
        return {a * o.a + c * o.b, b * o.a + d * o.b,
                a * o.c + c * o.d, b * o.c + d * o.d,
                a * o.e + c * o.f + e, b * o.e + d * o.f + f};
    }
    static Affine translate(double x, double y) { return {1, 0, 0, 1, x, y}; }
    static Affine scale(double sx, double sy) { return {sx, 0, 0, sy, 0, 0}; }
    static Affine rotate(double deg) {
        const double r = deg * kPi / 180, cs = std::cos(r), sn = std::sin(r);
        return {cs, sn, -sn, cs, 0, 0};
    }
    double det() const { return a * d - b * c; }
    bool isSimilarity() const {
        const double n1 = a * a + b * b, n2 = c * c + d * d, dot = a * c + b * d;
        const double tol = 1e-9 * std::max(1.0, n1 + n2);
        return std::abs(n1 - n2) <= tol && std::abs(dot) <= tol;
    }
};

struct Seg { bool cubic = false; Pt p0, c1, c2, p1; };
struct SubPath { std::vector<Seg> segs; bool closed = false; };
struct Circ { Pt c; double r = 0; };

struct Collector {
    std::vector<SubPath> paths;
    std::vector<Circ> circles;
    SvgInfo info;
};

// ---------------------------------------------------------------- nombres

bool isNumStart(char ch) { return std::isdigit(static_cast<unsigned char>(ch)) || ch == '-' || ch == '+' || ch == '.'; }

struct Scanner {
    std::string_view s;
    size_t i = 0;
    void skipSep() { while (i < s.size() && (std::isspace(static_cast<unsigned char>(s[i])) || s[i] == ',')) ++i; }
    bool atNumber() { skipSep(); return i < s.size() && isNumStart(s[i]); }
    bool number(double& v) {
        skipSep();
        if (i >= s.size()) return false;
        size_t j = i;
        if (s[j] == '+' || s[j] == '-') ++j;
        bool digits = false, dot = false;
        while (j < s.size()) {
            const char ch = s[j];
            if (std::isdigit(static_cast<unsigned char>(ch))) { digits = true; ++j; }
            else if (ch == '.' && !dot) { dot = true; ++j; }
            else break;
        }
        if (!digits) return false;
        if (j < s.size() && (s[j] == 'e' || s[j] == 'E')) {
            size_t k = j + 1;
            if (k < s.size() && (s[k] == '+' || s[k] == '-')) ++k;
            if (k < s.size() && std::isdigit(static_cast<unsigned char>(s[k]))) {
                while (k < s.size() && std::isdigit(static_cast<unsigned char>(s[k]))) ++k;
                j = k;
            }
        }
        // le '+' initial est ignoré ; le nombre doit occuper tout [b, j)
        size_t b = i;
        if (s[b] == '+') ++b;
        if (b >= j || parseDecimal(s.data() + b, s.data() + j, v) != s.data() + j) return false;
        i = j;
        return true;
    }
    bool flag(bool& f) {   // drapeaux d'arc : un seul caractère, éventuellement collé au suivant
        skipSep();
        if (i < s.size() && (s[i] == '0' || s[i] == '1')) { f = s[i] == '1'; ++i; return true; }
        return false;
    }
};

// Longueur avec unité -> unités utilisateur (px). Pourcentage : non pris en charge (renvoie false).
bool parseLength(const std::string* str, double& outPx) {
    if (!str) return false;
    Scanner sc{*str};
    double v = 0;
    if (!sc.number(v)) return false;
    std::string unit(str->substr(sc.i));
    unit.erase(std::remove_if(unit.begin(), unit.end(), [](unsigned char c) { return std::isspace(c); }), unit.end());
    double k = 1;
    if (unit.empty() || unit == "px") k = 1;
    else if (unit == "mm") k = 96.0 / 25.4;
    else if (unit == "cm") k = 96.0 / 2.54;
    else if (unit == "in") k = 96.0;
    else if (unit == "pt") k = 96.0 / 72.0;
    else if (unit == "pc") k = 16.0;
    else if (unit == "%") return false;
    outPx = v * k;
    return true;
}

double attrNum(const Node& n, const char* k, double def = 0) {
    double v = def;
    return parseLength(n.attr(k), v) ? v : def;
}

Affine parseTransform(const std::string* str) {
    Affine m;
    if (!str) return m;
    const std::string& t = *str;
    size_t i = 0;
    while (i < t.size()) {
        while (i < t.size() && (std::isspace(static_cast<unsigned char>(t[i])) || t[i] == ',')) ++i;
        const size_t n0 = i;
        while (i < t.size() && std::isalpha(static_cast<unsigned char>(t[i]))) ++i;
        const std::string name = t.substr(n0, i - n0);
        const size_t open = t.find('(', i), close = t.find(')', i);
        if (name.empty() || open == std::string::npos || close == std::string::npos || close < open) break;
        Scanner sc{std::string_view(t).substr(open + 1, close - open - 1)};
        std::vector<double> v;
        double x;
        while (sc.number(x)) v.push_back(x);
        Affine op;
        if (name == "matrix" && v.size() == 6) op = {v[0], v[1], v[2], v[3], v[4], v[5]};
        else if (name == "translate" && !v.empty()) op = Affine::translate(v[0], v.size() > 1 ? v[1] : 0);
        else if (name == "scale" && !v.empty()) op = Affine::scale(v[0], v.size() > 1 ? v[1] : v[0]);
        else if (name == "rotate" && !v.empty()) {
            op = Affine::rotate(v[0]);
            if (v.size() >= 3) op = Affine::translate(v[1], v[2]) * op * Affine::translate(-v[1], -v[2]);
        } else if (name == "skewX" && !v.empty()) op = {1, 0, std::tan(v[0] * kPi / 180), 1, 0, 0};
        else if (name == "skewY" && !v.empty()) op = {1, std::tan(v[0] * kPi / 180), 0, 1, 0, 0};
        m = m * op;
        i = close + 1;
    }
    return m;
}

// Valeur d'une propriété CSS dans style="a:b;c:d" (ou attribut de présentation du même nom).
std::string styleProp(const Node& n, const std::string& prop) {
    if (const std::string* st = n.attr("style")) {
        size_t p = 0;
        while (p < st->size()) {
            size_t semi = st->find(';', p);
            if (semi == std::string::npos) semi = st->size();
            const std::string decl = st->substr(p, semi - p);
            const size_t colon = decl.find(':');
            if (colon != std::string::npos) {
                auto trim = [](std::string x) {
                    const auto a = x.find_first_not_of(" \t\r\n");
                    const auto b = x.find_last_not_of(" \t\r\n");
                    return a == std::string::npos ? std::string() : x.substr(a, b - a + 1);
                };
                if (trim(decl.substr(0, colon)) == prop) return trim(decl.substr(colon + 1));
            }
            p = semi + 1;
        }
    }
    if (const std::string* a = n.attr(prop)) return *a;
    return {};
}

bool hidden(const Node& n) {
    return styleProp(n, "display") == "none" || styleProp(n, "visibility") == "hidden";
}

// ---------------------------------------------------------------- tracés

struct PathBuilder {
    const Affine& m;
    Collector& col;
    SubPath cur;
    void line(Pt a, Pt b) { cur.segs.push_back({false, m.apply(a), {}, {}, m.apply(b)}); }
    void cubic(Pt a, Pt c1, Pt c2, Pt b) { cur.segs.push_back({true, m.apply(a), m.apply(c1), m.apply(c2), m.apply(b)}); }
    void close() { cur.closed = true; flush(); }
    void flush() {
        if (!cur.segs.empty()) col.paths.push_back(std::move(cur));
        cur = SubPath{};
    }

    // Arc elliptique SVG (paramètres d'extrémités) -> cubiques (spécification SVG, annexe F.6).
    void arc(Pt p0, double rx, double ry, double phiDeg, bool large, bool sweep, Pt p1) {
        if (std::abs(p0.x - p1.x) < 1e-12 && std::abs(p0.y - p1.y) < 1e-12) return;
        rx = std::abs(rx); ry = std::abs(ry);
        if (rx < 1e-12 || ry < 1e-12) { line(p0, p1); return; }
        const double phi = phiDeg * kPi / 180, cp = std::cos(phi), sp = std::sin(phi);
        const double dx = (p0.x - p1.x) / 2, dy = (p0.y - p1.y) / 2;
        const double x1 = cp * dx + sp * dy, y1 = -sp * dx + cp * dy;
        const double lambda = (x1 * x1) / (rx * rx) + (y1 * y1) / (ry * ry);
        if (lambda > 1) { const double k = std::sqrt(lambda); rx *= k; ry *= k; }
        const double num = rx * rx * ry * ry - rx * rx * y1 * y1 - ry * ry * x1 * x1;
        const double den = rx * rx * y1 * y1 + ry * ry * x1 * x1;
        double co = den > 0 ? std::sqrt(std::max(0.0, num / den)) : 0;
        if (large == sweep) co = -co;
        const double cxp = co * rx * y1 / ry, cyp = -co * ry * x1 / rx;
        const double cx = cp * cxp - sp * cyp + (p0.x + p1.x) / 2;
        const double cy = sp * cxp + cp * cyp + (p0.y + p1.y) / 2;
        auto ang = [](double ux, double uy, double vx, double vy) {
            return std::atan2(ux * vy - uy * vx, ux * vx + uy * vy);
        };
        const double t1 = ang(1, 0, (x1 - cxp) / rx, (y1 - cyp) / ry);
        double dt = ang((x1 - cxp) / rx, (y1 - cyp) / ry, (-x1 - cxp) / rx, (-y1 - cyp) / ry);
        if (!sweep && dt > 0) dt -= 2 * kPi;
        else if (sweep && dt < 0) dt += 2 * kPi;
        // Morceaux de 30° au plus : l'erreur de l'approximation cubique d'un arc vaut ~2,7e-4 x rayon à 90°,
        // ~4e-7 x rayon à 30° (négligeable devant la tolérance d'aplatissement).
        const int nseg = std::max(1, static_cast<int>(std::ceil(std::abs(dt) / (kPi / 6) - 1e-9)));
        const double step = dt / nseg, k = 4.0 / 3.0 * std::tan(step / 4);
        auto ell = [&](double t) {   // point de l'ellipse
            return Pt{cx + rx * std::cos(t) * cp - ry * std::sin(t) * sp, cy + rx * std::cos(t) * sp + ry * std::sin(t) * cp};
        };
        auto der = [&](double t) {   // dérivée
            return Pt{-rx * std::sin(t) * cp - ry * std::cos(t) * sp, -rx * std::sin(t) * sp + ry * std::cos(t) * cp};
        };
        Pt a = p0;
        for (int i = 0; i < nseg; ++i) {
            const double ta = t1 + i * step, tb = ta + step;
            const Pt b = (i == nseg - 1) ? p1 : ell(tb);
            cubic(a, a + der(ta) * k, b - der(tb) * k, b);
            a = b;
        }
    }
};

void parsePathData(const std::string& d, const Affine& m, Collector& col) {
    PathBuilder pb{m, col, {}};
    Scanner sc{d};
    Pt cur, start, lastCtrl;
    char lastCmd = 0;
    char cmd = 0;
    while (true) {
        sc.skipSep();
        if (sc.i >= d.size()) break;
        const char ch = d[sc.i];
        if (std::isalpha(static_cast<unsigned char>(ch)) && ch != 'e' && ch != 'E') {
            cmd = ch;
            ++sc.i;
        } else if (!cmd || !isNumStart(ch)) {
            break;   // donnée invalide : on garde ce qui précède (comportement des navigateurs)
        }
        const bool rel = std::islower(static_cast<unsigned char>(cmd));
        const char C = static_cast<char>(std::toupper(static_cast<unsigned char>(cmd)));
        auto P = [&](double x, double y) { return rel ? Pt{cur.x + x, cur.y + y} : Pt{x, y}; };
        double a1, a2, a3, a4, a5, a6, a7;
        bool f1, f2;
        bool ok = true;
        switch (C) {
        case 'M':
            if (!(sc.number(a1) && sc.number(a2))) { ok = false; break; }
            pb.flush();
            cur = start = P(a1, a2);
            cmd = rel ? 'l' : 'L';   // paires suivantes = lignes
            break;
        case 'L':
            if (!(sc.number(a1) && sc.number(a2))) { ok = false; break; }
            { const Pt p = P(a1, a2); pb.line(cur, p); cur = p; }
            break;
        case 'H':
            if (!sc.number(a1)) { ok = false; break; }
            { const Pt p{rel ? cur.x + a1 : a1, cur.y}; pb.line(cur, p); cur = p; }
            break;
        case 'V':
            if (!sc.number(a1)) { ok = false; break; }
            { const Pt p{cur.x, rel ? cur.y + a1 : a1}; pb.line(cur, p); cur = p; }
            break;
        case 'C':
            if (!(sc.number(a1) && sc.number(a2) && sc.number(a3) && sc.number(a4) && sc.number(a5) && sc.number(a6))) { ok = false; break; }
            { const Pt c1 = P(a1, a2), c2 = P(a3, a4), p = P(a5, a6); pb.cubic(cur, c1, c2, p); lastCtrl = c2; cur = p; }
            break;
        case 'S':
            if (!(sc.number(a1) && sc.number(a2) && sc.number(a3) && sc.number(a4))) { ok = false; break; }
            {
                const char L = static_cast<char>(std::toupper(static_cast<unsigned char>(lastCmd)));
                const Pt c1 = (L == 'C' || L == 'S') ? cur * 2 - lastCtrl : cur;
                const Pt c2 = P(a1, a2), p = P(a3, a4);
                pb.cubic(cur, c1, c2, p); lastCtrl = c2; cur = p;
            }
            break;
        case 'Q':
            if (!(sc.number(a1) && sc.number(a2) && sc.number(a3) && sc.number(a4))) { ok = false; break; }
            {
                const Pt q = P(a1, a2), p = P(a3, a4);
                pb.cubic(cur, cur + (q - cur) * (2.0 / 3), p + (q - p) * (2.0 / 3), p);
                lastCtrl = q; cur = p;
            }
            break;
        case 'T':
            if (!(sc.number(a1) && sc.number(a2))) { ok = false; break; }
            {
                const char L = static_cast<char>(std::toupper(static_cast<unsigned char>(lastCmd)));
                const Pt q = (L == 'Q' || L == 'T') ? cur * 2 - lastCtrl : cur;
                const Pt p = P(a1, a2);
                pb.cubic(cur, cur + (q - cur) * (2.0 / 3), p + (q - p) * (2.0 / 3), p);
                lastCtrl = q; cur = p;
            }
            break;
        case 'A':
            if (!(sc.number(a1) && sc.number(a2) && sc.number(a3) && sc.flag(f1) && sc.flag(f2) && sc.number(a6) && sc.number(a7))) { ok = false; break; }
            { const Pt p = P(a6, a7); pb.arc(cur, a1, a2, a3, f1, f2, p); cur = p; }
            break;
        case 'Z':
            if (std::hypot(cur.x - start.x, cur.y - start.y) > 0) pb.line(cur, start);
            cur = start;
            pb.close();
            break;
        default:
            ok = false;
        }
        (void)a5;
        if (!ok) break;
        lastCmd = cmd;
        // Z sans argument : la commande suivante doit être explicite
        if (C == 'Z') cmd = 0;
    }
    pb.flush();
}

void addEllipse(double cx, double cy, double rx, double ry, const Affine& m, Collector& col) {
    if (rx <= 0 || ry <= 0) return;
    if (std::abs(rx - ry) < 1e-12 && m.isSimilarity()) {
        col.circles.push_back({m.apply({cx, cy}), rx * std::sqrt(std::abs(m.det()))});
        return;
    }
    PathBuilder pb{m, col, {}};
    pb.arc({cx + rx, cy}, rx, ry, 0, false, true, {cx - rx, cy});
    pb.arc({cx - rx, cy}, rx, ry, 0, false, true, {cx + rx, cy});
    pb.close();
}

void addPoly(const std::string* pts, bool closed, const Affine& m, Collector& col) {
    if (!pts) return;
    Scanner sc{*pts};
    std::vector<Pt> v;
    double x, y;
    while (sc.number(x) && sc.number(y)) v.push_back({x, y});
    if (v.size() < 2) return;
    PathBuilder pb{m, col, {}};
    for (size_t i = 1; i < v.size(); ++i) pb.line(v[i - 1], v[i]);
    if (closed) { pb.line(v.back(), v.front()); pb.close(); }
    else pb.flush();
}

struct Walker {
    Collector& col;
    std::unordered_map<std::string, const Node*> ids;
    int useDepth = 0;

    void index(const Node& n) {
        if (const std::string* id = n.attr("id")) ids.emplace(*id, &n);
        for (const auto& c : n.children) index(*c);
    }

    void children(const Node& n, const Affine& m) {
        for (const auto& c : n.children) walk(*c, m);
    }

    void walk(const Node& n, const Affine& parent) {
        if (hidden(n)) return;
        const std::string& t = n.name;
        static const char* skipped[] = {"defs", "symbol", "clipPath", "mask", "pattern", "marker", "linearGradient",
                                        "radialGradient", "filter", "metadata", "title", "desc", "style", "script",
                                        "namedview", "font", "font-face", "foreignObject"};
        for (const char* s : skipped)
            if (t == s) return;
        const Affine m = parent * parseTransform(n.attr("transform"));
        if (t == "g" || t == "a" || t == "switch") { children(n, m); return; }
        if (t == "svg") {   // svg imbriqué : position + viewBox
            Affine inner = m * Affine::translate(attrNum(n, "x"), attrNum(n, "y"));
            if (const std::string* vb = n.attr("viewBox")) {
                Scanner sc{*vb};
                double x, y, w, h;
                double W, H;
                if (sc.number(x) && sc.number(y) && sc.number(w) && sc.number(h) && w > 0 && h > 0 &&
                    parseLength(n.attr("width"), W) && parseLength(n.attr("height"), H)) {
                    const double s = std::min(W / w, H / h);
                    inner = inner * Affine::scale(s, s) * Affine::translate(-x, -y);
                }
            }
            children(n, inner);
            return;
        }
        if (t == "use") {
            const std::string* href = n.attr("href");
            if (!href || href->size() < 2 || (*href)[0] != '#' || useDepth > 16) return;
            auto it = ids.find(href->substr(1));
            if (it == ids.end()) return;
            const Affine mu = m * Affine::translate(attrNum(n, "x"), attrNum(n, "y"));
            ++useDepth;
            const Node& target = *it->second;
            if (target.name == "symbol" || target.name == "defs") children(target, mu);
            else if (target.name == "clipPath" || target.name == "mask") { /* rien */ }
            else walk(target, mu);
            --useDepth;
            return;
        }
        if (t == "text" || t == "flowRoot") { ++col.info.skippedText; return; }
        if (t == "image") { ++col.info.skippedImages; return; }

        const size_t before = col.paths.size() + col.circles.size();
        if (t == "path") {
            if (const std::string* d = n.attr("d")) parsePathData(*d, m, col);
        } else if (t == "rect") {
            const double x = attrNum(n, "x"), y = attrNum(n, "y"), w = attrNum(n, "width"), h = attrNum(n, "height");
            if (w > 0 && h > 0) {
                double rx = -1, ry = -1;
                parseLength(n.attr("rx"), rx);
                parseLength(n.attr("ry"), ry);
                if (rx < 0) rx = ry;
                if (ry < 0) ry = rx;
                rx = std::clamp(rx, 0.0, w / 2);
                ry = std::clamp(ry, 0.0, h / 2);
                PathBuilder pb{m, col, {}};
                if (rx <= 0 || ry <= 0) {
                    pb.line({x, y}, {x + w, y});
                    pb.line({x + w, y}, {x + w, y + h});
                    pb.line({x + w, y + h}, {x, y + h});
                    pb.line({x, y + h}, {x, y});
                } else {
                    pb.line({x + rx, y}, {x + w - rx, y});
                    pb.arc({x + w - rx, y}, rx, ry, 0, false, true, {x + w, y + ry});
                    pb.line({x + w, y + ry}, {x + w, y + h - ry});
                    pb.arc({x + w, y + h - ry}, rx, ry, 0, false, true, {x + w - rx, y + h});
                    pb.line({x + w - rx, y + h}, {x + rx, y + h});
                    pb.arc({x + rx, y + h}, rx, ry, 0, false, true, {x, y + h - ry});
                    pb.line({x, y + h - ry}, {x, y + ry});
                    pb.arc({x, y + ry}, rx, ry, 0, false, true, {x + rx, y});
                }
                pb.close();
            }
        } else if (t == "circle") {
            addEllipse(attrNum(n, "cx"), attrNum(n, "cy"), attrNum(n, "r"), attrNum(n, "r"), m, col);
        } else if (t == "ellipse") {
            addEllipse(attrNum(n, "cx"), attrNum(n, "cy"), attrNum(n, "rx"), attrNum(n, "ry"), m, col);
        } else if (t == "line") {
            PathBuilder pb{m, col, {}};
            pb.line({attrNum(n, "x1"), attrNum(n, "y1")}, {attrNum(n, "x2"), attrNum(n, "y2")});
            pb.flush();
        } else if (t == "polyline") {
            addPoly(n.attr("points"), false, m, col);
        } else if (t == "polygon") {
            addPoly(n.attr("points"), true, m, col);
        } else {
            children(n, m);   // élément inconnu : on explore son contenu
            return;
        }
        if (col.paths.size() + col.circles.size() > before) ++col.info.shapes;
    }
};

// Aplatissement adaptatif d'une cubique : subdivision jusqu'à ce que les points de contrôle
// soient à moins de « tol » de la corde.
void flattenCubic(Pt p0, Pt c1, Pt c2, Pt p1, double tol, std::vector<Pt>& out, int depth = 0) {
    const double dx = p1.x - p0.x, dy = p1.y - p0.y, len = std::hypot(dx, dy);
    auto dist = [&](Pt q) {
        return len < 1e-15 ? std::hypot(q.x - p0.x, q.y - p0.y) : std::abs((q.x - p0.x) * dy - (q.y - p0.y) * dx) / len;
    };
    if (depth >= 18 || std::max(dist(c1), dist(c2)) <= tol) {
        out.push_back(p1);
        return;
    }
    const Pt a = (p0 + c1) * 0.5, b = (c1 + c2) * 0.5, c = (c2 + p1) * 0.5;
    const Pt ab = (a + b) * 0.5, bc = (b + c) * 0.5, m = (ab + bc) * 0.5;
    flattenCubic(p0, a, ab, m, tol, out, depth + 1);
    flattenCubic(m, bc, c, p1, tol, out, depth + 1);
}

// Remplace une suite dense de points par des segments et arcs (polyligne à « bulges ») : chaque morceau
// relie deux points de la suite (la fermeture est donc conservée) et passe à moins de « tol » de tous les
// points intermédiaires. Les arcs restent des arcs exacts dans l'esquisse et dans le solide (moins de faces).
void fitBulges(const std::vector<Vec2>& in, bool closed, double tol, std::vector<Vec2>& outPts, std::vector<double>& outBulges) {
    std::vector<Vec2> p = in;
    if (closed) p.push_back(in.front());
    const size_t n = p.size();
    auto cross = [](Vec2 a, Vec2 b, Vec2 c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); };
    auto lineFits = [&](size_t i, size_t j) {
        const double dx = p[j].x - p[i].x, dy = p[j].y - p[i].y, len = std::hypot(dx, dy);
        if (len < 1e-12) return false;
        for (size_t k = i + 1; k < j; ++k) {
            const double t = ((p[k].x - p[i].x) * dx + (p[k].y - p[i].y) * dy) / (len * len);
            if (t < 0 || t > 1) return false;
            if (std::abs(cross(p[i], p[j], p[k])) / len > tol) return false;
        }
        return true;
    };
    // Arc passant par p[i], p[m], p[j] ; renvoie le bulge (0 si impossible).
    auto arcFits = [&](size_t i, size_t j, double& bulge) {
        const size_t m = (i + j) / 2;
        const Vec2 a = p[i], b = p[m], c = p[j];
        const double d2 = 2 * (a.x * (b.y - c.y) + b.x * (c.y - a.y) + c.x * (a.y - b.y));
        if (std::abs(d2) < 1e-15) return false;
        const double a2 = a.x * a.x + a.y * a.y, b2 = b.x * b.x + b.y * b.y, c2 = c.x * c.x + c.y * c.y;
        const Vec2 ctr{(a2 * (b.y - c.y) + b2 * (c.y - a.y) + c2 * (a.y - b.y)) / d2,
                       (a2 * (c.x - b.x) + b2 * (a.x - c.x) + c2 * (b.x - a.x)) / d2};
        const double r = std::hypot(a.x - ctr.x, a.y - ctr.y);
        const double chord = std::hypot(c.x - a.x, c.y - a.y);
        if (chord < 1e-12 || r > 1e6) return false;
        const double side = cross(a, c, b);   // côté de la corde où passe l'arc
        for (size_t k = i + 1; k < j; ++k) {
            if (std::abs(std::hypot(p[k].x - ctr.x, p[k].y - ctr.y) - r) > tol) return false;
            if (cross(a, c, p[k]) * side < 0) return false;
        }
        // Milieu de l'arc : point du cercle du même côté de la corde que p[m].
        const Vec2 cm{(a.x + c.x) / 2, (a.y + c.y) / 2};
        double ux = cm.x - ctr.x, uy = cm.y - ctr.y;
        double ul = std::hypot(ux, uy);
        if (ul < 1e-12) { ux = -(c.y - a.y); uy = c.x - a.x; ul = std::hypot(ux, uy); }
        ux /= ul; uy /= ul;
        Vec2 mid{ctr.x + r * ux, ctr.y + r * uy};
        if (cross(a, c, mid) * side < 0) mid = {ctr.x - r * ux, ctr.y - r * uy};
        const Vec2 rightN{(c.y - a.y) / chord, -(c.x - a.x) / chord};
        const double sag = (mid.x - cm.x) * rightN.x + (mid.y - cm.y) * rightN.y;
        bulge = 2 * sag / chord;
        return std::abs(bulge) <= 1.0 + 1e-9;   // au plus un demi-cercle par morceau
    };
    outPts.clear();
    outBulges.clear();
    size_t i = 0;
    while (i + 1 < n) {
        size_t best = i + 1;
        double bestBulge = 0;
        for (size_t j = i + 2; j < n && j - i <= 400; ++j) {
            double b = 0;
            if (lineFits(i, j)) { best = j; bestBulge = 0; continue; }
            if (j - i >= 3 && arcFits(i, j, b)) { best = j; bestBulge = b; continue; }
            if (j - i < 3) continue;   // deux segments non alignés : on essaie l'arc avec un point de plus
            break;
        }
        outPts.push_back(p[i]);
        outBulges.push_back(bestBulge);
        i = best;
    }
    if (!closed) { outPts.push_back(p[n - 1]); outBulges.push_back(0); }
}

} // namespace

IoResult readSvgString(const std::string& text, const SvgOptions& opt, Drawing& out, SvgInfo* infoOut) {
    IoResult res;
    const std::unique_ptr<Node> doc = parseXml(text);
    const Node* root = nullptr;
    for (const auto& c : doc->children)
        if (c->name == "svg") { root = c.get(); break; }
    if (!root) {
        res.message = tr("Ce fichier n'est pas un SVG (élément <svg> introuvable).");
        return res;
    }

    // Repère racine : unités utilisateur -> mm.
    double W = 0, H = 0;
    const bool hasW = parseLength(root->attr("width"), W);
    const bool hasH = parseLength(root->attr("height"), H);
    Affine base = Affine::scale(kPxToMm, kPxToMm);   // 1 unité utilisateur = 1 px
    if (const std::string* vb = root->attr("viewBox")) {
        Scanner sc{*vb};
        double x, y, w, h;
        if (sc.number(x) && sc.number(y) && sc.number(w) && sc.number(h) && w > 0 && h > 0) {
            double s = 1;   // px par unité utilisateur
            if (hasW && hasH) s = std::min(W / w, H / h);
            else if (hasW) s = W / w;
            else if (hasH) s = H / h;
            base = Affine::scale(s * kPxToMm, s * kPxToMm) * Affine::translate(-x, -y);
        }
    }

    Collector col;
    Walker walker{col, {}};
    walker.index(*root);
    walker.children(*root, base * parseTransform(root->attr("transform")));

    if (col.paths.empty() && col.circles.empty()) {
        res.message = tr("Aucune forme trouvée dans ce SVG.");
        if (col.info.skippedText > 0)
            res.message += tr(" Il contient du texte : convertissez-le d'abord en tracés (Inkscape : Chemin > Objet en chemin ; Illustrator : Vectoriser).");
        return res;
    }

    // Boîte approximative (points de contrôle) pour fixer l'échelle, donc la tolérance d'aplatissement.
    double xmin = 1e300, ymin = 1e300, xmax = -1e300, ymax = -1e300;
    auto grow = [&](Pt p) { xmin = std::min(xmin, p.x); xmax = std::max(xmax, p.x); ymin = std::min(ymin, p.y); ymax = std::max(ymax, p.y); };
    for (const auto& sp : col.paths)
        for (const auto& s : sp.segs) { grow(s.p0); grow(s.p1); if (s.cubic) { grow(s.c1); grow(s.c2); } }
    for (const auto& c : col.circles) { grow({c.c.x - c.r, c.c.y - c.r}); grow({c.c.x + c.r, c.c.y + c.r}); }
    const double approxW = std::max(xmax - xmin, 1e-9);
    const double approxK = opt.targetWidth > 0 ? opt.targetWidth / approxW : 1.0;
    // Aplatissement à 1/4 de la tolérance, recalage en arcs à 1/2 : écart total < tolérance.
    const double tolNatural = std::max(1e-6, opt.tolerance * 0.25 / approxK);

    // Aplatissement en mm « naturels ».
    std::vector<std::pair<std::vector<Pt>, bool>> polys;
    for (const auto& sp : col.paths) {
        std::vector<Pt> pts{sp.segs.front().p0};
        for (const auto& s : sp.segs) {
            if (s.cubic) flattenCubic(s.p0, s.c1, s.c2, s.p1, tolNatural, pts);
            else pts.push_back(s.p1);
        }
        // points confondus consécutifs
        std::vector<Pt> clean;
        for (const Pt& p : pts)
            if (clean.empty() || std::hypot(p.x - clean.back().x, p.y - clean.back().y) > tolNatural * 0.01) clean.push_back(p);
        bool closed = sp.closed;
        if (clean.size() >= 3 && std::hypot(clean.front().x - clean.back().x, clean.front().y - clean.back().y) <= tolNatural) {
            closed = true;
        }
        if (closed && clean.size() >= 2 &&
            std::hypot(clean.front().x - clean.back().x, clean.front().y - clean.back().y) <= tolNatural)
            clean.pop_back();
        if (clean.size() < 2 || (closed && clean.size() < 3)) continue;
        polys.emplace_back(std::move(clean), closed);
    }

    // Boîte exacte puis mise à l'échelle et placement.
    xmin = ymin = 1e300; xmax = ymax = -1e300;
    for (const auto& pl : polys) for (const Pt& p : pl.first) grow(p);
    for (const auto& c : col.circles) { grow({c.c.x - c.r, c.c.y - c.r}); grow({c.c.x + c.r, c.c.y + c.r}); }
    if (xmax < xmin) { res.message = tr("Formes du SVG dégénérées (taille nulle)."); return res; }
    const double natW = xmax - xmin, natH = ymax - ymin;
    const double k = (opt.targetWidth > 0 && natW > 1e-12) ? opt.targetWidth / natW : 1.0;
    // SVG : y vers le bas -> CAO : y vers le haut.
    const double refX = opt.center ? (xmin + xmax) / 2 : xmin;
    const double refY = opt.center ? (ymin + ymax) / 2 : ymax;
    auto map = [&](Pt p) { return Vec2{(p.x - refX) * k, (refY - p.y) * k}; };

    SvgInfo info = col.info;
    for (const auto& pl : polys) {
        Entity2D e;
        e.kind = EntityKind::Polyline;
        e.layer = opt.layer;
        e.closed = pl.second;
        std::vector<Vec2> pts;
        pts.reserve(pl.first.size());
        for (const Pt& p : pl.first) pts.push_back(map(p));
        if (opt.fitArcs) {
            fitBulges(pts, e.closed, opt.tolerance * 0.5, e.points, e.bulges);
        } else {
            e.points = std::move(pts);
            e.bulges.assign(e.points.size(), 0.0);
        }
        if (e.points.size() < 2) continue;
        if (e.closed) ++info.closedContours;
        out.entities.push_back(std::move(e));
        ++info.contours;
    }
    for (const auto& c : col.circles) {
        Entity2D e;
        e.kind = EntityKind::Circle;
        e.layer = opt.layer;
        e.center = map(c.c);
        e.radius = c.r * k;
        out.entities.push_back(std::move(e));
        ++info.contours;
        ++info.closedContours;
    }
    info.naturalWidth = natW;
    info.naturalHeight = natH;
    info.width = natW * k;
    info.height = natH * k;
    if (infoOut) *infoOut = info;
    res.ok = true;
    return res;
}

} // namespace cao::geom
