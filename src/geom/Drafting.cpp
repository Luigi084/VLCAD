#include "Drafting.h"
#include "Feature.h"
#include "Hole.h"
#include "HoleWizard.h"
#include "NumFormat.h"
#include "geom/Text.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>

#include <BRepAdaptor_Surface.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gp_Lin.hxx>

namespace cao::geom {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kSqrtHalf = 0.70710678118654752;

std::string dia(double d, bool comma) { return "\xC3\x98" + dimText(d, comma); }   // « Ø6.6 »

// Même axe (droites confondues) à tol près.
bool sameAxis(const gp_Pnt& p1, const gp_Dir& d1, const gp_Pnt& p2, const gp_Dir& d2, double tol = 1e-4) {
    return d1.IsParallel(d2, 1e-6) && gp_Lin(p1, d1).Distance(p2) < tol;
}

// Libellé d'un perçage de l'assistant (bêta 0.2).
std::string holeLabel(const HoleSpec& h, bool comma) {
    std::string t;
    switch (h.type) {
    case HoleType::Tapped: {
        const MetricSize* m = metricSize(h.size);
        t = m ? threadDesignation(m->d, h.threadPitch, comma) : dia(h.diameter, comma);
        if (!h.through) t = trf("%1, prof. %2", {t, dimText(h.threadDepth, comma)});
        return t;
    }
    case HoleType::Counterbore:
        t = trf("%1, lamage %2 \xC3\x97 %3", {dia(h.diameter, comma), dia(h.cboreDiameter, comma), dimText(h.cboreDepth, comma)});
        break;
    case HoleType::Countersink:
        t = trf("%1, fraisure %2 \xC3\x97 %3\xC2\xB0", {dia(h.diameter, comma), dia(h.cskDiameter, comma), dimText(h.cskAngle, comma)});
        break;
    default:
        t = dia(h.diameter, comma);
    }
    if (!h.through) t = trf("%1, prof. %2", {t, dimText(h.depth, comma)});
    return t;
}

struct Labelled {
    gp_Pnt start;
    gp_Dir dir;
    double drill = 0;     // Ø de la paroi attendu (0 : inconnu)
    std::string label;
    bool thread = false;  // libellé de filetage (prioritaire sur un perçage du même axe)
};

// ---- Dessin des annotations -------------------------------------------------------------------------------------

struct Ann {
    Drawing& d;
    std::vector<DxfText>& t;
    const DraftOptions& o;
    double u = 1;   // mm du modèle par mm du papier (échelle 1:2 -> 2) : flèches, jours, écarts et textes à taille papier
};

void line(Ann& a, Vec2 p, Vec2 q, const char* layer = kDimLayer) {
    Entity2D e;
    e.kind = EntityKind::Line;
    e.layer = layer;
    e.a = p;
    e.b = q;
    a.d.entities.push_back(e);
}

// Flèche fermée (ISO 129 : 15°), pointe en tip, dirigée selon u (unitaire).
void arrow(Ann& a, Vec2 tip, Vec2 u) {
    const double len = 2.5 * a.u, half = len * std::tan(15.0 * kPi / 180.0);
    const Vec2 base{tip.x - u.x * len, tip.y - u.y * len};
    Entity2D e;
    e.kind = EntityKind::Polyline;
    e.layer = kDimLayer;
    e.closed = true;
    e.points = {tip, {base.x - u.y * half, base.y + u.x * half}, {base.x + u.y * half, base.y - u.x * half}};
    e.bulges.assign(3, 0.0);
    a.d.entities.push_back(e);
}

void text(Ann& a, double x, double y, const std::string& s, double rot = 0, int halign = 0) {
    DxfText t;
    t.x = x;
    t.y = y;
    t.height = a.o.textHeight * a.u;
    t.text = s;
    t.layer = kDimLayer;
    t.rotation = rot;
    t.halign = halign;
    a.t.push_back(t);
}

// Largeur approchée d'un texte (caractères UTF-8 × 0,7 h).
double textWidth(const std::string& s, double h) {
    int n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++n;
    return n * 0.7 * h;
}

// Cote horizontale de x1 à x2, lignes d'attache depuis (x1, y1) et (x2, y2), ligne de cote en yLine.
void hDim(Ann& a, double x1, double y1, double x2, double y2, double yLine) {
    if (std::abs(x2 - x1) < 1e-3) return;
    if (x2 < x1) { std::swap(x1, x2); std::swap(y1, y2); }
    const double s1 = yLine > y1 ? 1 : -1, s2 = yLine > y2 ? 1 : -1;
    const double u = a.u;
    line(a, {x1, y1 + s1 * 1.0 * u}, {x1, yLine + s1 * 2.0 * u});   // jour de 1 mm, dépassement de 2 mm (ISO 129)
    line(a, {x2, y2 + s2 * 1.0 * u}, {x2, yLine + s2 * 2.0 * u});
    const std::string v = dimText(x2 - x1, a.o.decimalComma);
    if (x2 - x1 >= 8 * u) {   // flèches intérieures
        line(a, {x1, yLine}, {x2, yLine});
        arrow(a, {x1, yLine}, {-1, 0});
        arrow(a, {x2, yLine}, {1, 0});
    } else {              // cote courte : flèches extérieures
        line(a, {x1 - 6 * u, yLine}, {x2 + 6 * u, yLine});
        arrow(a, {x1, yLine}, {1, 0});
        arrow(a, {x2, yLine}, {-1, 0});
    }
    text(a, (x1 + x2) / 2.0, yLine + 1.0 * u, v, 0, 1);
}

// Cote verticale de y1 à y2, lignes d'attache depuis (x1, y1) et (x2, y2), ligne de cote en xLine ; texte tourné de
// 90°, lu depuis la droite, à gauche de la ligne.
void vDim(Ann& a, double x1, double y1, double x2, double y2, double xLine) {
    if (std::abs(y2 - y1) < 1e-3) return;
    if (y2 < y1) { std::swap(x1, x2); std::swap(y1, y2); }
    const double s1 = xLine > x1 ? 1 : -1, s2 = xLine > x2 ? 1 : -1;
    const double u = a.u;
    line(a, {x1 + s1 * 1.0 * u, y1}, {xLine + s1 * 2.0 * u, y1});
    line(a, {x2 + s2 * 1.0 * u, y2}, {xLine + s2 * 2.0 * u, y2});
    const std::string v = dimText(y2 - y1, a.o.decimalComma);
    if (y2 - y1 >= 8 * u) {
        line(a, {xLine, y1}, {xLine, y2});
        arrow(a, {xLine, y1}, {0, -1});
        arrow(a, {xLine, y2}, {0, 1});
    } else {
        line(a, {xLine, y1 - 6 * u}, {xLine, y2 + 6 * u});
        arrow(a, {xLine, y1}, {0, 1});
        arrow(a, {xLine, y2}, {0, -1});
    }
    text(a, xLine - 1.0 * u, (y1 + y2) / 2.0, v, 90, 1);
}

// Repère à ligne de rappel : flèche sur le contour en p0, coude à 45° vers le haut à droite, épaulement et texte.
void callout(Ann& a, Vec2 p0, Vec2 out, const std::string& s) {
    const double u = a.u;
    const Vec2 p1{p0.x + out.x * 7 * u, p0.y + out.y * 7 * u};
    const double w = textWidth(s, a.o.textHeight * u);
    const double sign = out.x >= 0 ? 1 : -1;
    const Vec2 p2{p1.x + sign * (w + 2 * u), p1.y};
    line(a, p0, p1);
    line(a, p1, p2);
    arrow(a, p0, {-out.x, -out.y});
    text(a, sign > 0 ? p1.x + 1 * u : p2.x + 1 * u, p1.y + 0.8 * u, s);
}

Entity2D arc(Vec2 c, double r, double a0, double a1, const char* layer) {
    Entity2D e;
    e.kind = EntityKind::Arc;
    e.layer = layer;
    e.center = c;
    e.radius = r;
    e.startDeg = a0;
    e.endDeg = a1;
    return e;
}

} // namespace

