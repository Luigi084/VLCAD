#include <QtTest>
#include <cmath>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Ax2.hxx>

#include "geom/Section.h"

using namespace cao::geom;

static const double kPi = 3.14159265358979323846;

class TestSection : public QObject {
    Q_OBJECT
private slots:
    void boxSection();
    void tubeAndSphere();
    void outsideAndCombined();
    void tiltedAndShared();
};

// Boîte 10 × 20 × 30 coupée à z = 5 : rectangle 10 × 20.
void TestSection::boxSection() {
    const TopoDS_Shape box = BRepPrimAPI_MakeBox(10, 20, 30).Shape();
    const gp_Pln pz(gp_Pnt(0, 0, 5), gp::DZ());   // axes u = X, v = Y
    const SectionProps s = sectionOf(box, pz);
    QVERIFY(s.ok);
    QCOMPARE(s.faceCount, 1);
    QVERIFY(std::abs(s.area - 200.0) < 1e-6);
    QVERIFY(s.centroid.Distance(gp_Pnt(5, 10, 5)) < 1e-6);
    // Iu (autour de X) = b·h³/12 = 10·20³/12 ; Iv (autour de Y) = 20·10³/12.
    QVERIFY(std::abs(s.iu - 10.0 * 8000.0 / 12.0) < 1e-4);
    QVERIFY(std::abs(s.iv - 20.0 * 1000.0 / 12.0) < 1e-4);
    QVERIFY(std::abs(s.ip - (s.iu + s.iv)) < 1e-4);
    // Coupe verticale x = 4 : rectangle 20 × 30 (plan YZ).
    const SectionProps sx = sectionOf(box, gp_Pln(gp_Pnt(4, 0, 0), gp::DX()));
    QVERIFY(sx.ok);
    QVERIFY(std::abs(sx.area - 600.0) < 1e-6);
}

// Tube R10 / r6 (couronne) et sphère R10 coupée à 6 mm du centre (disque de rayon 8).
void TestSection::tubeAndSphere() {
    const TopoDS_Shape outer = BRepPrimAPI_MakeCylinder(10, 20).Shape();
    const TopoDS_Shape inner = BRepPrimAPI_MakeCylinder(6, 20).Shape();
    const TopoDS_Shape tube = BRepAlgoAPI_Cut(outer, inner).Shape();
    const SectionProps t = sectionOf(tube, gp_Pln(gp_Pnt(0, 0, 10), gp::DZ()));
    QVERIFY(t.ok);
    QVERIFY(std::abs(t.area - kPi * (100.0 - 36.0)) < 1e-3);
    // Couronne : I = π(R⁴ − r⁴)/4 autour d'un diamètre, polaire = π(R⁴ − r⁴)/2.
    const double iRing = kPi * (10000.0 - 1296.0) / 4.0;
    QVERIFY(std::abs(t.iu - iRing) < 1e-2 * iRing);
    QVERIFY(std::abs(t.ip - 2 * iRing) < 1e-2 * iRing);
    QVERIFY(t.centroid.Distance(gp_Pnt(0, 0, 10)) < 1e-6);

    const TopoDS_Shape sph = BRepPrimAPI_MakeSphere(10).Shape();
    const SectionProps s = sectionOf(sph, gp_Pln(gp_Pnt(0, 0, 6), gp::DZ()));
    QVERIFY(s.ok);
    QVERIFY(std::abs(s.area - kPi * 64.0) < 1e-3);
}

// Plan hors de la pièce : rien ; deux pièces : aires additionnées, moments ramenés au centre commun.
void TestSection::outsideAndCombined() {
    const TopoDS_Shape box = BRepPrimAPI_MakeBox(10, 20, 30).Shape();
    QVERIFY(!sectionOf(box, gp_Pln(gp_Pnt(0, 0, 40), gp::DZ())).ok);
    QVERIFY(!sectionOf(TopoDS_Shape(), gp_Pln(gp::XOY())).ok);

    // Deux carrés 10 × 10 côte à côte (x 0..10 et 20..30) : centre commun x = 15.
    const gp_Pln pz(gp_Pnt(0, 0, 5), gp::DZ());
    const TopoDS_Shape a = BRepPrimAPI_MakeBox(10, 10, 10).Shape();
    const TopoDS_Shape b = BRepPrimAPI_MakeBox(gp_Pnt(20, 0, 0), 10, 10, 10).Shape();
    const SectionProps parts[2] = {sectionOf(a, pz), sectionOf(b, pz)};
    QVERIFY(parts[0].ok && parts[1].ok);
    const SectionProps all = combineSections(parts, 2, pz);
    QVERIFY(all.ok);
    QCOMPARE(all.faceCount, 2);
    QVERIFY(std::abs(all.area - 200.0) < 1e-6);
    QVERIFY(all.centroid.Distance(gp_Pnt(15, 5, 5)) < 1e-6);
    // Iv (autour d'un axe parallèle à Y par x = 15) : 2 × (10·10³/12 + 100·10²).
    const double iv = 2 * (10.0 * 1000.0 / 12.0 + 100.0 * 100.0);
    QVERIFY(std::abs(all.iv - iv) < 1e-3);
    // Même résultat que la section de l'ensemble en une seule forme.
    BRep_Builder bb;
    TopoDS_Compound c;
    bb.MakeCompound(c);
    bb.Add(c, a);
    bb.Add(c, b);
    const SectionProps one = sectionOf(c, pz);
    QVERIFY(one.ok);
    QVERIFY(std::abs(one.area - all.area) < 1e-6);
    QVERIFY(std::abs(one.iv - all.iv) < 1e-3);
    QVERIFY(std::abs(one.iu - all.iu) < 1e-3);
}

// Plan incliné à 45° dans une boîte ; pièce partagée (même TShape, deux positions) non modifiée.
void TestSection::tiltedAndShared() {
    const TopoDS_Shape box = BRepPrimAPI_MakeBox(gp_Pnt(-50, -50, -10), 100, 100, 20).Shape();
    // Plan contenant l'axe Y, incliné à 45° : coupe un rectangle 100 × 20·√2.
    const gp_Pln tilt(gp::Origin(), gp_Dir(1, 0, 1));
    const SectionProps s = sectionOf(box, tilt);
    QVERIFY(s.ok);
    QVERIFY(std::abs(s.area - 100.0 * 20.0 * std::sqrt(2.0)) < 1e-6);

    const TopoDS_Shape cyl = BRepPrimAPI_MakeCylinder(5, 10).Shape();
    gp_Trsf t;
    t.SetTranslation(gp_Vec(30, 0, 0));
    const TopoDS_Shape moved = cyl.Moved(TopLoc_Location(t));   // même géométrie, autre position
    const gp_Pln pz(gp_Pnt(0, 0, 5), gp::DZ());
    const SectionProps s1 = sectionOf(cyl, pz), s2 = sectionOf(moved, pz);
    QVERIFY(s1.ok && s2.ok);
    QVERIFY(std::abs(s1.area - s2.area) < 1e-9);
    QVERIFY(s2.centroid.Distance(gp_Pnt(30, 0, 5)) < 1e-6);
    // La forme d'origine est intacte : une seconde section donne la même chose.
    QVERIFY(std::abs(sectionOf(cyl, pz).area - kPi * 25.0) < 1e-3);
}

QTEST_APPLESS_MAIN(TestSection)
#include "test_section.moc"
