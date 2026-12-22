#include "Dxf.h"

#include <cstdio>
#include "geom/Text.h"
#include "NumParse.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

namespace cao::geom {

namespace {

std::filesystem::path utf8Path(const std::string& s) {
    return std::filesystem::path(reinterpret_cast<const char8_t*>(s.c_str()));
}

IoResult fail(const std::string& m) { return {false, m}; }
IoResult success() { return {true, {}}; }

// ---------- écriture ----------

std::string fmt(double v) {
    if (std::fabs(v) < 1e-12) v = 0.0;
    char buf[64];
    const auto r = std::to_chars(buf, buf + sizeof(buf), v, std::chars_format::general, 12);
    return std::string(buf, r.ptr);
}

void put(std::ostream& o, int code, const std::string& v) { o << code << "\n" << v << "\n"; }
void put(std::ostream& o, int code, double v) { put(o, code, fmt(v)); }
void put(std::ostream& o, int code, int v) { put(o, code, std::to_string(v)); }

void writeEntity(std::ostream& o, const Entity2D& e) {
    switch (e.kind) {
    case EntityKind::Line:
        put(o, 0, std::string("LINE")); put(o, 8, e.layer);
        put(o, 10, e.a.x); put(o, 20, e.a.y); put(o, 30, 0.0);
        put(o, 11, e.b.x); put(o, 21, e.b.y); put(o, 31, 0.0);
        break;
    case EntityKind::Circle:
        put(o, 0, std::string("CIRCLE")); put(o, 8, e.layer);
        put(o, 10, e.center.x); put(o, 20, e.center.y); put(o, 30, 0.0);
        put(o, 40, e.radius);
        break;
    case EntityKind::Arc:
        put(o, 0, std::string("ARC")); put(o, 8, e.layer);
        put(o, 10, e.center.x); put(o, 20, e.center.y); put(o, 30, 0.0);
        put(o, 40, e.radius);
        put(o, 50, normalizeDeg(e.startDeg)); put(o, 51, normalizeDeg(e.endDeg));
        break;
    case EntityKind::Polyline:
        put(o, 0, std::string("POLYLINE")); put(o, 8, e.layer);
        put(o, 66, 1);
        put(o, 10, 0.0); put(o, 20, 0.0); put(o, 30, 0.0);
        put(o, 70, e.closed ? 1 : 0);
        for (size_t i = 0; i < e.points.size(); ++i) {
            put(o, 0, std::string("VERTEX")); put(o, 8, e.layer);
            put(o, 10, e.points[i].x); put(o, 20, e.points[i].y); put(o, 30, 0.0);
            const double bulge = i < e.bulges.size() ? e.bulges[i] : 0.0;
            if (std::fabs(bulge) > 1e-12) put(o, 42, bulge);
        }
        put(o, 0, std::string("SEQEND")); put(o, 8, e.layer);
        break;
    }
}

// ---------- lecture ----------

bool parseDouble(const std::string& s, double& v) {
    size_t i = 0, j = s.size();
    while (i < j && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    while (j > i && std::isspace(static_cast<unsigned char>(s[j - 1]))) --j;
    if (i < j && s[i] == '+') ++i;
    if (i >= j) return false;
    return parseDecimal(s.data() + i, s.data() + j, v) != s.data() + i;
}

bool parseInt(const std::string& s, int& v) {
    double d = 0;
    if (!parseDouble(s, d)) return false;
    v = static_cast<int>(d);
    return true;
}

std::string trim(const std::string& s) {
    size_t i = 0, j = s.size();
    while (i < j && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    while (j > i && std::isspace(static_cast<unsigned char>(s[j - 1]))) --j;
    return s.substr(i, j - i);
}

struct Current {
    std::string type;
    std::string layer = "0";
    Vec2 p, q;
    double r = 0, a0 = 0, a1 = 360, nz = 1, bulge = 0;
    int flags = 0;
    std::vector<Vec2> pts;
    std::vector<double> bulges;
};

void mirrorX(Entity2D& e) {
    // Extrusion Z négative : le dessin est symétrique par rapport à l'axe Y.
    e.center.x = -e.center.x;
    const double s = e.startDeg, t = e.endDeg;
    e.startDeg = normalizeDeg(180.0 - t);
    e.endDeg = normalizeDeg(180.0 - s);
    for (Vec2& p : e.points) p.x = -p.x;
    for (double& b : e.bulges) b = -b;
}

} // namespace

std::string dxfEscape(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        unsigned cp = c;
        size_t n = 1;
        if (c >= 0xF0) { cp = c & 0x07u; n = 4; }
        else if (c >= 0xE0) { cp = c & 0x0Fu; n = 3; }
        else if (c >= 0xC0) { cp = c & 0x1Fu; n = 2; }
        if (n > 1) {
            if (i + n > s.size()) break;   // séquence tronquée
            for (size_t k = 1; k < n; ++k) cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3Fu);
        }
        i += n;
        if (cp < 0x80 && cp >= 0x20) o += static_cast<char>(cp);
        else if (cp >= 0x80 && cp <= 0xFFFF) {
            char buf[10];
            std::snprintf(buf, sizeof buf, "\\U+%04X", cp);
            o += buf;
        } else if (cp > 0xFFFF) {
            o += '?';   // hors plan multilingue de base : non représentable en R12
        }
    }
    return o;
}

IoResult writeDxf(const std::string& path, const Drawing& d, const std::vector<DxfText>& texts) {
    std::ostringstream o;
    o.imbue(std::locale::classic());

    std::set<std::string> layers;
    layers.insert("0");
    for (const Entity2D& e : d.entities) layers.insert(e.layer.empty() ? "0" : e.layer);
    for (const DxfText& t : texts) layers.insert(t.layer.empty() ? "0" : t.layer);

    put(o, 0, std::string("SECTION")); put(o, 2, std::string("HEADER"));
    put(o, 9, std::string("$ACADVER")); put(o, 1, std::string("AC1009"));
    put(o, 0, std::string("ENDSEC"));

    put(o, 0, std::string("SECTION")); put(o, 2, std::string("TABLES"));
    put(o, 0, std::string("TABLE")); put(o, 2, std::string("LTYPE")); put(o, 70, 3);
    put(o, 0, std::string("LTYPE")); put(o, 2, std::string("CONTINUOUS")); put(o, 70, 0);
    put(o, 3, std::string("Solid line")); put(o, 72, 65); put(o, 73, 0); put(o, 40, 0.0);
    // Pointillés pour les arêtes cachées (calque CACHE)
    put(o, 0, std::string("LTYPE")); put(o, 2, std::string("DASHED")); put(o, 70, 0);
    put(o, 3, std::string("Dashed __ __ __")); put(o, 72, 65); put(o, 73, 2); put(o, 40, 4.5);
    put(o, 49, 3.0); put(o, 49, -1.5);
    // Trait mixte fin pour les axes (calque AXES, ISO 128 : tiret long, espace, point, espace)
    put(o, 0, std::string("LTYPE")); put(o, 2, std::string("CENTER")); put(o, 70, 0);
    put(o, 3, std::string("Center ____ _ ____ _")); put(o, 72, 65); put(o, 73, 4); put(o, 40, 20.0);
    put(o, 49, 12.5); put(o, 49, -2.5); put(o, 49, 2.5); put(o, 49, -2.5);
    put(o, 0, std::string("ENDTAB"));
    put(o, 0, std::string("TABLE")); put(o, 2, std::string("LAYER")); put(o, 70, static_cast<int>(layers.size()));
    for (const std::string& l : layers) {
        const bool hidden = (l == "CACHE"), axes = (l == "AXES" || l == "PLIAGE");
        // Couleurs : cachées gris (8), axes rouge (1), cotes vert (3), filets fins bleu (5), lignes de pliage cyan (4,
        // trait mixte), le reste blanc / noir (7).
        const int color = hidden ? 8 : l == "PLIAGE" ? 4 : axes ? 1 : l == "COTES" ? 3 : l == "FILETAGE" ? 5 : 7;
        put(o, 0, std::string("LAYER")); put(o, 2, l); put(o, 70, 0);
        put(o, 62, color); put(o, 6, std::string(hidden ? "DASHED" : axes ? "CENTER" : "CONTINUOUS"));
    }
    put(o, 0, std::string("ENDTAB"));
    put(o, 0, std::string("ENDSEC"));

    put(o, 0, std::string("SECTION")); put(o, 2, std::string("ENTITIES"));
    for (Entity2D e : d.entities) {
        if (e.layer.empty()) e.layer = "0";
        writeEntity(o, e);
    }
    for (const DxfText& t : texts) {
        put(o, 0, std::string("TEXT"));
        put(o, 8, t.layer.empty() ? std::string("0") : t.layer);
        put(o, 10, t.x); put(o, 20, t.y); put(o, 30, 0.0);
        put(o, 40, t.height);
        put(o, 1, dxfEscape(t.text));
        if (t.rotation != 0) put(o, 50, t.rotation);
        if (t.halign > 0) {   // justification : point d'alignement (11, 21, 31)
            put(o, 72, t.halign);
            put(o, 11, t.x); put(o, 21, t.y); put(o, 31, 0.0);
        }
    }
    put(o, 0, std::string("ENDSEC"));
    put(o, 0, std::string("EOF"));

    std::ofstream f(utf8Path(path), std::ios::binary);
    if (!f) return fail(trf("Impossible d'écrire le fichier : %1", {path}));
    const std::string s = o.str();
    f.write(s.data(), static_cast<std::streamsize>(s.size()));
    if (!f) return fail(trf("Erreur d'écriture du fichier : %1", {path}));
    return success();
}

IoResult readDxf(const std::string& path, Drawing& out, DxfReport& report) {
    std::ifstream f(utf8Path(path), std::ios::binary);
    if (!f) return fail(trf("Impossible d'ouvrir le fichier : %1", {path}));

    std::vector<std::string> lines;
    for (std::string l; std::getline(f, l);) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        lines.push_back(std::move(l));
    }
    if (!lines.empty() && lines[0].rfind(tr("AutoCAD Binary DXF"), 0) == 0)
        return fail(tr("DXF binaire non pris en charge : reexportez le fichier en DXF ASCII."));
    if (lines.size() < 4) return fail(tr("Fichier DXF vide ou invalide."));

