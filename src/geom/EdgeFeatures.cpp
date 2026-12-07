#include "EdgeFeatures.h"
#include "geom/Text.h"
#include "MeshIO.h"

#include <algorithm>
#include <cmath>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepFilletAPI_MakeChamfer.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>

namespace cao::geom {

namespace {

IoResult fail(const std::string& m) { return {false, m}; }

double diagonal(const TopoDS_Shape& s) {
    Bnd_Box b;
    BRepBndLib::Add(s, b);
    return b.IsVoid() ? 0 : std::sqrt(b.SquareExtent());
}

bool hasMesh(const TopoDS_Shape& s) {
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next())
        if (isMeshFace(TopoDS::Face(ex.Current()))) return true;
    return false;
}

// Prépare les arêtes : sans doublon, appartenant à la forme, pas d'arête dégénérée.
IoResult checkEdges(const TopoDS_Shape& shape, const std::vector<TopoDS_Edge>& edges, TopTools_IndexedMapOfShape& unique) {
    if (shape.IsNull()) return fail(tr("Pièce vide."));
    if (hasMesh(shape)) return fail(tr("Pièce maillée (STL, OBJ, 3MF) : pas d'arêtes exactes, congé et chanfrein impossibles."));
    if (edges.empty()) return fail(tr("Choisissez au moins une arête (ou une face pour toutes ses arêtes)."));
    TopTools_IndexedMapOfShape all;
    TopExp::MapShapes(shape, TopAbs_EDGE, all);
    for (const TopoDS_Edge& e : edges) {
        if (e.IsNull() || BRep_Tool::Degenerated(e)) continue;
        if (!all.Contains(e)) return fail(tr("Une arête choisie n'appartient pas à la pièce."));
        unique.Add(e);
    }
    if (unique.IsEmpty()) return fail(tr("Aucune arête utilisable."));
    return {true, {}};
}

IoResult finish(BRepBuilderAPI_MakeShape& mk, const char* what, TopoDS_Shape& out) {
    mk.Build();
    if (!mk.IsDone() || mk.Shape().IsNull())
        return fail(trf("%1 impossible : valeur trop grande pour ces arêtes, ou arêtes incompatibles "
                        "(essayez une valeur plus petite, ou moins d'arêtes à la fois).", {tr(what)}));
    const TopoDS_Shape r = mk.Shape();
    if (!BRepCheck_Analyzer(r).IsValid()) return fail(trf("%1 : résultat non valide (essayez une valeur plus petite).", {tr(what)}));
    out = r;
    return {true, {}};
}

} // namespace

namespace {

void curveInfo(const TopoDS_Edge& e, EdgeRef& r) {
    BRepAdaptor_Curve c(e);
    r.mid = c.Value(0.5 * (c.FirstParameter() + c.LastParameter()));
    r.length = GCPnts_AbscissaPoint::Length(c);
    if (c.GetType() == GeomAbs_Line) {
        r.type = 1;
        r.dir = c.Line().Direction();
    } else if (c.GetType() == GeomAbs_Circle) {
        r.type = 2;
        r.dir = c.Circle().Axis().Direction();
    }
}

void facesInfo(const TopoDS_Edge& e, const TopTools_ListOfShape& faces, EdgeRef& r) {
    TopTools_IndexedMapOfShape seen;
    for (TopTools_ListOfShape::Iterator it(faces); it.More(); it.Next()) {
        if (seen.Contains(it.Value())) continue;
        seen.Add(it.Value());
        const TopoDS_Face f = TopoDS::Face(it.Value());
        if (isMeshFace(f)) continue;
        BRepAdaptor_Surface a(f, false);
        if (a.GetType() != GeomAbs_Plane) continue;
        gp_Dir n = a.Plane().Axis().Direction();
        if (!a.Plane().Direct()) n.Reverse();
        if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
        if (r.planarFaces == 0) r.n1 = n;
        else if (r.planarFaces == 1) r.n2 = n;
        ++r.planarFaces;
    }
    // Ordre canonique : n1 « avant » n2 (comparaison lexicographique), pour comparer deux arêtes.
    if (r.planarFaces >= 2) {
        // (tolérance : un bruit numérique de signe sur une composante nulle ne doit pas inverser l'ordre)
        const gp_XYZ a = r.n1.XYZ(), b = r.n2.XYZ();
        auto greater = [](const gp_XYZ& p, const gp_XYZ& q) {
            for (int k = 1; k <= 3; ++k) {
                if (p.Coord(k) > q.Coord(k) + 1e-9) return true;
                if (p.Coord(k) < q.Coord(k) - 1e-9) return false;
            }
            return false;
        };
        if (greater(a, b)) std::swap(r.n1, r.n2);
    }
    (void)e;
}

bool sameSignature(const EdgeRef& a, const EdgeRef& b) {
    constexpr double ang = 1e-6;
    if (a.type != b.type || a.planarFaces != b.planarFaces) return false;
    if (a.type != 0 && !a.dir.IsParallel(b.dir, ang)) return false;
    if (a.planarFaces >= 1 && !a.n1.IsEqual(b.n1, ang)) return false;
    if (a.planarFaces >= 2 && !a.n2.IsEqual(b.n2, ang)) return false;
    return true;
}

} // namespace

EdgeRef edgeRef(const TopoDS_Edge& e) {
    EdgeRef r;
    try {
        curveInfo(e, r);
    } catch (const Standard_Failure&) {
    }
    return r;
}

