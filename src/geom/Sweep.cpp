#include "Sweep.h"
#include "Boolean.h"
#include "Chaining.h"
#include "Profile.h"
#include "Projection.h"
#include "geom/Text.h"

#include <cmath>
#include <BRepAdaptor_CompCurve.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_TransitionMode.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepLib.hxx>
#include <BRepOffsetAPI_MakePipeShell.hxx>
#include <BRepTools.hxx>
#include <BRep_Tool.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <Geom_Circle.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Solid.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>

namespace cao::geom {

namespace {

IoResult fail(const std::string& m) { return {false, m}; }
IoResult ok() { return {true, {}}; }

gp_Pnt P3(const Vec2& v) { return gp_Pnt(v.x, v.y, 0.0); }

double volumeOf(const TopoDS_Shape& s) {
    GProp_GProps p;
    BRepGProp::VolumeProperties(s, p);
    return p.Mass();
}

// Un seul fil (ouvert ou fermé) sous forme de solide balayé, bien orienté.
IoResult pipeOf(const TopoDS_Wire& profile, const TopoDS_Wire& spine, TopoDS_Shape& out) {
    BRepOffsetAPI_MakePipeShell ps(spine);
    ps.SetMode(false);   // trièdre de Frenet corrigé : pas de vrillage sur un chemin plan
    ps.SetTransitionMode(BRepBuilderAPI_RightCorner);
    ps.Add(profile, false, false);
    ps.Build();
    if (!ps.IsDone()) return fail(tr("Balayage impossible : le profil ne peut pas suivre ce chemin (rayon d'un arc plus petit que le profil, "
                                     "ou profil trop loin du début du chemin)."));
    if (!ps.MakeSolid()) return fail(tr("Balayage impossible : le résultat n'est pas fermé."));
    TopoDS_Shape s = ps.Shape();
    for (TopExp_Explorer ex(s, TopAbs_SOLID); ex.More(); ex.Next()) {
        TopoDS_Solid so = TopoDS::Solid(ex.Current());
        BRepLib::OrientClosedSolid(so);
        out = so;
        return ok();
    }
    return fail(tr("Balayage impossible : le résultat n'est pas un solide."));
}

} // namespace

IoResult sweepPath(const Drawing& path, const Frame3& frame, SweepPathInfo& out) {
    Drawing d;
    for (const Entity2D& e : path.entities)
        if (e.layer != kHiddenLayer && !isConstruction(e)) d.entities.push_back(e);
    if (d.entities.empty()) return fail(tr("Le chemin est vide : dessinez des lignes et des arcs bout à bout."));
    out = SweepPathInfo{};
    try {
        std::vector<Entity2D> circles;
        const std::vector<Piece> pieces = piecesFromDrawing(d, circles);
        TopoDS_Wire wire;
        int segments = 0;
        bool closed = false;
        if (!circles.empty()) {
            if (circles.size() > 1 || !pieces.empty())
                return fail(tr("Le chemin doit être d'un seul tenant : un cercle seul, ou des lignes et des arcs bout à bout."));
            const Entity2D& c = circles.front();
            const gp_Circ circ(gp_Ax2(P3(c.center), gp::DZ(), gp::DX()), c.radius);
            wire = BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(circ).Edge()).Wire();
            segments = 1;
            closed = true;
            out.minArcRadius = c.radius;
        } else {
            const std::vector<Chain> chains = chainPieces(pieces, 0.01);
            if (chains.size() != 1)
                return fail(trf("Le chemin doit être d'un seul tenant : %1 morceaux séparés trouvés (les extrémités doivent se toucher).",
                                {std::to_string(chains.size())}));
            const Chain& ch = chains.front();
            BRepBuilderAPI_MakeWire mw;
            for (const Piece& pc : ch.pieces) {
                if (pc.arc) {
                    GC_MakeArcOfCircle arc(P3(pc.p), P3(pc.m), P3(pc.q));
                    if (!arc.IsDone()) return fail(tr("Chemin : arc invalide."));
                    const double r = Handle(Geom_Circle)::DownCast(arc.Value()->BasisCurve())->Radius();
                    if (out.minArcRadius == 0 || r < out.minArcRadius) out.minArcRadius = r;
                    mw.Add(BRepBuilderAPI_MakeEdge(arc.Value()).Edge());
                } else {
                    if (std::hypot(pc.q.x - pc.p.x, pc.q.y - pc.p.y) < 1e-6) continue;
                    mw.Add(BRepBuilderAPI_MakeEdge(P3(pc.p), P3(pc.q)).Edge());
                }
                if (!mw.IsDone()) return fail(tr("Chemin : les morceaux ne se raccordent pas."));
                ++segments;
            }
            if (segments == 0) return fail(tr("Le chemin est vide : dessinez des lignes et des arcs bout à bout."));
            wire = mw.Wire();
            closed = ch.closed;
        }
        out.wire = TopoDS::Wire(placeOnFrame(wire, frame));
        out.closed = closed;
        out.segments = segments;
        // Point et tangente au départ : début de la première arête ajoutée (le fil garde l'ordre et le sens dessinés).
        BRepAdaptor_CompCurve cc(out.wire);
        gp_Pnt p;
        gp_Vec v;
        cc.D1(cc.FirstParameter(), p, v);
        GProp_GProps g;
        BRepGProp::LinearProperties(out.wire, g);
        out.length = g.Mass();
        out.start = p;
        if (v.Magnitude() < 1e-12) return fail(tr("Chemin : tangente nulle au départ."));
        out.tangent = gp_Dir(v);
        return ok();
    } catch (const Standard_Failure& e) {
        return fail(trf("Chemin invalide (erreur OpenCASCADE : %1).", {std::string(e.GetMessageString() ? e.GetMessageString() : "?")}));
    }
}

