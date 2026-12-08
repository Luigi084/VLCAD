// Balayage (alpha 0.35) : chemin, repère du profil, solides balayés, fonction de l'historique.
#include <QtTest>
#include <cmath>

#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <TopExp_Explorer.hxx>

#include "geom/Feature.h"
#include "geom/ShapeProps.h"
#include "geom/SketchModel.h"
#include "geom/SketchSolver.h"
#include "geom/Sweep.h"
#include "project/Project.h"

using namespace cao::geom;

namespace {

const double kPi = 3.14159265358979323846;

Entity2D line(double x0, double y0, double x1, double y1) {
    Entity2D e;
    e.kind = EntityKind::Line;
    e.a = {x0, y0};
    e.b = {x1, y1};
    return e;
}
Entity2D arc(double cx, double cy, double r, double a0, double a1) {
    Entity2D e;
    e.kind = EntityKind::Arc;
    e.center = {cx, cy};
    e.radius = r;
    e.startDeg = a0;
    e.endDeg = a1;
    return e;
}
Entity2D circle(double cx, double cy, double r) {
    Entity2D e;
    e.kind = EntityKind::Circle;
    e.center = {cx, cy};
    e.radius = r;
    return e;
}
Drawing drawing(std::vector<Entity2D> es) {
    Drawing d;
    d.entities = std::move(es);
    ensureIds(d);
    return d;
}
double volumeOf(const TopoDS_Shape& s) { return computeProps(s).volume; }
bool near(double a, double b, double rel) { return std::abs(a - b) <= rel * std::max(1.0, std::abs(b)); }
int solids(const TopoDS_Shape& s) {
    int n = 0;
    for (TopExp_Explorer ex(s, TopAbs_SOLID); ex.More(); ex.Next()) ++n;
    return n;
}

// Balayage complet : profil dessiné dans le repère perpendiculaire au départ du chemin.
IoResult sweepOf(const Drawing& profile, const Drawing& path, const Frame3& pathFrame, TopoDS_Shape& out) {
    Feature f;
    f.kind = FeatureKind::Sweep;
    f.op = FeatureOp::NewBody;
    f.name = "Balayage 1";
    f.sketch = profile;
    f.path = path;
    f.pathFrame = pathFrame;
    if (IoResult r = sweepProfileFrame(path, pathFrame, f.frame); !r.ok) return r;
    return rebuildPart({f}, out);
}

} // namespace

class TestSweep : public QObject {
    Q_OBJECT
private slots:
    void pathAndProfileFrame() {
        // Chemin sur le plan Face (XZ) : ligne verticale de 100 mm depuis l'origine -> départ (0,0,0), tangente +Z.
        const Frame3 face = frameOf(SketchPlane::XZ);
        SweepPathInfo info;
        QVERIFY(sweepPath(drawing({line(0, 0, 0, 100)}), face, info).ok);
        QVERIFY(info.start.Distance(gp_Pnt(0, 0, 0)) < 1e-9);
        QVERIFY(info.tangent.IsEqual(gp::DZ(), 1e-9));
        QCOMPARE(info.segments, 1);
        QVERIFY(!info.closed);
        QVERIFY(near(info.length, 100, 1e-9));
        Frame3 pf;
        QVERIFY(sweepProfileFrame(drawing({line(0, 0, 0, 100)}), face, pf).ok);
        QVERIFY(std::abs(pf.nz - 1) < 1e-9 && std::abs(pf.ox) + std::abs(pf.oy) + std::abs(pf.oz) < 1e-9);
        // Axe X du profil : normale du plan du chemin (-Y pour le plan Face), perpendiculaire à la tangente.
        QVERIFY(std::abs(pf.xy + 1) < 1e-9);
        // Erreurs : vide, morceaux séparés, deux cercles.
        QVERIFY(!sweepPath(Drawing{}, face, info).ok);
        const IoResult two = sweepPath(drawing({line(0, 0, 10, 0), line(20, 0, 30, 0)}), face, info);
        QVERIFY(!two.ok && QString::fromStdString(two.message).contains("2"));
        QVERIFY(!sweepPath(drawing({circle(0, 0, 5), circle(20, 0, 5)}), face, info).ok);
    }

    void straightAndBentTube() {
        const Frame3 face = frameOf(SketchPlane::XZ);
        TopoDS_Shape s;
        // Barre ronde Ø 10 sur 100 mm.
        QVERIFY(sweepOf(drawing({circle(0, 0, 5)}), drawing({line(0, 0, 0, 100)}), face, s).ok);
        QVERIFY(near(volumeOf(s), kPi * 25 * 100, 1e-6));
        // Tube Ø 10 x 1 cintré : 50 mm, arc R 30 sur 90°, 50 mm (raccords tangents).
        const Drawing path = drawing({line(0, 0, 0, 50), arc(30, 50, 30, 90, 180), line(30, 80, 80, 80)});
        QVERIFY(sweepOf(drawing({circle(0, 0, 5), circle(0, 0, 4)}), path, face, s).ok);
        const double length = 50 + 50 + kPi * 30 / 2;
        QVERIFY2(near(volumeOf(s), kPi * (25 - 16) * length, 1e-4), qPrintable(QString::number(volumeOf(s))));
        QCOMPARE(solids(s), 1);
    }