namespace {

// Texte de cote centré en « base » (pied du texte), le long de d (normale n), suivi des écarts superposés.
void labelAt(Ann& a, Vec2 base, Vec2 d, const std::string& label, const DimTolText& tol) {
    const double h = a.o.textHeight * a.u, hs = 0.65 * h, gap = 0.6 * a.u;
    const double rot = std::atan2(d.y, d.x) * 180 / kPi;
    const Vec2 n{-d.y, d.x};
    const bool stacked = !tol.upper.empty() || !tol.lower.empty();
    const double w = label.empty() ? 0 : textWidth(label, h);
    const double wt = stacked ? std::max(textWidth(tol.upper, hs), textWidth(tol.lower, hs)) : 0;
    const double total = w + (stacked && w > 0 ? gap : 0) + wt;
    const double s0 = -total / 2;   // début du bloc, relatif à base
    auto P = [&](double s, double t) { return Vec2{base.x + d.x * s + n.x * t, base.y + d.y * s + n.y * t}; };
    if (!label.empty()) {
        const Vec2 c = P(s0 + w / 2, 0);
        text(a, c.x, c.y, label, rot, 1);
    }
    if (stacked) {
        const double st = s0 + w + (w > 0 ? gap : 0);
        DxfText t;
        t.height = hs;
        t.layer = kDimLayer;
        t.rotation = rot;
        t.halign = 0;
        if (!tol.upper.empty()) {
            const Vec2 q = P(st, label.empty() ? 0.1 * h : 0.5 * h);
            t.x = q.x;
            t.y = q.y;
            t.text = tol.upper;
            a.t.push_back(t);
        }
        if (!tol.lower.empty()) {
            const Vec2 q = P(st, label.empty() ? -0.8 * h : -0.2 * h);
            t.x = q.x;
            t.y = q.y;
            t.text = tol.lower;
            a.t.push_back(t);
        }
    }
}

} // namespace

double angleBetween(Vec2 apex, Vec2 p1, Vec2 p2) {
    const double a1 = std::atan2(p1.y - apex.y, p1.x - apex.x), a2 = std::atan2(p2.y - apex.y, p2.x - apex.x);
    double d = std::abs(a2 - a1) * 180 / kPi;
    if (d > 180) d = 360 - d;
    return d;
}

double angleSectorAt(Vec2 apex, Vec2 p1, Vec2 p2, Vec2 at, int* s1, int* s2) {
    const double a1 = std::atan2(p1.y - apex.y, p1.x - apex.x), a2 = std::atan2(p2.y - apex.y, p2.x - apex.x);
    const double t = std::atan2(at.y - apex.y, at.x - apex.x);
    auto norm = [](double x) { while (x < 0) x += 2 * kPi; while (x >= 2 * kPi) x -= 2 * kPi; return x; };
    double best = -1;
    int b1 = 1, b2 = 1;
    for (int i : {1, -1})
        for (int j : {1, -1}) {
            const double r1 = a1 + (i < 0 ? kPi : 0), r2 = a2 + (j < 0 ? kPi : 0);
            double sweep = norm(r2 - r1), from = r1;
            if (sweep > kPi) { sweep = 2 * kPi - sweep; from = r2; }   // plus petit secteur entre ces deux demi-droites
            if (sweep < 1e-9) continue;
            if (norm(t - from) <= sweep + 1e-9 && (best < 0 || i + j > b1 + b2)) {
                best = sweep;
                b1 = i;
                b2 = j;
            }
        }
    if (best < 0) {   // côtés confondus : rien à coter
        if (s1) *s1 = 1;
        if (s2) *s2 = 1;
        return angleBetween(apex, p1, p2);
    }
    if (s1) *s1 = b1;
    if (s2) *s2 = b2;
    return best * 180 / kPi;
}

