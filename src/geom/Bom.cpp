#include "Bom.h"
#include "ShapeProps.h"
#include "Document.h"
#include "Materials.h"
#include "NumFormat.h"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <array>
#include <cmath>

#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <Bnd_OBB.hxx>
#include <GProp_GProps.hxx>
#include <GProp_PrincipalProps.hxx>
#include <Standard_Failure.hxx>

namespace cao::geom {

namespace {

// Signature géométrique indépendante de la position et de l'orientation.
struct Signature {
    bool solid = false;
    double volume = -1, area = 0;
    std::array<double, 3> moments{0, 0, 0};   // moments principaux d'inertie (masse volumique 1), triés
    double size[3] = {0, 0, 0};
};

Signature signatureOf(const TopoDS_Shape& s) {
    Signature g;
    if (s.IsNull()) return g;
    try {
        GProp_GProps vp;
        volumeProperties(s, vp);
        GProp_GProps sp;
        surfaceProperties(s, sp);
        g.area = sp.Mass();
        if (vp.Mass() > 1e-9) {
            g.solid = true;
            g.volume = vp.Mass();
            double i1 = 0, i2 = 0, i3 = 0;
            vp.PrincipalProperties().Moments(i1, i2, i3);
            g.moments = {i1, i2, i3};
            std::sort(g.moments.begin(), g.moments.end());
        }
        Bnd_OBB obb;
        BRepBndLib::AddOBB(s, obb, false, true, false);   // boîte orientée minimale, géométrie exacte
        if (!obb.IsVoid()) {
            double h[3] = {2 * obb.XHSize(), 2 * obb.YHSize(), 2 * obb.ZHSize()};
            std::sort(h, h + 3, std::greater<double>());
            for (int k = 0; k < 3; ++k) g.size[k] = std::abs(h[k]) < 1e-9 ? 0 : h[k];
        }
    } catch (const Standard_Failure&) {
    }
    return g;
}

bool close(double a, double b, double rel) { return std::abs(a - b) <= rel * std::max({1.0, std::abs(a), std::abs(b)}); }

bool sameGeometry(const Signature& a, const Signature& b) {
    if (a.solid != b.solid || !a.solid) return false;   // sans volume : jamais regroupées (pas de signature fiable)
    if (!close(a.volume, b.volume, 1e-6) || !close(a.area, b.area, 1e-6)) return false;
    for (int k = 0; k < 3; ++k)
        if (!close(a.moments[size_t(k)], b.moments[size_t(k)], 1e-5)) return false;
    return true;
}

std::string num(double v, int decimals, bool comma) {
    std::string s = fixedNumber(v, decimals);
    if (comma)
        for (char& c : s)
            if (c == '.') c = ',';
    return s;
}

std::string csvField(const std::string& s, char sep) {
    if (s.find_first_of(std::string(1, sep) + "\"\n\r") == std::string::npos) return s;
    std::string q = "\"";
    for (char c : s) {
        if (c == '"') q += '"';
        q += c;
    }
    return q + "\"";
}

std::string sizeText(const double size[3], bool comma) {
    if (size[0] <= 0) return {};
    return num(size[0], 1, comma) + " x " + num(size[1], 1, comma) + " x " + num(size[2], 1, comma);
}

// Largeur estimée d'un texte en police de plan (ISO 3098 : largeur moyenne ≈ 0,7 × hauteur), en UTF-8.
double textWidth(const std::string& s, double h) {
    size_t n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++n;
    return double(n) * 0.7 * h;
}

} // namespace

std::vector<BomLine> buildBom(const std::vector<Part>& parts, const DensityFn& density, const BomOptions& opt) {
    std::vector<BomLine> out;
    std::vector<Signature> sigs;   // signature de la première pièce de chaque ligne
    for (int i = 0; i < int(parts.size()); ++i) {
        const Part& p = parts[size_t(i)];
        if (!opt.includeHidden && !p.visible) continue;
        std::string label;
        const double rho = density ? density(i, label) : 0.0;
        const Signature s = signatureOf(p.shape);
        int found = -1;
        if (opt.groupIdentical)
            for (size_t k = 0; k < out.size(); ++k)
                if (out[k].material == label && sameGeometry(sigs[k], s)) {
                    found = int(k);
                    break;
                }
        if (found >= 0) {
            BomLine& l = out[size_t(found)];
            l.parts.push_back(i);
            l.names.push_back(p.name);
            ++l.quantity;
            continue;
        }
        BomLine l;
        l.item = int(out.size()) + 1;
        l.name = p.name;
        l.parts = {i};
        l.names = {p.name};
        l.quantity = 1;
        l.material = label;
        l.unitVolume = s.solid ? s.volume : -1;
        l.unitMass = s.solid && rho > 0 ? massKg(s.volume, rho) : -1;
        for (int k = 0; k < 3; ++k) l.size[k] = s.size[k];
        out.push_back(l);
        sigs.push_back(s);
    }
    return out;
}

BomTotals bomTotals(const std::vector<BomLine>& lines) {
    BomTotals t;
    std::vector<int> mult{1};   // quantité cumulée des sous-ensembles par profondeur
    for (const BomLine& l : lines) {
        const size_t d = static_cast<size_t>(std::max(0, l.depth));
        if (mult.size() < d + 1) mult.resize(d + 1, mult.back());
        const int m = mult[d];
        if (l.assembly) {
            mult.resize(d + 2);
            mult[d + 1] = m * l.quantity;
            continue;
        }
        t.pieces += l.quantity * m;
        if (l.unitMass >= 0) t.mass += l.unitMass * l.quantity * m;
        else ++t.unknownMass;
    }
    return t;
}

std::vector<BomLine> buildIndentedBom(const std::vector<Part>& parts, const DensityFn& density, const BomOptions& opt) {
    auto baseName = [](const std::string& n) {   // « Roue (2) » -> « Roue »
        const size_t open = n.rfind(" (");
        if (open == std::string::npos || n.empty() || n.back() != ')') return n;
        const std::string num = n.substr(open + 2, n.size() - open - 3);
        return !num.empty() && num.find_first_not_of("0123456789") == std::string::npos ? n.substr(0, open) : n;
    };
    struct Block {
        std::vector<BomLine> lines;   // la ligne du sous-ensemble (si c'en est un) puis son contenu, profondeur 0
        std::string signature;        // contenu, pour reconnaître deux exemplaires
    };
    std::function<Block(const std::vector<std::string>&)> level = [&](const std::vector<std::string>& path) {
        Block b;
        std::vector<int> direct;
        std::vector<std::vector<std::string>> groups;
        for (int i = 0; i < int(parts.size()); ++i) {
            const Part& p = parts[size_t(i)];
            if (!opt.includeHidden && !p.visible) continue;
            if (p.assembly.size() < path.size() || !std::equal(path.begin(), path.end(), p.assembly.begin())) continue;
            if (p.assembly.size() == path.size()) {
                direct.push_back(i);
            } else {
                std::vector<std::string> g(p.assembly.begin(), p.assembly.begin() + static_cast<std::ptrdiff_t>(path.size() + 1));
                if (std::find(groups.begin(), groups.end(), g) == groups.end()) groups.push_back(g);
            }
        }
        std::vector<Part> sub;
        for (int i : direct) sub.push_back(parts[size_t(i)]);
        BomOptions o = opt;
        o.includeHidden = true;   // déjà filtrées
        std::vector<BomLine> lines = buildBom(sub, [&](int k, std::string& label) { return density(direct[size_t(k)], label); }, o);
        std::vector<std::string> sigs;
        for (BomLine& l : lines) {
            for (int& k : l.parts) k = direct[size_t(k)];
            b.lines.push_back(l);
            char buf[160];
            std::snprintf(buf, sizeof buf, "%d|%s|%.3f|%.2f/%.2f/%.2f", l.quantity, l.material.c_str(), l.unitVolume, l.size[0], l.size[1], l.size[2]);
            sigs.push_back(buf);
        }
        // Sous-ensembles : exemplaires de même nom de base et de même contenu réunis.
        struct Sub {
            std::string name;
            Block block;
            int quantity = 1;
            std::vector<int> parts;
        };
        std::vector<Sub> subs;
        for (const auto& g : groups) {
            Block inner = level(g);
            std::vector<int> members;
            for (int i = 0; i < int(parts.size()); ++i) {
                const auto& a = parts[size_t(i)].assembly;
                if ((opt.includeHidden || parts[size_t(i)].visible) && a.size() >= g.size() && std::equal(g.begin(), g.end(), a.begin()))
                    members.push_back(i);
            }
            auto same = std::find_if(subs.begin(), subs.end(), [&](const Sub& s) {
                return opt.groupIdentical && baseName(s.name) == baseName(g.back()) && s.block.signature == inner.signature;
            });
            if (same != subs.end()) {
                ++same->quantity;
                same->parts.insert(same->parts.end(), members.begin(), members.end());
                continue;
            }
            subs.push_back({g.back(), std::move(inner), 1, members});
        }
        for (Sub& s : subs) {
            BomLine head;
            head.assembly = true;
            head.name = s.quantity > 1 ? baseName(s.name) : s.name;
            head.quantity = s.quantity;
            head.parts = s.parts;
            for (int i : s.parts) head.names.push_back(parts[size_t(i)].name);
            double mass = 0;
            bool known = true;
            for (const BomLine& l : s.block.lines) {   // masse d'un exemplaire : son contenu direct (profondeur 0)
                if (l.depth != 0) continue;
                if (l.unitMass < 0) known = false;
                else mass += l.unitMass * l.quantity;
            }
            head.unitMass = known ? mass : -1;
            b.lines.push_back(head);
            for (BomLine l : s.block.lines) {
                ++l.depth;
                b.lines.push_back(std::move(l));
            }
            sigs.push_back("[" + baseName(s.name) + "x" + std::to_string(s.quantity) + ":" + s.block.signature + "]");
        }
        std::sort(sigs.begin(), sigs.end());
        for (const std::string& x : sigs) b.signature += x + ";";
        return b;
    };
    std::vector<BomLine> out = level({}).lines;
    // Repères hiérarchiques : 1, 2, 3 ; 3.1, 3.2…
    std::vector<int> counter;
    std::vector<std::string> prefix{""};
    int item = 0;
    for (BomLine& l : out) {
        const size_t d = static_cast<size_t>(l.depth);
        counter.resize(d + 1, 0);
        prefix.resize(d + 1);
        ++counter[d];
        l.label = prefix[d] + std::to_string(counter[d]);
        l.item = ++item;
        if (l.assembly) {
            counter.resize(d + 2);
            counter[d + 1] = 0;
            prefix.resize(d + 2);
            prefix[d + 1] = l.label + ".";
        }
    }
    return out;
}

std::string bomCsv(const std::vector<BomLine>& lines, const std::vector<std::string>& h, char sep, bool comma) {
    std::string o = "\xEF\xBB\xBF";   // UTF-8 avec BOM : accents corrects à l'ouverture dans Excel
    auto row = [&o, sep](const std::vector<std::string>& cells) {
        for (size_t k = 0; k < cells.size(); ++k) {
            if (k) o += sep;
            o += csvField(cells[k], sep);
        }
        o += "\r\n";
    };
    row(h);
    for (const BomLine& l : lines) {
        std::string names;
        for (size_t k = 0; k < l.names.size(); ++k) names += (k ? ", " : "") + l.names[k];
        row({l.label.empty() ? std::to_string(l.item) : l.label, std::string(size_t(std::max(0, l.depth)) * 2, ' ') + l.name,
             std::to_string(l.quantity), l.material,
             l.unitMass >= 0 ? num(l.unitMass, 4, comma) : std::string(), l.unitMass >= 0 ? num(l.unitMass * l.quantity, 4, comma) : std::string(),
             sizeText(l.size, comma), names});
    }
    return o;
}

void bomTable(const std::vector<BomLine>& lines, const std::vector<std::string>& h, double right, double bottom, double th,
              Drawing& frame, std::vector<TableText>& texts, bool headerTop) {
    // Colonnes : repère, quantité, désignation, matériau, masse unitaire (kg). ISO 7573 : au-dessus du cartouche,
    // en-tête en bas, repères de bas en haut.
    std::vector<std::vector<std::string>> rows;
    rows.push_back({h.size() > 0 ? h[0] : "", h.size() > 1 ? h[1] : "", h.size() > 2 ? h[2] : "", h.size() > 3 ? h[3] : "",
                    h.size() > 4 ? h[4] : ""});
    for (const BomLine& l : lines)
        rows.push_back({std::to_string(l.item), std::to_string(l.quantity), l.name, l.material.empty() ? "-" : l.material,
                        l.unitMass >= 0 ? fixedNumber(l.unitMass, 3) : "-"});
    if (headerTop) std::reverse(rows.begin(), rows.end());   // dessinées de bas en haut : en-tête en dernier, en haut
    const double pad = th * 0.6, rowH = th * 2;
    std::vector<double> w(5, 0);
    for (const auto& r : rows)
        for (size_t c = 0; c < 5; ++c) w[c] = std::max(w[c], textWidth(r[c], th) + 2 * pad);
    double total = 0;
    for (double x : w) total += x;
    const double left = right - total, top = bottom + rowH * double(rows.size());
    auto line = [&frame](double x0, double y0, double x1, double y1) {
        Entity2D e;
        e.kind = EntityKind::Line;
        e.layer = "NOMENCLATURE";
        e.a = {x0, y0};
        e.b = {x1, y1};
        frame.entities.push_back(e);
    };
    for (size_t r = 0; r <= rows.size(); ++r) line(left, bottom + rowH * double(r), right, bottom + rowH * double(r));
    double x = left;
    line(x, bottom, x, top);
    for (double cw : w) {
        x += cw;
        line(x, bottom, x, top);
    }
    for (size_t r = 0; r < rows.size(); ++r) {
        const double y = bottom + rowH * double(r) + (rowH - th) / 2;
        double cx = left;
        for (size_t c = 0; c < 5; ++c) {
            if (!rows[r][c].empty()) texts.push_back({cx + pad, y, th, rows[r][c]});
            cx += w[c];
        }
    }
}

} // namespace cao::geom
