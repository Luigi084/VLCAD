#include "ShapeProps.h"

#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gp_Pnt.hxx>

namespace cao::geom {

bool hasFreeformFaces(const TopoDS_Shape& shape) {
    for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) {
        switch (BRepAdaptor_Surface(TopoDS::Face(ex.Current()), false).GetType()) {
        case GeomAbs_Plane:
        case GeomAbs_Cylinder:
        case GeomAbs_Cone:
        case GeomAbs_Sphere:
        case GeomAbs_Torus:
        case GeomAbs_SurfaceOfRevolution:   // révolution, extrusion : l'intégration rapide est juste pour elles
        case GeomAbs_SurfaceOfExtrusion: break;
        default: return true;   // B-spline, Bézier, décalée…
        }
    }
    return false;
}

void volumeProperties(const TopoDS_Shape& shape, GProp_GProps& out) {
    out = GProp_GProps();
    if (hasFreeformFaces(shape)) BRepGProp::VolumeProperties(shape, out, 1e-4);
    else BRepGProp::VolumeProperties(shape, out);
}

void surfaceProperties(const TopoDS_Shape& shape, GProp_GProps& out) {
    out = GProp_GProps();
    if (hasFreeformFaces(shape)) BRepGProp::SurfaceProperties(shape, out, 1e-4);
    else BRepGProp::SurfaceProperties(shape, out);
}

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
            volumeProperties(shape, v);
            p.volume = v.Mass();
            const gp_Pnt c = v.CentreOfMass();
            p.cx = c.X(); p.cy = c.Y(); p.cz = c.Z();
            p.hasVolume = true;
        }
        GProp_GProps a;
        surfaceProperties(shape, a);
        p.area = a.Mass();
        p.hasArea = p.area > 0.0;
    } catch (const Standard_Failure&) {
        // proprietes partielles : on renvoie ce qui a pu etre calcule
    }
    return p;
}

} // namespace cao::geom