void drawAngleDim(Drawing& lines, std::vector<DxfText>& texts, double u, double textHeight, Vec2 apex, Vec2 p1, Vec2 p2,
                  Vec2 at, const std::string& label, const DimTolText& tol) {
    int sg1 = 1, sg2 = 1;
    angleSectorAt(apex, p1, p2, at, &sg1, &sg2);
    // Côté prolongé au-delà du sommet : point miroir, et pas de géométrie à franchir (ligne d'attache depuis le sommet).
    const bool ext1 = sg1 < 0, ext2 = sg2 < 0;
    if (ext1) p1 = {2 * apex.x - p1.x, 2 * apex.y - p1.y};
    if (ext2) p2 = {2 * apex.x - p2.x, 2 * apex.y - p2.y};
    DraftOptions o;
    o.textHeight = textHeight;
    Ann a{lines, texts, o, u};
    const double r = std::hypot(at.x - apex.x, at.y - apex.y);
    const double l1 = std::hypot(p1.x - apex.x, p1.y - apex.y), l2 = std::hypot(p2.x - apex.x, p2.y - apex.y);
    if (r < 1e-9 || l1 < 1e-9 || l2 < 1e-9) return;
    double a1 = std::atan2(p1.y - apex.y, p1.x - apex.x), a2 = std::atan2(p2.y - apex.y, p2.x - apex.x);
    double sweep = a2 - a1;
    while (sweep < 0) sweep += 2 * kPi;
    bool e1x = ext1, e2x = ext2;
    if (sweep > kPi) {   // plus petit secteur, parcouru dans le sens trigonométrique
        std::swap(a1, a2);
        std::swap(p1, p2);
        std::swap(e1x, e2x);
        sweep = 2 * kPi - sweep;
    }
    if (sweep < 1e-9) return;
    Entity2D arc;
    arc.kind = EntityKind::Arc;
    arc.layer = kDimLayer;
    arc.center = apex;
    arc.radius = r;
    arc.startDeg = a1 * 180 / kPi;
    arc.endDeg = (a1 + sweep) * 180 / kPi;
    lines.entities.push_back(arc);
    const double e1 = a1, e2 = a1 + sweep;
    const Vec2 q1{apex.x + r * std::cos(e1), apex.y + r * std::sin(e1)}, q2{apex.x + r * std::cos(e2), apex.y + r * std::sin(e2)};
    arrow(a, q1, {std::sin(e1), -std::cos(e1)});
    arrow(a, q2, {-std::sin(e2), std::cos(e2)});
    // Lignes d'attache : prolongement des côtés jusqu'à l'arc (+ 2 mm), au-delà de leur extrémité (jour de 1 mm).
    for (int k = 0; k < 2; ++k) {
        const double e = k == 0 ? e1 : e2;
        const Vec2 dir{std::cos(e), std::sin(e)};
        const Vec2 side = k == 0 ? p1 : p2;
        const double ls = (k == 0 ? e1x : e2x) ? 0.0 : std::hypot(side.x - apex.x, side.y - apex.y);
        if (r > ls + 1 * u) line(a, {apex.x + dir.x * (ls + 1 * u), apex.y + dir.y * (ls + 1 * u)}, {apex.x + dir.x * (r + 2 * u), apex.y + dir.y * (r + 2 * u)});
    }
    const double em = a1 + sweep / 2, rt = r + 1.5 * u;
    const double h = textHeight * u;
    Vec2 base{apex.x + rt * std::cos(em), apex.y + rt * std::sin(em)};
    if (std::sin(em) < -0.3) base.y -= h;   // sous l'arc : texte en dessous
    if (std::cos(em) > 0.5) base.x += textWidth(label, h) / 2;
    else if (std::cos(em) < -0.5) base.x -= textWidth(label, h) / 2;
    labelAt(a, base, {1, 0}, label, tol);
}

void drawLeaderText(Drawing& lines, std::vector<DxfText>& texts, double u, double textHeight, Vec2 target, Vec2 at,
                    const std::string& label, bool dot) {
    DraftOptions o;
    o.textHeight = textHeight;
    Ann a{lines, texts, o, u};
    const double dx = target.x - at.x, dy = target.y - at.y, l = std::hypot(dx, dy);
    if (l > 1e-9) {
        line(a, at, target);
        if (dot) {   // point : repère sur une surface (ISO 128-22)
            Entity2D e;
            e.kind = EntityKind::Polyline;
            e.layer = kDimLayer;
            e.closed = true;
            for (int k = 0; k < 8; ++k)
                e.points.push_back({target.x + 0.6 * u * std::cos(k * kPi / 4), target.y + 0.6 * u * std::sin(k * kPi / 4)});
            e.bulges.assign(8, 0.0);
            lines.entities.push_back(e);
        } else {
            arrow(a, target, {dx / l, dy / l});
        }
    }
    if (label.empty()) return;
    const double h = textHeight * u, w = textWidth(label, h);
    const double sign = target.x <= at.x ? 1 : -1;   // épaulement à l'opposé de la cible
    const Vec2 end{at.x + sign * (w + 2 * u), at.y};
    line(a, at, end);
    text(a, sign > 0 ? at.x + 1 * u : end.x + 1 * u, at.y + 0.8 * u, label);
}

