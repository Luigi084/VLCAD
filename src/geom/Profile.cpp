#include "Profile.h"
#include "geom/Text.h"
#include "Chaining.h"

#include <algorithm>
#include <cmath>

#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Circ.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GProp_GProps.hxx>
#include <Geom_Plane.hxx>
#include <ShapeFix_Face.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Wire.hxx>
#include <gp.hxx>
#include <gp_Ax2.hxx>
#include <gp_Ax3.hxx>
#include <gp_Dir.hxx>
#include <gp_Trsf.hxx>
#include <gp_Circ.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

namespace cao::geom {

namespace { constexpr double M_PI_VALUE = 3.14159265358979323846; }

namespace {

IoResult fail(const std::string& m) { return {false, m}; }
IoResult success() { return {true, {}}; }

gp_Pnt P3(const Vec2& v) { return gp_Pnt(v.x, v.y, 0.0); }

TopoDS_Edge makeEdge(const Piece& pc) {
    if (pc.arc) {
        GC_MakeArcOfCircle arc(P3(pc.p), P3(pc.m), P3(pc.q));
        if (arc.IsDone()) {
            BRepBuilderAPI_MakeEdge me(arc.Value());
            if (me.IsDone()) return me.Edge();
        }
        // points alignés : on retombe sur un segment
    }
    BRepBuilderAPI_MakeEdge me(P3(pc.p), P3(pc.q));
    return me.IsDone() ? me.Edge() : TopoDS_Edge();
}

struct Loop {
    TopoDS_Wire wire;
    TopoDS_Face face;
    double area = 0;
    gp_Pnt probe;
};

bool finishLoop(const TopoDS_Wire& wire, Loop& loop) {
    BRepBuilderAPI_MakeFace mf(wire, true);
    if (!mf.IsDone()) return false;
    loop.wire = wire;
    loop.face = mf.Face();
    GProp_GProps g;
    BRepGProp::SurfaceProperties(loop.face, g);
    loop.area = std::fabs(g.Mass());
    TopExp_Explorer ex(wire, TopAbs_EDGE);
    if (!ex.More()) return false;
    BRepAdaptor_Curve c(TopoDS::Edge(ex.Current()));
    loop.probe = c.Value(0.5 * (c.FirstParameter() + c.LastParameter()));
    return loop.area > 1e-9;
}

TopoDS_Face normalizeFace(const TopoDS_Face& f) {
    ShapeFix_Face fix(f);
    fix.Perform();
    fix.FixOrientation();
    TopoDS_Face out = fix.Face();
    Handle(Geom_Plane) plane = Handle(Geom_Plane)::DownCast(BRep_Tool::Surface(out));
    if (!plane.IsNull()) {
        gp_Dir n = plane->Axis().Direction();
        if (out.Orientation() == TopAbs_REVERSED) n.Reverse();
        if (n.Z() < 0) out = TopoDS::Face(out.Reversed());   // normale vers +Z
    }
    return out;
}

} // namespace

bool closeOnAxis(Drawing& d, const Vec2& a, const Vec2& b, double tol) {
    const double ax = b.x - a.x, ay = b.y - a.y, len = std::hypot(ax, ay);
    if (len < 1e-12) return false;
    std::vector<Vec2> ends;
    for (const Entity2D& e : d.entities) {
        if (e.kind == EntityKind::Line) {
            ends.push_back(e.a);
            ends.push_back(e.b);
        } else if (e.kind == EntityKind::Arc) {
            const double s = e.startDeg * M_PI_VALUE / 180.0, t = e.endDeg * M_PI_VALUE / 180.0;
            ends.push_back({e.center.x + e.radius * std::cos(s), e.center.y + e.radius * std::sin(s)});
            ends.push_back({e.center.x + e.radius * std::cos(t), e.center.y + e.radius * std::sin(t)});
        } else if (e.kind == EntityKind::Polyline && !e.closed && e.points.size() >= 2) {
            ends.push_back(e.points.front());
            ends.push_back(e.points.back());
        }
    }
    std::vector<Vec2> free;
    for (size_t i = 0; i < ends.size(); ++i) {
        int same = 0;
        for (size_t j = 0; j < ends.size(); ++j)
            if (i != j && std::hypot(ends[i].x - ends[j].x, ends[i].y - ends[j].y) <= tol) ++same;
        if (same == 0) free.push_back(ends[i]);
    }
    if (free.size() != 2) return false;
    for (const Vec2& p : free)
        if (std::abs(ax * (p.y - a.y) - ay * (p.x - a.x)) / len > tol) return false;
    if (std::hypot(free[0].x - free[1].x, free[0].y - free[1].y) <= tol) return false;
    Entity2D closing;
    closing.kind = EntityKind::Line;
    closing.a = free[0];
    closing.b = free[1];
    d.entities.push_back(closing);
    return true;
}

IoResult buildProfile(const Drawing& drawing, ProfileResult& out, double tol) {
    try {
        std::vector<Entity2D> circles;
        std::vector<Piece> pieces = piecesFromDrawing(drawing, circles);
        const std::vector<Chain> chains = chainPieces(std::move(pieces), tol);

        std::vector<Loop> loops;
        int open = 0;

        for (const Entity2D& c : circles) {
            BRepBuilderAPI_MakeEdge me(gp_Circ(gp_Ax2(gp_Pnt(c.center.x, c.center.y, 0.0), gp::DZ()), c.radius));
            if (!me.IsDone()) continue;
            BRepBuilderAPI_MakeWire mw(me.Edge());
            Loop l;
            if (mw.IsDone() && finishLoop(mw.Wire(), l)) loops.push_back(l);
        }
        for (const Chain& ch : chains) {
            if (!ch.closed) { ++open; continue; }
            BRepBuilderAPI_MakeWire mw;
            bool bad = false;
            for (const Piece& pc : ch.pieces) {
                const TopoDS_Edge e = makeEdge(pc);
                if (e.IsNull()) { bad = true; break; }
                mw.Add(e);
                if (!mw.IsDone()) { bad = true; break; }
            }
            Loop l;
            if (bad || !BRep_Tool::IsClosed(mw.Wire()) || !finishLoop(mw.Wire(), l)) { ++open; continue; }
            loops.push_back(l);
        }

        out = ProfileResult{};
        out.closedLoops = static_cast<int>(loops.size());
        out.openChains = open;
        if (loops.empty())
            return fail(trf("Aucun contour fermé dans le dessin (%1 chaîne(s) ouverte(s)). Vérifiez que les extrémités se rejoignent.",
                            {std::to_string(open)}));

        // Imbrication : profondeur = nombre de contours plus grands qui contiennent celui-ci.
        const size_t n = loops.size();
        std::vector<int> depth(n, 0);
        std::vector<int> parent(n, -1);
        for (size_t i = 0; i < n; ++i) {
            double bestArea = 0;
            for (size_t j = 0; j < n; ++j) {
                if (i == j || loops[j].area <= loops[i].area) continue;
                BRepClass_FaceClassifier cls(loops[j].face, loops[i].probe, 1e-6);
                if (cls.State() == TopAbs_IN) {
                    ++depth[i];
                    if (parent[i] < 0 || loops[j].area < bestArea) { parent[i] = static_cast<int>(j); bestArea = loops[j].area; }
                }
            }
        }

        for (size_t i = 0; i < n; ++i) {
            if (depth[i] % 2 != 0) continue;   // trou : rattaché à son parent
            BRepBuilderAPI_MakeFace mf(loops[i].wire, true);
            for (size_t h = 0; h < n; ++h)
                if (depth[h] % 2 != 0 && parent[h] == static_cast<int>(i))
                    mf.Add(TopoDS::Wire(loops[h].wire.Reversed()));
            if (mf.IsDone()) out.faces.push_back(normalizeFace(mf.Face()));
        }
        if (out.faces.empty()) return fail(tr("Impossible de construire une face a partir des contours."));
        return success();
    } catch (const Standard_Failure& e) {
        const char* m = e.GetMessageString();
        return fail(trf("Erreur OpenCASCADE : %1", {m ? std::string(m) : tr("inconnue")}));
    }
}

IoResult extrude(const ProfileResult& profile, double distance, TopoDS_Shape& out) {
    try {
        if (profile.faces.empty()) return fail(tr("Aucun profil a extruder."));
        if (std::fabs(distance) < 1e-9) return fail(tr("La distance d'extrusion est nulle."));

        std::vector<TopoDS_Shape> solids;
        for (const TopoDS_Face& f : profile.faces) {
            BRepPrimAPI_MakePrism prism(f, gp_Vec(0.0, 0.0, distance));
            if (!prism.IsDone()) return fail(tr("Echec de l'extrusion."));
            const TopoDS_Shape s = prism.Shape();
            bool any = false;
            for (TopExp_Explorer ex(s, TopAbs_SOLID); ex.More(); ex.Next()) {
                TopoDS_Shape solid = ex.Current();
                GProp_GProps g;
                BRepGProp::VolumeProperties(solid, g);
                if (g.Mass() < 0) solid.Reverse();   // solide retourne : on corrige l'orientation
                solids.push_back(solid);
                any = true;
            }
            if (!any) return fail(tr("L'extrusion n'a produit aucun solide."));
        }
        if (solids.size() == 1) {
            out = solids.front();
        } else {
            BRep_Builder bb;
            TopoDS_Compound comp;
            bb.MakeCompound(comp);
            for (const TopoDS_Shape& s : solids) bb.Add(comp, s);
            out = comp;
        }
        return success();
    } catch (const Standard_Failure& e) {
        const char* m = e.GetMessageString();
        return fail(trf("Erreur OpenCASCADE : %1", {m ? std::string(m) : tr("inconnue")}));
    }
}

TopoDS_Shape placeOnFrame(const TopoDS_Shape& shape, const Frame3& f) {
    if (shape.IsNull()) return shape;
    const gp_Ax3 target(gp_Pnt(f.ox, f.oy, f.oz), gp_Dir(f.nx, f.ny, f.nz), gp_Dir(f.xx, f.xy, f.xz));
    gp_Trsf toLocal;
    toLocal.SetTransformation(target);        // global -> repere de l'esquisse
    const gp_Trsf toGlobal = toLocal.Inverted();
    return BRepBuilderAPI_Transform(shape, toGlobal, true).Shape();
}

TopoDS_Shape placeOnPlane(const TopoDS_Shape& shape, SketchPlane plane) {
    if (plane == SketchPlane::XY) return shape;
    return placeOnFrame(shape, frameOf(plane));
}

} // namespace cao::geom


