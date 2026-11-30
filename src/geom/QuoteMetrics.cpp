#include "QuoteMetrics.h"

#include <algorithm>
#include <cmath>

#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Pln.hxx>

namespace cao::geom {

PartMetrics computeMetrics(const TopoDS_Shape& shape) {
    PartMetrics m;
    if (shape.IsNull()) return m;
    try {
        Bnd_Box box;
        BRepBndLib::AddOptimal(shape, box, false, false);
        if (box.IsVoid()) BRepBndLib::Add(shape, box);
        if (box.IsVoid()) return m;
        double x0, y0, z0, x1, y1, z1;
        box.Get(x0, y0, z0, x1, y1, z1);
        m.dx = x1 - x0; m.dy = y1 - y0; m.dz = z1 - z0;
        for (TopExp_Explorer ex(shape, TopAbs_SOLID); ex.More(); ex.Next()) { m.solid = true; break; }
        if (m.solid) {
            GProp_GProps v;
            BRepGProp::VolumeProperties(shape, v);
            m.volume = v.Mass();
        }
        GProp_GProps s;
        BRepGProp::SurfaceProperties(shape, s);
        m.area = s.Mass();
        m.valid = true;

        // Axe le plus mince
        const double d[3] = {m.dx, m.dy, m.dz};
        const int thin = static_cast<int>(std::min_element(d, d + 3) - d);
        m.thickness = d[thin];
        m.sheetW = d[(thin + 1) % 3];
        m.sheetH = d[(thin + 2) % 3];
        const gp_Dir axis = thin == 0 ? gp::DX() : thin == 1 ? gp::DY() : gp::DZ();

        // Plus grande face plane perpendiculaire à cet axe : son contour est le parcours de découpe.
        double bestArea = 0;
        TopoDS_Face best;
        for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) {
            const TopoDS_Face f = TopoDS::Face(ex.Current());
            BRepAdaptor_Surface su(f, true);
            if (su.GetType() != GeomAbs_Plane) continue;
            if (!su.Plane().Axis().Direction().IsParallel(axis, 1e-6)) continue;
            GProp_GProps fp;
            BRepGProp::SurfaceProperties(f, fp);
            if (fp.Mass() > bestArea) { bestArea = fp.Mass(); best = f; }
        }
        if (!best.IsNull() && m.solid) {
            GProp_GProps lp;
            BRepGProp::LinearProperties(best, lp);
            m.cutLength = lp.Mass();
            for (TopExp_Explorer ex(best, TopAbs_WIRE); ex.More(); ex.Next()) ++m.pierces;
            // Tôle si la face couvre l'essentiel du format (pièce plate, pas un bloc usiné).
            m.flat = bestArea > 0.3 * m.sheetW * m.sheetH && m.thickness <= 0.5 * m.sheetW;
        }
    } catch (const Standard_Failure&) {
        m.valid = false;
    }
    return m;
}

} // namespace cao::geom
