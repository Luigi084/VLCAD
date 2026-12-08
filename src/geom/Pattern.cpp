#include "Pattern.h"
#include "Boolean.h"
#include "MeshIO.h"
#include "geom/Text.h"

#include <algorithm>
#include <cmath>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepOffsetAPI_MakeOffsetShape.hxx>
#include <BRepOffsetAPI_MakeThickSolid.hxx>
#include <BRepOffset_Mode.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_JoinType.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopExp.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Solid.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax2.hxx>
#include <gp_Cone.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Pln.hxx>
#include <gp_Torus.hxx>

namespace cao::geom {

namespace {

constexpr double kPi = 3.14159265358979323846;   // M_PI n'existe pas sous MSVC sans _USE_MATH_DEFINES

IoResult fail(const std::string& m) { return {false, m}; }
IoResult ok() { return {true, {}}; }

double diagonal(const TopoDS_Shape& s) {
    Bnd_Box b;
    BRepBndLib::Add(s, b);
    return b.IsVoid() ? 0 : std::sqrt(b.SquareExtent());
}

bool hasSolid(const TopoDS_Shape& s) { return TopExp_Explorer(s, TopAbs_SOLID).More(); }

bool hasMesh(const TopoDS_Shape& s) {
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next())
        if (isMeshFace(TopoDS::Face(ex.Current()))) return true;
    return false;
}

double solidVolume(const TopoDS_Shape& s) {
    GProp_GProps p;
    BRepGProp::VolumeProperties(s, p);
    return p.Mass();
}

// Même direction au signe près.
bool sameAxis(const gp_Dir& a, const gp_Dir& b) { return std::abs(a.Dot(b)) > 1.0 - 1e-6; }
bool sameDir(const gp_Dir& a, const gp_Dir& b) { return a.Dot(b) > 1.0 - 1e-6; }

} // namespace

FaceRef faceRef(const TopoDS_Face& face) {
    FaceRef r;
    try {
        GProp_GProps p;
        BRepGProp::SurfaceProperties(face, p);
        r.center = p.CentreOfMass();
        r.area = p.Mass();
        BRepAdaptor_Surface s(face, false);
        switch (s.GetType()) {
        case GeomAbs_Plane: {
            r.type = 1;
            gp_Dir n = s.Plane().Axis().Direction();
            if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
            r.dir = n;
            break;
        }
        case GeomAbs_Cylinder: r.type = 2; r.dir = s.Cylinder().Axis().Direction(); break;
        case GeomAbs_Cone: r.type = 3; r.dir = s.Cone().Axis().Direction(); break;
        case GeomAbs_Sphere: r.type = 4; break;
        case GeomAbs_Torus: r.type = 5; r.dir = s.Torus().Axis().Direction(); break;
        default: break;
        }
    } catch (const Standard_Failure&) {
    }
    return r;
}

std::vector<TopoDS_Face> findFaces(const TopoDS_Shape& shape, const std::vector<FaceRef>& refs, int* missing) {
    std::vector<TopoDS_Face> out;
    int miss = 0;
    TopTools_IndexedMapOfShape map;
    TopExp::MapShapes(shape, TopAbs_FACE, map);
    std::vector<TopoDS_Face> faces;
    std::vector<FaceRef> cand;
    for (int i = 1; i <= map.Extent(); ++i) {
        faces.push_back(TopoDS::Face(map(i)));
        cand.push_back(faceRef(faces.back()));
    }
    const double tol = std::max(1e-4, 1e-6 * diagonal(shape));
    for (const FaceRef& ref : refs) {
        // 1. Face inchangée : même centre, même aire (à 0,1 % près).
        int best = -1;
        double bestD = 1e300;
        for (int i = 0; i < int(cand.size()); ++i) {
            const FaceRef& c = cand[size_t(i)];
            const double d = c.center.Distance(ref.center);
            if (d <= 10 * tol && std::abs(c.area - ref.area) <= 1e-3 * std::max(ref.area, 1e-9) && d < bestD) {
                bestD = d;
                best = i;
            }
        }
        // 2. Face de même type et même orientation : la seule, ou nettement la plus proche.
        if (best < 0 && ref.type != 0) {
            double d1 = 1e300, d2 = 1e300;
            int i1 = -1;
            for (int i = 0; i < int(cand.size()); ++i) {
                const FaceRef& c = cand[size_t(i)];
                if (c.type != ref.type) continue;
                if (ref.type == 1 && !sameDir(c.dir, ref.dir)) continue;
                if ((ref.type == 2 || ref.type == 3 || ref.type == 5) && !sameAxis(c.dir, ref.dir)) continue;
                const double d = c.center.Distance(ref.center);
                if (d < d1) { d2 = d1; d1 = d; i1 = i; }
                else if (d < d2) d2 = d;
            }
            if (i1 >= 0 && (d2 >= 1e299 || d2 >= 1.5 * d1)) best = i1;
        }
        if (best < 0) {
            ++miss;
            continue;
        }
        const bool dup = std::any_of(out.begin(), out.end(), [&](const TopoDS_Face& f) { return f.IsSame(faces[size_t(best)]); });
        if (!dup) out.push_back(faces[size_t(best)]);
    }
    if (missing) *missing = miss;
    return out;
}

