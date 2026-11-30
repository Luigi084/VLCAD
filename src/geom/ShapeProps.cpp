#include "ShapeProps.h"

#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <gp_Pnt.hxx>

namespace cao::geom {

ShapeProps computeProps(const TopoDS_Shape& shape) {
    ShapeProps p;
    if (shape.IsNull()) return p;
    try {
        // Boîte exacte (sans la marge de tolérance d'OpenCASCADE, qui affichait 120,067 au lieu de 120).
        Bnd_Box box;
        BRepBndLib::AddOptimal(shape, box, false, false);
        if (box.IsVoid()) BRepBndLib::Add(shape, box);   // maillage STL sans surface exacte
        if (!box.IsVoid()) {
            box.Get(p.xmin, p.ymin, p.zmin, p.xmax, p.ymax, p.zmax);
            p.hasBox = true;
        }
        for (TopExp_Explorer ex(shape, TopAbs_SOLID); ex.More(); ex.Next()) ++p.solidCount;
        if (p.solidCount > 0) {
            GProp_GProps v;
            BRepGProp::VolumeProperties(shape, v);
            p.volume = v.Mass();
            const gp_Pnt c = v.CentreOfMass();
            p.cx = c.X(); p.cy = c.Y(); p.cz = c.Z();
            p.hasVolume = true;
        }
        GProp_GProps a;
        BRepGProp::SurfaceProperties(shape, a);
        p.area = a.Mass();
        p.hasArea = p.area > 0.0;
    } catch (const Standard_Failure&) {
        // proprietes partielles : on renvoie ce qui a pu etre calcule
    }
    return p;
}

} // namespace cao::geom