EdgeRef edgeRef(const TopoDS_Edge& e, const TopoDS_Shape& shape) {
    EdgeRef r = edgeRef(e);
    try {
        TopTools_IndexedDataMapOfShapeListOfShape m;
        TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, m);
        if (m.Contains(e)) facesInfo(e, m.FindFromKey(e), r);
        r.hasSignature = true;
    } catch (const Standard_Failure&) {
    }
    return r;
}

std::vector<TopoDS_Edge> findEdges(const TopoDS_Shape& shape, const std::vector<EdgeRef>& refs, int* missing) {
    std::vector<TopoDS_Edge> out;
    int miss = 0;
    TopTools_IndexedDataMapOfShapeListOfShape m;
    TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, m);
    std::vector<EdgeRef> cand;
    std::vector<TopoDS_Edge> edges;
    for (int i = 1; i <= m.Extent(); ++i) {
        const TopoDS_Edge e = TopoDS::Edge(m.FindKey(i));
        if (BRep_Tool::Degenerated(e)) continue;
        EdgeRef r;
        try {
            curveInfo(e, r);
            facesInfo(e, m.FindFromIndex(i), r);
        } catch (const Standard_Failure&) {
            continue;
        }
        cand.push_back(r);
        edges.push_back(e);
    }
    const double tol = std::max(1e-4, 1e-6 * diagonal(shape));
    for (const EdgeRef& ref : refs) {
        // 1. Arête inchangée : même milieu, même longueur.
        int best = -1;
        double bestD = 1e300;
        for (int i = 0; i < int(cand.size()); ++i) {
            const double d = cand[size_t(i)].mid.Distance(ref.mid);
            if (d < bestD && std::abs(cand[size_t(i)].length - ref.length) <= 10 * tol) {
                bestD = d;
                best = i;
            }
        }
        if (best >= 0 && bestD <= 10 * tol) {
            out.push_back(edges[size_t(best)]);
            continue;
        }
        // 2. Arête allongée / déplacée : même signature, seule candidate ou nettement la plus proche.
        if (ref.hasSignature) {
            int b1 = -1, n = 0;
            double d1 = 1e300, d2 = 1e300;
            for (int i = 0; i < int(cand.size()); ++i) {
                if (!sameSignature(cand[size_t(i)], ref)) continue;
                ++n;
                const double d = cand[size_t(i)].mid.Distance(ref.mid);
                if (d < d1) { d2 = d1; d1 = d; b1 = i; }
                else if (d < d2) d2 = d;
            }
            if (b1 >= 0 && (n == 1 || d2 >= 1.5 * d1)) {
                out.push_back(edges[size_t(b1)]);
                continue;
            }
        }
        ++miss;
    }
    if (missing) *missing = miss;
    return out;
}

std::vector<TopoDS_Edge> faceEdges(const TopoDS_Shape& face) {
    std::vector<TopoDS_Edge> out;
    if (face.IsNull() || face.ShapeType() != TopAbs_FACE) return out;
    TopTools_IndexedMapOfShape m;
    for (TopExp_Explorer ex(face, TopAbs_EDGE); ex.More(); ex.Next()) {
        const TopoDS_Edge e = TopoDS::Edge(ex.Current());
        if (BRep_Tool::Degenerated(e) || BRep_Tool::IsClosed(e, TopoDS::Face(face))) continue;   // couture d'un cylindre
        m.Add(e);
    }
    for (int i = 1; i <= m.Extent(); ++i) out.push_back(TopoDS::Edge(m(i)));
    return out;
}

IoResult filletEdges(const TopoDS_Shape& shape, const std::vector<TopoDS_Edge>& edges, double radius, TopoDS_Shape& out) {
    try {
        if (!(radius > 0)) return fail(tr("Rayon positif attendu."));
        TopTools_IndexedMapOfShape unique;
        if (IoResult r = checkEdges(shape, edges, unique); !r.ok) return r;
        BRepFilletAPI_MakeFillet mk(shape);
        for (int i = 1; i <= unique.Extent(); ++i) mk.Add(radius, TopoDS::Edge(unique(i)));
        return finish(mk, GT_NOOP("Congé"), out);
    } catch (const Standard_Failure& e) {
        return fail(trf("Congé impossible (OpenCASCADE : %1). Essayez un rayon plus petit.",
                        {e.GetMessageString() ? std::string(e.GetMessageString()) : tr("erreur")}));
    }
}

IoResult chamferEdges(const TopoDS_Shape& shape, const std::vector<TopoDS_Edge>& edges, double distance, TopoDS_Shape& out) {
    try {
        if (!(distance > 0)) return fail(tr("Distance positive attendue."));
        TopTools_IndexedMapOfShape unique;
        if (IoResult r = checkEdges(shape, edges, unique); !r.ok) return r;
        BRepFilletAPI_MakeChamfer mk(shape);
        for (int i = 1; i <= unique.Extent(); ++i) mk.Add(distance, TopoDS::Edge(unique(i)));
        return finish(mk, GT_NOOP("Chanfrein"), out);
    } catch (const Standard_Failure& e) {
        return fail(trf("Chanfrein impossible (OpenCASCADE : %1). Essayez une distance plus petite.",
                        {e.GetMessageString() ? std::string(e.GetMessageString()) : tr("erreur")}));
    }
}

} // namespace cao::geom