IoResult sweepProfileFrame(const Drawing& path, const Frame3& pathFrame, Frame3& out) {
    SweepPathInfo info;
    if (IoResult r = sweepPath(path, pathFrame, info); !r.ok) return r;
    out.ox = info.start.X();
    out.oy = info.start.Y();
    out.oz = info.start.Z();
    out.nx = info.tangent.X();
    out.ny = info.tangent.Y();
    out.nz = info.tangent.Z();
    // Axe X : normale du plan du chemin (perpendiculaire à la tangente, puisque le chemin est dans ce plan).
    gp_Vec x(pathFrame.nx, pathFrame.ny, pathFrame.nz);
    x -= gp_Vec(info.tangent) * x.Dot(gp_Vec(info.tangent));
    if (x.Magnitude() < 1e-9) x = gp_Vec(pathFrame.xx, pathFrame.xy, pathFrame.xz);
    x.Normalize();
    out.xx = x.X();
    out.xy = x.Y();
    out.xz = x.Z();
    return ok();
}

IoResult sweepFaces(const std::vector<TopoDS_Face>& faces, const TopoDS_Wire& spine, TopoDS_Shape& out) {
    if (faces.empty()) return fail(tr("Balayage : aucun profil fermé."));
    try {
        TopoDS_Shape result;
        for (const TopoDS_Face& f : faces) {
            const TopoDS_Wire outer = BRepTools::OuterWire(f);
            TopoDS_Shape solid;
            if (IoResult r = pipeOf(outer, spine, solid); !r.ok) return r;
            // Trous du profil (tube) : balayés à part puis retirés.
            for (TopExp_Explorer ex(f, TopAbs_WIRE); ex.More(); ex.Next()) {
                const TopoDS_Wire w = TopoDS::Wire(ex.Current());
                if (w.IsSame(outer)) continue;
                TopoDS_Shape hole, cut;
                if (IoResult r = pipeOf(w, spine, hole); !r.ok) return r;
                if (IoResult r = combine(solid, hole, BoolOp::Cut, cut); !r.ok) return r;
                solid = cut;
            }
            if (result.IsNull()) {
                result = solid;
            } else {
                TopoDS_Shape fused;
                if (IoResult r = combine(result, solid, BoolOp::Fuse, fused); !r.ok) return r;
                result = fused;
            }
        }
        if (volumeOf(result) <= 1e-9 || !BRepCheck_Analyzer(result).IsValid())
            return fail(tr("Balayage impossible : le profil se recoupe le long du chemin (arc trop serré pour la taille du profil ?)."));
        out = result;
        return ok();
    } catch (const Standard_Failure& e) {
        return fail(trf("Balayage impossible (erreur OpenCASCADE : %1).", {std::string(e.GetMessageString() ? e.GetMessageString() : "?")}));
    }
}

} // namespace cao::geom
