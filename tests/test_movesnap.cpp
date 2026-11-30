#include <QtTest>
#include <cmath>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <gp_Ax2.hxx>

#include "geom/MoveSnap.h"

using namespace cao::geom;

class TestMoveSnap : public QObject {
    Q_OBJECT
private slots:
    void snapsToFacesCentresAndContact();
    void alignsCylinderAxes();
    void stepsAndNiceValues();
};

// Boîte mobile 50 x 30 x 20 en (0, -100, 0) ; obstacle 50 x 30 x 40 en (0, 0, 0). Déplacement selon +Y.
void TestMoveSnap::snapsToFacesCentresAndContact() {
    const TopoDS_Shape moving = BRepPrimAPI_MakeBox(gp_Pnt(0, -100, 0), 50, 30, 20).Shape();
    const TopoDS_Shape obstacle = BRepPrimAPI_MakeBox(gp_Pnt(0, 0, 0), 50, 30, 40).Shape();
    MoveSnapper s;
    s.prepare(moving, {obstacle}, gp::DY());
    // Appui face contre face : y=-70 (face +Y du mobile) sur y=0 (face -Y de l'obstacle) → course 70.
    MoveSnapResult r = s.snap(68.5, 2.0, 1.0);
    QCOMPARE(r.kind, MoveSnapKind::FaceOnFace);
    QVERIFY(std::abs(r.t - 70) < 1e-9);
    QCOMPARE(r.obstacle, 0);
    // Centres alignés : 15 - (-85) = 100 (et faces alignées au même endroit : la plus parlante gagne).
    r = s.snap(100.7, 2.0, 1.0);
    QVERIFY(std::abs(r.t - 100) < 1e-9);
    QCOMPARE(r.kind, MoveSnapKind::FaceAligned);
    // Hors accroche : arrondi au pas.
    r = s.snap(84.3, 2.0, 1.0);
    QCOMPARE(r.kind, MoveSnapKind::None);
    QVERIFY(std::abs(r.t - 84) < 1e-9);
    // Position de départ.
    QCOMPARE(s.snap(0.8, 2.0, 1.0).kind, MoveSnapKind::Start);

    // Contact réel (maillage) : 70 mm en +Y, rien en -Y.
    double plus, minus;
    int po, mo;
    MoveSnapper::computeContacts(moving, {obstacle}, gp::DY(), plus, po, minus, mo);
    QVERIFY(std::abs(plus - 70) < 1e-6);
    QCOMPARE(po, 0);
    QVERIFY(minus < 0);
    s.setContacts(plus, po, minus, mo);
    // Le contact colle : en tirant jusqu'à 75 (< 70 + 3 × 2) la pièce reste à 70 ; au-delà elle passe.
    r = s.snap(75.0, 2.0, 1.0);
    QCOMPARE(r.kind, MoveSnapKind::Contact);
    QVERIFY(std::abs(r.t - 70) < 1e-9);
    QCOMPARE(s.snap(77.0, 2.0, 1.0).kind, MoveSnapKind::None);
}

// Axe Ø8 selon X, déplacé selon Z vers une plaque percée d'un trou Ø8 d'axe X à z = 50.
void TestMoveSnap::alignsCylinderAxes() {
    const TopoDS_Shape rod = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(-100, 15, 12), gp::DX()), 4, 80).Shape();
    const TopoDS_Shape block = BRepPrimAPI_MakeBox(gp_Pnt(0, 0, 30), 20, 30, 40).Shape();
    const TopoDS_Shape hole = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(-1, 15, 50), gp::DX()), 4, 22).Shape();
    const TopoDS_Shape bored = BRepAlgoAPI_Cut(block, hole).Shape();
    MoveSnapper s;
    s.prepare(rod, {bored}, gp::DZ());
    const MoveSnapResult r = s.snap(37.2, 1.5, 0.5);
    QCOMPARE(r.kind, MoveSnapKind::Axis);
    QVERIFY(std::abs(r.t - 38) < 1e-9);    // 50 - 12
}

void TestMoveSnap::stepsAndNiceValues() {
    QVERIFY(std::abs(niceStep(0.03) - 0.05) < 1e-12);
    QVERIFY(std::abs(niceStep(0.7) - 1.0) < 1e-12);
    QVERIFY(std::abs(niceStep(2.0) - 5.0) < 1e-12);
    QVERIFY(std::abs(niceStep(5.0) - 5.0) < 1e-12);
    QCOMPARE(niceStep(0), 0.0);
}

QTEST_GUILESS_MAIN(TestMoveSnap)
#include "test_movesnap.moc"