namespace cao::geom {

IoResult revolve(const ProfileResult& profile, const Vec2& a, const Vec2& b, double angleDeg, TopoDS_Shape& out) {
    try {
        if (profile.faces.empty()) return fail(tr("Aucun profil à faire tourner."));
        const double L = std::hypot(b.x - a.x, b.y - a.y);
        if (L < 1e-9) return fail(tr("L'axe de révolution est de longueur nulle."));
        if (angleDeg <= 1e-6 || angleDeg > 360.0) return fail(tr("L'angle doit être compris entre 0 et 360°."));
        // Le profil doit rester d'un seul côté de l'axe (il peut le toucher).
        const double ux = (b.x - a.x) / L, uy = (b.y - a.y) / L;
        double minSide = 0, maxSide = 0;
        for (const TopoDS_Face& f : profile.faces) {
            for (TopExp_Explorer ex(f, TopAbs_EDGE); ex.More(); ex.Next()) {
                BRepAdaptor_Curve c(TopoDS::Edge(ex.Current()));
                for (int k = 0; k <= 16; ++k) {
                    const gp_Pnt p = c.Value(c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * k / 16.0);
                    const double side = ux * (p.Y() - a.y) - uy * (p.X() - a.x);
                    minSide = std::min(minSide, side);
                    maxSide = std::max(maxSide, side);
                }
            }
        }
        if (minSide < -1e-6 && maxSide > 1e-6)
            return fail(tr("Le profil traverse l'axe de révolution : il doit rester d'un seul côté de l'axe."));
        const gp_Ax1 axis(gp_Pnt(a.x, a.y, 0), gp_Dir(ux, uy, 0));
        const double angle = angleDeg >= 360.0 - 1e-9 ? 2 * M_PI_VALUE : angleDeg * M_PI_VALUE / 180.0;
        std::vector<TopoDS_Shape> solids;
        for (const TopoDS_Face& f : profile.faces) {
            BRepPrimAPI_MakeRevol rev(f, axis, angle);
            if (!rev.IsDone()) return fail(tr("Échec de la révolution."));
            for (TopExp_Explorer ex(rev.Shape(), TopAbs_SOLID); ex.More(); ex.Next()) {
                TopoDS_Shape solid = ex.Current();
                GProp_GProps g;
                BRepGProp::VolumeProperties(solid, g);
                if (g.Mass() < 0) solid.Reverse();
                solids.push_back(solid);
            }
        }
        if (solids.empty()) return fail(tr("La révolution n'a produit aucun solide."));
        if (solids.size() == 1) {
            out = solids.front();
        } else {
            BRep_Builder bb;
            TopoDS_Compound comp;
            bb.MakeCompound(comp);
            for (const TopoDS_Shape& s : solids) bb.Add(comp, s);
            out = comp;
        }
        return success();
    } catch (const Standard_Failure& e) {
        return fail(trf("Erreur OpenCASCADE : %1", {e.GetMessageString() ? std::string(e.GetMessageString()) : tr("inconnue")}));
    }
}

TopoDS_Shape drawingToEdges(const Drawing& d, const Frame3& frame, const std::string& skipLayer) {
    BRep_Builder b;
    TopoDS_Compound c;
    b.MakeCompound(c);
    auto P = [](const Vec2& v) { return gp_Pnt(v.x, v.y, 0); };
    auto addSeg = [&](const Vec2& a, const Vec2& e) {
        if (std::hypot(e.x - a.x, e.y - a.y) < 1e-9) return;
        BRepBuilderAPI_MakeEdge me(P(a), P(e));
        if (me.IsDone()) b.Add(c, me.Edge());
    };
    constexpr double kPiLocal = 3.14159265358979323846;
    for (const Entity2D& e : d.entities) {
        if (!skipLayer.empty() && e.layer == skipLayer) continue;
        try {
            switch (e.kind) {
            case EntityKind::Line: addSeg(e.a, e.b); break;
            case EntityKind::Circle:
                if (e.radius > 1e-9) b.Add(c, BRepBuilderAPI_MakeEdge(gp_Circ(gp_Ax2(P(e.center), gp::DZ()), e.radius)).Edge());
                break;
            case EntityKind::Arc: {
                if (e.radius <= 1e-9) break;
                const gp_Circ circ(gp_Ax2(P(e.center), gp::DZ()), e.radius);
                double a0 = e.startDeg * kPiLocal / 180.0, a1 = e.endDeg * kPiLocal / 180.0;
                if (a1 <= a0) a1 += 2 * kPiLocal;
                b.Add(c, BRepBuilderAPI_MakeEdge(circ, a0, a1).Edge());
                break;
            }
            case EntityKind::Polyline: {
                const size_t n = e.points.size();
                for (size_t k = 1; k < n; ++k) addSeg(e.points[k - 1], e.points[k]);
                if (e.closed && n > 2) addSeg(e.points[n - 1], e.points[0]);
                break;
            }
            }
        } catch (...) {
        }
    }
    return placeOnFrame(c, frame);
}

} // namespace cao::geom
