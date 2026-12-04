#include "Feature.h"

#include <cmath>

#include <TopLoc_Location.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <gp_Trsf.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepBndLib.hxx>
#include <BRep_Builder.hxx>
#include <Bnd_Box.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Ax3.hxx>
#include <gp_Pln.hxx>
#include <Standard_Failure.hxx>
#include <optional>

#include "Boolean.h"
#include "NumFormat.h"
#include "Profile.h"
#include "Projection.h"
#include "RefGeometry.h"
#include "ShapeProps.h"
#include "SketchSolver.h"

namespace cao::geom {
namespace {

IoResult ok() { return {true, {}}; }
IoResult fail(std::string m) { return {false, std::move(m)}; }

std::string mm(double v) {
    std::string s = fixedNumber(v, 3);
    // 10.000 -> 10 ; 2.500 -> 2.5
    if (s.find('.') != std::string::npos) {
        while (!s.empty() && s.back() == '0') s.pop_back();
        if (!s.empty() && s.back() == '.') s.pop_back();
    }
    return s;
}

// Profil d'une esquisse sans les arêtes cachées d'une projection (ni l'entité « skip »).
IoResult profileOf(const Drawing& sketch, unsigned skipId, ProfileResult& profile) {
    Drawing d;
    for (const Entity2D& e : sketch.entities)
        if (e.layer != kHiddenLayer && (skipId == 0 || e.id != skipId)) d.entities.push_back(e);
    if (d.entities.empty()) return fail("L'esquisse est vide.");
    return buildProfile(d, profile);
}


// Longueur qui traverse toute la pièce depuis n'importe quel plan : diagonale + distance du plan au centre.
double throughLength(const TopoDS_Shape& current, const Frame3& frame) {
    const ShapeProps p = computeProps(current);
    const double dx = p.xmax - p.xmin, dy = p.ymax - p.ymin, dz = p.zmax - p.zmin;
    const double cx = 0.5 * (p.xmin + p.xmax), cy = 0.5 * (p.ymin + p.ymax), cz = 0.5 * (p.zmin + p.zmax);
    const double toCenter = std::sqrt((cx - frame.ox) * (cx - frame.ox) + (cy - frame.oy) * (cy - frame.oy) + (cz - frame.oz) * (cz - frame.oz));
    return std::sqrt(dx * dx + dy * dy + dz * dz) * 1.1 + toCenter + 1.0;
}

struct CutPlane {
    gp_Pnt origin;
    gp_Vec away;   // normale unitaire vers le côté à retirer (opposé à l'esquisse)
};

// Placé dans le repère d'esquisse après un décalage dz le long de la normale (repère local).
TopoDS_Shape placeShifted(const TopoDS_Shape& s, const Frame3& f, double dz) {
    const gp_Ax3 target(gp_Pnt(f.ox, f.oy, f.oz), gp_Dir(f.nx, f.ny, f.nz), gp_Dir(f.xx, f.xy, f.xz));
    gp_Trsf toLocal;
    toLocal.SetTransformation(target);
    gp_Trsf shift;
    shift.SetTranslation(gp_Vec(0, 0, dz));
    return BRepBuilderAPI_Transform(s, toLocal.Inverted() * shift, true).Shape();
}

// Étendue d'une direction (mm, le long de dir) et, pour « jusqu'au plan », le plan qui la coupe.
IoResult sideExtent(const ExtrudeSide& sd, bool cut, const TopoDS_Shape& current, const Frame3& frame, const gp_Vec& dir,
                    const Bnd_Box& profileBox, const char* which, double& len, std::optional<CutPlane>& cp) {
    switch (sd.end) {
    case ExtrudeEnd::Blind:
        if (!(sd.distance > 0)) return fail(std::string("distance positive attendue (") + which + ").");
        len = sd.distance;
        return ok();
    case ExtrudeEnd::ThroughAll:
        if (!cut) return fail("« à travers tout » ne sert qu'aux enlèvements de matière.");
        if (current.IsNull()) return fail("rien à traverser.");
        len = throughLength(current, frame);
        return ok();
    case ExtrudeEnd::MidPlane:
        return fail(std::string("« plan milieu » n'est possible que pour la 1re direction (") + which + ").");
    case ExtrudeEnd::UpToPlane: {
        Frame3 t = sd.upTo;
        if (!normalizeFrame(t)) return fail("plan visé invalide.");
        const gp_Vec np(t.nx, t.ny, t.nz);
        gp_Pnt p0(t.ox, t.oy, t.oz);
        double x0, y0, z0, x1, y1, z1;
        profileBox.Get(x0, y0, z0, x1, y1, z1);
        const gp_Pnt c(0.5 * (x0 + x1), 0.5 * (y0 + y1), 0.5 * (z0 + z1));
        const double h = gp_Vec(p0, c).Dot(np);
        const std::string name = sd.upToLabel.empty() ? std::string("le plan visé") : sd.upToLabel;
        if (std::abs(h) < 1e-6) return fail("l'esquisse est sur " + name + " : rien à extruder jusqu'à lui.");
        const double sgn = h > 0 ? 1.0 : -1.0;
        const double k = dir.Dot(np);
        if (std::abs(k) < 1e-9) return fail(name + " est parallèle à la direction d'extrusion (" + which + ") : il n'est jamais atteint.");
        if (sgn * k > 0)
            return fail(name + " n'est pas du côté de la " + which +
                        " : cochez « Sens inverse » (ou choisissez un plan de l'autre côté).");
        p0.Translate(np * (sgn * sd.upToOffset));
        if (gp_Vec(p0, c).Dot(np) * sgn < 1e-6) return fail("le décalage dépasse la distance entre l'esquisse et " + name + ".");
        // Assez long pour que tout le profil atteigne le plan (plan incliné : coins les plus éloignés).
        double reach = 0;
        for (double x : {x0, x1})
            for (double y : {y0, y1})
                for (double z : {z0, z1}) reach = std::max(reach, -gp_Vec(p0, gp_Pnt(x, y, z)).Dot(np) / k);
        if (!(reach > 1e-6)) return fail(name + " n'est pas devant l'esquisse (" + which + ").");
        len = reach * 1.01 + 1.0;
        cp = CutPlane{p0, np * -sgn};
        return ok();
    }
    }
    return fail("condition de fin inconnue.");
}

// Extrusion (outil placé dans l'espace) selon les conditions de fin des deux directions.
IoResult extrudeFeature(const Feature& f, const TopoDS_Shape& current, const ProfileResult& profile, TopoDS_Shape& out) {
    Frame3 fr = f.frame;
    if (!normalizeFrame(fr)) return fail("repère d'esquisse invalide.");
    const bool cut = f.op == FeatureOp::Cut;
    // Sens de la 1re direction le long de la normale : un enlèvement part vers l'intérieur de la matière.
    const double s1 = (cut ? -1.0 : 1.0) * (f.reverse ? -1.0 : 1.0);
    const gp_Vec n(fr.nx, fr.ny, fr.nz);
    Bnd_Box pbox;
    {
        BRep_Builder bb;
        TopoDS_Compound faces;
        bb.MakeCompound(faces);
        for (const TopoDS_Face& face : profile.faces) bb.Add(faces, face);
        BRepBndLib::Add(placeOnFrame(faces, fr), pbox);
    }
    if (pbox.IsVoid()) return fail("profil vide.");
    double a = 0, b = 0;   // étendues de la 1re et de la 2e direction
    std::optional<CutPlane> c1, c2;
    if (f.end == ExtrudeEnd::MidPlane) {
        if (!(f.distance > 0)) return fail("distance positive attendue.");
        a = b = 0.5 * f.distance;
    } else {
        if (IoResult r = sideExtent(side1Of(f), cut, current, fr, n * s1, pbox, "1re direction", a, c1); !r.ok) return r;
        if (f.twoSided)
            if (IoResult r = sideExtent(f.side2, cut, current, fr, n * -s1, pbox, "2e direction", b, c2); !r.ok) return r;
    }
    // Prisme d'un seul tenant de zmin à zmax (repère local, z = normale du plan d'esquisse).
    const double zmin = s1 > 0 ? -b : -a, zmax = s1 > 0 ? a : b;
    TopoDS_Shape tool;
    if (IoResult r = extrude(profile, zmax - zmin, tool); !r.ok) return r;
    tool = placeShifted(tool, fr, zmin);
    // « Jusqu'au plan » : ce qui dépasse le plan visé est retiré par une dalle épaisse posée sur ce plan.
    for (const std::optional<CutPlane>& cp : {c1, c2}) {
        if (!cp) continue;
        Bnd_Box tb;
        BRepBndLib::Add(tool, tb);
        double x0, y0, z0, x1, y1, z1;
        tb.Get(x0, y0, z0, x1, y1, z1);
        const gp_Pnt tc(0.5 * (x0 + x1), 0.5 * (y0 + y1), 0.5 * (z0 + z1));
        const double S = 2.0 * (gp_Pnt(x0, y0, z0).Distance(gp_Pnt(x1, y1, z1)) + tc.Distance(cp->origin)) + 10.0;
        // Centre de la dalle : projection du centre de l'outil sur le plan.
        const gp_Vec v(cp->origin, tc);
        const gp_Pnt o = cp->origin.Translated(v - cp->away * v.Dot(cp->away));
        const TopoDS_Face slabFace = BRepBuilderAPI_MakeFace(gp_Pln(gp_Ax3(o, gp_Dir(cp->away))), -S, S, -S, S).Face();
        const TopoDS_Shape slab = BRepPrimAPI_MakePrism(slabFace, cp->away * S).Shape();
        TopoDS_Shape trimmed;
        if (IoResult r = combine(tool, slab, BoolOp::Cut, trimmed); !r.ok) return fail("arrêt sur le plan visé impossible (" + r.message + ").");
        tool = trimmed;
    }
    out = tool;
    return ok();
}

} // namespace

bool isParametric(FeatureKind k) { return k != FeatureKind::Base && k != FeatureKind::Frozen; }

TopoDS_Shape translated(const TopoDS_Shape& s, double dx, double dy, double dz) {
    if (s.IsNull()) return s;
    gp_Trsf t;
    t.SetTranslation(gp_Vec(dx, dy, dz));
    // Emplacement (TopLoc_Location) : rapide, géométrie partagée, et valable pour les maillages (STL…),
    // qu'une copie transformée ne sait pas recopier.
    return s.Moved(TopLoc_Location(t));
}

std::string featureSummary(const Feature& f) {
    switch (f.kind) {
    case FeatureKind::Base: return f.name;
    case FeatureKind::Frozen: return f.name + " (figée)";
    case FeatureKind::Extrude: {
        auto sideText = [](const ExtrudeSide& sd) {
            switch (sd.end) {
            case ExtrudeEnd::Blind: return mm(sd.distance) + " mm";
            case ExtrudeEnd::ThroughAll: return std::string("à travers tout");
            case ExtrudeEnd::MidPlane: return "plan milieu " + mm(sd.distance) + " mm";
            case ExtrudeEnd::UpToPlane:
                return "jusqu'à " + (sd.upToLabel.empty() ? std::string("un plan") : sd.upToLabel) +
                       (std::abs(sd.upToOffset) > 1e-12 ? " (décalage " + mm(sd.upToOffset) + " mm)" : std::string());
            }
            return std::string();
        };
        std::string t = f.name + " — " + sideText(side1Of(f)) + (f.reverse ? ", inversée" : "");
        if (f.twoSided && f.end != ExtrudeEnd::MidPlane) t += " ; 2e direction : " + sideText(f.side2);
        return t;
    }
    case FeatureKind::Revolve: return f.name + " — " + mm(f.angle) + "°";
    case FeatureKind::Box: return f.name + " — " + mm(f.sx) + " x " + mm(f.sy) + " x " + mm(f.sz) + " mm";
    case FeatureKind::Cylinder: return f.name + " — R " + mm(f.radius) + " x " + mm(f.height) + " mm";
    case FeatureKind::Fillet:
        return f.name + " — R " + mm(f.radius) + " mm, " + std::to_string(f.edges.size()) + (f.edges.size() > 1 ? " arêtes" : " arête");
    case FeatureKind::Chamfer:
        return f.name + " — " + mm(f.distance) + " mm, " + std::to_string(f.edges.size()) + (f.edges.size() > 1 ? " arêtes" : " arête");
    case FeatureKind::Move: {
        std::string t;
        auto add = [&](const char* axis, double v) {
            if (std::abs(v) < 1e-12) return;
            if (!t.empty()) t += ", ";
            t += std::string(axis) + (v > 0 ? " +" : " ") + mm(v);
        };
        add("X", f.mx);
        add("Y", f.my);
        add("Z", f.mz);
        return f.name + " — " + (t.empty() ? std::string("0") : t) + " mm";
    }
    }
    return f.name;
}

Feature makeExtrude(const Drawing& sketch, const Frame3& frame, const std::string& label, FeatureOp op, double distance,
                    bool reverse, bool throughAll) {
    Feature f;
    f.kind = FeatureKind::Extrude;
    f.op = op;
    f.sketch = sketch;
    ensureIds(f.sketch);
    f.frame = frame;
    f.sketchLabel = label;
    f.distance = distance;
    f.reverse = reverse;
    f.end = throughAll && op == FeatureOp::Cut ? ExtrudeEnd::ThroughAll : ExtrudeEnd::Blind;
    return f;
}

ExtrudeSide side1Of(const Feature& f) {
    ExtrudeSide s;
    s.end = f.end;
    s.distance = f.distance;
    s.upTo = f.upTo;
    s.upToOffset = f.upToOffset;
    s.upToLabel = f.upToLabel;
    return s;
}

void setSide1(Feature& f, const ExtrudeSide& s) {
    f.end = s.end;
    f.distance = s.distance;
    f.upTo = s.upTo;
    f.upToOffset = s.upToOffset;
    f.upToLabel = s.upToLabel;
}

bool usesExtendedExtrude(const Feature& f) {
    return f.kind == FeatureKind::Extrude && (f.end == ExtrudeEnd::MidPlane || f.end == ExtrudeEnd::UpToPlane || f.twoSided);
}

namespace {
IoResult featureSolidImpl(const Feature& f, const TopoDS_Shape& current, TopoDS_Shape& out);
}

IoResult featureSolid(const Feature& f, const TopoDS_Shape& current, TopoDS_Shape& out) {
    IoResult r = featureSolidImpl(f, current, out);
    // Fonction pas encore nommée (dialogue de création) : message sans le « nom » vide en tête.
    const std::string empty = "«  » : ";
    if (!r.ok && f.name.empty() && r.message.rfind(empty, 0) == 0) {
        r.message.erase(0, empty.size());
        if (!r.message.empty() && r.message[0] >= 'a' && r.message[0] <= 'z') r.message[0] = char(r.message[0] - 'a' + 'A');
    }
    return r;
}

namespace {
IoResult featureSolidImpl(const Feature& f, const TopoDS_Shape& current, TopoDS_Shape& out) {
    try {
        switch (f.kind) {
        case FeatureKind::Move:
            if (current.IsNull()) return fail("« " + f.name + " » : rien à déplacer.");
            out = translated(current, f.mx, f.my, f.mz);
            return ok();
        case FeatureKind::Fillet:
        case FeatureKind::Chamfer: {
            if (current.IsNull()) return fail("« " + f.name + " » : pas de pièce à arrondir.");
            int missing = 0;
            const std::vector<TopoDS_Edge> edges = findEdges(current, f.edges, &missing);
            if (missing > 0)
                return fail("« " + f.name + " » : " + std::to_string(missing) + " arête(s) introuvable(s) après la modification en amont "
                            "(l'arête a bougé ou changé de longueur). Supprimez la fonction ou refaites-la sur les nouvelles arêtes.");
            IoResult r = f.kind == FeatureKind::Fillet ? filletEdges(current, edges, f.radius, out) : chamferEdges(current, edges, f.distance, out);
            if (!r.ok) r.message = "« " + f.name + " » : " + r.message;
            return r;
        }
        case FeatureKind::Base:
        case FeatureKind::Frozen:
            if (f.shape.IsNull()) return fail("« " + f.name + " » : forme absente.");
            out = f.shape;
            return ok();
        case FeatureKind::Box:
            if (!(f.sx > 0 && f.sy > 0 && f.sz > 0)) return fail("« " + f.name + " » : dimensions positives attendues.");
            out = BRepPrimAPI_MakeBox(f.sx, f.sy, f.sz).Shape();
            return ok();
        case FeatureKind::Cylinder:
            if (!(f.radius > 0 && f.height > 0)) return fail("« " + f.name + " » : rayon et hauteur positifs attendus.");
            out = BRepPrimAPI_MakeCylinder(f.radius, f.height).Shape();
            return ok();
        case FeatureKind::Extrude: {
            ProfileResult profile;
            if (IoResult r = profileOf(f.sketch, 0, profile); !r.ok) return fail("« " + f.name + " » : " + r.message);
            IoResult r = extrudeFeature(f, current, profile, out);
            if (!r.ok) r.message = "« " + f.name + " » : " + r.message;
            return r;
        }
        case FeatureKind::Revolve: {
            const Entity2D* axis = entityById(f.sketch, f.axisId);
            if (!axis || axis->kind != EntityKind::Line)
                return fail("« " + f.name + " » : la ligne d'axe a disparu de l'esquisse (choisissez de nouveau l'axe).");
            ProfileResult profile;
            if (IoResult r = profileOf(f.sketch, f.axisId, profile); !r.ok) return fail("« " + f.name + " » : " + r.message);
            TopoDS_Shape solid;
            if (IoResult r = revolve(profile, axis->a, axis->b, f.angle, solid); !r.ok) return fail("« " + f.name + " » : " + r.message);
            out = placeOnFrame(solid, f.frame);
            return ok();
        }
        }
    } catch (const Standard_Failure& e) {
        return fail("« " + f.name + " » : erreur OpenCASCADE (" + std::string(e.GetMessageString() ? e.GetMessageString() : "?") + ").");
    }
    return fail("Fonction inconnue.");
}
} // namespace

IoResult rebuildPart(const std::vector<Feature>& history, TopoDS_Shape& out, size_t* failedAt) {
    TopoDS_Shape current;
    for (size_t i = 0; i < history.size(); ++i) {
        const Feature& f = history[i];
        TopoDS_Shape solid;
        IoResult r = featureSolid(f, current, solid);
        if (r.ok) {
            // Première fonction : crée le corps. Forme figée (modification directe) : remplace tout.
            if (current.IsNull() || f.kind == FeatureKind::Frozen || f.kind == FeatureKind::Base || f.kind == FeatureKind::Move ||
                f.kind == FeatureKind::Fillet || f.kind == FeatureKind::Chamfer) {
                current = solid;
            } else {
                TopoDS_Shape combined;
                r = combine(current, solid, f.op == FeatureOp::Cut ? BoolOp::Cut : BoolOp::Fuse, combined);
                if (r.ok) current = combined;
                else r.message = "« " + f.name + " » : " + r.message;
            }
        }
        if (!r.ok) {
            if (failedAt) *failedAt = i;
            return r;
        }
    }
    if (current.IsNull()) return fail("Historique vide.");
    out = current;
    return ok();
}

} // namespace cao::geom