    void closedRingAndSharpCorner() {
        const Frame3 top = frameOf(SketchPlane::XY);
        TopoDS_Shape s;
        // Tore : cercle R 40, profil Ø 10 -> 2 π² R r².
        QVERIFY(sweepOf(drawing({circle(0, 0, 5)}), drawing({circle(0, 0, 40)}), top, s).ok);
        QVERIFY2(near(volumeOf(s), 2 * kPi * kPi * 40 * 25, 1e-4), qPrintable(QString::number(volumeOf(s))));
        // Carré 10 x 10 le long d'un L à coin vif (100 + 100) : raccord en onglet, volume = aire x longueur.
        Drawing sq;
        for (const Entity2D& e : rectangleLines({-5, -5}, {5, 5})) sq.entities.push_back(e);
        ensureIds(sq);
        QVERIFY(sweepOf(sq, drawing({line(0, 0, 100, 0), line(100, 0, 100, 100)}), top, s).ok);
        QVERIFY2(near(volumeOf(s), 100 * 200, 1e-6), qPrintable(QString::number(volumeOf(s))));
        // Arc trop serré pour le profil : refus clair.
        QVERIFY(!sweepOf(drawing({circle(0, 0, 8)}), drawing({line(0, 0, 50, 0), arc(50, 3, 3, 270, 360), line(53, 3, 53, 50)}), top, s).ok);
    }

    void featureCutPatternAndEdit() {
        // Boîte 100 x 40 x 20, rainure demi-ronde R 4 balayée le long d'un chemin droit sur le dessus (en X), puis
        // répétée 3 fois en Y.
        std::vector<Feature> h;
        Feature b;
        b.kind = FeatureKind::Box;
        b.op = FeatureOp::NewBody;
        b.sx = 100; b.sy = 40; b.sz = 20;
        b.name = "Boîte 1";
        h.push_back(b);
        Feature g;
        g.kind = FeatureKind::Sweep;
        g.op = FeatureOp::Cut;
        g.name = "Balayage 1";
        Frame3 top = frameOf(SketchPlane::XY);
        top.oz = 20;
        g.path = drawing({line(-5, 8, 105, 8)});   // dépasse des deux côtés : rainure débouchante
        g.pathFrame = top;
        g.pathLabel = "face du dessus";
        QVERIFY(sweepProfileFrame(g.path, g.pathFrame, g.frame).ok);
        g.sketch = drawing({circle(0, 0, 4)});
        h.push_back(g);
        ensureFeatureIds(h);
        TopoDS_Shape s;
        QVERIFY(rebuildPart(h, s).ok);
        const double groove = kPi * 16 / 2 * 100;   // demi-cylindre dans la boîte
        QVERIFY2(near(volumeOf(s), 80000 - groove, 1e-5), qPrintable(QString::number(volumeOf(s))));
        Feature p;
        p.kind = FeatureKind::LinearPattern;
        p.name = "Répétition linéaire 1";
        p.sources = {h[1].id};
        p.dir1x = 0; p.dir1y = 1; p.dir1z = 0;
        p.distance = 12;
        p.count1 = 3;
        h.push_back(p);
        ensureFeatureIds(h);
        QVERIFY(rebuildPart(h, s).ok);
        QVERIFY(near(volumeOf(s), 80000 - 3 * groove, 1e-5));
        // Profil modifié (R 4 -> R 3) : toutes les rainures suivent.
        h[1].sketch = drawing({circle(0, 0, 3)});
        QVERIFY(rebuildPart(h, s).ok);
        QVERIFY(near(volumeOf(s), 80000 - 3 * kPi * 9 / 2 * 100, 1e-5));
        QVERIFY(QString::fromStdString(featureSummary(h[1])).contains("face du dessus"));

        // Projet : balayage relu à l'identique (format 5), même volume recalculé.
        cao::project::ProjectData in;
        Part part;
        part.name = "Plaque rainurée";
        part.shape = s;
        part.history = h;
        in.parts.push_back(part);
        const QByteArray json = cao::project::projectToJson(in);
        QVERIFY(json.contains("\"formatVersion\": 5"));
        QVERIFY(json.contains("\"sweep\""));
        cao::project::ProjectData out;
        QVERIFY(cao::project::projectFromJson(json, out).ok);
        const Feature& g2 = out.parts[0].history[1];
        QCOMPARE(int(g2.kind), int(FeatureKind::Sweep));
        QCOMPARE(int(g2.op), int(FeatureOp::Cut));
        QCOMPARE(g2.path.entities.size(), size_t(1));
        QCOMPARE(g2.pathLabel, std::string("face du dessus"));
        QCOMPARE(g2.pathFrame.oz, 20.0);
        TopoDS_Shape s2;
        QVERIFY(rebuildPart(out.parts[0].history, s2).ok);
        QVERIFY(near(volumeOf(s2), volumeOf(s), 1e-9));
    }
};

QTEST_GUILESS_MAIN(TestSweep)
#include "test_sweep.moc"
