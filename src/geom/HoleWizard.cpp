#include "HoleWizard.h"
#include "NumFormat.h"
#include "geom/Text.h"
#include "Thread.h"

#include <algorithm>
#include <cmath>

#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <Standard_Failure.hxx>
#include <gp_Ax1.hxx>
#include <gp_Pnt.hxx>

namespace cao::geom {

namespace {
IoResult ok() { return {true, {}}; }
IoResult fail(std::string m) { return {false, std::move(m)}; }
constexpr double kPi = 3.14159265358979323846;
// L'outil part exactement du plan d'esquisse : rien n'est enlevé au-dessus (esquisse sur un plan intérieur,
// matière des deux côtés). Les faces coplanaires sont traitées par l'opération booléenne.
constexpr double kOvershoot = 0.0;

std::string num(double v) {
    std::string s = fixedNumber(v, 3);
    if (s.find('.') != std::string::npos) {
        while (!s.empty() && s.back() == '0') s.pop_back();
        if (!s.empty() && s.back() == '.') s.pop_back();
    }
    return s;
}

// Profondeur de la partie conique d'une fraisure (de Ø csk à Ø de perçage).
double cskHeight(const HoleSpec& s) {
    return (s.cskDiameter - s.diameter) / 2.0 / std::tan(s.cskAngle / 2.0 * kPi / 180.0);
}
// Hauteur du cône de pointe d'un trou borgne.
double tipHeight(const HoleSpec& s) {
    return s.tipAngle > 0 ? s.diameter / 2.0 / std::tan(s.tipAngle / 2.0 * kPi / 180.0) : 0.0;
}
} // namespace

const std::vector<MetricSize>& metricSizes() {
    // Sources : ISO 261 (pas gros), ISO 2306 / usage atelier (foret de taraudage), ISO 273 (passages fin / moyen),
    // DIN 974-1 rangée 1 (Ø de lamage pour ISO 4762), ISO 4762 (k max = d), ISO 10642 (dk théorique max).
    static const std::vector<MetricSize> sizes = {
        {"M3", 3, 0.5, 2.5, 3.2, 3.4, 6.5, 3, 6.72},
        {"M4", 4, 0.7, 3.3, 4.3, 4.5, 8, 4, 8.96},
        {"M5", 5, 0.8, 4.2, 5.3, 5.5, 10, 5, 11.2},
        {"M6", 6, 1.0, 5.0, 6.4, 6.6, 11, 6, 13.44},
        {"M8", 8, 1.25, 6.8, 8.4, 9, 15, 8, 17.92},
        {"M10", 10, 1.5, 8.5, 10.5, 11, 18, 10, 22.4},
        {"M12", 12, 1.75, 10.2, 13, 13.5, 20, 12, 26.88},
        {"M14", 14, 2.0, 12.0, 15, 15.5, 24, 14, 30.8},
        {"M16", 16, 2.0, 14.0, 17, 17.5, 26, 16, 33.6},
        {"M20", 20, 2.5, 17.5, 21, 22, 33, 20, 40.32},
    };
    return sizes;
}

const MetricSize* metricSize(const std::string& name) {
    for (const MetricSize& m : metricSizes())
        if (name == m.name) return &m;
    return nullptr;
}

HoleSpec standardHole(HoleType type, const std::string& size, HoleFit fit) {
    HoleSpec s;
    s.type = type;
    s.fit = fit;
    s.size = size;
    const MetricSize* m = metricSize(size);
    if (!m) {
        s.size.clear();
        if (type != HoleType::Simple) {   // les autres types ont besoin d'une taille : M6 par défaut
            m = metricSize("M6");
            s.size = "M6";
        }
    }
    if (!m) {   // simple, Ø libre
        s.diameter = 10;
        return s;
    }
    const double clear = fit == HoleFit::Fine ? m->clearFine : m->clearMedium;
    s.diameter = clear;
    s.cboreDiameter = m->cboreDiameter;
    s.cboreDepth = m->cboreDepth;
    s.cskDiameter = m->cskDiameter;
    s.cskAngle = 90;
    s.threadPitch = m->pitch;
    s.threadDepth = 1.5 * m->d;
    s.depth = 2 * m->d;
    s.through = true;
    if (type == HoleType::Tapped) {
        s.diameter = m->tapDrill;
        s.through = false;
    }
    return s;
}

IoResult validateHole(const HoleSpec& s) {
    if (!(s.diameter > 0)) return fail(tr("Le diamètre de perçage doit être positif."));
    if (!s.through && !(s.depth > 0)) return fail(tr("La profondeur du trou borgne doit être positive."));
    if (!s.through && s.tipAngle != 0 && !(s.tipAngle >= 60 && s.tipAngle < 180))
        return fail(tr("Angle de pointe entre 60° et 180° attendu (0 = fond plat)."));
    if (s.type == HoleType::Counterbore) {
        if (!(s.cboreDiameter > s.diameter)) return fail(tr("Le diamètre du lamage doit dépasser le diamètre de perçage."));
        if (!(s.cboreDepth > 0)) return fail(tr("La profondeur du lamage doit être positive."));
        if (!s.through && !(s.depth > s.cboreDepth)) return fail(tr("Le trou borgne doit être plus profond que le lamage."));
    }
    if (s.type == HoleType::Countersink) {
        if (!(s.cskDiameter > s.diameter)) return fail(tr("Le diamètre de la fraisure doit dépasser le diamètre de perçage."));
        if (!(s.cskAngle >= 60 && s.cskAngle < 180)) return fail(tr("Angle de fraisure entre 60° et 180° attendu."));
        if (!s.through && !(s.depth > cskHeight(s))) return fail(tr("Le trou borgne doit être plus profond que la fraisure."));
    }
    if (s.type == HoleType::Tapped) {
        if (!(s.threadPitch > 0)) return fail(tr("Le pas du filetage doit être positif."));
        if (!s.through && s.threadDepth > s.depth + 1e-9)
            return fail(tr("La longueur filetée ne peut pas dépasser la profondeur du perçage."));
        if (s.threadModeled) {
            const MetricSize* m = metricSize(s.size);
            if (!m) return fail(tr("Choisissez une taille de filetage (M3 à M20) pour modéliser le filet."));
            ThreadSpec t;
            t.diameter = m->d;
            t.pitch = s.threadPitch;
            t.length = s.through ? std::max(s.threadPitch, s.depth) : s.threadDepth;
            t.internal = true;
            if (IoResult r = validateThread(t); !r.ok) return r;
            if (!(s.diameter < m->d)) return fail(tr("Le perçage d'un taraudage doit être plus petit que le diamètre nominal."));
            if (s.diameter < threadMinorInternal(m->d, s.threadPitch) - 0.05 * s.threadPitch - 1e-9)
                return fail(trf("Perçage trop petit pour un filet modélisé : Ø %1 au moins (Ø intérieur D1 du taraudage).",
                                {num(threadMinorInternal(m->d, s.threadPitch))}));
        }
    }
    return ok();
}

IoResult holeTool(const HoleSpec& s, double throughLength, TopoDS_Shape& out) {
    if (IoResult r = validateHole(s); !r.ok) return r;
    const double r0 = s.diameter / 2.0;
    const double depth = s.through ? throughLength : s.depth;
    if (!(depth > 0)) return fail(tr("Aucune matière à percer sous l'esquisse."));
    // Demi-profil (rayon, z) dans le plan XZ, z < 0 dans la matière, tourné autour de l'axe Z.
    std::vector<std::pair<double, double>> p;
    p.push_back({0, kOvershoot});
    switch (s.type) {
    case HoleType::Counterbore: {
        const double rc = s.cboreDiameter / 2.0;
        p.push_back({rc, kOvershoot});
        p.push_back({rc, -s.cboreDepth});
        p.push_back({r0, -s.cboreDepth});
        break;
    }
    case HoleType::Countersink: {
        const double rk = s.cskDiameter / 2.0;
        p.push_back({rk, kOvershoot});
        p.push_back({r0, -cskHeight(s)});
        break;
    }
    default:
        p.push_back({r0, kOvershoot});
        break;
    }
    if (s.type == HoleType::Countersink && s.through && cskHeight(s) >= depth)
        return fail(tr("La fraisure est plus profonde que la pièce."));
    if (s.type == HoleType::Counterbore && s.through && s.cboreDepth >= depth)
        return fail(tr("Le lamage est plus profond que la pièce."));
    p.push_back({r0, -depth});
    if (!s.through && s.tipAngle > 0) p.push_back({0, -depth - tipHeight(s)});
    else p.push_back({0, -depth});
    try {
        BRepBuilderAPI_MakePolygon poly;
        for (const auto& [r, z] : p) poly.Add(gp_Pnt(r, 0, z));
        poly.Close();
        if (!poly.IsDone()) return fail(tr("Profil de perçage invalide."));
        BRepBuilderAPI_MakeFace face(poly.Wire(), true);
        if (!face.IsDone()) return fail(tr("Profil de perçage invalide."));
        BRepPrimAPI_MakeRevol rev(face.Face(), gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), 2 * kPi);
        if (!rev.IsDone()) return fail(tr("Révolution du perçage impossible."));
        out = rev.Shape();
        ThreadSpec t;
        if (holeThreadSpec(s, throughLength, t)) {   // taraudage modélisé : perçage + creux du filet, un seul outil
            TopoDS_Shape ridge;
            if (IoResult r = threadTool(t, ridge, s.diameter); !r.ok) return r;   // fond du filet sur le perçage
            BRepAlgoAPI_Fuse fuse(out, ridge);
            if (!fuse.IsDone()) return fail(tr("Assemblage du filet et du perçage impossible."));
            out = fuse.Shape();
        }
    } catch (const Standard_Failure& e) {
        return fail(trf("Perçage : erreur OpenCASCADE (%1).", {std::string(e.GetMessageString() ? e.GetMessageString() : "?")}));
    }
    return ok();
}