void drawLinearDim(Drawing& lines, std::vector<DxfText>& texts, double u, double textHeight, Vec2 p1, Vec2 p2, Vec2 d,
                   Vec2 at, const std::string& label, const DimTolText& tol) {
    DraftOptions o;
    o.textHeight = textHeight;
    Ann a{lines, texts, o, u};
    const double dl = std::hypot(d.x, d.y);
    if (dl < 1e-12) return;
    d = {d.x / dl, d.y / dl};
    // Texte lisible : direction de mesure vers la droite (ou vers le haut pour une ligne verticale).
    if (d.x < -1e-9 || (std::abs(d.x) <= 1e-9 && d.y < 0)) d = {-d.x, -d.y};
    const Vec2 n{-d.y, d.x};
    auto dot = [](Vec2 p, Vec2 q) { return p.x * q.x + p.y * q.y; };
    double s1 = dot(p1, d), s2 = dot(p2, d);
    if (s2 < s1) { std::swap(s1, s2); std::swap(p1, p2); }
    if (s2 - s1 < 1e-6) return;
    const double t = dot(at, n);
    auto P = [&](double s, double tt) { return Vec2{d.x * s + n.x * tt, d.y * s + n.y * tt}; };
    for (Vec2 p : {p1, p2}) {   // lignes d'attache : jour de 1 mm, dépassement de 2 mm
        const double tp = dot(p, n), sp = dot(p, d);
        if (std::abs(t - tp) < 1e-9) continue;
        const double sg = t > tp ? 1 : -1;
        line(a, P(sp, tp + sg * 1.0 * u), P(sp, t + sg * 2.0 * u));
    }
    const Vec2 q1 = P(s1, t), q2 = P(s2, t);
    if (s2 - s1 >= 8 * u) {
        line(a, q1, q2);
        arrow(a, q1, {-d.x, -d.y});
        arrow(a, q2, d);
    } else {
        line(a, P(s1 - 6 * u, t), P(s2 + 6 * u, t));
        arrow(a, q1, d);
        arrow(a, q2, {-d.x, -d.y});
    }
    labelAt(a, P((s1 + s2) / 2, t + 1.0 * u), d, label, tol);
}

void drawCircleDim(Drawing& lines, std::vector<DxfText>& texts, double u, double textHeight, Vec2 c, double r, Vec2 at,
                   const std::string& label, bool diameter, const DimTolText& tol) {
    DraftOptions o;
    o.textHeight = textHeight;
    Ann a{lines, texts, o, u};
    double dx = at.x - c.x, dy = at.y - c.y, l = std::hypot(dx, dy);
    if (l < 1e-9) { dx = kSqrtHalf; dy = kSqrtHalf; l = 1; }
    const Vec2 v{dx / l, dy / l};
    const Vec2 near{c.x + v.x * r, c.y + v.y * r}, far{c.x - v.x * r, c.y - v.y * r};
    const Vec2 end = l > r ? at : near;   // texte hors du cercle : ligne prolongée jusqu'à lui
    line(a, diameter ? far : c, end);
    arrow(a, near, v);
    if (diameter) arrow(a, far, {-v.x, -v.y});
    const double h = textHeight * u, hs = 0.65 * h;
    const double wt = tol.upper.empty() && tol.lower.empty() ? 0 : std::max(textWidth(tol.upper, hs), textWidth(tol.lower, hs)) + 0.6 * u;
    const double w = textWidth(label, h) + wt;
    const double sign = v.x >= 0 ? 1 : -1;
    const Vec2 shoulder{end.x + sign * (w + 2 * u), end.y};
    line(a, end, shoulder);
    const double x0 = sign > 0 ? end.x + 1 * u : shoulder.x + 1 * u;
    labelAt(a, {x0 + w / 2, end.y + 0.8 * u}, {1, 0}, label, tol);
}

std::string dimText(double v, bool decimalComma) {
    std::string s = fixedNumber(std::round(v * 100.0) / 100.0 + 0.0, 2);   // indépendant de la langue du système
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    if (s == "-0") s = "0";
    if (decimalComma) std::replace(s.begin(), s.end(), '.', ',');
    return s;
}

