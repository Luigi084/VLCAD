#include <QtTest>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <gp_Ax1.hxx>
#include <gp_Trsf.hxx>
#include <TopLoc_Location.hxx>

#include "geom/MeshIO.h"
#include "geom/PartColors.h"

using namespace cao::geom;

class TestPartColors : public QObject {
    Q_OBJECT
private slots:
    void instancesAndCopiesAreIdentical();
    void autoColorKeepsGroupsTogether();
};

// Boîte maillée (12 triangles, normales extérieures) de dimensions a x b x c, décalée de (ox, oy, oz).
static TopoDS_Shape meshBox(double a, double b, double c, double ox = 0, double oy = 0, double oz = 0) {
    TriMesh m;
    for (int i = 0; i < 8; ++i) m.nodes.emplace_back(ox + (i & 1 ? a : 0), oy + (i & 2 ? b : 0), oz + (i & 4 ? c : 0));
    m.triangles = {{0, 2, 1}, {1, 2, 3}, {4, 5, 6}, {5, 7, 6}, {0, 1, 4}, {1, 5, 4},
                   {2, 6, 3}, {3, 6, 7}, {0, 4, 2}, {2, 4, 6}, {1, 3, 5}, {3, 7, 5}};
    return meshToShape(m);
}

static TopoDS_Shape rotatedCopy(const TopoDS_Shape& s) {
    gp_Trsf r;
    r.SetRotation(gp_Ax1(gp_Pnt(10, 0, 0), gp_Dir(1, 1, 0)), 0.7);
    gp_Trsf t;
    t.SetTranslation(gp_Vec(100, -40, 25));
    return BRepBuilderAPI_Transform(s, t * r, true).Shape();   // copie : géométrie non partagée
}

void TestPartColors::instancesAndCopiesAreIdentical() {
    const TopoDS_Shape screw = BRepPrimAPI_MakeCylinder(1.5, 12).Shape();
    gp_Trsf t;
    t.SetTranslation(gp_Vec(30, 0, 0));
    const TopoDS_Shape instance = screw.Moved(TopLoc_Location(t));    // instance STEP : même géométrie, autre place
    const TopoDS_Shape copy = rotatedCopy(screw);                    // copie tournée et déplacée
    const TopoDS_Shape longer = BRepPrimAPI_MakeCylinder(1.5, 16).Shape();
    const TopoDS_Shape box = BRepPrimAPI_MakeBox(10, 20, 30).Shape();
    const TopoDS_Shape box2 = BRepPrimAPI_MakeBox(gp_Pnt(50, 50, 0), 30, 10, 20).Shape();   // même boîte, autre orientation

    const ShapeSignature s0 = shapeSignature(screw), s1 = shapeSignature(instance), s2 = shapeSignature(copy),
                         s3 = shapeSignature(longer), s4 = shapeSignature(box), s5 = shapeSignature(box2);
    QVERIFY(s0.tshape == s1.tshape);
    QVERIFY(identical(s0, s1));
    QVERIFY(s0.tshape != s2.tshape);
    QVERIFY(identical(s0, s2));
    QVERIFY(!identical(s0, s3));
    QVERIFY(!identical(s0, s4));
    QVERIFY(identical(s4, s5));

    const std::vector<int> g = identicalGroups({s0, s4, s1, s3, s2, s5});
    QCOMPARE(g, (std::vector<int>{0, 1, 0, 2, 0, 1}));

    // Maillages (STL) : même maillage déplacé -> identique ; maillage d'une autre pièce -> différent.
    const TopoDS_Shape m1 = meshBox(10, 20, 30), m1b = meshBox(10, 20, 30, 0, 0, 80), m2 = meshBox(10, 20, 31);
    QVERIFY(!m1.IsNull() && !m1b.IsNull() && !m2.IsNull());
    const ShapeSignature a = shapeSignature(m1), b = shapeSignature(m1b), c = shapeSignature(m2);
    QVERIFY(std::abs(a.area - 2200) < 1e-6);
    QVERIFY(std::abs(a.volume - 6000) < 1e-6);
    QVERIFY(a.tshape != b.tshape);
    QVERIFY(identical(a, b));
    QVERIFY(!identical(a, c));
    QCOMPARE(a.triangles, 12);
    QVERIFY(a.mesh);
    // Arrondi des coordonnées float d'un 3MF déplacé (quelques 1e-5 en relatif) : toujours identique.
    QVERIFY(identical(a, shapeSignature(meshBox(10.0003, 20, 30, 5, 5, 5))));
    // Pièce exacte (non maillée) de même surface : jamais identique à un maillage.
    QVERIFY(!identical(a, shapeSignature(box)));
}

void TestPartColors::autoColorKeepsGroupsTogether() {
    const TopoDS_Shape screw = BRepPrimAPI_MakeCylinder(1.5, 12).Shape();
    const TopoDS_Shape box = BRepPrimAPI_MakeBox(10, 20, 30).Shape();
    gp_Trsf t;
    t.SetTranslation(gp_Vec(30, 0, 0));
    const std::vector<ShapeSignature> sigs = {shapeSignature(screw), shapeSignature(box),
                                              shapeSignature(screw.Moved(TopLoc_Location(t))), shapeSignature(rotatedCopy(box))};
    std::vector<int> colors(4, kNoColor);
    QCOMPARE(autoColor(sigs, colors), 4);
    QCOMPARE(colors[0], colors[2]);
    QCOMPARE(colors[1], colors[3]);
    QVERIFY(colors[0] != colors[1]);

    // Une pièce déjà colorée (couleur choisie) donne sa couleur à ses pièces identiques ajoutées ensuite.
    std::vector<int> c2 = {kNoColor, 0x123456, kNoColor, kNoColor};
    QCOMPARE(autoColor(sigs, c2), 3);
    QCOMPARE(c2[3], 0x123456);
    QCOMPARE(c2[0], c2[2]);
    QVERIFY(c2[0] != 0x123456);
    // Rien à faire si tout est coloré.
    QCOMPARE(autoColor(sigs, c2), 0);
    // Pièces existantes laissées à la couleur par défaut : seules les nouvelles (masque) sont colorées.
    std::vector<int> c3(4, kNoColor);
    const std::vector<bool> fresh = {false, false, true, true};
    QCOMPARE(autoColor(sigs, c3, &fresh), 2);
    QCOMPARE(c3[0], kNoColor);
    QCOMPARE(c3[1], kNoColor);
    QVERIFY(c3[2] != kNoColor && c3[3] != kNoColor && c3[2] != c3[3]);
}

QTEST_GUILESS_MAIN(TestPartColors)
#include "test_partcolors.moc"
