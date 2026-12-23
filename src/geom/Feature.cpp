#include "Feature.h"

#include <map>
#include "geom/Text.h"

#include <cmath>

#include <TopLoc_Location.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <gp_Trsf.hxx>
#include <gp_Quaternion.hxx>
#include <gp_Vec.hxx>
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
#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepGProp.hxx>
#include <BRepTools.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <GeomAdaptor_Surface.hxx>
#include <GeomLib.hxx>
#include <Geom_BoundedSurface.hxx>
#include <Geom_ConicalSurface.hxx>
#include <Geom_RectangularTrimmedSurface.hxx>
#include <Geom_Surface.hxx>
#include <Precision.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>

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

// Profil d'une esquisse sans les arêtes cachées d'une projection, la géométrie de construction ni l'entité « skip ».
// Révolution (closeAxis) : un demi-profil ouvert contre l'axe est refermé le long de l'axe.
IoResult profileOf(const Drawing& sketch, unsigned skipId, ProfileResult& profile, const Entity2D* closeAxis = nullptr) {
    Drawing d;
    for (const Entity2D& e : sketch.entities)
        if (e.layer != kHiddenLayer && !isConstruction(e) && (skipId == 0 || e.id != skipId)) d.entities.push_back(e);
    if (d.entities.empty()) return fail(tr("L'esquisse est vide."));
    if (closeAxis) closeOnAxis(d, closeAxis->a, closeAxis->b);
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
    TopoDS_Face face;   // « jusqu'à une face » : face visée (le plan n'est alors pas utilisé)
    gp_Vec dir;         // sens de la direction concernée
    std::string name;
};

// Face prolongée bien au-delà de ses bords (surface sous-jacente, sur « extra » mm de chaque côté), pour que
// l'extrusion la rencontre même si la face réelle est plus petite que le profil (comme SolidWorks).
TopoDS_Face extendedFace(const TopoDS_Face& face, double extra) {
    Handle(Geom_Surface) s = BRep_Tool::Surface(face);
    if (auto t = Handle(Geom_RectangularTrimmedSurface)::DownCast(s)) s = t->BasisSurface();
    double u0, u1, v0, v1;
    BRepTools::UVBounds(face, u0, u1, v0, v1);
    double U0, U1, V0, V1;
    s->Bounds(U0, U1, V0, V1);
    const bool infU = Precision::IsInfinite(U0) || Precision::IsInfinite(U1);
    const bool infV = Precision::IsInfinite(V0) || Precision::IsInfinite(V1);
    if (auto b = Handle(Geom_BoundedSurface)::DownCast(s)) {
        // Surface libre (BSpline…) : prolongée en tangence de chaque côté.
        Handle(Geom_BoundedSurface) e = b;
        for (int dirU = 0; dirU < 2; ++dirU)
            for (int after = 0; after < 2; ++after) GeomLib::ExtendSurfByLength(e, extra, 1, dirU == 1, after == 1);
        e->Bounds(u0, u1, v0, v1);
        return BRepBuilderAPI_MakeFace(e, u0, u1, v0, v1, Precision::Confusion()).Face();
    }
    // Directions périodiques : tour complet ; directions infinies (plan, génératrice de cylindre…) : prolongées.
    if (s->IsUPeriodic()) { u0 = U0; u1 = U0 + s->UPeriod(); }
    else if (infU) { u0 -= extra; u1 += extra; }
    if (s->IsVPeriodic()) { v0 = V0; v1 = V0 + s->VPeriod(); }
    else if (infV) { v0 -= extra; v1 += extra; }
    else { v0 = V0; v1 = V1; }   // sphère : de pôle à pôle
    if (auto c = Handle(Geom_ConicalSurface)::DownCast(s)) {
        // Cône : pas au-delà du sommet (la surface se recouperait).
        const double apex = -c->RefRadius() / std::sin(c->SemiAngle());
        if (apex < 0) v0 = std::max(v0, apex + 1e-6);
        else v1 = std::min(v1, apex - 1e-6);
    }
    return BRepBuilderAPI_MakeFace(s, u0, u1, v0, v1, Precision::Confusion()).Face();
}

// Un point intérieur de chaque face du profil (repère local, z = 0).
std::vector<gp_Pnt> interiorPoints(const ProfileResult& profile) {
    std::vector<gp_Pnt> pts;
    for (const TopoDS_Face& f : profile.faces) {
        GProp_GProps g;
        BRepGProp::SurfaceProperties(f, g);
        gp_Pnt c = g.CentreOfMass();
        Bnd_Box b;
        BRepBndLib::Add(f, b);
        double x0, y0, z0, x1, y1, z1;
        b.Get(x0, y0, z0, x1, y1, z1);
        bool found = BRepClass_FaceClassifier(f, c, 1e-7).State() == TopAbs_IN;
        // Centre hors de la face (anneau, forme en U) : grille de plus en plus fine.
        for (int n = 4; !found && n <= 64; n *= 2)
            for (int i = 1; i < n && !found; ++i)
                for (int j = 1; j < n && !found; ++j) {
                    const gp_Pnt p(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * j / n, 0.0);
                    if (BRepClass_FaceClassifier(f, p, 1e-7).State() == TopAbs_IN) { c = p; found = true; }
                }
        if (found) pts.push_back(c);
    }
    return pts;
}

double volumeOf(const TopoDS_Shape& s) {
    GProp_GProps g;
    BRepGProp::VolumeProperties(s, g);
    return std::abs(g.Mass());
}

