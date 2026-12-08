// Détection d'interférences entre pièces (alpha 0.37).
#include <QtTest>
#include <cmath>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRep_Builder.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Shell.hxx>

#include "geom/Interference.h"

using namespace cao::geom;

namespace {
const double kPi = 3.14159265358979323846;
TopoDS_Shape box(double x, double y, double z, double dx, double dy, double dz) {
    return BRepPrimAPI_MakeBox(gp_Pnt(x, y, z), dx, dy, dz).Shape();
}
bool near(double a, double b, double rel = 1e-6) { return std::abs(a - b) <= rel * std::max(1.0, std::abs(b)); }
} // namespace

class TestInterference : public QObject {
    Q_OBJECT
private slots:
    void overlapContactAndClear() {
        // 0 et 1 se chevauchent de 10 x 20 x 10 ; 2 touche 1 par une face ; 3 est loin.
        const std::vector<TopoDS_Shape> parts{box(0, 0, 0, 40, 20, 10), box(30, 0, 0, 40, 20, 10),
                                              box(70, 0, 0, 10, 10, 10), box(200, 0, 0, 5, 5, 5)};
        InterferenceReport r;
        QVERIFY(findInterferences(parts, r).ok);
        QCOMPARE(int(r.interferences.size()), 1);
        QCOMPARE(r.interferences[0].a, 0);
        QCOMPARE(r.interferences[0].b, 1);
        QVERIFY(near(r.interferences[0].volume, 10 * 20 * 10));
        QVERIFY(!r.interferences[0].common.IsNull());
        QCOMPARE(int(r.contacts.size()), 1);
        QVERIFY(r.contacts[0] == std::make_pair(1, 2));
        QVERIFY(r.failed.empty() && r.skipped.empty());
        QCOMPARE(r.pairsTested, 2);   // la pièce lointaine n'est pas calculée
    }

    void pinInHole() {
        // Plaque percée Ø 10 ; axe Ø 10,1 (serrage : anneau de 0,05 mm) puis Ø 9,8 (jeu : rien).
        TopoDS_Shape plate = box(-20, -20, 0, 40, 40, 10);
        plate = BRepAlgoAPI_Cut(plate, BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, -1), gp::DZ()), 5, 12).Shape()).Shape();
        const TopoDS_Shape tight = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, -5), gp::DZ()), 5.05, 20).Shape();
        const TopoDS_Shape loose = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, -5), gp::DZ()), 4.9, 20).Shape();
        InterferenceReport r;
        QVERIFY(findInterferences({plate, tight}, r).ok);
        QCOMPARE(int(r.interferences.size()), 1);
        QVERIFY(near(r.interferences[0].volume, kPi * (5.05 * 5.05 - 25) * 10, 1e-6));
        QVERIFY(findInterferences({plate, loose}, r).ok);
        QVERIFY(r.interferences.empty());
        QVERIFY(r.contacts.empty());
        QCOMPARE(r.pairsTested, 1);
    }

    void sortedAndSkipped() {
        // Deux interférences triées par volume ; une coque sans solide n'est pas vérifiée.
        TopoDS_Shell shell;
        for (TopExp_Explorer ex(box(0, 0, 0, 10, 10, 10), TopAbs_SHELL); ex.More(); ex.Next()) shell = TopoDS::Shell(ex.Current());
        const std::vector<TopoDS_Shape> parts{box(0, 0, 0, 10, 10, 10), box(9, 0, 0, 10, 10, 10), box(5, 5, 5, 10, 10, 10), shell};
        InterferenceReport r;
        QVERIFY(findInterferences(parts, r).ok);
        QCOMPARE(int(r.interferences.size()), 3);
        for (size_t k = 1; k < r.interferences.size(); ++k) QVERIFY(r.interferences[k - 1].volume >= r.interferences[k].volume);
        QCOMPARE(int(r.skipped.size()), 1);
        QCOMPARE(r.skipped[0], 3);
        // Moins de deux pièces vérifiables : refus clair.
        QVERIFY(!findInterferences({box(0, 0, 0, 1, 1, 1), shell}, r).ok);
        QVERIFY(!findInterferences({}, r).ok);
    }
};

QTEST_GUILESS_MAIN(TestInterference)
#include "test_interference.moc"
