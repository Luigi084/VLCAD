#include "Curvature.h"
#include "geom/Text.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <BRepTools.hxx>
#include <Bnd_Box.hxx>
#include <GeomAPI_ProjectPointOnSurf.hxx>
#include <Geom_Surface.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>

namespace cao::geom {

double curvatureScale(double k) {
    if (!(k > 1e-3)) return 0.0;   // R ≥ 1000 mm, plan
    return std::clamp(std::log10(k * 1000.0), 0.0, kCurvatureScaleMax);
}

IoResult curvatureMesh(const TopoDS_Shape& shape, CurvatureMesh& out) {
    out = CurvatureMesh{};
    if (shape.IsNull()) return {false, tr("Rien à analyser.")};
    try {
        // Faces pas encore maillées : même précision que la vue 3D (0,4 % de la plus grande dimension, 20°).
        bool missing = false;
        for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More() && !missing; ex.Next()) {
            TopLoc_Location loc;
            missing = BRep_Tool::Triangulation(TopoDS::Face(ex.Current()), loc).IsNull();
        }
        if (missing) {
            Bnd_Box b;
            BRepBndLib::Add(shape, b);
            if (!b.IsVoid()) {
                double x0, y0, z0, x1, y1, z1;
                b.Get(x0, y0, z0, x1, y1, z1);
                BRepMesh_IncrementalMesh(shape, std::max({x1 - x0, y1 - y0, z1 - z0}) * 0.004, false, 0.3490658503988659, false);
            }
        }
        for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) {
            const TopoDS_Face face = TopoDS::Face(ex.Current());
            TopLoc_Location loc;
            const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);
            if (tri.IsNull() || tri->NbNodes() == 0) continue;
            const gp_Trsf tr = loc.Transformation();
            const bool reversed = face.Orientation() == TopAbs_REVERSED;
            const bool exact = !BRep_Tool::Surface(face).IsNull();
            if (!exact) ++out.meshFaces;
            std::unique_ptr<BRepAdaptor_Surface> surf;
            double uMid = 0, vMid = 0;
            if (exact) {
                surf = std::make_unique<BRepAdaptor_Surface>(face, Standard_False);
                double u0, u1, v0, v1;
                BRepTools::UVBounds(face, u0, u1, v0, v1);
                uMid = 0.5 * (u0 + u1);
                vMid = 0.5 * (v0 + v1);
            }
            const int base = static_cast<int>(out.nodes.size());
            for (int i = 1; i <= tri->NbNodes(); ++i) {
                const gp_Pnt p = tri->Node(i).Transformed(tr);
                out.nodes.push_back(p);
                double k = -1.0;
                if (exact) {
                    double u = 0, v = 0;
                    bool uv = false;
                    if (tri->HasUVNodes()) {
                        const gp_Pnt2d q = tri->UVNode(i);
                        u = q.X();
                        v = q.Y();
                        uv = true;
                    } else {
                        // Pas de coordonnées (u, v) gardées par le maillage : projection sur la surface.
                        GeomAPI_ProjectPointOnSurf proj(tri->Node(i), BRep_Tool::Surface(face));
                        if (proj.NbPoints() > 0) {
                            proj.LowerDistanceParameters(u, v);
                            uv = true;
                        }
                    }
                    if (uv) {
                        // Point singulier (pôle d'une sphère, sommet de cône) : courbure prise juste à côté, vers
                        // l'intérieur de la face ; neutre si elle reste indéfinie.
                        k = 0.0;
                        for (double t : {0.0, 1e-4, 1e-3}) {
                            BRepLProp_SLProps props(*surf, u + t * (uMid - u), v + t * (vMid - v), 2, 1e-7);
                            if (props.IsCurvatureDefined()) {
                                k = std::max(std::abs(props.MinCurvature()), std::abs(props.MaxCurvature()));
                                break;
                            }
                        }
                    }
                }
                out.curvature.push_back(k);
            }
            for (int t = 1; t <= tri->NbTriangles(); ++t) {
                int a, b, c;
                tri->Triangle(t).Get(a, b, c);
                if (reversed) std::swap(b, c);
                out.triangles.push_back({base + a - 1, base + b - 1, base + c - 1});
            }
        }
    } catch (const Standard_Failure& e) {
        return {false, trf("Courbure impossible (erreur OpenCASCADE : %1).", {e.GetMessageString() ? e.GetMessageString() : "?"})};
    }
    if (out.nodes.empty()) return {false, tr("Aucune face maillée à analyser.")};
    return {true, {}};
}

} // namespace cao::geom
