#include "Sheet.h"
#include <algorithm>
#include <cmath>
#include "Drafting.h"
#include "NumFormat.h"

namespace cao::geom {

namespace {

const PaperFormat kPapers[] = {{"A4", 210, 297}, {"A4", 297, 210}, {"A3", 420, 297},
                               {"A2", 594, 420}, {"A1", 841, 594}, {"A0", 1189, 841}};

int utf8Length(const std::string& s) {
    int n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++n;
    return n;
}

std::string ellipsize(const std::string& s, int maxChars) {
    if (utf8Length(s) <= maxChars) return s;
    std::string out;
    int n = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if ((c & 0xC0) != 0x80 && ++n > std::max(0, maxChars - 1)) break;
        out += s[i];
    }
    return out + "\xE2\x80\xA6";
}

struct SheetPen {
    const SheetPlacement& s;
    Drawing& d;
    std::vector<DxfText>& t;
    void line(double x0, double y0, double x1, double y1, const char* layer) {
        Entity2D e;
        e.kind = EntityKind::Line;
        e.layer = layer;
        e.a = s.at(x0, y0);
        e.b = s.at(x1, y1);
        d.entities.push_back(e);
    }
    void rect(double x0, double y0, double x1, double y1, const char* layer) {
        line(x0, y0, x1, y0, layer);
        line(x1, y0, x1, y1, layer);
        line(x1, y1, x0, y1, layer);
        line(x0, y1, x0, y0, layer);
    }
    void circle(double cx, double cy, double r, const char* layer) {
        Entity2D e;
        e.kind = EntityKind::Circle;
        e.layer = layer;
        e.center = s.at(cx, cy);
        e.radius = s.toModel(r);
        d.entities.push_back(e);
    }
    void text(double x, double y, double h, const std::string& str, int halign = 0) {
        if (str.empty()) return;
        DxfText x1;
        const Vec2 p = s.at(x, y);
        x1.x = p.x;
        x1.y = p.y;
        x1.height = s.toModel(h);
        x1.text = str;
        x1.layer = kTitleLayer;
        x1.halign = halign;
        t.push_back(x1);
    }
    // Case du cartouche : libellé en petit en haut à gauche, valeur dessous ; valeur réduite (jusqu'à 2,5 mm) puis
    // abrégée si elle dépasse la case.
    void cell(double x, double y, double w, const std::string& label, const std::string& value, double h = 3.5) {
        text(x + 1.2, y + 10 - 1.0 - 1.8, 1.8, label);
        if (value.empty()) return;
        const double room = w - 2.4;
        const int n = std::max(1, utf8Length(value));
        while (h > 2.5 && n * 0.7 * h > room) h -= 0.5;
        // Ligne de base à 1,6 mm (1,2 mm pour le titre de 5 mm) : jambages et hampes restent sous le libellé.
        text(x + 1.2, y + (h > 3.5 ? 1.2 : 1.6), h, ellipsize(value, static_cast<int>(room / (0.7 * h))));
    }
};

} // namespace

int paperCount() { return static_cast<int>(std::size(kPapers)); }
const PaperFormat& paperFormat(int i) { return kPapers[std::clamp(i, 0, paperCount() - 1)]; }

const std::vector<double>& standardScales() {
    static const std::vector<double> s = {10, 5, 2, 1, 0.5, 0.2, 0.1, 0.05, 0.02, 0.01};
    return s;
}

std::string scaleText(double scale) {
    if (scale >= 1) return fixedNumber(std::round(scale), 0) + ":1";
    return "1:" + fixedNumber(std::round(1.0 / scale), 0);
}

Bounds2D drawingBounds(const Drawing& d, const std::vector<DxfText>& texts) {
    Bounds2D b = boundsOf(d);
    auto add = [&b](double x, double y) {
        if (!b.valid) {
            b = {true, x, y, x, y};
            return;
        }
        b.xmin = std::min(b.xmin, x);
        b.ymin = std::min(b.ymin, y);
        b.xmax = std::max(b.xmax, x);
        b.ymax = std::max(b.ymax, y);
    };
    for (const DxfText& t : texts) {
        const double w = utf8Length(t.text) * 0.7 * t.height, h = t.height;
        const double x0 = t.halign == 1 ? -w / 2 : t.halign == 2 ? -w : 0;
        const double a = t.rotation * 3.14159265358979323846 / 180.0, c = std::cos(a), s = std::sin(a);
        for (const auto& [u, v] : {std::pair{x0, 0.0}, {x0 + w, 0.0}, {x0, h}, {x0 + w, h}})
            add(t.x + u * c - v * s, t.y + u * s + v * c);
    }
    return b;
}