// Repère local de l'esquisse -> espace.
gp_Trsf placeTrsf(const Frame3& f) {
    const gp_Ax3 target(gp_Pnt(f.ox, f.oy, f.oz), gp_Dir(f.nx, f.ny, f.nz), gp_Dir(f.xx, f.xy, f.xz));
    gp_Trsf toLocal;
    toLocal.SetTransformation(target);
    return toLocal.Inverted();
}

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
                    const Bnd_Box& profileBox, const std::string& which, double& len, std::optional<CutPlane>& cp) {
    switch (sd.end) {
    case ExtrudeEnd::Blind:
        if (!(sd.distance > 0)) return fail(trf("distance positive attendue (%1).", {which}));
        len = sd.distance;
        return ok();
    case ExtrudeEnd::ThroughAll:
        if (!cut) return fail(tr("« à travers tout » ne sert qu'aux enlèvements de matière."));
        if (current.IsNull()) return fail(tr("rien à traverser."));
        len = throughLength(current, frame);
        return ok();
    case ExtrudeEnd::MidPlane:
        return fail(trf("« plan milieu » n'est possible que pour la 1re direction (%1).", {which}));
    case ExtrudeEnd::UpToPlane: {
        Frame3 t = sd.upTo;
        if (!normalizeFrame(t)) return fail(tr("plan visé invalide."));
        const gp_Vec np(t.nx, t.ny, t.nz);
        gp_Pnt p0(t.ox, t.oy, t.oz);
        double x0, y0, z0, x1, y1, z1;
        profileBox.Get(x0, y0, z0, x1, y1, z1);
        const gp_Pnt c(0.5 * (x0 + x1), 0.5 * (y0 + y1), 0.5 * (z0 + z1));
        const double h = gp_Vec(p0, c).Dot(np);
        const std::string name = sd.upToLabel.empty() ? tr("le plan visé") : sd.upToLabel;
        if (std::abs(h) < 1e-6) return fail(trf("l'esquisse est sur %1 : rien à extruder jusqu'à lui.", {name}));
        const double sgn = h > 0 ? 1.0 : -1.0;
        const double k = dir.Dot(np);
        if (std::abs(k) < 1e-9) return fail(trf("%1 est parallèle à la direction d'extrusion (%2) : il n'est jamais atteint.", {name, which}));
        if (sgn * k > 0)
            return fail(trf("%1 n'est pas du côté de la %2 : cochez « Sens inverse » (ou choisissez un plan de l'autre côté).",
                            {name, which}));
        p0.Translate(np * (sgn * sd.upToOffset));
        if (gp_Vec(p0, c).Dot(np) * sgn < 1e-6) return fail(trf("le décalage dépasse la distance entre l'esquisse et %1.", {name}));
        // Assez long pour que tout le profil atteigne le plan (plan incliné : coins les plus éloignés).
        double reach = 0;
        for (double x : {x0, x1})
            for (double y : {y0, y1})
                for (double z : {z0, z1}) reach = std::max(reach, -gp_Vec(p0, gp_Pnt(x, y, z)).Dot(np) / k);
        if (!(reach > 1e-6)) return fail(trf("%1 n'est pas devant l'esquisse (%2).", {name, which}));
        len = reach * 1.01 + 1.0;
        cp = CutPlane{p0, np * -sgn, {}, dir, name};
        return ok();
    }
    case ExtrudeEnd::UpToFace: {
        if (sd.upToFace.IsNull() || sd.upToFace.ShapeType() != TopAbs_FACE) return fail(tr("face visée absente."));
        // Longueur : assez pour traverser la face visée et le profil, quelle que soit leur position.
        Bnd_Box all = profileBox;
        BRepBndLib::Add(sd.upToFace, all);
        double x0, y0, z0, x1, y1, z1;
        all.Get(x0, y0, z0, x1, y1, z1);
        len = 2.0 * gp_Pnt(x0, y0, z0).Distance(gp_Pnt(x1, y1, z1)) + 10.0;
        cp = CutPlane{{}, {}, TopoDS::Face(sd.upToFace), dir, sd.upToLabel.empty() ? tr("la face visée") : sd.upToLabel};
        return ok();
    }
    }
    return fail(tr("condition de fin inconnue."));
}