bool holeThreadSpec(const HoleSpec& s, double throughLength, ThreadSpec& out) {
    if (s.type != HoleType::Tapped || !s.threadModeled) return false;
    const MetricSize* m = metricSize(s.size);
    if (!m) return false;
    out = ThreadSpec{};
    out.diameter = m->d;
    out.pitch = s.threadPitch;
    // Débouchant : filet sur toute la profondeur, prolongé d'un pas pour sortir franchement de la pièce.
    out.length = s.through ? throughLength + s.threadPitch : s.threadDepth;
    out.internal = true;
    out.leftHand = s.threadLeftHand;
    return true;
}

double holeVolume(const HoleSpec& s, double thickness) {
    const double r0 = s.diameter / 2.0;
    const double depth = s.through ? thickness : s.depth;
    double v = 0, top = 0;   // top : hauteur déjà comptée depuis la face
    if (s.type == HoleType::Counterbore) {
        const double rc = s.cboreDiameter / 2.0;
        v += kPi * rc * rc * s.cboreDepth;
        top = s.cboreDepth;
    } else if (s.type == HoleType::Countersink) {
        const double rk = s.cskDiameter / 2.0, h = cskHeight(s);
        v += kPi * h / 3.0 * (rk * rk + rk * r0 + r0 * r0);
        top = h;
    }
    v += kPi * r0 * r0 * (depth - top);
    if (!s.through) v += kPi * r0 * r0 * tipHeight(s) / 3.0;
    return v;
}

