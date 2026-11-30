// Historique de construction : rejouer, modifier une fonction, échecs.
#include <QtTest>
#include <cmath>

#include "geom/Feature.h"
#include "geom/ShapeProps.h"
#include "geom/SketchEdit.h"
#include "geom/SketchModel.h"
#include "geom/SketchSolver.h"

using namespace cao::geom;

namespace {

Drawing rectangleSketch(double w, double h) {
    Drawing d;
    for (const Entity2D& e : rectangleLines({0, 0}, {w, h})) d.entities.push_back(e);
    ensureIds(d);
    return d;
}

Drawing circleSketch(double x, double y, double r) {
    Drawing d;
    Entity2D c;
    c.kind = EntityKind::Circle;
    c.center = {x, y};
    c.radius = r;
    d.entities.push_back(c);
    ensureIds(d);
    return d;
}

double volumeOf(const TopoDS_Shape& s) { return computeProps(s).volume; }
bool near(double a, double b, double rel = 1e-6) { return std::abs(a - b) <= rel * std::max(1.0, std::abs(b)); }

} // namespace

class TestFeatures : public QObject {
    Q_OBJECT
private slots:
    void extrudeThenCutThroughAll() {
        std::vector<Feature> h;
        h.push_back(makeExtrude(rectangleSketch(100, 45), frameOf(SketchPlane::XY), "plan XY", FeatureOp::NewBody, 10, false, false));
        h.back().name = "Extrusion 1";
        // Trou débouchant esquissé sur le dessus (z = 10, normale +Z) : enlèvement à travers tout.
        Frame3 top = frameOf(SketchPlane::XY);
        top.oz = 10;
        h.push_back(makeExtrude(circleSketch(30, 22.5, 10), top, "face du dessus", FeatureOp::Cut, 1, false, true));
        h.back().name = "Enlèvement 1";
        TopoDS_Shape s;
        QVERIFY(rebuildPart(h, s).ok);
        const double pi = 3.14159265358979323846;
        QVERIFY(near(volumeOf(s), 100 * 45 * 10 - pi * 100 * 10));

        // Modifier l'épaisseur : le trou traverse toujours (à travers tout recalculé).
        h[0].distance = 25;
        QVERIFY(rebuildPart(h, s).ok);
        // Le plan du trou reste à z = 10 (repère absolu) : enlèvement vers -Z à travers tout depuis z = 10,
        // donc sur 10 mm seulement dans la pièce de 25 mm.
        QVERIFY(near(volumeOf(s), 100 * 45 * 25 - pi * 100 * 10));

        // Modifier l'esquisse : rectangle 120 x 45.
        h[0].sketch = rectangleSketch(120, 45);
        QVERIFY(rebuildPart(h, s).ok);
        QVERIFY(near(volumeOf(s), 120 * 45 * 25 - pi * 100 * 10));
        QCOMPARE(featureSummary(h[0]), std::string("Extrusion 1 — 25 mm"));
        QCOMPARE(featureSummary(h[1]), std::string("Enlèvement 1 — à travers tout"));
    }

    void addAndPrimitives() {
        std::vector<Feature> h;
        Feature box;
        box.kind = FeatureKind::Box;
        box.name = "Boîte 1";
        box.sx = 10; box.sy = 20; box.sz = 30;
        h.push_back(box);
        Frame3 top = frameOf(SketchPlane::XY);
        top.oz = 30;
        h.push_back(makeExtrude(rectangleSketch(10, 20), top, "dessus", FeatureOp::Add, 5, false, false));
        TopoDS_Shape s;
        QVERIFY(rebuildPart(h, s).ok);
        QVERIFY(near(volumeOf(s), 10 * 20 * 35));
        h[0].sz = 40;   // la boîte grandit, l'ajout reste à z = 30 (déjà dans la boîte)
        QVERIFY(rebuildPart(h, s).ok);
        QVERIFY(near(volumeOf(s), 10 * 20 * 40));
        Feature cyl;
        cyl.kind = FeatureKind::Cylinder;
        cyl.name = "Cylindre";
        cyl.radius = 5;
        cyl.height = 10;
        QVERIFY(rebuildPart({cyl}, s).ok);
        QVERIFY(near(volumeOf(s), 3.14159265358979323846 * 25 * 10, 1e-6));
        QCOMPARE(featureSummary(cyl), std::string("Cylindre — R 5 x 10 mm"));
    }

    void revolveUsesAxisById() {
        // Rectangle 10 x 30 à 20 mm d'un axe vertical : tube Ø ext. 60, Ø int. 40, hauteur 30.
        Drawing d;
        for (const Entity2D& e : rectangleLines({20, 0}, {30, 30})) d.entities.push_back(e);
        Entity2D axis;
        axis.kind = EntityKind::Line;
        axis.a = {0, 0};
        axis.b = {0, 50};
        d.entities.push_back(axis);
        ensureIds(d);
        Feature f;
        f.kind = FeatureKind::Revolve;
        f.name = "Révolution 1";
        f.sketch = d;
        f.frame = frameOf(SketchPlane::XZ);
        f.axisId = d.entities.back().id;
        f.angle = 360;
        TopoDS_Shape s;
        QVERIFY(rebuildPart({f}, s).ok);
        const double pi = 3.14159265358979323846;
        QVERIFY(near(volumeOf(s), pi * (30 * 30 - 20 * 20) * 30, 1e-5));
        // Axe supprimé de l'esquisse : message clair.
        f.sketch.entities.pop_back();
        const IoResult r = rebuildPart({f}, s);
        QVERIFY(!r.ok);
        QVERIFY(r.message.find("axe") != std::string::npos);
    }

    void frozenAndFailures() {
        std::vector<Feature> h;
        h.push_back(makeExtrude(rectangleSketch(10, 10), frameOf(SketchPlane::XY), "XY", FeatureOp::NewBody, 10, false, false));
        h.back().name = "Extrusion 1";
        TopoDS_Shape s;
        QVERIFY(rebuildPart(h, s).ok);
        // Modification directe figée : remplace la forme.
        Feature fz;
        fz.kind = FeatureKind::Frozen;
        fz.name = "Longueur modifiée";
        TopoDS_Shape other;
        QVERIFY(rebuildPart({makeExtrude(rectangleSketch(10, 10), frameOf(SketchPlane::XY), "", FeatureOp::NewBody, 3, false, false)}, other).ok);
        fz.shape = other;
        h.push_back(fz);
        QVERIFY(rebuildPart(h, s).ok);
        QVERIFY(near(volumeOf(s), 300));
        // Esquisse ouverte -> échec signalé sur la bonne fonction.
        Feature bad = makeExtrude(Drawing{}, frameOf(SketchPlane::XY), "", FeatureOp::Add, 5, false, false);
        bad.name = "Extrusion 2";
        h.push_back(bad);
        size_t at = 99;
        const IoResult r = rebuildPart(h, s, &at);
        QVERIFY(!r.ok);
        QCOMPARE(at, size_t(2));
        QVERIFY(r.message.find("Extrusion 2") != std::string::npos);
        QVERIFY(!rebuildPart({}, s).ok);
    }
};

QTEST_GUILESS_MAIN(TestFeatures)
#include "test_features.moc"