// Extrusion (outil placé dans l'espace) selon les conditions de fin des deux directions.
IoResult extrudeFeature(const Feature& f, const TopoDS_Shape& current, const ProfileResult& profile, TopoDS_Shape& out) {
    Frame3 fr = f.frame;
    if (!normalizeFrame(fr)) return fail(tr("repère d'esquisse invalide."));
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
    if (pbox.IsVoid()) return fail(tr("profil vide."));
    double a = 0, b = 0;   // étendues de la 1re et de la 2e direction
    std::optional<CutPlane> c1, c2;
    if (f.end == ExtrudeEnd::MidPlane) {
        if (!(f.distance > 0)) return fail(tr("distance positive attendue."));
        a = b = 0.5 * f.distance;
    } else {
        if (IoResult r = sideExtent(side1Of(f), cut, current, fr, n * s1, pbox, tr("1re direction"), a, c1); !r.ok) return r;
        if (f.twoSided)
            if (IoResult r = sideExtent(f.side2, cut, current, fr, n * -s1, pbox, tr("2e direction"), b, c2); !r.ok) return r;
    }
    // Prisme d'un seul tenant de zmin à zmax (repère local, z = normale du plan d'esquisse).
    const double zmin = s1 > 0 ? -b : -a, zmax = s1 > 0 ? a : b;
    TopoDS_Shape tool;
    if (IoResult r = extrude(profile, zmax - zmin, tool); !r.ok) return r;
    tool = placeShifted(tool, fr, zmin);
    // « Jusqu'au plan » : ce qui dépasse le plan visé est retiré par une dalle épaisse posée sur ce plan.
    const std::vector<gp_Pnt> inside = interiorPoints(profile);
    for (const std::optional<CutPlane>& cp : {c1, c2}) {
        if (!cp) continue;
        if (!cp->face.IsNull()) {
            // « Jusqu'à une face » : l'outil est découpé par la face prolongée ; on garde les morceaux qui partent
            // de l'esquisse dans cette direction (ceux qui contiennent un point du profil, un peu en avant).
            Bnd_Box tb;
            BRepBndLib::Add(tool, tb);
            const double diag = std::sqrt(tb.SquareExtent());
            BRepAlgoAPI_Splitter sp;
            TopTools_ListOfShape args, tools;
            args.Append(tool);
            tools.Append(extendedFace(cp->face, 2.0 * diag + 10.0));
            sp.SetArguments(args);
            sp.SetTools(tools);
            sp.Build();
            if (!sp.IsDone()) return fail(trf("découpe par %1 impossible.", {cp->name}));
            const gp_Vec step = cp->dir.Normalized() * std::min(0.01, 1e-4 * diag);
            BRep_Builder bb;
            TopoDS_Compound kept;
            bb.MakeCompound(kept);
            int pieces = 0, keptCount = 0;
            bool removedAhead = false;   // un morceau retiré est bien en avant de l'esquisse dans cette direction
            const gp_Pnt origin(fr.ox, fr.oy, fr.oz);
            for (TopExp_Explorer ex(sp.Shape(), TopAbs_SOLID); ex.More(); ex.Next()) {
                ++pieces;
                bool keep = false;
                for (const gp_Pnt& p : inside) {
                    const gp_Pnt w = gp_Pnt(p.X(), p.Y(), 0.0).Transformed(placeTrsf(fr)).Translated(step);
                    BRepClass3d_SolidClassifier cl(ex.Current(), w, 1e-7);
                    keep = keep || cl.State() == TopAbs_IN;
                }
                if (keep) {
                    bb.Add(kept, ex.Current());
                    ++keptCount;
                } else {
                    GProp_GProps g;
                    BRepGProp::VolumeProperties(ex.Current(), g);
                    removedAhead = removedAhead || gp_Vec(origin, g.CentreOfMass()).Dot(cp->dir) > 0;
                }
            }
            const double before = volumeOf(tool), after = keptCount ? volumeOf(kept) : 0.0;
            if (pieces < 2 || keptCount == 0 || !removedAhead || after > before * (1 - 1e-9))
                return fail(trf("%1 n'est pas atteinte dans ce sens : cochez « Sens inverse » ou choisissez une autre face.", {cp->name}));
            tool = keptCount == 1 ? TopoDS_Shape(TopExp_Explorer(kept, TopAbs_SOLID).Current()) : TopoDS_Shape(kept);
            continue;
        }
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
        if (IoResult r = combine(tool, slab, BoolOp::Cut, trimmed); !r.ok) return fail(trf("arrêt sur le plan visé impossible (%1).", {r.message}));
        tool = trimmed;
    }
    out = tool;
    return ok();
}

} // namespace

bool isParametric(FeatureKind k) { return k != FeatureKind::Base && k != FeatureKind::Frozen; }

bool isPatternable(FeatureKind k) {
    return k == FeatureKind::Extrude || k == FeatureKind::Revolve || k == FeatureKind::Box || k == FeatureKind::Cylinder || k == FeatureKind::Sweep ||
           k == FeatureKind::Hole || k == FeatureKind::Thread || k == FeatureKind::LinearPattern || k == FeatureKind::CircularPattern || k == FeatureKind::Mirror;
}

std::vector<FeatureParam> featureParams(Feature& f) {
    switch (f.kind) {
    case FeatureKind::Extrude: {
        std::vector<FeatureParam> p{{"distance", GT_NOOP("Distance"), &f.distance}};
        if (f.twoSided) p.push_back({"distance2", GT_NOOP("Distance (2e direction)"), &f.side2.distance});
        return p;
    }
    case FeatureKind::Revolve: return {{"angle", GT_NOOP("Angle"), &f.angle, true}};
    case FeatureKind::Box:
        return {{"sx", GT_NOOP("Longueur (X)"), &f.sx}, {"sy", GT_NOOP("Largeur (Y)"), &f.sy}, {"sz", GT_NOOP("Hauteur (Z)"), &f.sz}};
    case FeatureKind::Cylinder: return {{"radius", GT_NOOP("Rayon"), &f.radius}, {"height", GT_NOOP("Hauteur"), &f.height}};
    case FeatureKind::Fillet: return {{"radius", GT_NOOP("Rayon du congé"), &f.radius}};
    case FeatureKind::Chamfer: return {{"distance", GT_NOOP("Distance du chanfrein"), &f.distance}};
    case FeatureKind::Move:
        return {{"mx", GT_NOOP("Déplacement X"), &f.mx}, {"my", GT_NOOP("Déplacement Y"), &f.my}, {"mz", GT_NOOP("Déplacement Z"), &f.mz}};
    case FeatureKind::Shell: return {{"thickness", GT_NOOP("Épaisseur"), &f.distance}};
    case FeatureKind::LinearPattern: {
        std::vector<FeatureParam> p{{"spacing", GT_NOOP("Pas"), &f.distance}};
        if (f.twoSided) p.push_back({"spacing2", GT_NOOP("Pas (2e direction)"), &f.side2.distance});
        return p;
    }
    case FeatureKind::CircularPattern: return {{"angle", GT_NOOP("Angle"), &f.angle, true}};
    case FeatureKind::Hole: {
        std::vector<FeatureParam> p{{"diameter", GT_NOOP("Diamètre de perçage"), &f.hole.diameter}};
        if (!f.hole.through) p.push_back({"depth", GT_NOOP("Profondeur"), &f.hole.depth});
        return p;
    }
    case FeatureKind::Thread:
        return {{"length", GT_NOOP("Longueur filetée"), &f.thread.length}, {"pitch", GT_NOOP("Pas"), &f.thread.pitch}};
    case FeatureKind::SheetMetal:
        return {{"thickness", GT_NOOP("Épaisseur"), &f.sheet.thickness}, {"radius", GT_NOOP("Rayon de pliage"), &f.sheet.radius}};
    default: return {};
    }
}

int* featureCount(Feature& f, const std::string& key) {
    if (f.kind != FeatureKind::LinearPattern && f.kind != FeatureKind::CircularPattern) return nullptr;
    if (key == "count") return &f.count1;
    if (key == "count2" && f.kind == FeatureKind::LinearPattern && f.twoSided) return &f.count2;
    return nullptr;
}

