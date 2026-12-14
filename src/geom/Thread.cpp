#include "Thread.h"
#include "NumFormat.h"
#include "geom/Text.h"
#include "Parallel.h"
#include "Hole.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepFill.hxx>
#include <BRepLib.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <GCE2d_MakeSegment.hxx>
#include <Geom2d_Line.hxx>
#include <ShapeFix_Face.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <ShapeFix_Solid.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Shell.hxx>
#include <gp_Ax3.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Lin.hxx>
#include <gp_Dir2d.hxx>
#include <gp_Pnt2d.hxx>

namespace cao::geom {

namespace {
IoResult ok() { return {true, {}}; }
IoResult fail(std::string m) { return {false, std::move(m)}; }
constexpr double kPi = 3.14159265358979323846;
const double kTan30 = std::tan(kPi / 6.0);
// L'outil déborde de 5 % du pas au-delà du diamètre utile (D1 pour un taraudage, d pour un filetage) : la face de
// l'outil ne tombe pas sur la face cylindrique de la pièce (booléen plus sûr). Le débordement garde le creux plus
// étroit qu'un pas (pas de recouvrement entre deux spires).
constexpr double kOver = 0.05;

std::string num(double v, bool comma) {
    std::string s = fixedNumber(v, 3);
    if (s.find('.') != std::string::npos) {
        while (!s.empty() && s.back() == '0') s.pop_back();
        if (!s.empty() && s.back() == '.') s.pop_back();
    }
    if (comma) std::replace(s.begin(), s.end(), '.', ',');
    return s;
}

// Profil de l'outil : largeur wIn au rayon rIn, wOut au rayon rOut.
struct ToolProfile {
    double rIn, wIn, rOut, wOut;
};
// Largeur du creux au rayon r (profil de base, prolongé linéairement).
double grooveWidth(const ThreadSpec& s, double r) {
    const double P = s.pitch;
    if (s.internal) {
        const double r1 = threadMinorInternal(s.diameter, P) / 2.0, r2 = s.diameter / 2.0;
        return 0.75 * P + (r - r1) * (P / 8.0 - 0.75 * P) / (r2 - r1);
    }
    const double r3 = threadMinorExternal(s.diameter, P) / 2.0, r2 = s.diameter / 2.0;
    return P / 6.0 + (r - r3) * (7.0 * P / 8.0 - P / 6.0) / (r2 - r3);
}

ToolProfile toolProfile(const ThreadSpec& s) {
    const double P = s.pitch, e = kOver * P;
    if (s.internal) {
        // Creux du taraudage = dent de la vis de base : 3P/4 à D1, P/8 à D ; plus large encore sous D1 (flancs à 60°
        // prolongés). La bêta 0.5 le rétrécissait (signe inversé) : flancs à 51° environ.
        const double r1 = threadMinorInternal(s.diameter, P) / 2.0;
        return {r1 - e, 0.75 * P + 2 * e * kTan30, s.diameter / 2.0, P / 8.0};
    }
    // Creux du filetage : P/6 à d3, 7P/8 à d.
    return {threadMinorExternal(s.diameter, P) / 2.0, P / 6.0, s.diameter / 2.0 + e, 7.0 * P / 8.0 + 2 * e * kTan30};
}

// Hélice à droite de rayon r, centre z = z0 + pitch · t / 2π, t de t0 à t1 : arête sur le cylindre (droite de l'espace
// (angle, z)), courbe 3D construite à 1e-7 près. Le paramètre ne dépend pas du rayon : les surfaces réglées entre deux
// hélices ont leurs génératrices dans un plan axial.
TopoDS_Edge helixEdge(double r, double pitch, double z0, double t0, double t1) {
    const Handle(Geom_CylindricalSurface) cyl = new Geom_CylindricalSurface(gp_Ax3(gp::XOY()), r);
    const double perTurn = std::hypot(2 * kPi, pitch);
    Handle(Geom2d_Line) line = new Geom2d_Line(gp_Pnt2d(0, z0), gp_Dir2d(2 * kPi, pitch));
    TopoDS_Edge e = BRepBuilderAPI_MakeEdge(line, cyl, t0 / (2 * kPi) * perTurn, t1 / (2 * kPi) * perTurn);
    BRepLib::BuildCurves3d(e, 1e-7, GeomAbs_C1, 14, 1000);
    return e;
}
// Bande hélicoïdale (une spire au plus) sur la surface cylindrique analytique de rayon r, entre les hélices
// z0 ± w/2 : même surface que la face cylindrique de la pièce, si bien que les booléens n'ont pas à calculer les
// hélices d'intersection (elles sont les bords de la bande).
TopoDS_Face helicalBand(double r, double pitch, double z0, double w, double t0, double t1) {
    const Handle(Geom_CylindricalSurface) cyl = new Geom_CylindricalSurface(gp_Ax3(gp::XOY()), r);
    const double s = pitch / (2 * kPi);
    const gp_Pnt2d a(t0, z0 - w / 2 + s * t0), b(t1, z0 - w / 2 + s * t1), c(t1, z0 + w / 2 + s * t1), d(t0, z0 + w / 2 + s * t0);
    auto seg = [&](const gp_Pnt2d& p, const gp_Pnt2d& q) {
        TopoDS_Edge e = BRepBuilderAPI_MakeEdge(GCE2d_MakeSegment(p, q).Value(), cyl);
        BRepLib::BuildCurves3d(e, 1e-7, GeomAbs_C1, 14, 1000);
        return e;
    };
    BRepBuilderAPI_MakeWire w2(seg(a, b), seg(b, c), seg(c, d), seg(d, a));
    ShapeFix_Face fix(BRepBuilderAPI_MakeFace(cyl, w2.Wire(), true).Face());
    fix.Perform();
    return fix.Face();
}
} // namespace

const std::vector<ThreadSize>& threadSizes() {
    // ISO 262 (choix 1 et 2, sans le choix 3) : pas gros puis pas fins ; ISO 261 : M3 × 0,35, M4 × 0,5, M5 × 0,5,
    // M6 × 0,75 (pas fins courants des petits diamètres).
    static const std::vector<ThreadSize> sizes = {
        {1.6, 0.35, true}, {2, 0.4, true},    {2.5, 0.45, true}, {3, 0.5, true},     {3, 0.35, false},
        {3.5, 0.6, true},  {4, 0.7, true},    {4, 0.5, false},   {5, 0.8, true},     {5, 0.5, false},
        {6, 1.0, true},    {6, 0.75, false},  {7, 1.0, true},    {8, 1.25, true},    {8, 1.0, false},
        {10, 1.5, true},   {10, 1.25, false}, {10, 1.0, false},  {12, 1.75, true},   {12, 1.5, false},
        {12, 1.25, false}, {14, 2.0, true},   {14, 1.5, false},  {16, 2.0, true},    {16, 1.5, false},
        {18, 2.5, true},   {18, 2.0, false},  {18, 1.5, false},  {20, 2.5, true},    {20, 2.0, false},
        {20, 1.5, false},  {22, 2.5, true},   {22, 2.0, false},  {22, 1.5, false},   {24, 3.0, true},
        {24, 2.0, false},  {27, 3.0, true},   {27, 2.0, false},  {30, 3.5, true},    {30, 2.0, false},
    };
    return sizes;
}

double coarsePitch(double d) {
    for (const ThreadSize& t : threadSizes())
        if (t.coarse && std::abs(t.d - d) < 1e-9) return t.pitch;
    return 0;
}

std::string threadDesignation(double d, double pitch, bool decimalComma) {
    std::string s = "M" + num(d, decimalComma);
    const double c = coarsePitch(d);
    if (c > 0 && std::abs(c - pitch) < 1e-9) return s;
    return s + " \xC3\x97 " + num(pitch, decimalComma);   // « × »
}

double threadMinorInternal(double d, double pitch) { return d - 1.0825318 * pitch; }
double threadMinorExternal(double d, double pitch) { return d - 1.2268693 * pitch; }
double threadPitchDiameter(double d, double pitch) { return d - 0.6495191 * pitch; }

IoResult validateThread(const ThreadSpec& s) {
    if (!(s.diameter >= 1.0 && s.diameter <= 200.0)) return fail(tr("Le diamètre du filetage doit être compris entre 1 et 200 mm."));
    if (!(s.pitch >= 0.2 && s.pitch <= 6.0)) return fail(tr("Le pas doit être compris entre 0,2 et 6 mm."));
    if (s.pitch > s.diameter / 4.0 + 1e-9)
        return fail(tr("Le pas est trop grand pour ce diamètre (au plus le quart du diamètre)."));
    if (!(s.length >= s.pitch - 1e-9)) return fail(tr("La longueur filetée doit valoir au moins un pas."));
    if (s.length > 1000.0 * s.pitch) return fail(tr("La longueur filetée est trop grande (1 000 spires au plus)."));
    return ok();
}

IoResult helicalRidge(double rIn, double wIn, double rOut, double wOut, double pitch, double z0, double turns,
                      TopoDS_Shape& out, int analytic) {
    if (!(rIn > 0 && rOut > rIn && wIn > 0 && wOut > 0 && pitch > 0 && turns > 0))
        return fail(tr("Profil de filet incorrect."));
    if (std::max(wIn, wOut) >= pitch) return fail(tr("Profil de filet plus large que le pas."));
    try {
        BRepBuilderAPI_Sewing sew(1e-6);
        // Une face par spire et par côté (la dernière spire peut être partielle). Une seule face sur toutes les spires
        // est valide, mais les booléens d'OpenCASCADE n'y trouvent plus d'intersection (rien n'est coupé, sans erreur).
        // Les faces voisines d'une spire à l'autre sont sur la même hélicoïde : combine() interdit de les refondre.
        // Spires construites en parallèle (indépendantes), cousues ensuite.
        const int n = static_cast<int>(std::ceil(turns - 1e-9));
        std::vector<std::array<TopoDS_Face, 4>> faces(static_cast<size_t>(n));
        std::atomic_bool failed{false};
        parallelFor(n, [&](int k) {
            try {
                // Spire k décrite dans la première période du cylindre (angle de 0 à 2π, hauteur décalée de k pas) :
                // des coordonnées paramétriques au-delà de 2π trompent le classement des points d'OpenCASCADE.
                const double t1 = 2 * kPi * (std::min<double>(k + 1, turns) - k), zk = z0 + pitch * k;
                const TopoDS_Edge a = helixEdge(rIn, pitch, zk - wIn / 2, 0, t1);
                const TopoDS_Edge b = helixEdge(rIn, pitch, zk + wIn / 2, 0, t1);
                const TopoDS_Edge c = helixEdge(rOut, pitch, zk - wOut / 2, 0, t1);
                const TopoDS_Edge d = helixEdge(rOut, pitch, zk + wOut / 2, 0, t1);
                std::array<TopoDS_Face, 4>& f = faces[static_cast<size_t>(k)];
                // fond (cylindre rIn) et sommet (cylindre rOut) : bande sur la surface analytique ou surface réglée
                f[0] = (analytic & 1) ? helicalBand(rIn, pitch, zk, wIn, 0, t1) : BRepFill::Face(a, b);
                f[1] = (analytic & 2) ? helicalBand(rOut, pitch, zk, wOut, 0, t1) : BRepFill::Face(c, d);
                f[2] = BRepFill::Face(a, c);   // flanc inférieur
                f[3] = BRepFill::Face(b, d);   // flanc supérieur
            } catch (...) {
                failed = true;
            }
        });
        if (failed) return fail(tr("Construction du filet impossible."));
        for (const auto& f : faces)
            for (const TopoDS_Face& face : f) sew.Add(face);
        auto cap = [&](double t) {
            const double zc = z0 + pitch * t / (2 * kPi), co = std::cos(t), si = std::sin(t);
            BRepBuilderAPI_MakePolygon p(gp_Pnt(rIn * co, rIn * si, zc - wIn / 2), gp_Pnt(rOut * co, rOut * si, zc - wOut / 2),
                                         gp_Pnt(rOut * co, rOut * si, zc + wOut / 2), gp_Pnt(rIn * co, rIn * si, zc + wIn / 2), true);
            sew.Add(BRepBuilderAPI_MakeFace(p.Wire(), true).Face());
        };
        cap(0);
        cap(2 * kPi * turns);
        sew.Perform();
        TopoDS_Shell shell;
        int shells = 0;
        for (TopExp_Explorer x(sew.SewedShape(), TopAbs_SHELL); x.More(); x.Next()) {
            shell = TopoDS::Shell(x.Current());
            ++shells;
        }
        if (shells != 1) return fail(tr("Construction du filet impossible (surface non fermée)."));
        BRepBuilderAPI_MakeSolid ms(shell);
        if (!ms.IsDone()) return fail(tr("Construction du filet impossible."));
        ShapeFix_Solid fix(ms.Solid());
        fix.Perform();
        out = fix.Solid();
        if (!BRepCheck_Analyzer(out).IsValid()) return fail(tr("Construction du filet impossible (solide non valide)."));
        return ok();
    } catch (const Standard_Failure& e) {
        return fail(trf("Construction du filet impossible (%1).", {std::string(e.GetMessageString() ? e.GetMessageString() : "OpenCASCADE")}));
    }
}

IoResult threadTool(const ThreadSpec& spec, TopoDS_Shape& out, double contactDiameter) {
    if (IoResult r = validateThread(spec); !r.ok) return r;
    ToolProfile p = toolProfile(spec);
    // Contact avec la face cylindrique de la pièce : sommet (filetage) ou fond (taraudage) de l'outil posé sur la
    // même surface analytique. Les hélices d'intersection sont alors connues : booléen 2 à 3 fois plus rapide.
    int analytic = 0;
    const double rc = contactDiameter / 2.0;
    if (contactDiameter > 0 && checkThreadFits(spec, contactDiameter).ok) {
        if (spec.internal && rc > p.rIn - 1e-9 && rc < p.rOut - 1e-6) {
            p.rIn = rc;
            p.wIn = grooveWidth(spec, rc);
            analytic = 1;
        } else if (!spec.internal && rc > p.rIn + 1e-6 && rc < p.rOut + 1e-9) {
            p.rOut = rc;
            p.wOut = grooveWidth(spec, rc);
            analytic = 2;
        }
    }
    const double wMax = std::max(p.wIn, p.wOut);
    // Point le plus bas de l'outil exactement en z = −length ; en haut, l'outil dépasse la face d'un pas.
    const double zStart = -spec.length + wMax / 2.0;
    const double zEnd = spec.pitch + wMax / 2.0;
    const double turns = (zEnd - zStart) / spec.pitch;
    TopoDS_Shape ridge;
    if (IoResult r = helicalRidge(p.rIn, p.wIn, p.rOut, p.wOut, spec.pitch, zStart, turns, ridge, analytic); !r.ok) return r;
    // Phase fixe (bêta 0.6) : l'hélice médiane du creux passe en z = 0 (filetage) ou z = P/2 (taraudage) dans le
    // demi-plan XZ (x > 0). Une vis et un taraudage de même désignation, partis du même plan dans le même sens,
    // s'emboîtent alors exactement (la dent de la vis est au milieu du creux du taraudage).
    {
        const double zRef = spec.internal ? spec.pitch / 2.0 : 0.0;
        gp_Trsf rot;
        rot.SetRotation(gp::OZ(), 2 * kPi * (zStart - zRef) / spec.pitch);
        ridge = BRepBuilderAPI_Transform(ridge, rot, true).Shape();
    }
    if (spec.leftHand) {   // symétrie par rapport au plan XZ : hélice à gauche
        gp_Trsf m;
        m.SetMirror(gp_Ax2(gp::Origin(), gp::DY()));
        ridge = BRepBuilderAPI_Transform(ridge, m, true).Shape();
    }
    out = ridge;
    return ok();
}

IoResult checkThreadFits(const ThreadSpec& s, double D) {
    const std::string name = threadDesignation(s.diameter, s.pitch, false);
    if (s.internal) {
        const double d1 = threadMinorInternal(s.diameter, s.pitch);
        if (D > s.diameter - 0.5 * s.pitch + 1e-9)
            return fail(trf("Trou de Ø %1 trop grand pour un taraudage %2 : le filet serait trop peu profond ; percez à Ø %3 au "
                            "plus (usuellement Ø %4).",
                            {num(D, false), name, num(s.diameter - 0.5 * s.pitch, false), num(s.diameter - s.pitch, false)}));
        if (D < d1 - kOver * s.pitch - 1e-9)
            return fail(trf("Trou de Ø %1 trop petit pour un taraudage %2 : percez au moins à Ø %3 (Ø intérieur D1), "
                            "usuellement Ø %4.", {num(D, false), name, num(d1, false), num(s.diameter - s.pitch, false)}));
        return ok();
    }
    const double d3 = threadMinorExternal(s.diameter, s.pitch);
    if (D < s.diameter - 0.5 * s.pitch - 1e-9 || D <= d3 + 1e-9)
        return fail(trf("Arbre de Ø %1 trop petit pour un filetage %2 : le filet serait trop peu profond ; Ø %3 au moins "
                        "(usuellement Ø %4).",
                        {num(D, false), name, num(std::max(d3, s.diameter - 0.5 * s.pitch), false), num(s.diameter, false)}));
    if (D > s.diameter + 2 * kOver * s.pitch + 1e-9)
        return fail(trf("Arbre de Ø %1 trop gros pour un filetage %2 : ramenez-le à Ø %3.", {num(D, false), name, num(s.diameter, false)}));
    return ok();
}

bool suggestThread(double D, bool internal, double& d, double& pitch) {
    double best = 1e9;
    bool found = false;
    for (const ThreadSize& t : threadSizes()) {
        ThreadSpec s;
        s.diameter = t.d;
        s.pitch = t.pitch;
        s.internal = internal;
        if (!checkThreadFits(s, D).ok) continue;
        // Écart à la cote attendue ; le pas gros l'emporte à écart égal (à 1 µm près).
        const double gap = std::abs((internal ? t.d - t.pitch : t.d) - D) + (t.coarse ? 0 : 1e-3);
        if (gap < best) {
            best = gap;
            d = t.d;
            pitch = t.pitch;
            found = true;
        }
    }
    return found;
}

double coaxialCylinderDiameter(const TopoDS_Shape& part, const gp_Pnt& start, const gp_Dir& dir, const ThreadSpec& spec) {
    double best = 0, bestGap = 1e9;
    const double nominal = spec.internal ? spec.diameter - spec.pitch : spec.diameter;
    for (TopExp_Explorer ex(part, TopAbs_FACE); ex.More(); ex.Next()) {
        BRepAdaptor_Surface s(TopoDS::Face(ex.Current()), false);
        if (s.GetType() != GeomAbs_Cylinder) continue;
        const gp_Cylinder c = s.Cylinder();
        if (!c.Axis().Direction().IsParallel(dir, 1e-9)) continue;
        if (gp_Lin(c.Axis()).Distance(start) > 1e-7) continue;
        const double d = 2.0 * c.Radius();
        if (!checkThreadFits(spec, d).ok) continue;
        if (std::abs(d - nominal) < bestGap) {
            bestGap = std::abs(d - nominal);
            best = d;
        }
    }
    return best;
}

IoResult threadPlacement(const TopoDS_Shape& part, const TopoDS_Face& face, bool otherEnd, ThreadPlacement& out) {
    HoleInfo h;
    if (IoResult r = analyseCylinder(part, face, h); !r.ok) return r;
    const gp_Pnt a = h.axis.Location(), b = a.Translated(gp_Vec(h.axis.Direction()) * h.depth);
    bool fromA;   // départ à l'extrémité « début » (a)
    if (h.openStart != h.openEnd) {
        fromA = h.openStart;
    } else {
        auto height = [](const gp_Pnt& p) { return p.Z() * 1e6 + p.Y() * 1e3 + p.X(); };
        fromA = height(a) >= height(b);
    }
    if (otherEnd) fromA = !fromA;
    out.internal = !h.external;
    out.faceDiameter = h.diameter;
    out.start = fromA ? a : b;
    out.dir = fromA ? h.axis.Direction() : h.axis.Direction().Reversed();
    out.available = h.depth;
    out.farOpen = fromA ? h.openEnd : h.openStart;
    return ok();
}

double threadToolVolume(const ThreadSpec& spec, double rFrom, double rTo, double h) {
    const ToolProfile p = toolProfile(spec);
    const double a = std::max(rFrom, p.rIn), b = std::min(rTo, p.rOut);
    if (b <= a) return 0;
    // w(r) = w0 + k r ; ∫ w r dr = w0 (b² − a²)/2 + k (b³ − a³)/3
    const double k = (p.wOut - p.wIn) / (p.rOut - p.rIn), w0 = p.wIn - k * p.rIn;
    const double integral = w0 * (b * b - a * a) / 2.0 + k * (b * b * b - a * a * a) / 3.0;
    return h * 2 * kPi / spec.pitch * integral;
}

} // namespace cao::geom