DraftPart draftInfo(const TopoDS_Shape& shape, const std::vector<Feature>& history, bool comma) {
    DraftPart out;
    // 1. Libellés de l'historique : perçages (un par cercle de l'esquisse) et taraudages.
    std::vector<Labelled> labelled;
    struct TapHole {   // perçage taraudé : filet à représenter (longueur finale connue après la géométrie)
        size_t labelIndex;
        ThreadSpec spec;
        bool through;
    };
    std::vector<TapHole> taps;
    // Déplacements qui suivent chaque fonction : ses axes sont reportés là où la pièce a été déplacée.
    std::vector<gp_Trsf> after(history.size() + 1);
    for (size_t i = history.size(); i-- > 0;) {
        after[i] = after[i + 1];
        if (i + 1 < history.size() && history[i + 1].kind == FeatureKind::Move) after[i] = after[i + 1] * moveTransform(history[i + 1]);
    }
    for (size_t fi = 0; fi < history.size(); ++fi) {
        const Feature& f = history[fi];
        const gp_Trsf& T = after[fi];
        if (f.kind == FeatureKind::Hole) {
            const gp_Dir n(f.frame.nx, f.frame.ny, f.frame.nz), x(f.frame.xx, f.frame.xy, f.frame.xz);
            const gp_Dir y = n.Crossed(x);
            for (const Entity2D& e : f.sketch.entities) {
                if (e.kind != EntityKind::Circle) continue;
                Labelled l;
                l.start = gp_Pnt(f.frame.ox, f.frame.oy, f.frame.oz).Translated(gp_Vec(x) * e.center.x + gp_Vec(y) * e.center.y).Transformed(T);
                l.dir = (f.reverse ? n : n.Reversed()).Transformed(T);
                l.drill = f.hole.diameter;
                l.label = holeLabel(f.hole, comma);
                l.thread = f.hole.type == HoleType::Tapped;
                labelled.push_back(l);
                const MetricSize* m = metricSize(f.hole.size);
                if (f.hole.type == HoleType::Tapped && m) {
                    ThreadSpec s;
                    s.diameter = m->d;
                    s.pitch = f.hole.threadPitch;
                    s.length = f.hole.threadDepth;
                    s.internal = true;
                    taps.push_back({labelled.size() - 1, s, f.hole.through});
                }
            }
        } else if (f.kind == FeatureKind::Thread) {
            const gp_Pnt s = gp_Pnt(f.axisX, f.axisY, f.axisZ).Transformed(T);
            const gp_Dir d = gp_Dir(f.dir1x, f.dir1y, f.dir1z).Transformed(T);
            const bool whole = f.end == ExtrudeEnd::ThroughAll;
            DraftThread t;
            t.start = s;
            t.dir = d;
            t.spec = f.thread;
            t.length = whole && f.distance > 0 ? f.distance : f.thread.length;
            if (!f.thread.internal) t.label = threadDesignation(f.thread.diameter, f.thread.pitch, comma);
            out.threads.push_back(t);
            if (f.thread.internal) {
                Labelled l;
                l.start = s;
                l.dir = d;
                l.drill = 2.0 * f.radius;
                l.label = threadDesignation(f.thread.diameter, f.thread.pitch, comma);
                if (!whole) l.label = trf("%1, prof. %2", {l.label, dimText(f.thread.length, comma)});
                l.thread = true;
                labelled.push_back(l);
            }
        }
    }

    // 2. Trous de la géométrie : faces cylindriques concaves, regroupées par trou (analyseHole).
    std::vector<DraftHole> found;
    std::set<const void*> seen;
    for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face& face = TopoDS::Face(ex.Current());
        if (seen.count(face.TShape().get())) continue;
        try {
            if (BRepAdaptor_Surface(face, false).GetType() != GeomAbs_Cylinder) continue;
        } catch (...) {
            continue;
        }
        HoleInfo h;
        if (!analyseHole(shape, face, h).ok) continue;
        for (const TopoDS_Face& g : h.faces) seen.insert(g.TShape().get());
        DraftHole d;
        d.diameter = h.diameter;
        d.depth = h.depth;
        d.through = h.through();
        const gp_Pnt a = h.axis.Location();
        if (h.openStart || !h.openEnd) {
            d.start = a;
            d.dir = h.axis.Direction();
        } else {
            d.start = a.Translated(gp_Vec(h.axis.Direction()) * h.depth);
            d.dir = h.axis.Direction().Reversed();
        }
        found.push_back(d);
    }
    // Un seul repère par axe : le plus petit Ø (le libellé d'un lamage ou d'une fraisure décrit le reste) ; son trait
    // d'axe couvre tous les cylindres de cet axe.
    std::vector<DraftHole> holes;
    for (const DraftHole& d : found) {
        bool smaller = false;
        double lo = 0, hi = d.depth;   // le long de d.dir, depuis d.start
        for (const DraftHole& e : found) {
            if (&e == &d || !sameAxis(d.start, d.dir, e.start, e.dir)) continue;
            if (e.diameter < d.diameter - 1e-6) smaller = true;
            const double a = gp_Vec(d.start, e.start).Dot(gp_Vec(d.dir));
            const double b = a + e.depth * gp_Vec(e.dir).Dot(gp_Vec(d.dir));
            lo = std::min({lo, a, b});
            hi = std::max({hi, a, b});
        }
        if (smaller) continue;
        DraftHole k = d;
        k.axisFrom = d.start.Translated(gp_Vec(d.dir) * lo);
        k.axisLength = hi - lo;
        holes.push_back(k);
    }
    // 3. Libellés : même axe que l'historique (filetage prioritaire), sinon même Ø et même profondeur (copies).
    std::vector<int> labelOf(holes.size(), -1);
    for (size_t i = 0; i < holes.size(); ++i) {
        for (size_t k = 0; k < labelled.size(); ++k) {
            const Labelled& l = labelled[k];
            if (!sameAxis(holes[i].start, holes[i].dir, l.start, l.dir)) continue;
            if (l.drill > 0 && std::abs(l.drill - holes[i].diameter) > 1e-3) continue;
            if (labelOf[i] < 0 || (l.thread && !labelled[static_cast<size_t>(labelOf[i])].thread)) labelOf[i] = static_cast<int>(k);
        }
    }
    for (size_t i = 0; i < holes.size(); ++i) {
        if (labelOf[i] >= 0) {
            holes[i].label = labelled[static_cast<size_t>(labelOf[i])].label;
            continue;
        }
        for (size_t j = 0; j < holes.size() && holes[i].label.empty(); ++j)
            if (labelOf[j] >= 0 && std::abs(holes[j].diameter - holes[i].diameter) < 1e-3 &&
                holes[j].through == holes[i].through && (holes[i].through || std::abs(holes[j].depth - holes[i].depth) < 1e-3))
                holes[i].label = labelled[static_cast<size_t>(labelOf[j])].label;
        if (holes[i].label.empty()) {
            holes[i].label = dia(holes[i].diameter, comma);
            if (!holes[i].through) holes[i].label = trf("%1, prof. %2", {holes[i].label, dimText(holes[i].depth, comma)});
        }
    }
    // 4. Filets des perçages taraudés : sur chaque trou de même libellé (le perçage et ses copies).
    for (const TapHole& tp : taps) {
        const std::string& lab = labelled[tp.labelIndex].label;
        for (size_t i = 0; i < holes.size(); ++i) {
            if (holes[i].label != lab) continue;
            bool done = false;   // un filet par trou
            for (const DraftThread& t : out.threads)
                if (t.spec.internal && sameAxis(t.start, t.dir, holes[i].start, holes[i].dir)) done = true;
            if (done) continue;
            DraftThread t;
            t.start = holes[i].start;
            t.dir = holes[i].dir;
            t.spec = tp.spec;
            t.length = tp.through ? holes[i].depth : std::min(tp.spec.length, holes[i].depth);
            out.threads.push_back(t);
        }
    }
    out.holes = std::move(holes);
    return out;
}