void ensureFeatureIds(std::vector<Feature>& history) {
    unsigned next = 1;
    for (const Feature& f : history) next = std::max(next, f.id + 1);
    std::vector<unsigned> seen;
    for (Feature& f : history) {
        if (f.id == 0 || std::find(seen.begin(), seen.end(), f.id) != seen.end()) f.id = next++;
        seen.push_back(f.id);
    }
}

int featureIndexById(const std::vector<Feature>& history, unsigned id) {
    for (size_t i = 0; i < history.size(); ++i)
        if (history[i].id == id) return int(i);
    return -1;
}

std::vector<size_t> dropSourceId(std::vector<Feature>& history, unsigned id) {
    std::vector<size_t> empty;
    for (size_t i = 0; i < history.size(); ++i) {
        Feature& f = history[i];
        if (f.kind != FeatureKind::LinearPattern && f.kind != FeatureKind::CircularPattern && f.kind != FeatureKind::Mirror) continue;
        if (f.wholeBody) continue;
        const auto before = f.sources.size();
        f.sources.erase(std::remove(f.sources.begin(), f.sources.end(), id), f.sources.end());
        if (f.sources.empty() && before > 0) empty.push_back(i);
    }
    return empty;
}

TopoDS_Shape rigidMoved(const TopoDS_Shape& s, const gp_Trsf& t) {
    if (s.IsNull()) return s;
    return s.Moved(TopLoc_Location(t));
}

gp_Trsf moveTransform(const Feature& f) {
    gp_Trsf t;
    const double* r = f.rot;
    t.SetValues(r[0], r[1], r[2], f.mx, r[3], r[4], r[5], f.my, r[6], r[7], r[8], f.mz);
    return t;
}

void setMoveTransform(Feature& f, const gp_Trsf& t) {
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            double v = t.Value(i + 1, j + 1);
            if (std::abs(v) < 1e-12) v = 0;
            if (std::abs(v - 1) < 1e-12) v = 1;
            if (std::abs(v + 1) < 1e-12) v = -1;
            f.rot[i * 3 + j] = v;
        }
    double* m[3] = {&f.mx, &f.my, &f.mz};
    for (int i = 0; i < 3; ++i) {
        const double v = t.Value(i + 1, 4);
        *m[i] = std::abs(v) < 1e-9 ? 0 : v;
    }
}

bool moveHasRotation(const Feature& f) {
    static const double id[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    for (int k = 0; k < 9; ++k)
        if (std::abs(f.rot[k] - id[k]) > 1e-12) return true;
    return false;
}

void appendRigidMove(std::vector<Feature>& h, const gp_Trsf& t, const std::string& name) {
    if (!h.empty() && h.back().kind == FeatureKind::Move) {
        Feature& last = h.back();
        gp_Trsf total = t;
        total.Multiply(moveTransform(last));   // d'abord l'ancien déplacement, puis le nouveau
        setMoveTransform(last, total);
        if (!moveHasRotation(last) && last.mx == 0 && last.my == 0 && last.mz == 0) h.pop_back();   // retour au départ
        return;
    }
    Feature mv;
    mv.kind = FeatureKind::Move;
    mv.op = FeatureOp::Add;
    mv.name = name;
    setMoveTransform(mv, t);
    if (!moveHasRotation(mv) && mv.mx == 0 && mv.my == 0 && mv.mz == 0) return;
    h.push_back(mv);
}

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
    case FeatureKind::Frozen: return trf("%1 (figée)", {f.name});
    case FeatureKind::Extrude: {
        auto sideText = [](const ExtrudeSide& sd) {
            switch (sd.end) {
            case ExtrudeEnd::Blind: return mm(sd.distance) + " mm";
            case ExtrudeEnd::ThroughAll: return tr("à travers tout");
            case ExtrudeEnd::MidPlane: return trf("plan milieu %1 mm", {mm(sd.distance)});
            case ExtrudeEnd::UpToFace: return trf("jusqu'à %1", {sd.upToLabel.empty() ? tr("une face") : sd.upToLabel});
            case ExtrudeEnd::UpToPlane:
                return trf("jusqu'à %1", {sd.upToLabel.empty() ? tr("un plan") : sd.upToLabel}) +
                       (std::abs(sd.upToOffset) > 1e-12 ? trf(" (décalage %1 mm)", {mm(sd.upToOffset)}) : std::string());
            }
            return std::string();
        };
        std::string t = f.name + " — " + sideText(side1Of(f)) + (f.reverse ? tr(", inversée") : "");
        if (f.twoSided && f.end != ExtrudeEnd::MidPlane) t += trf(" ; 2e direction : %1", {sideText(f.side2)});
        return t;
    }
    case FeatureKind::Revolve: return f.name + " — " + mm(f.angle) + "°";
    case FeatureKind::Box: return f.name + " — " + mm(f.sx) + " x " + mm(f.sy) + " x " + mm(f.sz) + " mm";
    case FeatureKind::Cylinder: return f.name + " — R " + mm(f.radius) + " x " + mm(f.height) + " mm";
    case FeatureKind::Fillet:
        return f.name + " — R " + mm(f.radius) + " mm, " + std::to_string(f.edges.size()) + (f.edges.size() > 1 ? tr(" arêtes") : tr(" arête"));
    case FeatureKind::Chamfer:
        return f.name + " — " + mm(f.distance) + " mm, " + std::to_string(f.edges.size()) + (f.edges.size() > 1 ? tr(" arêtes") : tr(" arête"));
    case FeatureKind::Shell:
        return f.name + " — " + mm(f.distance) + " mm" + (f.reverse ? tr(", vers l'extérieur") : std::string()) +
               (f.faces.empty() ? tr(", fermée") : trf(", %1 face(s) ouverte(s)", {std::to_string(f.faces.size())}));
    case FeatureKind::LinearPattern: {
        std::string t = f.name + " — " + std::to_string(f.count1) + " x " + mm(f.distance) + " mm";
        if (f.twoSided) t += " ; " + std::to_string(f.count2) + " x " + mm(f.side2.distance) + " mm";
        return t;
    }
    case FeatureKind::CircularPattern:
        return f.name + " — " + std::to_string(f.count1) + " x " + mm(f.angle) + "°" + (f.equalSpacing ? tr(" (réparties)") : std::string());
    case FeatureKind::Mirror:
        return f.name + " — " + f.sketchLabel + (f.wholeBody ? tr(", toute la pièce") : std::string());
    case FeatureKind::Sweep:
        return trf("%1 — le long de %2", {f.name, f.pathLabel.empty() ? tr("un chemin") : f.pathLabel});
    case FeatureKind::Hole: {
        const size_t n = holeCenters(f.sketch).size();
        return f.name + " — " + holeDescription(f.hole) + (n > 1 ? " — " + std::to_string(n) + " x" : std::string());
    }
    case FeatureKind::Thread: {
        std::string t = f.name + " — " + threadDesignation(f.thread.diameter, f.thread.pitch) + ", " +
                        (f.end == ExtrudeEnd::ThroughAll ? tr("sur toute la longueur") : mm(f.thread.length) + " mm");
        if (f.thread.leftHand) t += tr(", à gauche");
        return t;
    }
    case FeatureKind::SheetMetal:
    {
        size_t bends = 0;   // rabats sur un rabat compris (bêta 0.15)
        for (const SheetFlange& g : f.sheet.flanges) bends += 1 + g.next.size();
        return trf("%1 — %2 mm, R %3, %4 pli(s)", {f.name, mm(f.sheet.thickness), mm(f.sheet.radius), std::to_string(bends)});
    }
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
        std::string s = f.name + " — " + (t.empty() ? std::string("0") : t) + " mm";
        if (moveHasRotation(f)) {
            gp_Vec axis;
            double angle = 0;
            moveTransform(f).GetRotation().GetVectorAndAngle(axis, angle);
            s += trf(", rotation %1° autour de (%2 ; %3 ; %4)", {mm(angle * 180.0 / 3.14159265358979323846), fixedNumber(axis.X(), 3),
                                                                fixedNumber(axis.Y(), 3), fixedNumber(axis.Z(), 3)});
        }
        return s;
    }
    }
    return f.name;
}