bool placeOnSheet(const Bounds2D& b, int paper, double scale, double reservedW, double reservedH, SheetPlacement& out) {
    if (!b.valid || scale <= 0) return false;
    const PaperFormat& f = paperFormat(paper);
    const double w = (b.xmax - b.xmin) * scale, h = (b.ymax - b.ymin) * scale;
    const double rw = std::max(kTitleBlockWidth, reservedW), rh = kTitleBlockHeight + reservedH;
    const double gap = 5;
    const double left = kFrameLeft + gap, right = f.width - kFrameMargin - gap;
    const double bottom = kFrameMargin + gap, top = f.height - kFrameMargin - gap;
    struct Area {
        double x0, y0, x1, y1;
    };
    const Area areas[] = {{left, kFrameMargin + rh + gap, right, top},                  // au-dessus du cartouche
                          {left, bottom, f.width - kFrameMargin - rw - gap, top}};       // à sa gauche
    for (const Area& a : areas) {
        if (w > a.x1 - a.x0 + 1e-9 || h > a.y1 - a.y0 + 1e-9) continue;
        out.paper = paper;
        out.scale = scale;
        const double cx = (a.x0 + a.x1) / 2, cy = (a.y0 + a.y1) / 2;
        out.x0 = (b.xmin + b.xmax) / 2 - cx / scale;
        out.y0 = (b.ymin + b.ymax) / 2 - cy / scale;
        return true;
    }
    return false;
}

Vec2 titleBlockTopRight(const SheetPlacement& s) {
    const PaperFormat& f = paperFormat(s.paper);
    return s.at(f.width - kFrameMargin, kFrameMargin + kTitleBlockHeight);
}

void drawSheet(const SheetPlacement& s, const TitleBlock& tb, Drawing& d, std::vector<DxfText>& texts) {
    SheetPen p{s, d, texts};
    const PaperFormat& f = paperFormat(s.paper);
    const double W = f.width, H = f.height, L = kFrameLeft, M = kFrameMargin;
    // Bord de la feuille coupée (trait fin), cadre (trait fort), repères de centrage du bord jusqu'à 5 mm dans le cadre.
    p.rect(0, 0, W, H, kTitleLayer);
    p.rect(L, M, W - M, H - M, kFrameLayer);
    const double mx = (L + W - M) / 2, my = H / 2;
    p.line(mx, 0, mx, M + 5, kFrameLayer);
    p.line(mx, H, mx, H - M - 5, kFrameLayer);
    p.line(0, my, L + 5, my, kFrameLayer);
    p.line(W, my, W - M - 5, my, kFrameLayer);

    // Cartouche : 180 × 30 mm dans le coin bas droit du cadre, trois rangées de 10 mm.
    const double x = W - M - kTitleBlockWidth, y = M;
    p.rect(x, y, W - M, y + kTitleBlockHeight, kFrameLayer);
    p.line(x, y + 10, W - M, y + 10, kTitleLayer);
    p.line(x, y + 20, W - M, y + 20, kTitleLayer);
    // Rangée du haut : société | dessiné par | date | feuille
    for (double c : {70.0, 110.0, 140.0}) p.line(x + c, y + 20, x + c, y + 30, kTitleLayer);
    p.cell(x, y + 20, 70, tb.lCompany, tb.company);
    p.cell(x + 70, y + 20, 40, tb.lAuthor, tb.author);
    p.cell(x + 110, y + 20, 30, tb.lDate, tb.date);
    p.cell(x + 140, y + 20, 40, tb.lSheet, tb.sheet);
    // Rangée du milieu : matériau | échelle | format | symbole de projection | masse
    for (double c : {70.0, 95.0, 115.0, 140.0}) p.line(x + c, y + 10, x + c, y + 20, kTitleLayer);
    p.cell(x, y + 10, 70, tb.lMaterial, tb.material);
    p.cell(x + 70, y + 10, 25, tb.lScale, scaleText(s.scale));
    p.cell(x + 95, y + 10, 20, tb.lFormat, f.name);
    p.cell(x + 140, y + 10, 40, tb.lMass, tb.mass);
    {
        // Projection européenne (ISO 5456-2, h = 3,5) : tronc de cône vu de côté à gauche, petite base à gauche
        // (côté opposé aux cercles), vu de bout à droite (deux cercles) ; axes en trait mixte fin.
        const double h = 3.5, cy = y + 15, x0 = x + 127.5 - 8.75;
        const double xb = x0 + 2 * h, cx = xb + 2 * h;
        p.line(x0, cy - h / 2, x0, cy + h / 2, kTitleLayer);
        p.line(xb, cy - h, xb, cy + h, kTitleLayer);
        p.line(x0, cy - h / 2, xb, cy - h, kTitleLayer);
        p.line(x0, cy + h / 2, xb, cy + h, kTitleLayer);
        p.circle(cx, cy, h, kTitleLayer);
        p.circle(cx, cy, h / 2, kTitleLayer);
        p.line(x0 - 1, cy, cx + h + 1, cy, kCenterLayer);
        p.line(cx, cy - h - 1, cx, cy + h + 1, kCenterLayer);
    }
    // Rangée du bas : titre (5 mm) | numéro de plan
    p.line(x + 110, y, x + 110, y + 10, kTitleLayer);
    p.cell(x, y, 110, tb.lTitle, tb.title, 5);
    p.cell(x + 110, y, 70, tb.lNumber, tb.drawingNumber);
}

} // namespace cao::geom
