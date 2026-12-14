#include "ShapeProps.h"

#include "Parallel.h"

#include <algorithm>
#include <thread>
#include <vector>

#include <BRepAdaptor_Surface.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <BRepBndLib.hxx>
#include <BRepGProp_Domain.hxx>
#include <BRepGProp_Face.hxx>
#include <BRepGProp_Sinert.hxx>
#include <BRepGProp_Vinert.hxx>
#include <Bnd_Box.hxx>
#include <TopoDS_Iterator.hxx>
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
        const TopoDS_Face& face = TopoDS::Face(ex.Current());
        TopLoc_Location loc;
        if (BRep_Tool::Surface(face, loc).IsNull()) continue;   // face de maillage (STL, OBJ, 3MF) : triangles seuls
        switch (BRepAdaptor_Surface(face, false).GetType()) {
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

namespace {
// Intégration adaptative répartie sur les cœurs (bêta 0.6), face par face, avec le même point de référence O pour
// toutes les faces (BRepGProp en choisit un par appel : des paquets de faces intégrés à part ne s'additionneraient
// pas). Même calcul que BRepGProp::VolumeProperties / SurfaceProperties avec une précision de 1e-4.
void adaptiveProperties(const TopoDS_Shape& shape, GProp_GProps& out, bool volume) {
    std::vector<TopoDS_Face> faces;
    for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) faces.push_back(TopoDS::Face(ex.Current()));
    Bnd_Box box;
    BRepBndLib::Add(shape, box);
    gp_Pnt o(0, 0, 0);
    if (!box.IsVoid()) o = gp_Pnt((box.CornerMin().XYZ() + box.CornerMax().XYZ()) / 2.0);
    const int cores = static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
    const int chunks = std::max(1, std::min(cores * 2, static_cast<int>(faces.size())));
    std::vector<GProp_GProps> part(static_cast<size_t>(chunks), GProp_GProps(o));
    parallelFor(chunks, [&](int c) {
        for (size_t i = static_cast<size_t>(c); i < faces.size(); i += static_cast<size_t>(chunks)) {
            try {
                const TopoDS_Face& f = faces[i];
                TopLoc_Location loc;
                if (BRep_Tool::Surface(f, loc).IsNull()) continue;   // face de maillage
                BRepGProp_Face bf;
                bf.Load(f);
                const bool natural = !TopoDS_Iterator(f).More();   // sans contour : limites naturelles
                BRepGProp_Domain bd;
                if (!natural) bd.Init(f);
                if (volume) {
                    BRepGProp_Vinert g;
                    g.SetLocation(o);
                    if (natural) g.Perform(bf, o, 1e-4);
                    else g.Perform(bf, bd, o, 1e-4);
                    part[static_cast<size_t>(c)].Add(g);
                } else {
                    BRepGProp_Sinert g;
                    g.SetLocation(o);
                    if (natural) g.Perform(bf, 1e-4);
                    else g.Perform(bf, bd, 1e-4);
                    part[static_cast<size_t>(c)].Add(g);
                }
            } catch (...) {
                // face ignorée (géométrie dégénérée), comme le fait BRepGProp
            }
        }
    });
    out = GProp_GProps(o);
    for (const GProp_GProps& p : part) out.Add(p);
}
} // namespace

void volumeProperties(const TopoDS_Shape& shape, GProp_GProps& out) {
    out = GProp_GProps();
    if (hasFreeformFaces(shape)) adaptiveProperties(shape, out, true);
    else BRepGProp::VolumeProperties(shape, out);
}

void surfaceProperties(const TopoDS_Shape& shape, GProp_GProps& out) {
    out = GProp_GProps();
    if (hasFreeformFaces(shape)) adaptiveProperties(shape, out, false);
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