void setThreadPlacement(Feature& f, const ThreadPlacement& p) {
    f.axisX = p.start.X(); f.axisY = p.start.Y(); f.axisZ = p.start.Z();
    f.dir1x = p.dir.X(); f.dir1y = p.dir.Y(); f.dir1z = p.dir.Z();
    f.thread.internal = p.internal;
    f.distance = p.available;
    f.reverse = p.farOpen;
    f.radius = p.faceDiameter / 2.0;
}

double threadWholeLength(const Feature& f) { return f.distance + (f.reverse ? f.thread.pitch : 0.0); }

IoResult threadFeatureOn(const TopoDS_Shape& part, const TopoDS_Face& face, bool otherEnd, Feature& f) {
    ThreadPlacement p;
    if (IoResult r = threadPlacement(part, face, otherEnd, p); !r.ok) return r;
    f = Feature{};
    f.kind = FeatureKind::Thread;
    f.op = FeatureOp::Cut;
    setThreadPlacement(f, p);
    double d = 0, pitch = 0;
    if (suggestThread(p.faceDiameter, p.internal, d, pitch)) {
        f.thread.diameter = d;
        f.thread.pitch = pitch;
    } else {   // rien de normalisé : Ø de l'arbre, ou foret + 1 mm ; pas ≈ 0,15·d au quart de mm
        f.thread.diameter = p.internal ? std::round(p.faceDiameter + 1.0) : p.faceDiameter;
        f.thread.pitch = std::max(0.25, std::min(6.0, std::round(f.thread.diameter * 0.15 * 4.0) / 4.0));
    }
    f.thread.length = std::min(p.available, (p.internal ? 1.5 : 2.0) * f.thread.diameter);
    f.end = p.internal && p.farOpen ? ExtrudeEnd::ThroughAll : ExtrudeEnd::Blind;
    if (f.end == ExtrudeEnd::ThroughAll) f.thread.length = threadWholeLength(f);
    return ok();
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
    s.upToFace = f.upToFace;
    return s;
}

void setSide1(Feature& f, const ExtrudeSide& s) {
    f.end = s.end;
    f.distance = s.distance;
    f.upTo = s.upTo;
    f.upToOffset = s.upToOffset;
    f.upToLabel = s.upToLabel;
    f.upToFace = s.upToFace;
}

bool usesUpToFace(const Feature& f) {
    return f.kind == FeatureKind::Extrude && (f.end == ExtrudeEnd::UpToFace || (f.twoSided && f.side2.end == ExtrudeEnd::UpToFace));
}

