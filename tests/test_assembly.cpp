// Contraintes d'assemblage : coïncidence, distance, concentricité, solveur, déplacement avec rotation, projet (bêta 0.2).
#include <QtTest>
#include <cmath>
#include <set>

#include <BRepAdaptor_Surface.hxx>
#include <BRep_Tool.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBndLib.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <Bnd_Box.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS.hxx>
#include <gp_Ax2.hxx>

#include "geom/Assembly.h"
#include "geom/Document.h"
#include "geom/Feature.h"
#include "geom/Pattern.h"
#include "project/Project.h"

using namespace cao::geom;

namespace {
const double kPi = 3.14159265358979323846;

TopoDS_Shape box(double x, double y, double z, double dx, double dy, double dz) {
    return BRepPrimAPI_MakeBox(gp_Pnt(x, y, z), dx, dy, dz).Shape();
}

// Face plane de normale extérieure n passant par le point p (ou face cylindrique si n est nul et r > 0).
TopoDS_Face planeFace(const TopoDS_Shape& s, const gp_Dir& n, double level) {
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face f = TopoDS::Face(ex.Current());
        const FaceRef r = faceRef(f);
        if (r.type == 1 && r.dir.IsEqual(n, 1e-9) && std::abs(r.center.XYZ().Dot(n.XYZ()) - level) < 1e-6) return f;
    }
    return {};
}
TopoDS_Face cylFace(const TopoDS_Shape& s, double radius) {
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face f = TopoDS::Face(ex.Current());
        BRepAdaptor_Surface a(f);
        if (a.GetType() == GeomAbs_Cylinder && std::abs(a.Cylinder().Radius() - radius) < 1e-9) return f;
    }
    return {};
}

void bounds(const TopoDS_Shape& s, double b[6]) {
    Bnd_Box bb;
    BRepBndLib::Add(s, bb);
    bb.SetGap(0);
    bb.Get(b[0], b[1], b[2], b[3], b[4], b[5]);
}
bool near(double a, double b, double tol = 1e-5) { return std::abs(a - b) <= tol; }

Mate mate(MateType t, const Document& d, int pa, const TopoDS_Face& fa, int pb, const TopoDS_Face& fb, double value = 0, bool flip = false) {
    Mate m;
    m.type = t;
    m.a = {d.part(pa).id, faceRef(fa)};
    m.b = {d.part(pb).id, faceRef(fb)};
    m.value = value;
    m.flip = flip;
    m.name = mateTypeName(t);
    return m;
}

// Résout et applique les mouvements au document ; faux si échec.
bool solveApply(Document& d, MateSolve* res = nullptr) {
    MateSolve s;
    const IoResult r = solveMates(d.parts(), d.mates(), s);
    if (res) *res = s;
    if (!r.ok) {
        qWarning("%s", r.message.c_str());
        return false;
    }
    for (const auto& [i, t] : s.moves) d.moveRigid(i, t, "Déplacement");
    return true;
}

// Sommet au point p ; arête droite de milieu m (bêta 0.14).
TopoDS_Shape vertexAt(const TopoDS_Shape& s, const gp_Pnt& p) {
    for (TopExp_Explorer ex(s, TopAbs_VERTEX); ex.More(); ex.Next())
        if (BRep_Tool::Pnt(TopoDS::Vertex(ex.Current())).Distance(p) < 1e-7) return ex.Current();
    return {};
}
TopoDS_Shape edgeAt(const TopoDS_Shape& s, const gp_Pnt& mid) {
    for (TopExp_Explorer ex(s, TopAbs_EDGE); ex.More(); ex.Next())
        if (mateEdgeRef(TopoDS::Edge(ex.Current())).center.Distance(mid) < 1e-7) return ex.Current();
    return {};
}
TopoDS_Shape circleEdge(const TopoDS_Shape& s, double z) {
    for (TopExp_Explorer ex(s, TopAbs_EDGE); ex.More(); ex.Next()) {
        const FaceRef r = mateEdgeRef(TopoDS::Edge(ex.Current()));
        if (r.type == 2 && std::abs(r.center.Z() - z) < 1e-7) return ex.Current();
    }
    return {};
}
Mate mateEl(MateType t, const Document& d, int pa, const TopoDS_Shape& ea, int pb, const TopoDS_Shape& eb, double value = 0) {
    Mate m;
    m.type = t;
    m.a = mateRefOf(d.part(pa).id, ea);
    m.b = mateRefOf(d.part(pb).id, eb);
    m.value = value;
    m.name = mateTypeName(t);
    return m;
}
double mateValue(const Document& d, int k) {
    double v = -1e9;
    return currentMateValue(d.parts(), d.mates()[size_t(k)], v) ? v : -1e9;
}
gp_Pnt elementPoint(const Document& d, int part, const MateRef& r) {
    const TopoDS_Shape e = findMateElement(d.part(part).shape, r);
    if (e.IsNull()) return gp_Pnt(1e9, 1e9, 1e9);
    return r.kind == MateRefKind::Vertex ? BRep_Tool::Pnt(TopoDS::Vertex(e)) : mateEdgeRef(TopoDS::Edge(e)).center;
}
} // namespace

class TestAssembly : public QObject {
    Q_OBJECT
private slots:
    void idsAndRemoval() {
        Document d;
        d.add("A", box(0, 0, 0, 10, 10, 10));
        d.add("B", box(20, 0, 0, 10, 10, 10));
        QCOMPARE(d.part(0).id, 1u);
        QCOMPARE(d.part(1).id, 2u);
        Part copy = d.part(1);   // collage : même identifiant -> renuméroté
        d.insert(2, copy);
        QCOMPARE(d.part(2).id, 3u);
        d.setMates({mate(MateType::Coincident, d, 0, planeFace(d.part(0).shape, gp::DZ(), 10), 1,
                         planeFace(d.part(1).shape, -gp::DZ(), 0))});
        d.checkpoint();
        d.remove(1);   // la pièce B emporte sa contrainte
        QVERIFY(d.mates().empty());
        QVERIFY(d.undo());
        QCOMPARE(int(d.mates().size()), 1);
        QCOMPARE(d.indexOfId(2), 1);
    }

    void coincidentMinimalMotion() {
        Document d;
        d.add("Socle", box(0, 0, 0, 40, 40, 20));
        d.add("Cube", box(50, 30, 5, 10, 10, 10));
        d.setMates({mate(MateType::Coincident, d, 0, planeFace(d.part(0).shape, gp::DZ(), 20), 1,
                         planeFace(d.part(1).shape, -gp::DZ(), -5))});
        MateSolve s;
        QVERIFY(solveApply(d, &s));
        QCOMPARE(int(s.moves.size()), 1);
        QCOMPARE(s.moves[0].first, 1);   // la première pièce du groupe reste en place
        double b[6];
        bounds(d.part(1).shape, b);
        // Seule la hauteur change : le cube se pose sur le socle sans glisser ni tourner.
        QVERIFY(near(b[0], 50) && near(b[1], 30) && near(b[2], 20) && near(b[3], 60) && near(b[4], 40) && near(b[5], 30));
        QVERIFY(near(mateError(d.parts(), d.mates()[0]), 0, 1e-6));
        // Distance 5 mm : la face du cube monte de 5 mm.
        std::vector<Mate> m = d.mates();
        m[0].type = MateType::Distance;
        m[0].value = 5;
        d.setMates(m);
        QVERIFY(solveApply(d));
        bounds(d.part(1).shape, b);
        QVERIFY(near(b[2], 25) && near(b[5], 35) && near(b[0], 50));
        // Pièce fixée : c'est l'autre qui bouge.
        d.setFixed(1, true);
        m[0].value = 0;
        d.setMates(m);
        QVERIFY(solveApply(d, &s));
        QCOMPARE(s.moves[0].first, 0);
        bounds(d.part(0).shape, b);
        QVERIFY(near(b[5], 25) && near(b[2], 5));
    }

