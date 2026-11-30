#include <QtTest>
#include <QTemporaryDir>

#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>

#include "geom/Document.h"
#include "geom/ShapeIO.h"
#include "geom/ShapeProps.h"

using namespace cao::geom;

class TestGeom : public QObject {
    Q_OBJECT
private slots:
    void boxProperties() {
        const TopoDS_Shape box = BRepPrimAPI_MakeBox(10, 20, 30).Shape();
        const ShapeProps p = computeProps(box);
        QVERIFY(p.hasVolume);
        QCOMPARE_EQ(p.solidCount, 1);
        QVERIFY(qAbs(p.volume - 6000.0) < 1e-6);
        QVERIFY(qAbs(p.area - 2200.0) < 1e-6);
        QVERIFY(qAbs(p.cx - 5.0) < 1e-6 && qAbs(p.cy - 10.0) < 1e-6 && qAbs(p.cz - 15.0) < 1e-6);
        QVERIFY(qAbs((p.xmax - p.xmin) - 10.0) < 1e-3);
    }
    void stepRoundTripKeepsVolume() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::string path = dir.filePath("piece.step").toStdString();
        const TopoDS_Shape cyl = BRepPrimAPI_MakeCylinder(5, 12).Shape();
        QVERIFY2(writeStep(path, cyl).ok, "ecriture STEP");
        TopoDS_Shape back;
        const IoResult r = readStep(path, back);
        QVERIFY2(r.ok, r.message.c_str());
        const double v0 = computeProps(cyl).volume;
        const double v1 = computeProps(back).volume;
        QVERIFY(qAbs(v1 - v0) / v0 < 1e-6);
    }
    void stlExportAndReimport() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::string path = dir.filePath("piece.stl").toStdString();
        const TopoDS_Shape box = BRepPrimAPI_MakeBox(10, 10, 10).Shape();
        const IoResult w = writeStl(path, box);
        QVERIFY2(w.ok, w.message.c_str());
        QVERIFY(QFileInfo(QString::fromStdString(path)).size() > 84);   // en-tete STL binaire + triangles
        TopoDS_Shape back;
        const IoResult r = readFile(path, back);
        QVERIFY2(r.ok, r.message.c_str());
        QVERIFY(!back.IsNull());
    }
    void unsupportedAndMissingFilesFail() {
        TopoDS_Shape s;
        QVERIFY(!readFile("modele.xyz", s).ok);
        QVERIFY(!readStep("n_existe_pas.step", s).ok);
        QVERIFY(!readStl("n_existe_pas.stl", s).ok);
        QVERIFY(!writeStep("x.step", TopoDS_Shape()).ok);
    }
    void documentCompoundHoldsAllParts() {
        Document doc;
        doc.add("a", BRepPrimAPI_MakeBox(1, 1, 1).Shape());
        doc.add("b", BRepPrimAPI_MakeBox(2, 2, 2).Shape());
        QCOMPARE_EQ(doc.count(), 2);
        QCOMPARE_EQ(computeProps(doc.asCompound()).solidCount, 2);
    }
};

QTEST_GUILESS_MAIN(TestGeom)
#include "test_geom.moc"