bool usesExtendedExtrude(const Feature& f) {
    return f.kind == FeatureKind::Extrude &&
           (f.end == ExtrudeEnd::MidPlane || f.end == ExtrudeEnd::UpToPlane || f.end == ExtrudeEnd::UpToFace || f.twoSided);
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
            if (current.IsNull()) return fail(trf("« %1 » : rien à déplacer.", {f.name}));
            out = moveHasRotation(f) ? rigidMoved(current, moveTransform(f)) : translated(current, f.mx, f.my, f.mz);
            return ok();
        case FeatureKind::Fillet:
        case FeatureKind::Chamfer: {
            if (current.IsNull()) return fail(trf("« %1 » : pas de pièce à arrondir.", {f.name}));
            int missing = 0;
            const std::vector<TopoDS_Edge> edges = findEdges(current, f.edges, &missing);
            if (missing > 0)
                return fail(trf("« %1 » : %2 arête(s) introuvable(s) après la modification en amont "
                                "(l'arête a bougé ou changé de longueur). Supprimez la fonction ou refaites-la sur les nouvelles arêtes.",
                                {f.name, std::to_string(missing)}));
            IoResult r = f.kind == FeatureKind::Fillet ? filletEdges(current, edges, f.radius, out) : chamferEdges(current, edges, f.distance, out);
            if (!r.ok) r.message = trf("« %1 » : %2", {f.name, r.message});
            return r;
        }
        case FeatureKind::Shell: {
            if (current.IsNull()) return fail(trf("« %1 » : pas de pièce à évider.", {f.name}));
            int missing = 0;
            const std::vector<TopoDS_Face> faces = findFaces(current, f.faces, &missing);
            if (missing > 0)
                return fail(trf("« %1 » : %2 face(s) introuvable(s) après la modification en amont. Modifiez la coque et "
                                "choisissez de nouveau les faces à retirer.",
                                {f.name, std::to_string(missing)}));
            IoResult r = shellSolid(current, faces, f.distance, f.reverse, out);
            if (!r.ok) r.message = trf("« %1 » : %2", {f.name, r.message});
            return r;
        }
        case FeatureKind::Sweep: {
            ProfileResult profile;
            if (IoResult r = profileOf(f.sketch, 0, profile); !r.ok) return fail(trf("« %1 » : profil : %2", {f.name, r.message}));
            SweepPathInfo path;
            if (IoResult r = sweepPath(f.path, f.pathFrame, path); !r.ok) return fail(trf("« %1 » : %2", {f.name, r.message}));
            // Profil dessiné au départ du chemin, perpendiculaire (cas courant) : il doit tenir dans le plus petit rayon
            // d'arc, sinon il se recouperait dans le virage (OpenCASCADE ne le signale pas toujours).
            const gp_Dir n(f.frame.nx, f.frame.ny, f.frame.nz);
            if (path.minArcRadius > 0 && n.IsParallel(path.tangent, 1e-6) &&
                path.start.Distance(gp_Pnt(f.frame.ox, f.frame.oy, f.frame.oz)) < 1e-6) {
                Drawing pd;
                for (const Entity2D& e : f.sketch.entities)
                    if (e.layer != kHiddenLayer) pd.entities.push_back(e);
                const Bounds2D bb = boundsOf(pd);
                const double half = bb.valid ? std::max(std::abs(bb.ymin), std::abs(bb.ymax)) : 0;
                if (half >= path.minArcRadius - 1e-6)
                    return fail(trf("« %1 » : le profil (%2 mm de part et d'autre du chemin) ne tient pas dans le plus petit arc du "
                                    "chemin (R %3) : agrandissez l'arc ou réduisez le profil.",
                                    {f.name, mm(half), mm(path.minArcRadius)}));
            }
            std::vector<TopoDS_Face> faces;
            for (const TopoDS_Face& face : profile.faces) faces.push_back(TopoDS::Face(placeOnFrame(face, f.frame)));
            IoResult r = sweepFaces(faces, path.wire, out);
            if (!r.ok) r.message = trf("« %1 » : %2", {f.name, r.message});
            return r;
        }
        case FeatureKind::Hole: {
            const std::vector<Vec2> centers = holeCenters(f.sketch);
            if (centers.empty())
                return fail(trf("« %1 » : aucun cercle dans l'esquisse (un cercle par trou, son centre donne la position).", {f.name}));
            Frame3 fr = f.frame;
            if (!normalizeFrame(fr)) return fail(trf("« %1 » : repère d'esquisse invalide.", {f.name}));
            const gp_Dir xd(fr.xx, fr.xy, fr.xz), n0(fr.nx, fr.ny, fr.nz);
            const gp_Dir yd = n0.Crossed(xd);   // Y de l'esquisse
            if (f.reverse) {   // perçage vers +normale : repère retourné (X conservé)
                fr.nx = -fr.nx; fr.ny = -fr.ny; fr.nz = -fr.nz;
            }
            // Débouchant : jusqu'au point de la pièce le plus loin sous le plan d'esquisse.
            double through = 0;
            if (f.hole.through) {
                if (current.IsNull()) return fail(trf("« %1 » : pas de pièce à percer.", {f.name}));
                Bnd_Box bb;
                BRepBndLib::Add(current, bb);
                if (bb.IsVoid()) return fail(trf("« %1 » : pas de pièce à percer.", {f.name}));
                double x0, y0, z0, x1, y1, z1;
                bb.Get(x0, y0, z0, x1, y1, z1);
                for (double x : {x0, x1})
                    for (double y : {y0, y1})
                        for (double z : {z0, z1})
                            through = std::max(through, -((x - fr.ox) * fr.nx + (y - fr.oy) * fr.ny + (z - fr.oz) * fr.nz));
                if (through <= 1e-9) return fail(trf("« %1 » : aucune matière sous l'esquisse (essayez « Inverser le sens de perçage »).", {f.name}));
                through += 1.0;
            }
            TopoDS_Shape tool;
            if (IoResult r = holeTool(f.hole, through, tool); !r.ok) return fail(trf("« %1 » : %2", {f.name, r.message}));
            // Un trou par centre (repère local : X, Y de l'esquisse, Z = normale de perçage, sortant de la matière).
            BRep_Builder bld;
            TopoDS_Compound all;
            bld.MakeCompound(all);
            for (const Vec2& c : centers) {
                const gp_Pnt o(fr.ox + c.x * xd.X() + c.y * yd.X(), fr.oy + c.x * xd.Y() + c.y * yd.Y(),
                               fr.oz + c.x * xd.Z() + c.y * yd.Z());
                gp_Trsf t;
                t.SetTransformation(gp_Ax3(o, gp_Dir(fr.nx, fr.ny, fr.nz), xd), gp_Ax3());
                bld.Add(all, BRepBuilderAPI_Transform(tool, t, true).Shape());
            }
            out = all;
            return ok();
        }
        case FeatureKind::Thread: {
            const gp_XYZ d(f.dir1x, f.dir1y, f.dir1z);
            if (d.Modulus() < 1e-12) return fail(trf("« %1 » : direction de l'axe nulle.", {f.name}));
            TopoDS_Shape tool;
            // Face cylindrique actuelle de la pièce (le Ø a pu changer depuis la création) : contact analytique.
            const double contact = coaxialCylinderDiameter(current, gp_Pnt(f.axisX, f.axisY, f.axisZ), gp_Dir(d), f.thread);
            if (IoResult r = threadTool(f.thread, tool, contact); !r.ok) return fail(trf("« %1 » : %2", {f.name, r.message}));
            // Outil : départ en z = 0, matière en z < 0 ; Z local = sens opposé à l'avance du filet.
            gp_Trsf t;
            t.SetTransformation(gp_Ax3(gp_Pnt(f.axisX, f.axisY, f.axisZ), gp_Dir(d).Reversed()), gp_Ax3());
            out = BRepBuilderAPI_Transform(tool, t, true).Shape();
            return ok();
        }
        case FeatureKind::LinearPattern:
        case FeatureKind::CircularPattern:
        case FeatureKind::Mirror:
            // Calculées par rebuildPart (elles reprennent les outils des fonctions désignées).
            return fail(trf("« %1 » : se calcule avec l'historique de la pièce.", {f.name}));
        case FeatureKind::Base:
        case FeatureKind::Frozen:
            if (f.shape.IsNull()) return fail(trf("« %1 » : forme absente.", {f.name}));
            out = f.shape;
            return ok();
        case FeatureKind::Box:
            if (!(f.sx > 0 && f.sy > 0 && f.sz > 0)) return fail(trf("« %1 » : dimensions positives attendues.", {f.name}));
            out = BRepPrimAPI_MakeBox(f.sx, f.sy, f.sz).Shape();
            return ok();
        case FeatureKind::Cylinder:
            if (!(f.radius > 0 && f.height > 0)) return fail(trf("« %1 » : rayon et hauteur positifs attendus.", {f.name}));
            out = BRepPrimAPI_MakeCylinder(f.radius, f.height).Shape();
            return ok();
        case FeatureKind::Extrude: {
            ProfileResult profile;
            if (IoResult r = profileOf(f.sketch, 0, profile); !r.ok) return fail(trf("« %1 » : %2", {f.name, r.message}));
            IoResult r = extrudeFeature(f, current, profile, out);
            if (!r.ok) r.message = trf("« %1 » : %2", {f.name, r.message});
            return r;
        }
        case FeatureKind::Revolve: {
            const Entity2D* axis = entityById(f.sketch, f.axisId);
            if (!axis || axis->kind != EntityKind::Line)
                return fail(trf("« %1 » : la ligne d'axe a disparu de l'esquisse (choisissez de nouveau l'axe).", {f.name}));
            ProfileResult profile;
            if (IoResult r = profileOf(f.sketch, f.axisId, profile, axis); !r.ok) return fail(trf("« %1 » : %2", {f.name, r.message}));
            TopoDS_Shape solid;
            if (IoResult r = revolve(profile, axis->a, axis->b, f.angle, solid); !r.ok) return fail(trf("« %1 » : %2", {f.name, r.message}));
            out = placeOnFrame(solid, f.frame);
            return ok();
        }
        case FeatureKind::SheetMetal: {
            TopoDS_Shape solid;
            if (IoResult r = sheetMetalSolid(f.sketch, f.sheet, solid); !r.ok) return fail(trf("« %1 » : %2", {f.name, r.message}));
            out = placeOnFrame(solid, f.frame);
            return ok();
        }
        }
    } catch (const Standard_Failure& e) {
        return fail(trf("« %1 » : erreur OpenCASCADE (%2).", {f.name, std::string(e.GetMessageString() ? e.GetMessageString() : "?")}));
    }
    return fail(tr("Fonction inconnue."));
}
} // namespace