    Drawing result;
    DxfReport rep;
    std::string section;
    bool sectionNext = false;
    Current cur;
    bool haveCur = false;
    bool polyActive = false;
    Current poly;

    auto push = [&](Entity2D e, const Current& c) {
        e.layer = c.layer;
        if (c.nz < 0) mirrorX(e);
        result.entities.push_back(std::move(e));
        ++rep.imported;
    };

    auto flush = [&]() {
        if (!haveCur) return;
        haveCur = false;
        const std::string& t = cur.type;
        if (polyActive) {
            if (t == "VERTEX") {
                if (!(cur.flags & (16 | 128))) {   // on ignore les sommets de courbe ajustee et de polyface
                    poly.pts.push_back(cur.p);
                    poly.bulges.push_back(cur.bulge);
                }
            } else if (t == "SEQEND") {
                Entity2D e;
                e.kind = EntityKind::Polyline;
                e.points = poly.pts;
                e.bulges = poly.bulges;
                e.closed = (poly.flags & 1) != 0;
                if (e.points.size() >= 2) push(std::move(e), poly);
                polyActive = false;
            }
            return;
        }
        Entity2D e;
        if (t == "LINE") {
            e.kind = EntityKind::Line; e.a = cur.p; e.b = cur.q;
            e.layer = cur.layer;
            result.entities.push_back(e); ++rep.imported;
            return;
        }
        if (t == "CIRCLE") {
            e.kind = EntityKind::Circle; e.center = cur.p; e.radius = cur.r;
            push(e, cur);
        } else if (t == "ARC") {
            e.kind = EntityKind::Arc; e.center = cur.p; e.radius = cur.r;
            e.startDeg = cur.a0; e.endDeg = cur.a1;
            push(e, cur);
        } else if (t == "LWPOLYLINE") {
            e.kind = EntityKind::Polyline; e.points = cur.pts; e.bulges = cur.bulges;
            e.closed = (cur.flags & 1) != 0;
            if (e.points.size() >= 2) push(e, cur);
        } else if (t == "POLYLINE") {
            // en-tête : traité au moment de la lecture (voir plus bas)
        } else if (!t.empty() && t != "ENDSEC" && t != "SEQEND" && t != "EOF") {
            ++rep.skipped[t];
        }
    };

