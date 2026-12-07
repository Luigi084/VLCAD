#include "FaceOutline.h"
#include "geom/Text.h"
#include "MeshIO.h"
#include "EdgeConvert.h"

#include <cmath>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRep_Tool.hxx>
#include <GCPnts_QuasiUniformDeflection.hxx>
#include <GeomAbs_CurveType.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <gp_Ax3.hxx>
#include <gp_Circ.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>

namespace cao::geom {

namespace {
constexpr double kPi = 3.14159265358979323846;
IoResult fail(const std::string& m) { return {false, m}; }
Vec2 local(const gp_Pnt& p, const gp_Trsf& t) {
    const gp_Pnt q = p.Transformed(t);
    return {q.X(), q.Y()};
}
} // namespace

IoResult faceToDrawing(const TopoDS_Face& face, Drawing& out, bool normalizeOrigin, Frame3* frameOut) {
    try {
        if (face.IsNull()) return fail(tr("Aucune face selectionnee."));
        if (isMeshFace(face)) return fail(tr("Face de maillage (STL, OBJ, 3MF) : pas de géométrie exacte, opération impossible."));
        BRepAdaptor_Surface surf(face);
        if (surf.GetType() != GeomAbs_Plane)
            return fail(tr("Seules les faces planes peuvent etre exportees en DXF. Selectionnez une face plane."));

        gp_Ax3 pos = surf.Plane().Position();
        if (face.Orientation() == TopAbs_REVERSED)   // vue depuis l'exterieur de la matiere
            pos = gp_Ax3(pos.Location(), pos.Direction().Reversed(), pos.XDirection());
        gp_Trsf t;
        t.SetTransformation(pos);   // coordonnees globales -> repere du plan
        if (frameOut) {
            const gp_Pnt o = pos.Location();
            const gp_Dir n = pos.Direction(), x = pos.XDirection();
            *frameOut = Frame3{o.X(), o.Y(), o.Z(), n.X(), n.Y(), n.Z(), x.X(), x.Y(), x.Z()};
        }

        Drawing d;
        const std::string layer = "CONTOUR";

        for (TopExp_Explorer ex(face, TopAbs_EDGE); ex.More(); ex.Next()) {
            const TopoDS_Edge edge = TopoDS::Edge(ex.Current());
            if (BRep_Tool::Degenerated(edge)) continue;
            Entity2D e;
            if (!edgeToEntity(edge, t, layer, e)) return fail(tr("Courbe du contour impossible a discretiser."));
            d.entities.push_back(std::move(e));
        }
        if (d.entities.empty()) return fail(tr("La face ne contient aucun contour exploitable."));

        if (normalizeOrigin) {
            const Bounds2D b = boundsOf(d);
            if (b.valid) translate(d, -b.xmin, -b.ymin);
        }
        out = std::move(d);
        return {true, {}};
    } catch (const Standard_Failure& e) {
        const char* m = e.GetMessageString();
        return fail(trf("Erreur OpenCASCADE : %1", {m ? std::string(m) : tr("inconnue")}));
    }
}

} // namespace cao::geom
