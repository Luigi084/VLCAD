#include "DirectEdit.h"
#include "ShapeProps.h"
#include "geom/Text.h"
#include "MeshIO.h"
#include "OcctAliases.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Defeaturing.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepAlgoAPI_Section.hxx>
#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepGProp.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Iterator.hxx>
#include <gp_Ax3.hxx>
#include <gp_Pln.hxx>

namespace cao::geom {
namespace {

constexpr double kLin = 1e-6;    // mm
constexpr double kAng = 1e-6;    // rad

IoResult fail(const std::string& m) { return {false, m}; }

IoResult occFailure(const Standard_Failure& e) {
    return fail(trf("Erreur OpenCASCADE : %1", {e.GetMessageString() ? std::string(e.GetMessageString()) : tr("inconnue")}));
}

bool findSolid(const TopoDS_Shape& part, const TopoDS_Face& face, TopoDS_Shape& solid) {
    for (TopExp_Explorer ex(part, TopAbs_SOLID); ex.More(); ex.Next()) {
        vlc::occ::ShapeIndexedMap faces;
        TopExp::MapShapes(ex.Current(), TopAbs_FACE, faces);
        if (faces.Contains(face)) {
            solid = ex.Current();
            return true;
        }
    }
    return false;
}

TopoDS_Shape rebuildPart(const TopoDS_Shape& part, const TopoDS_Shape& oldSolid, const TopoDS_Shape& newSolid) {
    int solids = 0;
    for (TopExp_Explorer ex(part, TopAbs_SOLID); ex.More(); ex.Next()) ++solids;
    if (solids <= 1) return newSolid;
    BRep_Builder b;
    TopoDS_Compound c;
    b.MakeCompound(c);
    for (TopExp_Explorer ex(part, TopAbs_SOLID); ex.More(); ex.Next())
        b.Add(c, ex.Current().IsSame(oldSolid) ? newSolid : ex.Current());
    return c;
}

double volumeOf(const TopoDS_Shape& s) {
    GProp_GProps g;
    BRepGProp::VolumeProperties(s, g);
    return g.Mass();
}

double areaOf(const TopoDS_Shape& s) {
    GProp_GProps g;
    BRepGProp::SurfaceProperties(s, g);
    return g.Mass();
}

gp_Pnt centroid(const TopoDS_Shape& s) {
    GProp_GProps g;
    BRepGProp::VolumeProperties(s, g);
    return g.CentreOfMass();
}

int countSolids(const TopoDS_Shape& s) {
    int n = 0;
    for (TopExp_Explorer ex(s, TopAbs_SOLID); ex.More(); ex.Next()) ++n;
    return n;
}

double along(const gp_Pnt& p, const gp_Dir& n) { return p.X() * n.X() + p.Y() * n.Y() + p.Z() * n.Z(); }

// Normale extérieure d'une face plane (tient compte de l'orientation de la face dans le solide).
bool planeNormal(const TopoDS_Face& f, gp_Dir& n, gp_Pln* plane = nullptr) {
    BRepAdaptor_Surface s(f, true);
    if (s.GetType() != GeomAbs_Plane) return false;
    const gp_Pln pl = s.Plane();
    n = pl.Axis().Direction();
    if (!pl.Direct()) n.Reverse();   // repère indirect : la normale de la surface est -Z local
    if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
    if (plane) *plane = pl;
    return true;
}

// Étendue exacte du solide le long de n (boîte optimale dans un repère dont Z = n).
void extentAlong(const TopoDS_Shape& s, const gp_Dir& n, double& lo, double& hi) {
    gp_Trsf t;
    t.SetTransformation(gp_Ax3(gp::Origin(), n));
    const TopoDS_Shape r = BRepBuilderAPI_Transform(s, t, false).Shape();
    Bnd_Box box;
    BRepBndLib::AddOptimal(r, box, false, false);
    double x0, y0, z0, x1, y1, z1;
    box.Get(x0, y0, z0, x1, y1, z1);
    lo = z0;
    hi = z1;
}

TopoDS_Face bigPlane(const gp_Dir& n, double at, double size) {
    const gp_Pnt p(n.X() * at, n.Y() * at, n.Z() * at);
    return BRepBuilderAPI_MakeFace(gp_Pln(p, n), -size, size, -size, size).Face();
}

int sectionEdges(const TopoDS_Shape& solid, const gp_Dir& n, double at) {
    const gp_Pnt p(n.X() * at, n.Y() * at, n.Z() * at);
    BRepAlgoAPI_Section sec(solid, gp_Pln(p, n), Standard_False);
    sec.Approximation(Standard_False);
    sec.Build();
    if (!sec.IsDone()) return std::numeric_limits<int>::max();
    int k = 0;
    for (TopExp_Explorer ex(sec.Shape(), TopAbs_EDGE); ex.More(); ex.Next()) ++k;
    return k == 0 ? std::numeric_limits<int>::max() : k;
}

// Faces planes du solide perpendiculaires à n : positions le long de n (à éviter pour le plan de coupe).
std::vector<double> parallelFacePositions(const TopoDS_Shape& solid, const gp_Dir& n) {
    std::vector<double> out;
    for (TopExp_Explorer ex(solid, TopAbs_FACE); ex.More(); ex.Next()) {
        gp_Dir fn;
        gp_Pln pl;
        if (planeNormal(TopoDS::Face(ex.Current()), fn, &pl) && fn.IsParallel(n, kAng)) out.push_back(along(pl.Location(), n));
    }
    return out;
}

TopoDS_Shape fuseAll(const std::vector<TopoDS_Shape>& shapes) {
    if (shapes.size() == 1) return shapes.front();
    vlc::occ::ShapeList args, tools;
    args.Append(shapes.front());
    for (size_t i = 1; i < shapes.size(); ++i) tools.Append(shapes[i]);
    BRepAlgoAPI_Fuse fu;
    fu.SetArguments(args);
    fu.SetTools(tools);
    fu.SetRunParallel(true);
    fu.Build();
    if (!fu.IsDone() || fu.HasErrors()) return {};
    if (hasFreeformFaces(fu.Shape())) return fu.Shape();   // filets : refonte impossible (voir combine)
    ShapeUpgrade_UnifySameDomain u(fu.Shape(), Standard_True, Standard_True, Standard_False);
    u.Build();
    return u.Shape();
}

// Une tentative d'étirement avec un plan de coupe donné.
IoResult stretchAt(const TopoDS_Shape& solid, const gp_Dir& n, double c, double delta, TopoDS_Shape& out) {
    double lo, hi;
    extentAlong(solid, n, lo, hi);
    const double size = 10.0 * (hi - lo) + 10.0 * std::sqrt([&] { Bnd_Box b; BRepBndLib::Add(solid, b); return b.SquareExtent(); }()) + 100.0;
    const double s = delta < 0 ? -delta : 0.0;   // épaisseur de la tranche retirée (raccourcir)
    if (c <= lo + 1e-3 || c + s >= hi - 1e-3)
        return fail(tr("Le plan de coupe doit traverser la pièce (et la tranche retirée doit rester dans la pièce)."));

    BRepAlgoAPI_Splitter sp;
    vlc::occ::ShapeList args, tools;
    args.Append(solid);
    tools.Append(bigPlane(n, c, size));
    if (s > 0) tools.Append(bigPlane(n, c + s, size));
    sp.SetArguments(args);
    sp.SetTools(tools);
    sp.Build();
    if (!sp.IsDone() || sp.HasErrors()) return fail(tr("Découpe de la pièce impossible à cette position."));

    std::vector<TopoDS_Shape> back, middle, front;
    for (TopExp_Explorer ex(sp.Shape(), TopAbs_SOLID); ex.More(); ex.Next()) {
        const double t = along(centroid(ex.Current()), n);
        if (t < c) back.push_back(ex.Current());
        else if (s > 0 && t < c + s) middle.push_back(ex.Current());
        else front.push_back(ex.Current());
    }
    if (back.empty() || front.empty()) return fail(tr("Le plan de coupe ne sépare pas la pièce en deux."));

    // Section de la coupe : faces des morceaux arrière posées sur le plan.
    std::vector<TopoDS_Face> section;
    for (const auto& b : back)
        for (TopExp_Explorer ex(b, TopAbs_FACE); ex.More(); ex.Next()) {
            gp_Dir fn;
            gp_Pln pl;
            const TopoDS_Face f = TopoDS::Face(ex.Current());
            if (planeNormal(f, fn, &pl) && fn.IsParallel(n, kAng) && std::abs(along(pl.Location(), n) - c) < 1e-6)
                section.push_back(f);
        }
    if (section.empty()) return fail(tr("Section de coupe introuvable."));

    gp_Trsf tr;
    tr.SetTranslation(gp_Vec(n) * delta);
    std::vector<TopoDS_Shape> pieces = back;
    for (const auto& f : front) pieces.push_back(BRepBuilderAPI_Transform(f, tr, Standard_True).Shape());
    if (delta > 0) {
        for (const auto& f : section) pieces.push_back(BRepPrimAPI_MakePrism(f, gp_Vec(n) * delta).Shape());
    } else {
        // Raccourcir : la tranche retirée doit être un prisme droit de la section (pas de trou ni de découpe
        // qui commence ou finit dedans), sinon les deux morceaux ne se recolleraient pas exactement.
        double area = 0;
        for (const auto& f : section) area += areaOf(f);
        double vMid = 0;
        for (const auto& m : middle) vMid += volumeOf(m);
        if (middle.empty() || std::abs(vMid - area * s) > 1e-6 * std::max(1.0, area * s) + 1e-6)
            return fail(geom::tr("La tranche à retirer n'est pas uniforme (un trou, une découpe ou un changement de forme s'y trouve)."));
    }
    TopoDS_Shape r = fuseAll(pieces);
    if (r.IsNull()) return fail(geom::tr("Recollage des morceaux impossible."));
    if (countSolids(r) != 1) return fail(geom::tr("Le résultat n'est plus d'un seul tenant ; la pièce n'a pas été modifiée."));
    if (!BRepCheck_Analyzer(r).IsValid()) return fail(geom::tr("Géométrie invalide après l'étirement ; la pièce n'a pas été modifiée."));
    out = r;
    return {true, {}};
}

} // namespace

IoResult analyseStretch(const TopoDS_Shape& part, const TopoDS_Face& face, StretchInfo& out,
                        const gp_Pnt* pick, const gp_Dir* dir) {
    try {
        if (face.IsNull()) return fail(geom::tr("Choisissez une face plane (ou la face cylindrique d'un axe)."));
        if (isMeshFace(face)) return fail(geom::tr("Face de maillage (STL, OBJ, 3MF) : pas de géométrie exacte, opération impossible."));
        TopoDS_Shape solid;
        if (!findSolid(part, face, solid)) return fail(tr("La face choisie n'appartient à aucun solide de la pièce."));
        gp_Dir n;
        if (planeNormal(face, n)) {
            out.direction = n;
            out.alongAxis = false;
        } else {
            BRepAdaptor_Surface s(face, true);
            if (s.GetType() != GeomAbs_Cylinder)
                return fail(tr("Choisissez une face plane (elle indique le côté qui s'allonge) ou la face cylindrique d'un axe."));
            // Cylindre extérieur seulement (un alésage se modifie avec « Diamètre du trou »).
            const gp_Cylinder cyl = s.Cylinder();
            const double u = 0.5 * (s.FirstUParameter() + s.LastUParameter());
            const double v = 0.5 * (s.FirstVParameter() + s.LastVParameter());
            gp_Pnt p;
            gp_Vec du, dv;
            s.D1(u, v, p, du, dv);
            gp_Vec nv = du.Crossed(dv);
            if (nv.Magnitude() < 1e-12) return fail(tr("Face cylindrique dégénérée."));
            if (face.Orientation() == TopAbs_REVERSED) nv.Reverse();
            const gp_Pnt o = cyl.Location();
            const gp_Dir a = cyl.Axis().Direction();
            gp_Vec radial(o, p);
            radial -= gp_Vec(a) * radial.Dot(gp_Vec(a));
            if (nv.Dot(radial) <= 0)
                return fail(tr("Face cylindrique intérieure (trou) : utilisez « Diamètre du trou » ou une face plane."));
            n = a;
            if (dir) {
                if (!dir->IsParallel(a, 1e-6)) return fail(tr("La direction imposée n'est pas parallèle à l'axe du cylindre."));
                n = *dir;
            } else if (pick) {
                double lo, hi;
                extentAlong(solid, a, lo, hi);
                if (along(*pick, a) < 0.5 * (lo + hi)) n.Reverse();
            }
            out.direction = n;
            out.alongAxis = true;
        }
        extentAlong(solid, out.direction, out.minAlong, out.maxAlong);
        return {true, {}};
    } catch (const Standard_Failure& e) {
        return occFailure(e);
    }
}

IoResult stretchPart(const TopoDS_Shape& part, const TopoDS_Face& face, double delta, double planeAt,
                     TopoDS_Shape& out, double* usedPlane, const gp_Pnt* pick, const gp_Dir* dir) {
    try {
        StretchInfo info;
        IoResult r = analyseStretch(part, face, info, pick, dir);
        if (!r.ok) return r;
        if (std::abs(delta) < 1e-4) return fail(tr("Variation de longueur nulle."));
        if (delta < 0 && -delta >= info.length() - 1e-3) return fail(tr("La pièce ne peut pas être raccourcie d'autant (longueur nulle ou négative)."));
        TopoDS_Shape solid;
        findSolid(part, face, solid);
        const gp_Dir n = info.direction;
        const double lo = info.minAlong, hi = info.maxAlong, L = hi - lo;
        const double s = delta < 0 ? -delta : 0.0;

        std::vector<double> candidates;
        if (std::isfinite(planeAt)) {
            candidates.push_back(planeAt);
        } else {
            // Plan automatique : section la plus simple (le moins d'arêtes), loin des faces parallèles,
            // de préférence au milieu ; pour raccourcir, la tranche [c, c+s] doit tenir dans la pièce.
            const std::vector<double> flats = parallelFacePositions(solid, n);
            struct Cand { double c; int edges; double offCentre; };
            std::vector<Cand> cs;
            for (int i = 0; i <= 28; ++i) {
                const double f = 0.15 + 0.025 * i;   // de 15 % à 85 %
                const double c = lo + f * (L - s);
                if (c <= lo + 1e-3 || c + s >= hi - 1e-3) continue;
                bool nearFlat = false;
                for (double p : flats)
                    if ((p > c - 1e-3 && p < c + s + 1e-3)) nearFlat = true;
                if (nearFlat) continue;
                int e = sectionEdges(solid, n, c);
                if (s > 0) e = std::max(e, sectionEdges(solid, n, c + s));
                cs.push_back({c, e, std::abs(f - 0.5)});
            }
            std::sort(cs.begin(), cs.end(), [](const Cand& a, const Cand& b) {
                return a.edges != b.edges ? a.edges < b.edges : a.offCentre < b.offCentre;
            });
            for (size_t i = 0; i < cs.size() && i < 6; ++i) candidates.push_back(cs[i].c);
            if (candidates.empty()) return fail(tr("Aucune position de coupe possible pour cette pièce."));
        }
        IoResult last;
        for (double c : candidates) {
            TopoDS_Shape res;
            last = stretchAt(solid, n, c, delta, res);
            if (last.ok) {
                out = rebuildPart(part, solid, res);
                if (usedPlane) *usedPlane = c;
                return last;
            }
        }
        return last;
    } catch (const Standard_Failure& e) {
        return occFailure(e);
    }
}

// ---------------------------------------------------------------- arrondis

namespace {

struct Blend {
    BlendInfo info;
    TopoDS_Shape solid;
    TopoDS_Face n1, n2;   // faces raccordées par l'arrondi
};

IoResult analyseBlendImpl(const TopoDS_Shape& part, const TopoDS_Face& face, Blend& b) {
    if (face.IsNull()) return fail(tr("Aucune face choisie."));
    if (isMeshFace(face)) return fail(tr("Face de maillage (STL, OBJ, 3MF) : pas de géométrie exacte, opération impossible."));
    BRepAdaptor_Surface s(face, true);
    if (s.GetType() == GeomAbs_Torus)
        return fail(tr("Arrondi d'arête courbe (tore) : pas encore pris en charge. Seuls les arrondis cylindriques le sont."));
    if (s.GetType() != GeomAbs_Cylinder) return fail(tr("La face choisie n'est pas un arrondi cylindrique."));
    if (!findSolid(part, face, b.solid)) return fail(tr("La face choisie n'appartient à aucun solide de la pièce."));
    const gp_Cylinder cyl = s.Cylinder();
    const gp_Dir D = cyl.Axis().Direction();

    vlc::occ::ShapeListMap edgeFaces;
    TopExp::MapShapesAndAncestors(b.solid, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
    std::vector<TopoDS_Face> tangentNb, endNb;
    bool seam = false;
    for (TopExp_Explorer ex(face, TopAbs_EDGE); ex.More(); ex.Next()) {
        const TopoDS_Edge e = TopoDS::Edge(ex.Current());
        BRepAdaptor_Curve c(e);
        const bool straight = c.GetType() == GeomAbs_Line && c.Line().Direction().IsParallel(D, 1e-6);
        const int idx = edgeFaces.FindIndex(e);
        if (idx == 0) continue;
        int others = 0;
        for (vlc::occ::ShapeList::Iterator it(edgeFaces(idx)); it.More(); it.Next()) {
            if (it.Value().IsSame(face)) continue;
            ++others;
            const TopoDS_Face f = TopoDS::Face(it.Value());
            auto& list = straight ? tangentNb : endNb;
            if (std::none_of(list.begin(), list.end(), [&](const TopoDS_Face& g) { return g.IsSame(f); })) list.push_back(f);
        }
        if (straight && others == 0) seam = true;
    }
    if (seam || tangentNb.size() != 2)
        return fail(tr("Cette face cylindrique ne raccorde pas deux faces (c'est peut-être un trou ou un arbre : "
                    "utilisez « Diamètre du trou » pour un alésage)."));
    // Pli de tôlerie : un autre cylindre coaxial partage une face d'extrémité avec celui-ci.
    for (const auto& en : endNb) {
        for (TopExp_Explorer ex(en, TopAbs_EDGE); ex.More(); ex.Next()) {
            const int idx = edgeFaces.FindIndex(ex.Current());
            if (idx == 0) continue;
            for (vlc::occ::ShapeList::Iterator it(edgeFaces(idx)); it.More(); it.Next()) {
                const TopoDS_Face f = TopoDS::Face(it.Value());
                if (f.IsSame(face)) continue;
                BRepAdaptor_Surface fs(f, true);
                if (fs.GetType() == GeomAbs_Cylinder && fs.Cylinder().Axis().IsCoaxial(cyl.Axis(), 1e-6, 1e-4) &&
                    std::abs(fs.Cylinder().Radius() - cyl.Radius()) > 1e-4)
                    return fail(tr("C'est un pli de tôlerie (deux cylindres coaxiaux, intérieur et extérieur) : la modification "
                                "du rayon de pli n'est pas encore prise en charge."));
            }
        }
    }
    b.n1 = tangentNb[0];
    b.n2 = tangentNb[1];
    b.info.radius = cyl.Radius();

    double u0, u1, v0, v1;
    BRepTools::UVBounds(face, u0, u1, v0, v1);
    b.info.length = std::abs(v1 - v0);
    BRepLProp_SLProps props(s, 0.5 * (u0 + u1), 0.5 * (v0 + v1), 1, 1e-7);
    if (props.IsNormalDefined()) {
        gp_Dir nrm = props.Normal();
        if (face.Orientation() == TopAbs_REVERSED) nrm.Reverse();
        const gp_Vec op(cyl.Location(), props.Value());
        const gp_Vec radial = op - gp_Vec(D) * op.Dot(gp_Vec(D));
        b.info.concave = gp_Vec(nrm).Dot(radial) < 0;   // normale vers l'axe : creux
    }
    return {true, {}};
}

} // namespace

IoResult analyseBlend(const TopoDS_Shape& part, const TopoDS_Face& face, BlendInfo& out) {
    try {
        Blend b;
        const IoResult r = analyseBlendImpl(part, face, b);
        if (r.ok) out = b.info;
        return r;
    } catch (const Standard_Failure& e) {
        return occFailure(e);
    }
}

IoResult changeBlendRadius(const TopoDS_Shape& part, const TopoDS_Face& face, double newRadius,
                           TopoDS_Shape& out, BlendInfo* before) {
    try {
        Blend b;
        IoResult r = analyseBlendImpl(part, face, b);
        if (!r.ok) return r;
        if (before) *before = b.info;
        if (newRadius <= 1e-3) return fail(tr("Le rayon doit être strictement positif."));
        if (std::abs(newRadius - b.info.radius) < 1e-4) return fail(tr("L'arrondi a déjà ce rayon."));

        BRepAlgoAPI_Defeaturing df;
        df.SetShape(b.solid);
        df.AddFaceToRemove(face);
        df.SetToFillHistory(Standard_True);
        df.Build();
        if (!df.IsDone() || df.Shape().IsNull())
            return fail(tr("Impossible de supprimer l'arrondi pour le refaire (faces voisines non prolongeables)."));
        const TopoDS_Shape base = df.Shape();

        auto images = [&](const TopoDS_Face& f) {
            vlc::occ::ShapeIndexedMap m;
            const vlc::occ::ShapeList& mod = df.Modified(f);
            if (mod.IsEmpty()) {
                if (!df.IsDeleted(f)) m.Add(f);
            } else {
                for (vlc::occ::ShapeList::Iterator it(mod); it.More(); it.Next()) m.Add(it.Value());
            }
            return m;
        };
        const vlc::occ::ShapeIndexedMap i1 = images(b.n1), i2 = images(b.n2);
        vlc::occ::ShapeIndexedMap e1;
        for (int i = 1; i <= i1.Extent(); ++i) TopExp::MapShapes(i1(i), TopAbs_EDGE, e1);
        vlc::occ::ShapeIndexedMap common;
        for (int i = 1; i <= i2.Extent(); ++i)
            for (TopExp_Explorer ex(i2(i), TopAbs_EDGE); ex.More(); ex.Next())
                if (e1.Contains(ex.Current())) common.Add(ex.Current());
        if (common.Extent() == 0) return fail(tr("Arête à arrondir introuvable après suppression de l'arrondi."));

        BRepFilletAPI_MakeFillet mf(base);
        for (int i = 1; i <= common.Extent(); ++i) mf.Add(newRadius, TopoDS::Edge(common(i)));
        mf.Build();
        if (!mf.IsDone())
            return fail(tr("Arrondi impossible avec ce rayon (trop grand pour les faces voisines ?)."));
        const TopoDS_Shape result = mf.Shape();
        if (countSolids(result) != 1 || !BRepCheck_Analyzer(result).IsValid())
            return fail(tr("Géométrie invalide avec ce rayon ; la pièce n'a pas été modifiée."));
        out = rebuildPart(part, b.solid, result);
        return {true, {}};
    } catch (const Standard_Failure& e) {
        return occFailure(e);
    }
}

} // namespace cao::geom