    void halfTurnAndFlip() {
        Document d;
        d.add("Socle", box(0, 0, 0, 40, 40, 20));
        d.add("Cube", box(50, 0, 0, 10, 10, 10));
        // Dessus du cube contre le dessus du socle : le cube doit se retourner.
        const TopoDS_Face top = planeFace(d.part(1).shape, gp::DZ(), 10);
        d.setMates({mate(MateType::Coincident, d, 0, planeFace(d.part(0).shape, gp::DZ(), 20), 1, top)});
        QVERIFY(solveApply(d));
        QVERIFY(near(mateError(d.parts(), d.mates()[0]), 0, 1e-6));
        double b[6];
        bounds(d.part(1).shape, b);
        QVERIFY(near(b[2], 20, 1e-5) && near(b[5], 30, 1e-5));
        // Faces alignées (flip) : le cube se pose à côté, dessus au même niveau que le socle.
        Document e;
        e.add("Socle", box(0, 0, 0, 40, 40, 20));
        e.add("Cube", box(50, 0, 3, 10, 10, 10));
        e.setMates({mate(MateType::Coincident, e, 0, planeFace(e.part(0).shape, gp::DZ(), 20), 1,
                         planeFace(e.part(1).shape, gp::DZ(), 13), 0, true)});
        QVERIFY(solveApply(e));
        bounds(e.part(1).shape, b);
        QVERIFY(near(b[5], 20) && near(b[2], 10) && near(b[0], 50));
    }