namespace {

// Matière apportée ou enlevée par une fonction (outil avant union / enlèvement), gardée pour les répétitions.
struct Tool {
    TopoDS_Shape shape;
    bool cut = false;
};

// Copies des outils des fonctions « sources », transformées, appliquées une à une à la pièce.
int solidCount(const TopoDS_Shape& s) {
    int n = 0;
    for (TopExp_Explorer ex(s, TopAbs_SOLID); ex.More(); ex.Next()) ++n;
    return n;
}

IoResult applyCopies(const Feature& f, const std::map<unsigned, std::vector<Tool>>& tools, const std::vector<Feature>& history,
                     const std::vector<gp_Trsf>& transforms, TopoDS_Shape& current, std::vector<Tool>& made, std::string* warning) {
    if (f.sources.empty()) return fail(trf("« %1 » : aucune fonction à reproduire.", {f.name}));
    if (transforms.empty()) return fail(trf("« %1 » : il faut au moins 2 positions.", {f.name}));
    std::vector<Tool> src;
    for (unsigned id : f.sources) {
        const auto it = tools.find(id);
        if (it == tools.end()) {
            const int k = featureIndexById(history, id);
            if (k < 0) return fail(trf("« %1 » : une fonction à reproduire a été supprimée.", {f.name}));
            return fail(trf("« %1 » : « %2 » ne peut pas être reproduite (seules les extrusions, révolutions, boîtes, "
                            "cylindres, répétitions et symétries de fonctions le peuvent, et seulement si elles sont avant).",
                            {f.name, history[size_t(k)].name}));
        }
        src.insert(src.end(), it->second.begin(), it->second.end());
    }
    int idle = 0, loose = 0;   // copies qui n'enlèvent rien / qui ajoutent un morceau séparé
    for (const gp_Trsf& t : transforms)
        for (const Tool& tool : src) {
            Tool copy{transformed(tool.shape, t), tool.cut};
            TopoDS_Shape combined;
            const double v0 = warning && tool.cut ? volumeOf(current) : 0;
            const int n0 = warning && !tool.cut ? solidCount(current) : 0;
            if (IoResult r = combine(current, copy.shape, tool.cut ? BoolOp::Cut : BoolOp::Fuse, combined); !r.ok)
                return fail(trf("« %1 » : %2", {f.name, r.message}));
            if (warning) {
                if (tool.cut && std::abs(volumeOf(combined) - v0) <= 1e-9 * std::max(1.0, v0)) ++idle;
                if (!tool.cut && solidCount(combined) > n0) ++loose;
            }
            current = combined;
            made.push_back(std::move(copy));
        }
    if (warning && (idle || loose)) {
        std::string w;
        if (idle) w = trf("« %1 » : %2 copie(s) hors de la pièce n'enlèvent rien (vérifiez la direction ou l'axe, le sens et le pas).",
                          {f.name, std::to_string(idle)});
        if (loose) {
            if (!w.empty()) w += "\n";
            w += trf("« %1 » : %2 copie(s) ne touchent pas la pièce et forment des corps séparés.", {f.name, std::to_string(loose)});
        }
        if (!warning->empty()) *warning += "\n";
        *warning += w;
    }
    return ok();
}

bool unitDir(double x, double y, double z, gp_Dir& out) {
    const gp_XYZ v(x, y, z);
    if (v.Modulus() < 1e-12) return false;
    out = gp_Dir(v);
    return true;
}

} // namespace