    for (size_t i = 0; i + 1 < lines.size(); i += 2) {
        int code = 0;
        if (!parseInt(lines[i], code)) return fail(trf("Fichier DXF invalide (code de groupe illisible, ligne %1).", {std::to_string(i + 1)}));
        const std::string value = trim(lines[i + 1]);

        if (code == 0) {
            flush();
            if (value == "SECTION") { sectionNext = true; continue; }
            if (value == "ENDSEC") { section.clear(); continue; }
            if (value == "EOF") break;
            if (section != "ENTITIES") continue;
            if (value == "POLYLINE") {
                polyActive = true;
                poly = Current{};
                poly.type = "POLYLINE";
                cur = Current{};
                cur.type = "POLYLINE";
                haveCur = false;   // l'en-tête alimente directement "poly"
                continue;
            }
            cur = Current{};
            cur.type = value;
            haveCur = true;
            continue;
        }
        if (sectionNext && code == 2) { section = value; sectionNext = false; continue; }
        if (section != "ENTITIES") continue;

        double v = 0;
        const bool num = parseDouble(value, v);

        if (polyActive && !haveCur) {          // en-tête de POLYLINE
            if (code == 8) poly.layer = value;
            else if (code == 70 && num) poly.flags = static_cast<int>(v);
            continue;
        }
        if (!haveCur) continue;

        if (code == 8) { cur.layer = value; continue; }
        if (!num) continue;
        const bool lw = cur.type == "LWPOLYLINE";
        switch (code) {
        case 10:
            if (lw) { cur.pts.push_back({v, 0}); cur.bulges.push_back(0.0); }
            else cur.p.x = v;
            break;
        case 20:
            if (lw) { if (!cur.pts.empty()) cur.pts.back().y = v; }
            else cur.p.y = v;
            break;
        case 11: cur.q.x = v; break;
        case 21: cur.q.y = v; break;
        case 40: cur.r = v; break;
        case 42:
            if (lw) { if (!cur.bulges.empty()) cur.bulges.back() = v; }
            else cur.bulge = v;
            break;
        case 50: cur.a0 = v; break;
        case 51: cur.a1 = v; break;
        case 70: cur.flags = static_cast<int>(v); break;
        case 230: cur.nz = v; break;
        default: break;
        }
    }
    flush();

    if (result.entities.empty() && rep.skipped.empty())
        return fail(tr("Aucune entite exploitable dans le fichier DXF."));
    out = std::move(result);
    report = std::move(rep);
    return success();
}

} // namespace cao::geom