std::vector<Vec2> holeCenters(const Drawing& d, double tolerance) {
    std::vector<Vec2> out;
    for (const Entity2D& e : d.entities) {
        if (e.kind != EntityKind::Circle) continue;
        const bool dup = std::any_of(out.begin(), out.end(), [&](const Vec2& c) {
            return std::hypot(c.x - e.center.x, c.y - e.center.y) <= tolerance;
        });
        if (!dup) out.push_back(e.center);
    }
    return out;
}

std::string holeDescription(const HoleSpec& s) {
    std::string t;
    const std::string end = s.through ? tr("débouchant") : trf("profondeur %1", {num(s.depth)});
    switch (s.type) {
    case HoleType::Simple:
        t = s.size.empty() ? trf("Trou Ø %1", {num(s.diameter)})
                           : trf("Passage %1 (ISO 273) — Ø %2", {s.size, num(s.diameter)});
        break;
    case HoleType::Tapped:
        t = trf("Taraudage %1 × %2 — perçage Ø %3, filetage %4", {s.size, num(s.threadPitch), num(s.diameter),
                                                                       s.through ? tr("débouchant") : num(s.threadDepth)});
        if (s.threadModeled) t += s.threadLeftHand ? tr(", filet modélisé à gauche") : tr(", filet modélisé");
        break;
    case HoleType::Counterbore:
        t = trf("Lamé %1 (ISO 4762) — Ø %2 / Ø %3 × %4", {s.size, num(s.diameter), num(s.cboreDiameter), num(s.cboreDepth)});
        break;
    case HoleType::Countersink:
        t = trf("Fraisé %1 (ISO 10642) — Ø %2 / Ø %3 à %4°", {s.size, num(s.diameter), num(s.cskDiameter), num(s.cskAngle)});
        break;
    }
    return t + ", " + end;
}

} // namespace cao::geom