IoResult rebuildPart(const std::vector<Feature>& history, TopoDS_Shape& out, size_t* failedAt, std::string* warning) {
    if (warning) warning->clear();
    TopoDS_Shape current;
    std::map<unsigned, std::vector<Tool>> tools;   // par identifiant de fonction
    for (size_t i = 0; i < history.size(); ++i) {
        const Feature& f = history[i];
        IoResult r = ok();
        try {
            switch (f.kind) {
            case FeatureKind::LinearPattern:
            case FeatureKind::CircularPattern: {
                if (current.IsNull()) { r = fail(trf("« %1 » : pas de pièce.", {f.name})); break; }
                std::vector<gp_Trsf> ts;
                gp_Dir d1, d2;
                if (!unitDir(f.dir1x, f.dir1y, f.dir1z, d1)) { r = fail(trf("« %1 » : direction nulle.", {f.name})); break; }
                if (f.kind == FeatureKind::LinearPattern) {
                    if (f.count1 < 1 || f.count1 > 1000 || (f.twoSided && (f.count2 < 1 || f.count2 > 1000))) {
                        r = fail(trf("« %1 » : nombre de positions entre 1 et 1000 attendu.", {f.name}));
                        break;
                    }
                    if (f.twoSided && !unitDir(f.dir2x, f.dir2y, f.dir2z, d2)) { r = fail(trf("« %1 » : direction 2 nulle.", {f.name})); break; }
                    if (f.twoSided && std::abs(d1.Dot(d2)) > 1 - 1e-9) {
                        r = fail(trf("« %1 » : les deux directions sont parallèles.", {f.name}));
                        break;
                    }
                    ts = linearPatternTransforms(d1, f.distance, f.count1, f.twoSided ? &d2 : nullptr, f.side2.distance, f.count2);
                } else {
                    if (f.count1 < 2 || f.count1 > 1000) { r = fail(trf("« %1 » : nombre de positions entre 2 et 1000 attendu.", {f.name})); break; }
                    ts = circularPatternTransforms(gp_Pnt(f.axisX, f.axisY, f.axisZ), d1, f.count1, f.angle, f.equalSpacing);
                }
                std::vector<Tool> made;
                r = applyCopies(f, tools, history, ts, current, made, warning);
                if (r.ok) tools[f.id] = std::move(made);
                break;
            }
            case FeatureKind::Mirror: {
                if (current.IsNull()) { r = fail(trf("« %1 » : pas de pièce.", {f.name})); break; }
                Frame3 plane = f.frame;
                if (!normalizeFrame(plane)) { r = fail(trf("« %1 » : plan de symétrie invalide.", {f.name})); break; }
                if (f.wholeBody) {
                    TopoDS_Shape result;
                    r = mirrorBody(current, plane, result);
                    if (r.ok) {
                        current = result;
                        // La pièce entière est remplacée : les outils d'avant restent valables pour leur moitié.
                    } else {
                        r.message = trf("« %1 » : %2", {f.name, r.message});
                    }
                    break;
                }
                std::vector<Tool> made;
                r = applyCopies(f, tools, history, {mirrorTransform(plane)}, current, made, warning);
                if (r.ok) tools[f.id] = std::move(made);
                break;
            }
            default: {
                TopoDS_Shape solid;
                r = featureSolid(f, current, solid);
                if (!r.ok) break;
                // Première fonction : crée le corps. Forme figée (modification directe), déplacement, congé, coque :
                // remplace tout.
                if (current.IsNull() || f.kind == FeatureKind::Frozen || f.kind == FeatureKind::Base || f.kind == FeatureKind::Move ||
                    f.kind == FeatureKind::Fillet || f.kind == FeatureKind::Chamfer || f.kind == FeatureKind::Shell) {
                    current = solid;
                } else {
                    TopoDS_Shape combined;
                    r = combine(current, solid, f.op == FeatureOp::Cut ? BoolOp::Cut : BoolOp::Fuse, combined);
                    if (r.ok) current = combined;
                    else r.message = trf("« %1 » : %2", {f.name, r.message});
                }
                if (!r.ok) break;
                if (f.kind == FeatureKind::Move) {   // les outils suivent la pièce déplacée
                    for (auto& [id, list] : tools)
                        for (Tool& t : list)
                            t.shape = moveHasRotation(f) ? rigidMoved(t.shape, moveTransform(f)) : translated(t.shape, f.mx, f.my, f.mz);
                } else if (isPatternable(f.kind)) {
                    tools[f.id] = {Tool{solid, f.op == FeatureOp::Cut}};
                }
                break;
            }
            }
        } catch (const Standard_Failure& e) {
            r = fail(trf("« %1 » : erreur OpenCASCADE (%2).", {f.name, std::string(e.GetMessageString() ? e.GetMessageString() : "?")}));
        }
        if (!r.ok) {
            if (failedAt) *failedAt = i;
            return r;
        }
    }
    if (current.IsNull()) return fail(tr("Historique vide."));
    out = current;
    return ok();
}

} // namespace cao::geom
