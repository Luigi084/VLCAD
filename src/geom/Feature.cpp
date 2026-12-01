#include "Feature.h"

#include <cmath>

#include <TopLoc_Location.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <gp_Trsf.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <Standard_Failure.hxx>

#include "Boolean.h"
#include "NumFormat.h"
#include "Profile.h"
#include "Projection.h"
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
    case FeatureKind::Extrude:
        return f.name + " — " + (f.throughAll ? std::string("à travers tout") : mm(f.distance) + " mm") + (f.reverse ? ", inversée" : "");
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
    f.throughAll = throughAll && op == FeatureOp::Cut;
    return f;
}

IoResult featureSolid(const Feature& f, const TopoDS_Shape& current, TopoDS_Shape& out) {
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
            double distance = f.distance;
            if (f.op == FeatureOp::Cut && f.throughAll) {
                if (current.IsNull()) return fail("« " + f.name + " » : rien à traverser.");
                const ShapeProps p = computeProps(current);
                const double dx = p.xmax - p.xmin, dy = p.ymax - p.ymin, dz = p.zmax - p.zmin;
                // Assez long depuis n'importe quel plan : diagonale + distance du plan au centre de la pièce.
                const double cx = 0.5 * (p.xmin + p.xmax), cy = 0.5 * (p.ymin + p.ymax), cz = 0.5 * (p.zmin + p.zmax);
                const double toCenter = std::sqrt((cx - f.frame.ox) * (cx - f.frame.ox) + (cy - f.frame.oy) * (cy - f.frame.oy) +
                                                  (cz - f.frame.oz) * (cz - f.frame.oz));
                distance = std::sqrt(dx * dx + dy * dy + dz * dz) * 1.1 + toCenter + 1.0;
            }
            if (!(distance > 0)) return fail("« " + f.name + " » : distance positive attendue.");
            // Sens normal : vers l'extérieur ; un enlèvement part vers l'intérieur de la matière.
            const double signedDistance = (f.op == FeatureOp::Cut ? -distance : distance) * (f.reverse ? -1.0 : 1.0);
            TopoDS_Shape tool;
            if (IoResult r = extrude(profile, signedDistance, tool); !r.ok) return fail("« " + f.name + " » : " + r.message);
            out = placeOnFrame(tool, f.frame);
            return ok();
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
