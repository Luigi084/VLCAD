#include "Bom.h"
#include "ShapeProps.h"
#include "Document.h"
#include "Materials.h"
#include "NumFormat.h"

#include <algorithm>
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
    for (const BomLine& l : lines) {
        t.pieces += l.quantity;
        if (l.unitMass >= 0) t.mass += l.unitMass * l.quantity;
        else ++t.unknownMass;
    }
    return t;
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
        row({std::to_string(l.item), l.name, std::to_string(l.quantity), l.material,
             l.unitMass >= 0 ? num(l.unitMass, 4, comma) : std::string(), l.unitMass >= 0 ? num(l.unitMass * l.quantity, 4, comma) : std::string(),
             sizeText(l.size, comma), names});
    }
    return o;
}

void bomTable(const std::vector<BomLine>& lines, const std::vector<std::string>& h, double right, double bottom, double th,
              Drawing& frame, std::vector<TableText>& texts) {
    // Colonnes : repère, quantité, désignation, matériau, masse unitaire (kg). ISO 7573 : au-dessus du cartouche,
    // en-tête en bas, repères de bas en haut.
    std::vector<std::vector<std::string>> rows;
    rows.push_back({h.size() > 0 ? h[0] : "", h.size() > 1 ? h[1] : "", h.size() > 2 ? h[2] : "", h.size() > 3 ? h[3] : "",
                    h.size() > 4 ? h[4] : ""});
    for (const BomLine& l : lines)
        rows.push_back({std::to_string(l.item), std::to_string(l.quantity), l.name, l.material.empty() ? "-" : l.material,
                        l.unitMass >= 0 ? fixedNumber(l.unitMass, 3) : "-"});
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