    void concentricPinAndBolt() {
        // Plaque percée Ø 10 en (20, 20) ; axe Ø 10 couché selon X, ailleurs.
        Document d;
        const TopoDS_Shape plate = BRepAlgoAPI_Cut(box(0, 0, 0, 40, 40, 10),
                                                   BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(20, 20, -1), gp::DZ()), 5, 12).Shape()).Shape();
        d.add("Plaque", plate);
        // Vis : tête Ø 16 x 5 sur tige Ø 10 x 30, posée de travers.
        const TopoDS_Shape bolt = BRepAlgoAPI_Fuse(BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(80, 0, 40), gp::DX()), 5, 30).Shape(),
                                                   BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(75, 0, 40), gp::DX()), 8, 5).Shape()).Shape();
        d.add("Vis", bolt);
        const TopoDS_Face hole = cylFace(d.part(0).shape, 5), shank = cylFace(d.part(1).shape, 5);
        QVERIFY(!hole.IsNull() && !shank.IsNull());
        // Dessous de la tête : face plane de normale +X en x = 80 (couronne autour de la tige).
        const TopoDS_Face under = planeFace(d.part(1).shape, gp::DX(), 80);
        QVERIFY(!under.IsNull());
        d.setMates({mate(MateType::Concentric, d, 0, hole, 1, shank),
                    mate(MateType::Coincident, d, 0, planeFace(d.part(0).shape, gp::DZ(), 10), 1, under)});
        MateSolve s;
        QVERIFY(solveApply(d, &s));
        for (const Mate& m : d.mates()) QVERIFY(near(mateError(d.parts(), m), 0, 1e-6));
        // Vis verticale, tige dans le trou, tête sur la plaque (z 10 à 15), tige vers le bas (z -20 à 10).
        double b[6];
        bounds(d.part(1).shape, b);
        QVERIFY(near(b[0], 12) && near(b[3], 28) && near(b[1], 12) && near(b[4], 28));
        QVERIFY(near(b[2], -20) && near(b[5], 15));
    }

    void randomStarts() {
        // Même vis, départs quelconques (rotations dans tous les sens, demi-tours compris) : toujours résolu.
        const TopoDS_Shape plate = BRepAlgoAPI_Cut(box(0, 0, 0, 40, 40, 10),
                                                   BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(20, 20, -1), gp::DZ()), 5, 12).Shape()).Shape();
        const TopoDS_Shape bolt0 = BRepAlgoAPI_Fuse(BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, 5), gp::DZ()), 5, 30).Shape(),
                                                    BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, 0), gp::DZ()), 8, 5).Shape()).Shape();
        unsigned seed = 12345;
        auto rnd = [&seed] { seed = seed * 1103515245u + 12345u; return double((seed >> 8) & 0xFFFF) / 65535.0; };
        int solved = 0;
        const int runs = 24;
        for (int k = 0; k < runs; ++k) {
            gp_Trsf t;
            gp_Dir axis(rnd() - 0.5, rnd() - 0.5, rnd() - 0.5 + 1e-3);
            if (k == 0) axis = gp::DX();   // demi-tour exact
            t.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), axis), k == 0 ? kPi : (rnd() * 2 - 1) * kPi);
            gp_Trsf mv;
            mv.SetTranslation(gp_Vec(60 + 40 * rnd(), -30 + 60 * rnd(), 40 * rnd()));
            mv.Multiply(t);
            Document d;
            d.add("Plaque", plate);
            d.add("Vis", rigidMoved(bolt0, mv));
            // Dessous de la tête (couronne autour de la tige) : normale +Z avant déplacement, au niveau z = 5.
            gp_Dir under = gp::DZ();
            under.Transform(mv);
            TopoDS_Face uf;
            for (TopExp_Explorer ex(d.part(1).shape, TopAbs_FACE); ex.More(); ex.Next()) {
                const FaceRef r = faceRef(TopoDS::Face(ex.Current()));
                if (r.type == 1 && r.dir.IsEqual(under, 1e-6) && r.area > 100) uf = TopoDS::Face(ex.Current());
            }
            QVERIFY(!uf.IsNull());
            d.setMates({mate(MateType::Concentric, d, 0, cylFace(d.part(0).shape, 5), 1, cylFace(d.part(1).shape, 5)),
                        mate(MateType::Coincident, d, 0, planeFace(d.part(0).shape, gp::DZ(), 10), 1, uf)});
            if (!solveApply(d)) continue;
            bool good = true;
            for (const Mate& m : d.mates()) good = good && near(mateError(d.parts(), m), 0, 1e-6);
            double b[6];
            bounds(d.part(1).shape, b);
            good = good && near(b[2], -20) && near(b[5], 15) && near(b[0], 12) && near(b[3], 28);
            if (good) ++solved;
            else qWarning("départ %d : position finale inattendue %g %g %g %g %g %g err %g", k, b[0], b[1], b[2], b[3], b[4], b[5], mateError(d.parts(), d.mates()[0]));
        }
        QCOMPARE(solved, runs);
    }

    void concentricAlone() {
        Document d;
        d.add("Plaque", BRepAlgoAPI_Cut(box(0, 0, 0, 60, 40, 10),
                                        BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(20, 20, -1), gp::DZ()), 5, 12).Shape()).Shape());
        d.add("Vis", BRepAlgoAPI_Fuse(BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(90, 0, 30), gp::DX()), 5, 30).Shape(),
                                      BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(85, 0, 30), gp::DX()), 8, 5).Shape()).Shape());
        for (double r : {5.0, 8.0}) {
            d.setMates({mate(MateType::Concentric, d, 0, cylFace(d.part(0).shape, 5), 1, cylFace(d.part(1).shape, r))});
            MateSolve s;
            const IoResult res = solveMates(d.parts(), d.mates(), s);
            QVERIFY2(res.ok, res.message.c_str());
        }
    }

    void parallelAndAngle() {
        // Plaque B posée n'importe comment : parallélisme de son dessus avec le dessus de A.
        Document d;
        d.add("A", box(0, 0, 0, 40, 40, 10));
        gp_Trsf t;
        t.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(1, 2, 3)), 0.7);
        d.add("B", rigidMoved(box(60, 0, 0, 20, 20, 5), t));
        gp_Dir up = gp::DZ();
        up.Transform(t);
        TopoDS_Face bTop;
        for (TopExp_Explorer ex(d.part(1).shape, TopAbs_FACE); ex.More(); ex.Next()) {
            const FaceRef r = faceRef(TopoDS::Face(ex.Current()));
            if (r.type == 1 && r.dir.IsEqual(up, 1e-9)) bTop = TopoDS::Face(ex.Current());
        }
        QVERIFY(!bTop.IsNull());
        const TopoDS_Face aTop = planeFace(d.part(0).shape, gp::DZ(), 10);
        d.setMates({mate(MateType::Parallel, d, 0, aTop, 1, bTop)});
        QVERIFY(solveApply(d));
        QVERIFY(near(mateError(d.parts(), d.mates()[0]), 0, 1e-6));
        // Angle de 30° entre les deux normales.
        std::vector<Mate> m = d.mates();
        m[0].type = MateType::Angle;
        m[0].value = 30;
        d.setMates(m);
        QVERIFY(solveApply(d));
        QVERIFY(near(mateError(d.parts(), d.mates()[0]), 0, 1e-6));
        // Départ sur un point plat (normales confondues) vers 90°, puis 180° - 1° ; et axes à 45°.
        for (double ang : {90.0, 179.0, 45.0}) {
            Document e;
            e.add("A", box(0, 0, 0, 40, 40, 10));
            e.add("B", box(60, 0, 0, 20, 20, 5));
            e.setMates({mate(MateType::Angle, e, 0, planeFace(e.part(0).shape, gp::DZ(), 10), 1,
                             planeFace(e.part(1).shape, gp::DZ(), 5), ang)});
            QVERIFY2(solveApply(e), qPrintable(QString::number(ang)));
            QVERIFY(near(mateError(e.parts(), e.mates()[0]), 0, 1e-6));
            QVERIFY(near(currentMateAngle(planeFace(e.part(0).shape, gp::DZ(), 10),
                                          TopoDS::Face(findFaces(e.part(1).shape, {e.mates()[0].b.face})[0])), ang, 1e-6));
        }
        // Axe parallèle à un plan : tige verticale couchée parallèlement au dessus de A.
        Document f;
        f.add("A", box(0, 0, 0, 40, 40, 10));
        f.add("Tige", BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(60, 0, 0), gp::DZ()), 4, 30).Shape());
        f.setMates({mate(MateType::Parallel, f, 0, planeFace(f.part(0).shape, gp::DZ(), 10), 1, cylFace(f.part(1).shape, 4))});
        QVERIFY(solveApply(f));
        QVERIFY(near(mateError(f.parts(), f.mates()[0]), 0, 1e-6));
        BRepAdaptor_Surface cs(cylFace(f.part(1).shape, 4));
        QVERIFY(std::abs(cs.Cylinder().Axis().Direction().Z()) < 1e-6);
        // Angle entre un plan et un axe : refusé.
        QVERIFY(!checkMatePair(MateType::Angle, planeFace(f.part(0).shape, gp::DZ(), 10), cylFace(f.part(1).shape, 4)).ok);
    }

    void tangency() {
        // Rouleau Ø 10 couché sur le dessus d'une plaque : axe à 5 mm au-dessus de la face, parallèle à elle.
        Document d;
        d.add("Plaque", box(0, 0, 0, 60, 40, 10));
        d.add("Rouleau", BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(80, 10, 30), gp::DZ()), 5, 40).Shape());
        d.setMates({mate(MateType::Tangent, d, 0, planeFace(d.part(0).shape, gp::DZ(), 10), 1, cylFace(d.part(1).shape, 5))});
        QVERIFY(solveApply(d));
        QVERIFY(near(mateError(d.parts(), d.mates()[0]), 0, 1e-6));
        double b[6];
        Bnd_Box bb;
        BRepBndLib::AddOptimal(d.part(1).shape, bb, false, false);
        bb.Get(b[0], b[1], b[2], b[3], b[4], b[5]);
        QVERIFY(near(b[2], 10, 1e-4) && near(b[5], 20, 1e-4));   // posé sur la plaque, dessus à 20
        // Intérieur (flip) : l'axe passe à 5 mm sous la face.
        std::vector<Mate> m = d.mates();
        m[0].flip = true;
        d.setMates(m);
        QVERIFY(solveApply(d));
        BRepAdaptor_Surface cs(cylFace(d.part(1).shape, 5));
        gp_Pnt c = cs.Cylinder().Axis().Location();
        QVERIFY(near(c.Z(), 5, 1e-6));
        // Deux cylindres : Ø 20 fixe et Ø 10, tangents extérieurement (entraxe 15) puis intérieurement (entraxe 5).
        Document e;
        e.add("Grand", BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, 0), gp::DZ()), 10, 20).Shape());
        e.add("Petit", BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(40, 30, 5), gp::DX()), 5, 20).Shape());
        e.setMates({mate(MateType::Tangent, e, 0, cylFace(e.part(0).shape, 10), 1, cylFace(e.part(1).shape, 5))});
        for (bool inside : {false, true}) {
            std::vector<Mate> mm = e.mates();
            mm[0].flip = inside;
            e.setMates(mm);
            QVERIFY(solveApply(e));
            QVERIFY(near(mateError(e.parts(), e.mates()[0]), 0, 1e-6));
            const gp_Ax1 ax = BRepAdaptor_Surface(cylFace(e.part(1).shape, 5)).Cylinder().Axis();
            QVERIFY(std::abs(std::abs(ax.Direction().Z()) - 1) < 1e-9);
            QVERIFY(near(std::hypot(ax.Location().X(), ax.Location().Y()), inside ? 5 : 15, 1e-6));
        }
        QVERIFY(!checkMatePair(MateType::Tangent, planeFace(d.part(0).shape, gp::DZ(), 10),
                               planeFace(d.part(0).shape, -gp::DZ(), 0)).ok);
    }

    void followsPartEdit() {
        // Socle avec historique : sa hauteur passe de 20 à 35 ; la référence est retrouvée, le cube remonte.
        Feature fb;
        fb.kind = FeatureKind::Box;
        fb.sx = 40; fb.sy = 40; fb.sz = 20;
        fb.name = "Boîte";
        std::vector<Feature> h{fb};
        TopoDS_Shape s;
        QVERIFY(rebuildPart(h, s).ok);
        Document d;
        d.add("Socle", s);
        d.setHistory(0, h);
        d.add("Cube", box(50, 0, 0, 10, 10, 10));
        d.setMates({mate(MateType::Coincident, d, 0, planeFace(d.part(0).shape, gp::DZ(), 20), 1,
                         planeFace(d.part(1).shape, -gp::DZ(), 0))});
        QVERIFY(solveApply(d));
        h[0].sz = 35;
        QVERIFY(rebuildPart(h, s).ok);
        d.replace(0, s);
        d.setHistory(0, h);
        QVERIFY(mateError(d.parts(), d.mates()[0]) > 14);
        QVERIFY(solveApply(d));
        double b[6];
        bounds(d.part(1).shape, b);
        QVERIFY(near(b[2], 35));
        std::vector<Mate> m = d.mates();
        QCOMPARE(refreshMateRefs(d.parts(), m), 1);   // le dessus du socle est maintenant à z = 35
        QVERIFY(near(m[0].a.face.center.Z(), 35));
        QCOMPARE(refreshMateRefs(d.parts(), m), 0);
    }

    void incompatible() {
        Document d;
        d.add("A", box(0, 0, 0, 40, 40, 20));
        d.add("B", box(50, 0, 0, 10, 10, 10));
        const TopoDS_Face bBottom = planeFace(d.part(1).shape, -gp::DZ(), 0);
        d.setMates({mate(MateType::Coincident, d, 0, planeFace(d.part(0).shape, gp::DZ(), 20), 1, bBottom),
                    mate(MateType::Distance, d, 0, planeFace(d.part(0).shape, gp::DZ(), 20), 1, bBottom, 7)});
        MateSolve s;
        const IoResult r = solveMates(d.parts(), d.mates(), s);
        QVERIFY(!r.ok);
        QVERIFY(!s.unsatisfied.empty());
        QVERIFY(r.message.find("incompatibles") != std::string::npos);
        // Face introuvable (pièce modifiée) : contrainte signalée, ignorée.
        std::vector<Mate> m = d.mates();
        m.pop_back();
        m[0].b.face.center.SetZ(500);
        m[0].b.face.dir = gp_Dir(1, 1, 0);   // aucune face de cette orientation
        QVERIFY(solveMates(d.parts(), m, s).ok);
        QCOMPARE(int(s.broken.size()), 1);
        QVERIFY(checkMateFace(MateType::Concentric, bBottom).ok == false);
        QVERIFY(checkMateFace(MateType::Coincident, bBottom).ok);
    }

    void rotationMoveFeature() {
        // Boîte puis déplacement avec rotation de 90° autour de Z : l'historique rejoue la même forme.
        Feature b;
        b.kind = FeatureKind::Box;
        b.sx = 30; b.sy = 10; b.sz = 5;
        b.name = "Boîte";
        std::vector<Feature> h{b};
        gp_Trsf r;
        r.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), gp::DZ()), kPi / 2);
        appendRigidMove(h, r, "Déplacement 1");
        QCOMPARE(int(h.size()), 2);
        QVERIFY(moveHasRotation(h[1]));
        gp_Trsf t;
        t.SetTranslation(gp_Vec(5, 0, 0));
        appendRigidMove(h, t, "x");   // fusionné
        QCOMPARE(int(h.size()), 2);
        TopoDS_Shape s;
        QVERIFY(rebuildPart(h, s).ok);
        double bb[6];
        bounds(s, bb);
        QVERIFY(near(bb[0], -5) && near(bb[3], 5) && near(bb[1], 0) && near(bb[4], 30));
        QVERIFY(featureSummary(h[1]).find("rotation 90°") != std::string::npos);
        // Retour exact au départ : la fonction disparaît.
        appendRigidMove(h, moveTransform(h[1]).Inverted(), "y");
        QCOMPARE(int(h.size()), 1);
    }

    // Bêta 0.15 : répétition de composants (copies indépendantes, géométrie partagée, historique complété).
    void componentPattern() {
        Document d;
        Feature fb;
        fb.kind = FeatureKind::Box;
        fb.sx = 10; fb.sy = 4; fb.sz = 2;
        fb.name = "Boîte";
        TopoDS_Shape s;
        QVERIFY(rebuildPart({fb}, s).ok);
        gp_Trsf off;
        off.SetTranslation(gp_Vec(20, 0, 0));
        d.add("Patte", s);
        d.setHistory(0, {fb});
        d.moveRigid(0, off, "Déplacement 1");   // patte à x = 20..30
        d.add("Socle", box(-5, -5, -10, 10, 10, 10));
        d.setFixed(1, true);
        Mate m;
        m.type = MateType::Coincident;
        m.a = mateRefOf(d.part(1).id, planeFace(d.part(1).shape, gp::DZ(), 0));
        m.b = mateRefOf(d.part(0).id, planeFace(d.part(0).shape, -gp::DZ(), 0));
        d.setMates({m});
        // Circulaire : 4 positions réparties sur 360° autour de Z.
        const auto rot = circularPatternTransforms(gp_Pnt(0, 0, 0), gp::DZ(), 4, 360, true);
        QCOMPARE(int(rot.size()), 3);
        QCOMPARE(d.addPatternCopies({0}, rot, "Déplacement "), 3);
        QCOMPARE(d.count(), 5);
        QCOMPARE(d.part(2).name, std::string("Patte (2)"));
        QCOMPARE(d.part(4).name, std::string("Patte (4)"));
        std::set<unsigned> ids;
        for (const Part& p : d.parts()) ids.insert(p.id);
        QCOMPARE(int(ids.size()), 5);   // identifiants tous différents
        QCOMPARE(int(d.mates().size()), 1);   // la contrainte reste sur l'original
        QCOMPARE(d.mates()[0].b.part, d.part(0).id);
        double bb[6];
        bounds(d.part(3).shape, bb);   // demi-tour : x de -30 à -20
        QVERIFY(near(bb[0], -30) && near(bb[3], -20) && near(bb[1], -4) && near(bb[4], 0));
        // L'historique de la copie rejoue la même forme.
        TopoDS_Shape again;
        QVERIFY(rebuildPart(d.part(3).history, again).ok);
        double ab[6];
        bounds(again, ab);
        for (int k = 0; k < 6; ++k) QVERIFY(near(ab[k], bb[k]));
        QVERIFY(d.part(2).fixed == d.part(0).fixed);
        // Linéaire de deux pièces (dont une sans historique) : 2 copies chacune, premier numéro libre.
        const auto lin = linearPatternTransforms(gp::DY(), 50, 3, nullptr, 0, 1);
        QCOMPARE(d.addPatternCopies({0, 1}, lin, "Déplacement "), 4);
        QCOMPARE(d.count(), 9);
        QCOMPARE(d.part(5).name, std::string("Patte (5)"));
        QCOMPARE(d.part(6).name, std::string("Socle (2)"));
        QCOMPARE(d.part(8).name, std::string("Socle (3)"));
        bounds(d.part(8).shape, bb);
        QVERIFY(near(bb[1], 95) && near(bb[4], 105) && near(bb[0], -5));
        QVERIFY(d.part(8).history.empty() && d.part(8).fixed);
        // Résolution : les copies ne sont pas contraintes, rien ne bouge.
        MateSolve so;
        QVERIFY(solveMates(d.parts(), d.mates(), so).ok);
        QVERIFY(so.moves.empty());
        QCOMPARE(d.addPatternCopies({42}, lin, "x"), 0);   // indice invalide : ignoré
        // Copie d'une copie : numérotée comme l'original.
        QCOMPARE(d.addPatternCopies({2}, {lin[0]}, "Déplacement "), 1);
        QCOMPARE(d.part(9).name, std::string("Patte (7)"));
    }

    // Bêta 0.16 : engrenage et pignon-crémaillère — mouvements liés à partir de la position actuelle.
    void gearAndRack() {
        auto cyl = [](double x, double r, double h) {
            return BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(x, 0, 0), gp::DZ()), r, h).Shape();
        };
        // Bâti : socle (dessus à z = 0) et deux axes Ø10 et Ø8.
        TopoDS_Shape bati = BRepAlgoAPI_Fuse(box(-50, -60, -10, 110, 90, 10), cyl(0, 5, 10)).Shape();
        bati = BRepAlgoAPI_Fuse(bati, cyl(30, 4, 10)).Shape();
        // Roues : R20 (avec un ergot pour la saisir) et R10.
        const TopoDS_Shape roueA = BRepAlgoAPI_Fuse(cyl(0, 20, 5), box(20, -2, 0, 5, 4, 5)).Shape();
        Document d;
        d.add("Bâti", bati);
        d.add("Roue A", roueA);
        d.add("Roue B", cyl(30, 10, 5));
        d.setFixed(0, true);
        std::vector<Mate> m{mate(MateType::Concentric, d, 0, cylFace(bati, 5), 1, cylFace(roueA, 20)),
                            mate(MateType::Concentric, d, 0, cylFace(bati, 4), 2, cylFace(d.part(2).shape, 10)),
                            mate(MateType::Gear, d, 1, cylFace(roueA, 20), 2, cylFace(d.part(2).shape, 10), 2)};
        d.setMates(m);
        QVERIFY(usesMatesBeta16(d.mates()) && !usesMatesBeta16({m[0]}));
        QCOMPARE(std::string(mateTypeName(MateType::Gear)), std::string("Engrenage"));
        // Résoudre : déjà satisfait (rien ne bouge) ; l'engrenage retire une rotation.
        MateSolve s;
        QVERIFY(solveMates(d.parts(), d.mates(), s).ok);
        QVERIFY(s.moves.empty());
        QVERIFY(near(mateError(d.parts(), d.mates()[2]), 0, 1e-9));
        DofReport dof;
        QVERIFY(mateDof(d.parts(), d.mates(), dof).ok);
        // Chaque roue garde sa rotation et son coulissement sur l'axe (comptés pièce par pièce, la rotation liée compte
        // pour chacune) ; l'engrenage n'est pas redondant.
        for (const PartDof& p : dof.parts)
            if (p.part == 1 || p.part == 2) QVERIFY2(p.rotations == 1 && p.translations == 1, std::to_string(p.rotations).c_str());
        QVERIFY(dof.redundantMates.empty());
        // La roue A tirée par son ergot de 10° : la roue B tourne de 20° en sens inverse.
        const double a10 = 10 * kPi / 180;
        QVERIFY(dragWithMates(d.parts(), d.mates(), 1, gp_Pnt(22.5, 0, 2.5), gp_Pnt(22.5 * std::cos(a10), 22.5 * std::sin(a10), 2.5), s).ok);
        auto zAngle = [&s](int part) {
            for (const auto& [i, t] : s.moves)
                if (i == part) return std::atan2(t.Value(2, 1), t.Value(1, 1)) * 180 / kPi;
            return 0.0;
        };
        QVERIFY2(near(zAngle(1), 10, 1e-3), std::to_string(zAngle(1)).c_str());
        QVERIFY2(near(zAngle(2), -20, 1e-3), std::to_string(zAngle(2)).c_str());
        m[2].flip = true;   // même sens (courroie)
        d.setMates(m);
        QVERIFY(dragWithMates(d.parts(), d.mates(), 1, gp_Pnt(22.5, 0, 2.5), gp_Pnt(22.5 * std::cos(a10), 22.5 * std::sin(a10), 2.5), s).ok);
        QVERIFY(near(zAngle(2), 20, 1e-3));
        // Paire refusée : une face plane pour un engrenage.
        QVERIFY(!checkMateElements(MateType::Gear, cylFace(roueA, 20), planeFace(bati, gp::DZ(), 0)).ok);

        // Crémaillère posée sur le socle, parallèle à X ; arête droite du dessus, côté y = -40.
        Document r;
        r.add("Bâti", bati);
        r.add("Pignon", roueA);
        r.add("Crémaillère", box(-40, -40, 0, 80, 5, 5));
        r.setFixed(0, true);
        TopoDS_Edge edge;
        for (TopExp_Explorer ex(r.part(2).shape, TopAbs_EDGE); ex.More(); ex.Next()) {
            const TopoDS_Edge e = TopoDS::Edge(ex.Current());
            TopoDS_Vertex v1, v2;
            TopExp::Vertices(e, v1, v2);
            const gp_Pnt p1 = BRep_Tool::Pnt(v1), p2 = BRep_Tool::Pnt(v2);
            if (std::abs(p1.Y() + 40) < 1e-9 && std::abs(p2.Y() + 40) < 1e-9 && std::abs(p1.Z() - 5) < 1e-9 && std::abs(p2.Z() - 5) < 1e-9) edge = e;
        }
        QVERIFY(!edge.IsNull());
        QVERIFY(checkMateElements(MateType::RackPinion, cylFace(roueA, 20), edge).ok);
        QVERIFY(!checkMateElements(MateType::RackPinion, cylFace(roueA, 20), cylFace(d.part(2).shape, 10)).ok);
        Mate rp;
        rp.type = MateType::RackPinion;
        rp.a = mateRefOf(r.part(1).id, cylFace(roueA, 20));
        rp.b = mateRefOf(r.part(2).id, edge);
        rp.value = 20;
        r.setMates({mate(MateType::Concentric, r, 0, cylFace(bati, 5), 1, cylFace(roueA, 20)),
                    mate(MateType::Coincident, r, 0, planeFace(bati, gp::DZ(), 0), 2, planeFace(r.part(2).shape, -gp::DZ(), 0)),
                    mate(MateType::Parallel, r, 0, planeFace(bati, -gp::DY(), 60), 2, planeFace(r.part(2).shape, -gp::DY(), 40)), rp});
        QVERIFY(solveMates(r.parts(), r.mates(), s).ok);
        QVERIFY(s.moves.empty());
        {
            const IoResult dr = dragWithMates(r.parts(), r.mates(), 1, gp_Pnt(22.5, 0, 2.5), gp_Pnt(22.5 * std::cos(a10), 22.5 * std::sin(a10), 2.5), s);
            QVERIFY2(dr.ok, dr.message.c_str());
        }
        double travel = 0;
        for (const auto& [i, t] : s.moves)
            if (i == 2) travel = t.TranslationPart().X();
        QVERIFY2(near(std::abs(travel), 20 * a10, 1e-3), std::to_string(travel).c_str());   // 3,49 mm
        // Projet : valeur et type relus.
        cao::project::ProjectData in;
        in.parts = r.parts();
        in.mates = r.mates();
        cao::project::ProjectData out;
        QVERIFY(cao::project::projectFromJson(cao::project::projectToJson(in, "test"), out).ok);
        QCOMPARE(int(out.mates.size()), 4);
        QVERIFY(out.mates[3].type == MateType::RackPinion && out.mates[3].value == 20 && out.mates[3].b.kind == MateRefKind::Edge);
        QVERIFY(cao::project::projectToJson(in, "test").contains("\"formatVersion\": 15"));
    }

    // Bêta 0.16 : répétition paramétrique — copies qui suivent la pièce répétée, réglages modifiables après coup.
    void parametricPattern() {
        Document d;
        Feature fb;
        fb.kind = FeatureKind::Box;
        fb.sx = 10; fb.sy = 4; fb.sz = 2;
        TopoDS_Shape s;
        QVERIFY(rebuildPart({fb}, s).ok);
        d.add("Patte", s);
        d.setHistory(0, {fb});
        d.setMaterial(0, "Acier");
        ComponentPattern p;
        p.sources = {d.part(0).id};
        p.dx = 1; p.dy = 0; p.dz = 0;
        p.step = 20;
        p.count = 3;
        p.axisLabel = "axe X";
        QCOMPARE(d.addPattern(p), 2);
        QCOMPARE(d.count(), 3);
        QCOMPARE(int(d.patterns().size()), 1);
        QCOMPARE(d.patterns()[0].name, std::string("Répétition linéaire 1"));
        QCOMPARE(d.part(1).name, std::string("Patte (2)"));
        QVERIFY(d.part(1).fixed && d.part(2).fixed && !d.part(0).fixed);
        QCOMPARE(d.patternOfCopy(d.part(2).id), 0);
        QCOMPARE(d.patternOfSource(d.part(0).id), 0);
        QCOMPARE(d.patternOfCopy(d.part(0).id), -1);
        double bb[6];
        bounds(d.part(2).shape, bb);
        QVERIFY(near(bb[0], 40) && near(bb[3], 50));
        bool all = false;
        d.takeFollowed(all);
        QVERIFY(all);
        // L'original change de taille et de matière : les copies suivent, à leur place.
        Feature big = fb;
        big.sx = 15;
        QVERIFY(rebuildPart({big}, s).ok);
        d.setHistory(0, {big});
        d.replace(0, s);
        d.setMaterial(0, "Laiton");
        bounds(d.part(1).shape, bb);
        QVERIFY(near(bb[0], 20) && near(bb[3], 35));
        QCOMPARE(d.part(2).material, std::string("Laiton"));
        TopoDS_Shape again;
        QVERIFY(rebuildPart(d.part(2).history, again).ok);
        double ab[6];
        bounds(again, ab);
        QVERIFY(near(ab[0], 40) && near(ab[3], 55));
        const std::vector<int> f = d.takeFollowed(all);
        QVERIFY(!all && f == std::vector<int>({1, 2}));
        // L'original est déplacé : les copies aussi.
        gp_Trsf up;
        up.SetTranslation(gp_Vec(0, 0, 5));
        d.moveRigid(0, up, "Déplacement 1");
        bounds(d.part(2).shape, bb);
        QVERIFY(near(bb[2], 5) && near(bb[5], 7));
        // Nombre et pas changés.
        ComponentPattern q = d.patterns()[0];
        q.count = 5;
        q.step = 30;
        QVERIFY(d.updatePattern(0, q).ok);
        QCOMPARE(d.count(), 5);
        bounds(d.part(4).shape, bb);
        QVERIFY(near(bb[0], 120));
        QCOMPARE(d.part(1).name, std::string("Patte (2)"));   // copies existantes gardées (même nom, même identifiant)
        // Une copie supprimée reste supprimée.
        const unsigned gone = d.part(2).id;
        d.remove(2);
        QCOMPARE(d.patterns()[0].copies[1][0], 0u);
        d.setMaterial(0, "Acier");
        QCOMPARE(d.count(), 4);
        QCOMPARE(d.indexOfId(gone), -1);
        q = d.patterns()[0];
        q.count = 2;   // moins de positions : copies en trop supprimées
        QVERIFY(d.updatePattern(0, q).ok);
        QCOMPARE(d.count(), 2);
        // Valeurs refusées.
        q.count = 1;
        QVERIFY(!d.updatePattern(0, q).ok);
        q.count = 3;
        q.step = 0;
        QVERIFY(!d.updatePattern(0, q).ok);
        q.step = 10;
        q.sources = {d.part(1).id};   // une copie ne se répète pas par sa propre répétition
        QVERIFY(!d.updatePattern(0, q).ok);
        // Annuler : répétition et copies d'avant.
        d.checkpoint();
        d.removePattern(0, true);
        QCOMPARE(d.count(), 1);
        QVERIFY(d.patterns().empty());
        QVERIFY(d.undo());
        QCOMPARE(d.count(), 2);
        QCOMPARE(int(d.patterns().size()), 1);
        // Copies rendues indépendantes : libres, ne suivent plus.
        d.removePattern(0, false);
        QCOMPARE(d.count(), 2);
        QVERIFY(!d.part(1).fixed);
        d.setMaterial(0, "Inox");
        QCOMPARE(d.part(1).material, std::string("Acier"));
        // Pièce répétée supprimée : la répétition disparaît, ses copies restent.
        p.sources = {d.part(0).id};
        p.circular = true;
        p.dx = 0; p.dz = 1;
        p.step = 360;
        p.count = 4;
        QCOMPARE(d.addPattern(p), 3);
        QCOMPARE(d.count(), 5);
        d.remove(0);
        QVERIFY(d.patterns().empty());
        QCOMPARE(d.count(), 4);
        ComponentPattern bad;
        QVERIFY(!validatePattern(bad).ok);   // aucune pièce
        QCOMPARE(d.addPattern(bad), -1);
    }

    // Bêta 0.14 : sommet sur sommet, sommet sur plan, arête dans un plan, arêtes alignées, cercle concentrique.
    void edgesAndVertices() {
        {   // Sommet sur sommet : le cube B vient poser son coin (30,0,0) sur le coin (10,10,10) de A, sans tourner.
            Document d;
            d.add("A", box(0, 0, 0, 10, 10, 10));
            d.add("B", box(30, 0, 0, 10, 10, 10));
            d.setFixed(0, true);
            d.setMates({mateEl(MateType::Coincident, d, 0, vertexAt(d.part(0).shape, gp_Pnt(10, 10, 10)), 1,
                               vertexAt(d.part(1).shape, gp_Pnt(30, 0, 0)))});
            QCOMPARE(d.mates()[0].a.kind, MateRefKind::Vertex);
            QVERIFY(solveApply(d));
            double b[6];
            bounds(d.part(1).shape, b);
            QVERIFY(near(b[0], 10) && near(b[1], 10) && near(b[2], 10) && near(b[3], 20) && near(b[4], 20) && near(b[5], 20));
            QVERIFY(near(mateError(d.parts(), d.mates()[0]), 0, 1e-6));
            // Distance de 5 mm entre les deux sommets.
            std::vector<Mate> m = d.mates();
            m[0].type = MateType::Distance;
            m[0].value = 5;
            d.setMates(m);
            QVERIFY(solveApply(d));
            QVERIFY(near(elementPoint(d, 0, d.mates()[0].a).Distance(elementPoint(d, 1, d.mates()[0].b)), 5, 1e-6));
            QVERIFY(near(mateValue(d, 0), 5, 1e-6));
        }
        {   // Sommet sur plan, puis arête dans un plan : B posé par une arête sur le dessus de A.
            Document d;
            d.add("A", box(0, 0, 0, 40, 40, 10));
            d.add("B", box(60, 0, 20, 10, 10, 10));
            d.setFixed(0, true);
            d.setMates({mateEl(MateType::Coincident, d, 0, planeFace(d.part(0).shape, gp::DZ(), 10), 1,
                               vertexAt(d.part(1).shape, gp_Pnt(60, 0, 20)))});
            QVERIFY(solveApply(d));
            QVERIFY(near(elementPoint(d, 1, d.mates()[0].b).Z(), 10, 1e-6));
            // Arête (de B) penchée dans un plan : l'arête verticale x=60, y=0 (milieu z = 15 après la pose) couchée sur A.
            Document e;
            e.add("A", box(0, 0, 0, 40, 40, 10));
            e.add("B", box(60, 0, 20, 10, 10, 10));
            e.setFixed(0, true);
            const TopoDS_Shape vert = edgeAt(e.part(1).shape, gp_Pnt(60, 0, 25));
            QVERIFY(!vert.IsNull());
            e.setMates({mateEl(MateType::Coincident, e, 0, planeFace(e.part(0).shape, gp::DZ(), 10), 1, vert)});
            QCOMPARE(e.mates()[0].b.kind, MateRefKind::Edge);
            QVERIFY(solveApply(e));
            QVERIFY(near(mateError(e.parts(), e.mates()[0]), 0, 1e-6));
            const TopoDS_Shape now = findMateElement(e.part(1).shape, e.mates()[0].b);
            QVERIFY(!now.IsNull());
            const FaceRef r = mateEdgeRef(TopoDS::Edge(now));
            QVERIFY(std::abs(r.dir.Z()) < 1e-6 && near(r.center.Z(), 10, 1e-6));
        }
        {   // Arêtes alignées : l'arête haute avant de B sur l'arête haute avant de A (même droite).
            Document d;
            d.add("A", box(0, 0, 0, 40, 20, 10));
            d.add("B", box(10, 50, 30, 10, 10, 10));
            d.setFixed(0, true);
            d.setMates({mateEl(MateType::Coincident, d, 0, edgeAt(d.part(0).shape, gp_Pnt(20, 0, 10)), 1,
                               edgeAt(d.part(1).shape, gp_Pnt(15, 50, 40)))});
            QVERIFY(solveApply(d));
            QVERIFY(near(mateError(d.parts(), d.mates()[0]), 0, 1e-6));
            const gp_Pnt c = elementPoint(d, 1, d.mates()[0].b);
            QVERIFY(near(c.Y(), 0, 1e-6) && near(c.Z(), 10, 1e-6));
        }
        {   // Cercle (arête d'un disque) concentrique à un alésage : axe confondu.
            Document d;
            TopoDS_Shape plate = BRepAlgoAPI_Cut(box(0, 0, 0, 40, 40, 10),
                                                 BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(20, 20, -1), gp::DZ()), 5, 12).Shape()).Shape();
            d.add("Plaque", plate);
            d.add("Disque", BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(70, 5, 3), gp::DZ()), 8, 2).Shape());
            d.setFixed(0, true);
            d.setMates({mateEl(MateType::Concentric, d, 0, cylFace(d.part(0).shape, 5), 1, circleEdge(d.part(1).shape, 5))});
            QVERIFY(checkMateElements(MateType::Concentric, cylFace(d.part(0).shape, 5), circleEdge(d.part(1).shape, 5)).ok);
            QVERIFY(solveApply(d));
            const gp_Pnt c = elementPoint(d, 1, d.mates()[0].b);
            QVERIFY(near(c.X(), 20, 1e-6) && near(c.Y(), 20, 1e-6));
        }
        // Refus clairs.
        const TopoDS_Shape b = box(0, 0, 0, 10, 10, 10);
        QVERIFY(!checkMateElement(MateType::Tangent, edgeAt(b, gp_Pnt(5, 0, 0))).ok);
        QVERIFY(!checkMateElement(MateType::Angle, vertexAt(b, gp_Pnt(0, 0, 0))).ok);
        QVERIFY(!checkMateElement(MateType::Concentric, vertexAt(b, gp_Pnt(0, 0, 0))).ok);
        QVERIFY(checkMateElement(MateType::Parallel, edgeAt(b, gp_Pnt(5, 0, 0))).ok);
        QVERIFY(!checkMateElements(MateType::Angle, planeFace(b, gp::DZ(), 10), edgeAt(b, gp_Pnt(5, 0, 0))).ok);
    }

    // Bêta 0.14 : distance et angle entre deux bornes.
    void limits() {
        Document d;
        d.add("A", box(0, 0, 0, 40, 40, 10));
        d.add("B", box(0, 0, 40, 20, 20, 5));
        d.setFixed(0, true);
        Mate m = mate(MateType::Distance, d, 0, planeFace(d.part(0).shape, gp::DZ(), 10), 1, planeFace(d.part(1).shape, -gp::DZ(), -40));
        m.limited = true;
        m.min = 5;
        m.max = 15;
        d.setMates({m});
        MateSolve s;
        QVERIFY(solveApply(d, &s));
        double b[6];
        bounds(d.part(1).shape, b);
        QVERIFY(near(b[2], 25));   // ramenée à la borne haute
        QVERIFY(near(mateValue(d, 0), 15, 1e-6));
        QVERIFY(solveApply(d, &s));
        QVERIFY(s.moves.empty());   // dans les bornes : rien ne bouge
        // Inversion vers la borne basse.
        Document e;
        e.add("A", box(0, 0, 0, 40, 40, 10));
        e.add("B", box(0, 0, 11, 20, 20, 5));
        e.setFixed(0, true);
        m = mate(MateType::Distance, e, 0, planeFace(e.part(0).shape, gp::DZ(), 10), 1, planeFace(e.part(1).shape, -gp::DZ(), -11));
        m.limited = true;
        m.min = 5;
        m.max = 15;
        e.setMates({m});
        QVERIFY(solveApply(e));
        bounds(e.part(1).shape, b);
        QVERIFY(near(b[2], 15));
        // Angle entre 0 et 30° : plaque penchée à 50° ramenée à 30°.
        Document f;
        f.add("A", box(0, 0, 0, 40, 40, 10));
        gp_Trsf t;
        t.SetRotation(gp_Ax1(gp_Pnt(60, 0, 0), gp::DY()), 50 * kPi / 180);
        f.add("B", rigidMoved(box(60, 0, 0, 20, 20, 5), t));
        f.setFixed(0, true);
        gp_Dir up = gp::DZ();
        up.Transform(t);
        TopoDS_Face bTop;
        for (TopExp_Explorer ex(f.part(1).shape, TopAbs_FACE); ex.More(); ex.Next()) {
            const FaceRef r = faceRef(TopoDS::Face(ex.Current()));
            if (r.type == 1 && r.dir.IsEqual(up, 1e-9)) bTop = TopoDS::Face(ex.Current());
        }
        Mate g = mate(MateType::Angle, f, 0, planeFace(f.part(0).shape, gp::DZ(), 10), 1, bTop);
        g.limited = true;
        g.min = 0;
        g.max = 30;
        f.setMates({g});
        QVERIFY(near(mateValue(f, 0), 50, 1e-6));
        QVERIFY(solveApply(f));
        QVERIFY(near(mateValue(f, 0), 30, 1e-5));
        // Projet : bornes et genre des références relus, format 13.
        cao::project::ProjectData data;
        data.parts = f.parts();
        data.mates = f.mates();
        data.mates.push_back(mateEl(MateType::Coincident, f, 0, vertexAt(f.part(0).shape, gp_Pnt(0, 0, 0)), 1,
                                    edgeAt(f.part(1).shape, mateEdgeRef(TopoDS::Edge(TopExp_Explorer(f.part(1).shape, TopAbs_EDGE).Current())).center)));
        const QByteArray json = cao::project::projectToJson(data);
        QVERIFY(json.contains("\"formatVersion\": 13"));
        cao::project::ProjectData back;
        QVERIFY(cao::project::projectFromJson(json, back).ok);
        QCOMPARE(back.matesDropped, 0);
        QVERIFY(back.mates[0].limited);
        QCOMPARE(back.mates[0].max, 30.0);
        QCOMPARE(back.mates[1].a.kind, MateRefKind::Vertex);
        QCOMPARE(back.mates[1].b.kind, MateRefKind::Edge);
        // Bornes inversées : refusées à la lecture.
        data.mates[0].min = 40;
        QVERIFY(cao::project::projectFromJson(cao::project::projectToJson(data), back).ok);
        QCOMPARE(back.matesDropped, 1);
        // Sans élément de la bêta 0.14 : format inchangé.
        data.mates = {mate(MateType::Coincident, f, 0, planeFace(f.part(0).shape, gp::DZ(), 10), 1, bTop)};
        QVERIFY(!cao::project::projectToJson(data).contains("\"formatVersion\": 13"));
    }

    // Bêta 0.14 : degrés de liberté restants et contraintes redondantes.
    void degreesOfFreedom() {
        Document d;
        d.add("A", box(0, 0, 0, 40, 40, 10));
        d.add("B", box(50, 0, 10, 10, 10, 10));
        d.add("Libre", box(100, 0, 0, 5, 5, 5));
        d.setFixed(0, true);
        std::vector<Mate> m{mate(MateType::Coincident, d, 0, planeFace(d.part(0).shape, gp::DZ(), 10), 1,
                                 planeFace(d.part(1).shape, -gp::DZ(), -10))};
        d.setMates(m);
        DofReport r;
        QVERIFY(mateDof(d.parts(), d.mates(), r).ok);
        QCOMPARE(int(r.parts.size()), 3);
        QVERIFY(r.parts[0].fixed && r.parts[0].dof == 0);
        QCOMPARE(r.parts[1].dof, 3);   // posée : glisse en X, en Y, tourne autour de Z
        QCOMPARE(r.parts[1].rotations, 1);
        QCOMPARE(r.parts[1].translations, 2);
        QVERIFY(!r.parts[2].constrained && r.parts[2].dof == 6);
        QCOMPARE(r.redundant, 0);
        // Côté contre côté : il reste la translation en Y.
        m.push_back(mate(MateType::Coincident, d, 0, planeFace(d.part(0).shape, gp::DX(), 40), 1,
                         planeFace(d.part(1).shape, -gp::DX(), -50)));
        d.setMates(m);
        QVERIFY(solveApply(d));
        QVERIFY(mateDof(d.parts(), d.mates(), r).ok);
        QCOMPARE(r.parts[1].dof, 1);
        QCOMPARE(r.parts[1].translations, 1);
        // Affleurement en Y : complètement contrainte.
        m = d.mates();
        Mate fl = mate(MateType::Coincident, d, 0, planeFace(d.part(0).shape, -gp::DY(), 0), 1,
                       planeFace(d.part(1).shape, -gp::DY(), 0), 0, true);
        m.push_back(fl);
        d.setMates(m);
        QVERIFY(solveApply(d));
        QVERIFY(mateDof(d.parts(), d.mates(), r).ok);
        QCOMPARE(r.parts[1].dof, 0);
        QCOMPARE(r.redundant, 0);
        // Parallélisme des dessus en plus : redondant (il ne retire rien que les coïncidences ne retirent déjà).
        m = d.mates();
        m.push_back(mate(MateType::Parallel, d, 0, planeFace(d.part(0).shape, gp::DZ(), 10), 1,
                         planeFace(d.part(1).shape, gp::DZ(), 20)));
        d.setMates(m);
        QVERIFY(mateDof(d.parts(), d.mates(), r).ok);
        QCOMPARE(r.redundant, 1);
        QCOMPARE(r.redundantMates, std::vector<int>{3});
        QCOMPARE(r.parts[1].dof, 0);
        // Sans pièce fixée : la première du groupe est la référence.
        d.setFixed(0, false);
        QVERIFY(mateDof(d.parts(), d.mates(), r).ok);
        QVERIFY(r.parts[0].reference && r.parts[0].dof == 0);
        QCOMPARE(r.parts[1].dof, 0);
        // Concentricité seule : coulisse et tourne autour de l'axe (2 degrés).
        Document e;
        TopoDS_Shape plate = BRepAlgoAPI_Cut(box(0, 0, 0, 40, 40, 10),
                                             BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(20, 20, -1), gp::DZ()), 5, 12).Shape()).Shape();
        e.add("Plaque", plate);
        e.add("Axe", BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(20, 20, -10), gp::DZ()), 5, 40).Shape());
        e.setFixed(0, true);
        e.setMates({mate(MateType::Concentric, e, 0, cylFace(e.part(0).shape, 5), 1, cylFace(e.part(1).shape, 5))});
        QVERIFY(mateDof(e.parts(), e.mates(), r).ok);
        QCOMPARE(r.parts[1].dof, 2);
        QCOMPARE(r.parts[1].rotations, 1);
        QCOMPARE(r.parts[1].translations, 1);
        // Une borne non atteinte ne retire rien.
        std::vector<Mate> em = e.mates();
        Mate lim = mate(MateType::Distance, e, 0, planeFace(e.part(0).shape, gp::DZ(), 10), 1,
                        planeFace(e.part(1).shape, gp::DZ(), 30), 0);
        lim.flip = true;   // deux dessus : normales de même sens
        lim.limited = true;
        lim.min = 0;
        lim.max = 50;
        em.push_back(lim);
        e.setMates(em);
        QVERIFY(mateDof(e.parts(), e.mates(), r).ok);
        QCOMPARE(r.parts[1].dof, 2);
        QCOMPARE(r.redundant, 0);
    }

    // Bêta 0.14 : glisser une pièce sans défaire ses contraintes.
    void dragRespectsMates() {
        Document d;
        d.add("A", box(0, 0, 0, 40, 40, 10));
        d.add("B", box(5, 5, 10, 10, 10, 10));
        d.setFixed(0, true);
        d.setMates({mate(MateType::Coincident, d, 0, planeFace(d.part(0).shape, gp::DZ(), 10), 1,
                         planeFace(d.part(1).shape, -gp::DZ(), -10))});
        MateSolve s;
        QVERIFY(dragWithMates(d.parts(), d.mates(), 1, gp_Pnt(10, 10, 15), gp_Pnt(15, 17, 35), s).ok);
        QCOMPARE(int(s.moves.size()), 1);
        for (const auto& [i, t] : s.moves) d.moveRigid(i, t, "Déplacement");
        double b[6];
        bounds(d.part(1).shape, b);
        // Le cube glisse sur le dessus (X +5, Y +7) mais ne décolle pas.
        QVERIFY(near(b[2], 10, 1e-6) && near(b[5], 20, 1e-6));
        QVERIFY(near(b[0], 10, 1e-3) && near(b[1], 12, 1e-3));
        QVERIFY(near(mateError(d.parts(), d.mates()[0]), 0, 1e-6));
        // Une pièce d'un autre groupe (contrainte à A, pas au cube) ne bouge pas.
        d.add("Autre", box(30, 30, 10, 5, 5, 5));
        {
            std::vector<Mate> m2 = d.mates();
            m2.push_back(mate(MateType::Coincident, d, 0, planeFace(d.part(0).shape, gp::DZ(), 10), 2,
                              planeFace(d.part(2).shape, -gp::DZ(), -10)));
            d.setMates(m2);
        }
        QVERIFY(dragWithMates(d.parts(), d.mates(), 1, gp_Pnt(15, 17, 15), gp_Pnt(16, 17, 15), s).ok);
        QCOMPARE(int(s.moves.size()), 1);
        QCOMPARE(s.moves[0].first, 1);
        // Pièce fixée : refusée ; pièce sans contrainte : simple translation.
        QVERIFY(!dragWithMates(d.parts(), d.mates(), 0, gp_Pnt(0, 0, 0), gp_Pnt(1, 0, 0), s).ok);
        d.add("Libre", box(100, 0, 0, 5, 5, 5));
        QVERIFY(dragWithMates(d.parts(), d.mates(), 3, gp_Pnt(100, 0, 0), gp_Pnt(103, 4, 0), s).ok);
        QCOMPARE(int(s.moves.size()), 1);
        QVERIFY(s.moves[0].second.TranslationPart().IsEqual(gp_XYZ(3, 4, 0), 1e-12));
        // Axe dans son alésage : tiré de côté, il ne fait que coulisser (et tourner), l'axe reste confondu.
        Document e;
        TopoDS_Shape plate = BRepAlgoAPI_Cut(box(0, 0, 0, 40, 40, 10),
                                             BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(20, 20, -1), gp::DZ()), 5, 12).Shape()).Shape();
        e.add("Plaque", plate);
        e.add("Axe", BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(20, 20, -10), gp::DZ()), 5, 40).Shape());
        e.setFixed(0, true);
        e.setMates({mate(MateType::Concentric, e, 0, cylFace(e.part(0).shape, 5), 1, cylFace(e.part(1).shape, 5))});
        QVERIFY(dragWithMates(e.parts(), e.mates(), 1, gp_Pnt(20, 20, 30), gp_Pnt(40, 25, 38), s).ok);
        for (const auto& [i, t] : s.moves) e.moveRigid(i, t, "Déplacement");
        QVERIFY(near(mateError(e.parts(), e.mates()[0]), 0, 1e-6));
        bounds(e.part(1).shape, b);
        QVERIFY(near(b[0], 15, 1e-5) && near(b[3], 25, 1e-5));   // toujours centré en X sur l'alésage
        QVERIFY(near(b[2], -2, 1e-3));   // monté de 8 mm le long de l'axe
        // Une borne arrête la course : la distance entre le dessus de la plaque et le haut de l'axe reste <= 25.
        std::vector<Mate> em = e.mates();
        Mate lim = mate(MateType::Distance, e, 0, planeFace(e.part(0).shape, gp::DZ(), 10), 1,
                        planeFace(e.part(1).shape, gp::DZ(), 38), 0);
        lim.flip = true;   // deux dessus : normales de même sens
        lim.limited = true;
        lim.min = 0;
        lim.max = 30;
        em.push_back(lim);
        e.setMates(em);
        {
            const IoResult rr = dragWithMates(e.parts(), e.mates(), 1, gp_Pnt(20, 20, 38), gp_Pnt(20, 20, 100), s);
            QVERIFY2(rr.ok, rr.message.c_str());
        }
        for (const auto& [i, t] : s.moves) e.moveRigid(i, t, "Déplacement");
        bounds(e.part(1).shape, b);
        QVERIFY(near(b[5], 40, 1e-5));
    }

    void projectRoundTrip() {
        Document d;
        d.add("Socle", box(0, 0, 0, 40, 40, 20));
        Feature fb;
        fb.kind = FeatureKind::Box;
        fb.sx = fb.sy = fb.sz = 10;
        fb.name = "Boîte";
        std::vector<Feature> h{fb};
        TopoDS_Shape s;
        QVERIFY(rebuildPart(h, s).ok);
        const int k = d.add("Cube", s);
        d.setHistory(k, h);
        d.setFixed(0, true);
        d.setMates({mate(MateType::Coincident, d, 0, planeFace(d.part(0).shape, gp::DZ(), 20), 1,
                         planeFace(d.part(1).shape, gp::DZ(), 10))});   // cube retourné : rotation dans l'historique
        QVERIFY(solveApply(d));
        QVERIFY(moveHasRotation(d.part(1).history.back()));
        cao::project::ProjectData data;
        data.parts = d.parts();
        data.mates = d.mates();
        const QByteArray json = cao::project::projectToJson(data);
        QVERIFY(json.contains("\"formatVersion\": 6"));
        cao::project::ProjectData back;
        const auto res = cao::project::projectFromJson(json, back);
        QVERIFY2(res.ok, qPrintable(res.message));
        QCOMPARE(back.matesDropped, 0);
        QCOMPARE(int(back.mates.size()), 1);
        QVERIFY(back.parts[0].fixed);
        Document e;
        e.setParts(back.parts);
        e.setMates(back.mates);
        QCOMPARE(e.part(1).id, d.part(1).id);
        QVERIFY(near(mateError(e.parts(), e.mates()[0]), 0, 1e-6));
        TopoDS_Shape again;
        QVERIFY(rebuildPart(e.part(1).history, again).ok);
        double b1[6], b2[6];
        bounds(again, b1);
        bounds(d.part(1).shape, b2);
        for (int i = 0; i < 6; ++i) QVERIFY(near(b1[i], b2[i]));
        // Angle (bêta 0.3) : format 7, valeur relue ; angle hors de 0..180 refusé à la lecture.
        {
            cao::project::ProjectData a7 = data;
            a7.mates[0].type = MateType::Angle;
            a7.mates[0].value = 30;
            const QByteArray j7 = cao::project::projectToJson(a7);
            QVERIFY(j7.contains("\"formatVersion\": 7"));
            cao::project::ProjectData r7;
            QVERIFY(cao::project::projectFromJson(j7, r7).ok);
            QCOMPARE(int(r7.mates.at(0).type), int(MateType::Angle));
            QCOMPARE(r7.mates[0].value, 30.0);
            a7.mates[0].value = 200;
            QVERIFY(cao::project::projectFromJson(cao::project::projectToJson(a7), r7).ok);
            QCOMPARE(r7.matesDropped, 1);
        }
        // Contrainte qui cite une pièce absente : ignorée à la lecture.
        data.mates[0].b.part = 99;
        cao::project::ProjectData bad;
        QVERIFY(cao::project::projectFromJson(cao::project::projectToJson(data), bad).ok);
        QCOMPARE(bad.matesDropped, 1);
    }
};

QTEST_GUILESS_MAIN(TestAssembly)
#include "test_assembly.moc"