IoResult shellSolid(const TopoDS_Shape& shape, const std::vector<TopoDS_Face>& openFaces, double thickness, bool outward,
                    TopoDS_Shape& out) {
    if (shape.IsNull() || !hasSolid(shape)) return fail(tr("Coque : il faut une pièce volumique."));
    if (hasMesh(shape)) return fail(tr("Coque impossible sur une pièce maillée (STL, OBJ, 3MF) : il faut une pièce exacte."));
    if (!(thickness > 0)) return fail(tr("Coque : épaisseur positive attendue."));
    const double offset = outward ? thickness : -thickness;
    const double tol = 1e-4;
    try {
        TopoDS_Shape result;
        if (!openFaces.empty()) {
            TopTools_ListOfShape faces;
            for (const TopoDS_Face& f : openFaces) faces.Append(f);
            BRepOffsetAPI_MakeThickSolid mk;
            mk.MakeThickSolidByJoin(shape, faces, offset, tol, BRepOffset_Skin, false, false, GeomAbs_Intersection);
            if (!mk.IsDone()) return fail(tr("Coque impossible avec ces faces et cette épaisseur. Essayez une épaisseur plus "
                                             "faible, une autre face à retirer (le dessous par exemple), ou faites la coque avant "
                                             "d'ajouter les bossages."));
            result = mk.Shape();
        } else {
            // Solide creux fermé : la pièce moins sa copie décalée vers l'intérieur (ou la copie décalée vers
            // l'extérieur moins la pièce).
            BRepOffsetAPI_MakeOffsetShape off;
            off.PerformByJoin(shape, offset, tol, BRepOffset_Skin, false, false, GeomAbs_Intersection);
            if (!off.IsDone()) return fail(tr("Coque impossible avec cette épaisseur (paroi trop épaisse pour la pièce, ou "
                                              "rayon de courbure plus petit que l'épaisseur)."));
            TopoDS_Shape other = off.Shape();
            if (!hasSolid(other)) {
                // Pièce percée ou à bossages : OpenCASCADE rend parfois une coque (shell) fermée au lieu d'un solide.
                BRepBuilderAPI_MakeSolid ms;
                int shells = 0;
                for (TopExp_Explorer ex(other, TopAbs_SHELL); ex.More(); ex.Next(), ++shells) ms.Add(TopoDS::Shell(ex.Current()));
                if (shells == 0 || !ms.IsDone()) return fail(tr("Coque impossible avec cette épaisseur."));
                TopoDS_Solid solid = ms.Solid();
                BRepLib::OrientClosedSolid(solid);
                other = solid;
            }
            if (!hasSolid(other) || solidVolume(other) <= 1e-9) return fail(tr("Coque impossible avec cette épaisseur."));
            IoResult r = outward ? combine(other, shape, BoolOp::Cut, result) : combine(shape, other, BoolOp::Cut, result);
            if (!r.ok) return fail(tr("Coque impossible avec cette épaisseur."));
        }
        if (!hasSolid(result) || !BRepCheck_Analyzer(result).IsValid())
            return fail(tr("Coque impossible avec cette épaisseur (paroi trop épaisse pour la pièce, ou rayon de courbure "
                           "plus petit que l'épaisseur)."));
        // Garde-fou : une coque vers l'intérieur enlève de la matière, vers l'extérieur en ajoute.
        const double v0 = solidVolume(shape), v1 = solidVolume(result);
        if (v1 <= 1e-9 || (!outward && v1 >= v0 * (1 - 1e-9)))
            return fail(tr("Coque impossible avec cette épaisseur."));
        out = result;
        return ok();
    } catch (const Standard_Failure& e) {
        return fail(trf("Coque impossible (erreur OpenCASCADE : %1).", {std::string(e.GetMessageString() ? e.GetMessageString() : "?")}));
    }
}

std::vector<gp_Trsf> linearPatternTransforms(const gp_Dir& dir1, double spacing1, int count1, const gp_Dir* dir2, double spacing2,
                                             int count2) {
    std::vector<gp_Trsf> out;
    count1 = std::max(1, count1);
    count2 = dir2 ? std::max(1, count2) : 1;
    for (int j = 0; j < count2; ++j)
        for (int i = 0; i < count1; ++i) {
            if (i == 0 && j == 0) continue;
            gp_Vec v = gp_Vec(dir1) * (spacing1 * i);
            if (dir2) v += gp_Vec(*dir2) * (spacing2 * j);
            gp_Trsf t;
            t.SetTranslation(v);
            out.push_back(t);
        }
    return out;
}

std::vector<gp_Trsf> circularPatternTransforms(const gp_Pnt& axisPoint, const gp_Dir& axisDir, int count, double angleDeg,
                                               bool equalSpacing) {
    std::vector<gp_Trsf> out;
    if (count < 2) return out;
    double step = angleDeg;
    if (equalSpacing) step = std::abs(std::abs(angleDeg) - 360.0) < 1e-9 ? angleDeg / count : angleDeg / (count - 1);
    const gp_Ax1 ax(axisPoint, axisDir);
    for (int i = 1; i < count; ++i) {
        gp_Trsf t;
        t.SetRotation(ax, step * i * kPi / 180.0);
        out.push_back(t);
    }
    return out;
}

gp_Trsf mirrorTransform(const Frame3& plane) {
    gp_Trsf t;
    t.SetMirror(gp_Ax2(gp_Pnt(plane.ox, plane.oy, plane.oz), gp_Dir(plane.nx, plane.ny, plane.nz)));
    return t;
}

TopoDS_Shape transformed(const TopoDS_Shape& s, const gp_Trsf& t) {
    return BRepBuilderAPI_Transform(s, t, true).Shape();
}

IoResult mirrorBody(const TopoDS_Shape& shape, const Frame3& plane, TopoDS_Shape& out) {
    if (shape.IsNull()) return fail(tr("Symétrie : pas de pièce."));
    try {
        const TopoDS_Shape m = transformed(shape, mirrorTransform(plane));
        return combine(shape, m, BoolOp::Fuse, out);
    } catch (const Standard_Failure& e) {
        return fail(trf("Symétrie impossible (erreur OpenCASCADE : %1).", {std::string(e.GetMessageString() ? e.GetMessageString() : "?")}));
    }
}

} // namespace cao::geom