bool drawingShape(const std::vector<Feature>& history, TopoDS_Shape& out) {
    std::vector<Feature> h = history;
    bool changed = false;
    for (size_t i = h.size(); i-- > 0;) {
        if (h[i].kind == FeatureKind::Thread) {
            dropSourceId(h, h[i].id);
            h.erase(h.begin() + static_cast<long>(i));
            changed = true;
        } else if (h[i].kind == FeatureKind::Hole && h[i].hole.threadModeled) {
            h[i].hole.threadModeled = false;
            changed = true;
        }
    }
    if (!changed) return false;
    TopoDS_Shape s;
    if (!rebuildPart(h, s).ok || s.IsNull()) return false;
    out = s;
    return true;
}

void annotateDrawing(const std::vector<ViewPlacement>& views, ProjLayout layout, const std::vector<DraftPart>& parts,
                     const DraftOptions& opt, Drawing& lines, std::vector<DxfText>& texts) {
    Ann a{lines, texts, opt, opt.paperScale > 0 ? opt.paperScale : 1.0};
    struct Axes {
        gp_Dir n, x, y;
    };
    auto axesOf = [](ProjView v) {
        const Frame3 f = viewFrame(v);
        const gp_Dir n(f.nx, f.ny, f.nz), x(f.xx, f.xy, f.xz);
        return Axes{n, x, n.Crossed(x)};
    };
    auto map = [](const ViewPlacement& p, const Axes& ax, const gp_Pnt& q) {
        return Vec2{gp_Vec(q.XYZ()).Dot(gp_Vec(ax.x)) + p.dx, gp_Vec(q.XYZ()).Dot(gp_Vec(ax.y)) + p.dy};
    };
    auto inView = [&](const ViewPlacement& p, int part) { return p.part < 0 || p.part == part; };
    const bool multi = layout == ProjLayout::ThreeViews || layout == ProjLayout::SixViews;

    // Trous : vue de repérage (première vue où le trou est un cercle, de préférence entrée côté observateur).
    std::vector<std::vector<std::pair<int, int>>> holesOfView(views.size());   // (pièce, trou)
    for (int pi = 0; pi < static_cast<int>(parts.size()); ++pi) {
        for (int hi = 0; hi < static_cast<int>(parts[static_cast<size_t>(pi)].holes.size()); ++hi) {
            const DraftHole& h = parts[static_cast<size_t>(pi)].holes[static_cast<size_t>(hi)];
            int best = -1;
            for (int pass = 0; pass < 2 && best < 0; ++pass) {
                for (size_t v = 0; v < views.size() && best < 0; ++v) {
                    if (!inView(views[v], pi)) continue;
                    const double c = gp_Vec(h.dir).Dot(gp_Vec(axesOf(views[v].view).n));
                    if (std::abs(c) < 1 - 1e-9) continue;
                    if (pass == 0 && c > 0) continue;   // entrée du côté opposé à l'observateur
                    best = static_cast<int>(v);
                }
            }
            if (best >= 0) holesOfView[static_cast<size_t>(best)].push_back({pi, hi});
        }
    }

    // Repère d'un filetage extérieur : une seule fois, dans la première vue où il est vu de côté.
    std::vector<std::vector<char>> threadCalled(parts.size());
    for (size_t k = 0; k < parts.size(); ++k) threadCalled[k].assign(parts[k].threads.size(), 0);

    // Côtés libres d'une vue (aucune autre vue au-delà, en face) : 0 dessous, 1 dessus, 2 gauche, 3 droite.
    auto sideFree = [&](size_t i, int side) {
        const ViewPlacement& p = views[i];
        for (size_t j = 0; j < views.size(); ++j) {
            if (j == i) continue;
            const ViewPlacement& q = views[j];
            const bool xOverlap = q.xmin < p.xmax - 1e-6 && q.xmax > p.xmin + 1e-6;
            const bool yOverlap = q.ymin < p.ymax - 1e-6 && q.ymax > p.ymin + 1e-6;
            if (side == 0 && xOverlap && q.ymax <= p.ymin + 1e-6) return false;
            if (side == 1 && xOverlap && q.ymin >= p.ymax - 1e-6) return false;
            if (side == 2 && yOverlap && q.xmax <= p.xmin + 1e-6) return false;
            if (side == 3 && yOverlap && q.xmin >= p.xmax - 1e-6) return false;
        }
        return true;
    };
    std::vector<std::array<int, 4>> rows(views.size(), {0, 0, 0, 0});   // rangées de cotes déjà posées par côté
    // Cote horizontale (largeur ou position) sous la vue ou au-dessus ; verticale à gauche ou à droite.
    auto hDimSide = [&](size_t i, int side, double x1, double y1, double x2, double y2) {
        const ViewPlacement& p = views[i];
        const int k = rows[i][static_cast<size_t>(side)]++;
        hDim(a, x1, side == 0 ? std::min(y1, p.ymin) : y1, x2, side == 0 ? y2 : y2,
             side == 0 ? p.ymin - (10 + 7 * k) * a.u : p.ymax + (10 + 7 * k) * a.u);
    };
    auto vDimSide = [&](size_t i, int side, double x1, double y1, double x2, double y2) {
        const ViewPlacement& p = views[i];
        const int k = rows[i][static_cast<size_t>(side)]++;
        vDim(a, x1, y1, x2, y2, side == 2 ? p.xmin - (10 + 7 * k) * a.u : p.xmax + (10 + 7 * k) * a.u);
    };
    // Cotes d'encombrement.
    if (opt.overall && !views.empty()) {
        if (!multi) {
            for (size_t i = 0; i < views.size(); ++i) {   // largeur dessous (sinon dessus), hauteur à gauche (sinon à droite)
                const ViewPlacement& p = views[i];
                const int hs = sideFree(i, 0) ? 0 : 1, vs = sideFree(i, 2) ? 2 : 3;
                const double y = hs == 0 ? p.ymin : p.ymax, x = vs == 2 ? p.xmin : p.xmax;
                hDimSide(i, hs, p.xmin, y, p.xmax, y);
                vDimSide(i, vs, x, p.ymin, x, p.ymax);
            }
        } else {
            auto find = [&](std::initializer_list<ProjView> set, int side, bool maxCoord) {
                int best = -1;
                for (size_t i = 0; i < views.size(); ++i) {
                    if (std::find(set.begin(), set.end(), views[i].view) == set.end() || !sideFree(i, side)) continue;
                    const double c = side <= 1 ? views[i].ymax : views[i].xmax;
                    if (best < 0 || (maxCoord ? c > (side <= 1 ? views[size_t(best)].ymax : views[size_t(best)].xmax)
                                              : c < (side <= 1 ? views[size_t(best)].ymax : views[size_t(best)].xmax)))
                        best = static_cast<int>(i);
                }
                return best;
            };
            // Largeur : au-dessus de la plus haute vue de la colonne de la face (sinon dessous).
            int w = find({ProjView::Front, ProjView::Top, ProjView::Bottom}, 1, true);
            int ws = 1;
            if (w < 0) { w = find({ProjView::Front, ProjView::Top, ProjView::Bottom}, 0, false); ws = 0; }
            if (w >= 0) {
                const ViewPlacement& p = views[size_t(w)];
                const double y = ws == 1 ? p.ymax : p.ymin;
                hDimSide(size_t(w), ws, p.xmin, y, p.xmax, y);
            }
            // Hauteur : à droite de la vue la plus à droite de la rangée de la face (sinon à gauche).
            int h = find({ProjView::Front, ProjView::Left, ProjView::Right, ProjView::Back}, 3, true);
            int hs = 3;
            if (h < 0) { h = find({ProjView::Front, ProjView::Left, ProjView::Right, ProjView::Back}, 2, false); hs = 2; }
            if (h >= 0) {
                const ViewPlacement& p = views[size_t(h)];
                const double x = hs == 3 ? p.xmax : p.xmin;
                vDimSide(size_t(h), hs, x, p.ymin, x, p.ymax);
            }
            // Profondeur : à gauche de la vue de dessus (sinon à droite).
            for (size_t i = 0; i < views.size(); ++i) {
                if (views[i].view != ProjView::Top) continue;
                const int ds = sideFree(i, 2) ? 2 : sideFree(i, 3) ? 3 : -1;
                if (ds < 0) break;
                const ViewPlacement& p = views[i];
                const double x = ds == 2 ? p.xmin : p.xmax;
                vDimSide(i, ds, x, p.ymin, x, p.ymax);
            }
        }
    }

    for (size_t v = 0; v < views.size(); ++v) {
        const ViewPlacement& p = views[v];
        const Axes ax = axesOf(p.view);
        // Trous vus en cercle : axes, positions, repères regroupés.
        if (opt.holes && !holesOfView[v].empty()) {
            struct Circle {
                Vec2 c;
                double r;
                std::string label;
            };
            std::vector<Circle> circles;
            for (const auto& [pi, hi] : holesOfView[v]) {
                const DraftHole& h = parts[static_cast<size_t>(pi)].holes[static_cast<size_t>(hi)];
                circles.push_back({map(p, ax, h.start), h.diameter / 2.0, h.label});
            }
            for (const Circle& c : circles) {   // traits d'axe dépassant de 2 mm
                const double e = c.r + 2 * a.u;
                line(a, {c.c.x - e, c.c.y}, {c.c.x + e, c.c.y}, kCenterLayer);
                line(a, {c.c.x, c.c.y - e}, {c.c.x, c.c.y + e}, kCenterLayer);
            }
            if (opt.positions) {
                // Cotation en parallèle depuis le bord gauche (sous la vue) et le bord bas (à gauche de la vue).
                std::vector<double> xs, ys;
                for (const Circle& c : circles) {
                    auto add = [](std::vector<double>& l, double val) {
                        for (double w : l)
                            if (std::abs(w - val) < 0.01) return;
                        l.push_back(val);
                    };
                    if (c.c.x - p.xmin > 0.01) add(xs, c.c.x);
                    if (c.c.y - p.ymin > 0.01) add(ys, c.c.y);
                }
                std::sort(xs.begin(), xs.end());
                std::sort(ys.begin(), ys.end());
                const int hs = sideFree(v, 0) ? 0 : sideFree(v, 1) ? 1 : -1;
                const int vs = sideFree(v, 2) ? 2 : sideFree(v, 3) ? 3 : -1;
                if (xs.size() <= 10 && ys.size() <= 10) {
                    // Cotes depuis le bord gauche et le bord bas ; ligne d'attache depuis le centre le plus proche du
                    // côté de la cote.
                    if (hs >= 0)
                        for (double x : xs) {
                            double cy = hs == 0 ? 1e300 : -1e300;
                            for (const Circle& c : circles)
                                if (std::abs(c.c.x - x) < 0.01) cy = hs == 0 ? std::min(cy, c.c.y) : std::max(cy, c.c.y);
                            hDimSide(v, hs, p.xmin, hs == 0 ? p.ymin : p.ymax, x, cy);
                        }
                    if (vs >= 0)
                        for (double y : ys) {
                            double cx = vs == 2 ? 1e300 : -1e300;
                            for (const Circle& c : circles)
                                if (std::abs(c.c.y - y) < 0.01) cx = vs == 2 ? std::min(cx, c.c.x) : std::max(cx, c.c.x);
                            vDimSide(v, vs, vs == 2 ? p.xmin : p.xmax, p.ymin, cx, y);
                        }
                }
            }
            // Repères : un par libellé, sur le trou le plus en haut à droite ; « n × » si plusieurs.
            std::vector<std::string> labels;
            for (const Circle& c : circles)
                if (std::find(labels.begin(), labels.end(), c.label) == labels.end()) labels.push_back(c.label);
            for (const std::string& lab : labels) {
                const Circle* top = nullptr;
                int count = 0;
                for (const Circle& c : circles) {
                    if (c.label != lab) continue;
                    ++count;
                    if (!top || c.c.x + c.c.y > top->c.x + top->c.y) top = &c;
                }
                const std::string s = count > 1 ? std::to_string(count) + " \xC3\x97 " + lab : lab;
                callout(a, {top->c.x + top->r * kSqrtHalf, top->c.y + top->r * kSqrtHalf}, {kSqrtHalf, kSqrtHalf}, s);
            }
        }
        // Axes des trous vus de côté.
        if (opt.holes) {
            for (int pi = 0; pi < static_cast<int>(parts.size()); ++pi) {
                if (!inView(p, pi)) continue;
                for (const DraftHole& h : parts[static_cast<size_t>(pi)].holes) {
                    if (std::abs(gp_Vec(h.dir).Dot(gp_Vec(ax.n))) > 1e-9) continue;
                    const Vec2 s = map(p, ax, h.axisFrom), e = map(p, ax, h.axisFrom.Translated(gp_Vec(h.dir) * h.axisLength));
                    const double len = std::hypot(e.x - s.x, e.y - s.y);
                    if (len < 1e-6) continue;
                    const Vec2 u{(e.x - s.x) / len, (e.y - s.y) / len};
                    const double x2 = 2 * a.u;
                    line(a, {s.x - x2 * u.x, s.y - x2 * u.y}, {e.x + x2 * u.x, e.y + x2 * u.y}, kCenterLayer);
                }
            }
        }
        // Filets (ISO 6410).
        if (opt.threads) {
            for (int pi = 0; pi < static_cast<int>(parts.size()); ++pi) {
                if (!inView(p, pi)) continue;
                for (size_t ti = 0; ti < parts[static_cast<size_t>(pi)].threads.size(); ++ti) {
                    const DraftThread& t = parts[static_cast<size_t>(pi)].threads[ti];
                    const double c = gp_Vec(t.dir).Dot(gp_Vec(ax.n));
                    const double d = t.spec.diameter, root = t.spec.internal ? d : threadMinorExternal(d, t.spec.pitch);
                    if (std::abs(c) > 1 - 1e-9) {
                        // Vu de bout : trois quarts de cercle fin au fond du filet, si l'entrée fait face à l'observateur.
                        if (c < 0) a.d.entities.push_back(arc(map(p, ax, t.start), root / 2.0, 90, 360, kThreadLayer));
                        continue;
                    }
                    if (std::abs(c) > 1e-9) continue;   // vue oblique : rien
                    const Vec2 s = map(p, ax, t.start), e = map(p, ax, t.start.Translated(gp_Vec(t.dir) * t.length));
                    const double len = std::hypot(e.x - s.x, e.y - s.y);
                    if (len < 1e-6) continue;
                    const Vec2 u{(e.x - s.x) / len, (e.y - s.y) / len}, n{-u.y, u.x};
                    auto off = [&](const Vec2& q, double k) { return Vec2{q.x + n.x * k, q.y + n.y * k}; };
                    if (t.spec.internal) {
                        if (!opt.hiddenLines) continue;
                        line(a, off(s, d / 2), off(e, d / 2), kHiddenLayer);
                        line(a, off(s, -d / 2), off(e, -d / 2), kHiddenLayer);
                        line(a, off(e, d / 2), off(e, -d / 2), kHiddenLayer);   // fin de filetage
                        continue;
                    }
                    line(a, off(s, root / 2), off(e, root / 2), kThreadLayer);
                    line(a, off(s, -root / 2), off(e, -root / 2), kThreadLayer);
                    line(a, off(e, d / 2), off(e, -d / 2), kVisibleLayer);      // fin de filetage (trait fort)
                    char& called = threadCalled[static_cast<size_t>(pi)][ti];
                    if (!t.label.empty() && !called) {
                        // Repère au milieu de la longueur filetée, sur le contour du côté haut (ou droit) de la vue,
                        // ligne de rappel vers le haut à droite.
                        called = 1;
                        // Côté droit déjà coté : repère vers la gauche (contour gauche d'un filet vertical).
                        const double hdir = rows[v][3] > 0 ? -1 : 1;
                        const double side = std::abs(n.y) > 1e-9 ? (n.y > 0 ? 1 : -1) : (n.x * hdir > 0 ? 1 : -1);
                        const Vec2 mid{(s.x + e.x) / 2, (s.y + e.y) / 2};
                        const Vec2 p0 = off(mid, side * d / 2);
                        const Vec2 w{side * n.x + 0.6 * hdir, side * n.y + 0.6};
                        const double wl = std::hypot(w.x, w.y);
                        callout(a, p0, {w.x / wl, w.y / wl}, t.label);
                    }
                }
            }
        }
    }
}

} // namespace cao::geom
