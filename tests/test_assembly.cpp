// Contraintes d'assemblage : coïncidence, distance, concentricité, solveur, déplacement avec rotation, projet (bêta 0.2).
#include <QtTest>
#include <cmath>

#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBndLib.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <Bnd_Box.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gp_Ax2.hxx>

#include "geom/Assembly.h"
#include "geom/Document.h"
#include "geom/Feature.h"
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
