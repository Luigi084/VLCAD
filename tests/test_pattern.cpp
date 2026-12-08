// Coque, répétitions de fonctions et symétrie (alpha 0.34).
#include <QtTest>
#include <algorithm>
#include <cmath>

#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>

#include "geom/EdgeFeatures.h"
#include "geom/Feature.h"
#include "geom/Pattern.h"
#include "geom/ShapeProps.h"
#include "geom/SketchModel.h"
#include "geom/SketchSolver.h"

using namespace cao::geom;

namespace {

const double kPi = 3.14159265358979323846;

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

Drawing rectangleSketch(double x, double y, double w, double h) {
    Drawing d;
    for (const Entity2D& e : rectangleLines({x, y}, {x + w, y + h})) d.entities.push_back(e);
    ensureIds(d);
    return d;
}

double volumeOf(const TopoDS_Shape& s) { return computeProps(s).volume; }
bool near(double a, double b, double rel = 1e-6) { return std::abs(a - b) <= rel * std::max(1.0, std::abs(b)); }

int solidCount(const TopoDS_Shape& s) {
    int n = 0;
    for (TopExp_Explorer ex(s, TopAbs_SOLID); ex.More(); ex.Next()) ++n;
    return n;
}

void bounds(const TopoDS_Shape& s, double& x0, double& y0, double& z0, double& x1, double& y1, double& z1) {
    Bnd_Box b;
    BRepBndLib::Add(s, b, false);
    b.Get(x0, y0, z0, x1, y1, z1);
}

// Face plane de normale n (la seule de la boîte).
TopoDS_Face faceWithNormal(const TopoDS_Shape& s, const gp_Dir& n) {
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face f = TopoDS::Face(ex.Current());
        const FaceRef r = faceRef(f);
        if (r.type == 1 && r.dir.IsEqual(n, 1e-6)) return f;
    }
    return {};
}

Feature box(double sx, double sy, double sz) {
    Feature f;
    f.kind = FeatureKind::Box;
    f.op = FeatureOp::NewBody;
    f.sx = sx; f.sy = sy; f.sz = sz;
    f.name = "Boîte 1";
    return f;
}

// Plaque 100 x 40 x 5 et un trou Ø 6 débouchant en (10, 20), esquissé sur le dessus.
std::vector<Feature> plateWithHole() {
    std::vector<Feature> h;
    h.push_back(box(100, 40, 5));
    Frame3 top = frameOf(SketchPlane::XY);
    top.oz = 5;
    h.push_back(makeExtrude(circleSketch(10, 20, 3), top, "face du dessus", FeatureOp::Cut, 1, false, true));
    h.back().name = "Enlèvement 1";
    ensureFeatureIds(h);
    return h;
}

const double kPlate = 100 * 40 * 5;
const double kHole = kPi * 9 * 5;

} // namespace

class TestPattern : public QObject {
    Q_OBJECT
private slots:
    void shellOpenTopInward() {
        std::vector<Feature> h{box(50, 30, 20)};
        TopoDS_Shape s;
        QVERIFY(rebuildPart(h, s).ok);
        Feature shell;
        shell.kind = FeatureKind::Shell;
        shell.name = "Coque 1";
        shell.distance = 2;
        shell.faces.push_back(faceRef(faceWithNormal(s, gp::DZ())));
        h.push_back(shell);
        ensureFeatureIds(h);
        QVERIFY(rebuildPart(h, s).ok);
        QVERIFY(near(volumeOf(s), 50 * 30 * 20 - 46 * 26 * 18, 1e-5));
        double x0, y0, z0, x1, y1, z1;
        bounds(s, x0, y0, z0, x1, y1, z1);
        QVERIFY2(near(x1 - x0, 50, 1e-4 * 50) && near(z1 - z0, 20, 1e-4 * 50), qPrintable(QString("%1 %2 %3 %4").arg(x0).arg(x1).arg(z0).arg(z1)));   // cotes extérieures conservées

        // Boîte élargie en amont : la face du dessus (agrandie) est retrouvée par sa normale.
        h[0].sx = 60;
        QVERIFY(rebuildPart(h, s).ok);
        QVERIFY(near(volumeOf(s), 60 * 30 * 20 - 56 * 26 * 18, 1e-5));
    }

    void shellAfterFilletAndCylinder() {
        // Boîtier : boîte aux arêtes verticales arrondies (R 5), coque de 2 mm ouverte en haut.
        std::vector<Feature> h{box(60, 40, 25)};
        TopoDS_Shape s;
        QVERIFY(rebuildPart(h, s).ok);
        Feature fil;
        fil.kind = FeatureKind::Fillet;
        fil.name = "Congé 1";
        fil.radius = 5;
        for (TopExp_Explorer ex(s, TopAbs_EDGE); ex.More(); ex.Next()) {
            const EdgeRef r = edgeRef(TopoDS::Edge(ex.Current()), s);
            if (r.type == 1 && std::abs(std::abs(r.dir.Z()) - 1) < 1e-9 &&
                std::none_of(fil.edges.begin(), fil.edges.end(), [&](const EdgeRef& e) { return e.mid.Distance(r.mid) < 1e-6; }))
                fil.edges.push_back(r);
        }
        QCOMPARE(int(fil.edges.size()), 4);
        h.push_back(fil);
        ensureFeatureIds(h);
        QVERIFY(rebuildPart(h, s).ok);
        const double v0 = volumeOf(s);
        Feature shell;
        shell.kind = FeatureKind::Shell;
        shell.name = "Coque 1";
        shell.distance = 2;
        shell.faces.push_back(faceRef(faceWithNormal(s, gp::DZ())));
        h.push_back(shell);
        ensureFeatureIds(h);
        QVERIFY(rebuildPart(h, s).ok);
        // Intérieur : 56 x 36 x 23 aux coins arrondis R 3 (décalage du R 5).
        const double inner = (56 * 36 - (4 - kPi) * 9) * 23;
        QVERIFY(near(volumeOf(s), v0 - inner, 1e-4));
        // Tube : cylindre R 20 ouvert aux deux bouts, paroi 3.
        TopoDS_Shape cyl;
        Feature c;
        c.kind = FeatureKind::Cylinder;
        c.op = FeatureOp::NewBody;
        c.radius = 20;
        c.height = 50;
        QVERIFY(rebuildPart({c}, cyl).ok);
        QVERIFY(shellSolid(cyl, {faceWithNormal(cyl, gp::DZ()), faceWithNormal(cyl, -gp::DZ())}, 3, false, s).ok);
        QVERIFY(near(volumeOf(s), kPi * (400 - 289) * 50, 1e-5));
    }

    void shellWithBoss() {
        // Plaque 100 x 60 x 10 avec bossage 20 x 20 x 8 dessus : coque ouverte par-dessous (boîtier retourné).
        std::vector<Feature> h{box(100, 60, 10)};
        Frame3 top = frameOf(SketchPlane::XY);
        top.oz = 10;
        h.push_back(makeExtrude(rectangleSketch(60, 30, 20, 20), top, "face du dessus", FeatureOp::Add, 8, false, false));
        h.back().name = "Extrusion 1";
        ensureFeatureIds(h);
        TopoDS_Shape s;
        QVERIFY(rebuildPart(h, s).ok);
        TopoDS_Shape out;
        QVERIFY(shellSolid(s, {faceWithNormal(s, -gp::DZ())}, 2, false, out).ok);
        // Plaque : 60000 - 96 x 56 x 8 ; bossage creux : 3200 - 16 x 16 x 8 (relié à la cavité).
        QVERIFY(near(volumeOf(out), (60000 - 96 * 56 * 8) + (3200 - 16 * 16 * 8), 1e-5));
        // Creux fermé (OpenCASCADE rend ici une coque à transformer en solide) : intérieur 96 x 56 x 6 + 16 x 16 x 8.
        QVERIFY(shellSolid(s, {}, 2, false, out).ok);
        QVERIFY(near(volumeOf(out), 63200 - (96 * 56 * 6 + 16 * 16 * 8), 1e-5));
        QCOMPARE(solidCount(out), 1);
        // Ouverture du dessus autour du bossage : limite d'OpenCASCADE, refus avec un conseil clair.
        TopoDS_Face upper;
        for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) {
            const FaceRef r = faceRef(TopoDS::Face(ex.Current()));
            if (r.type == 1 && r.dir.Z() > 0.99 && std::abs(r.center.Z() - 10) < 1e-6) upper = TopoDS::Face(ex.Current());
        }
        const IoResult r = shellSolid(s, {upper}, 2, false, out);
        if (!r.ok) QVERIFY(QString::fromStdString(r.message).contains(QStringLiteral("avant")));
    }

    void shellOutwardAndClosed() {
        TopoDS_Shape b;
        QVERIFY(rebuildPart({box(50, 30, 20)}, b).ok);
        TopoDS_Shape s;
        QVERIFY(shellSolid(b, {faceWithNormal(b, gp::DZ())}, 2, true, s).ok);
        QVERIFY(near(volumeOf(s), 54 * 34 * 22 - 50 * 30 * 20, 1e-5));   // cotes intérieures conservées
        QVERIFY(shellSolid(b, {}, 2, false, s).ok);                      // creux fermé
        QVERIFY(near(volumeOf(s), 50 * 30 * 20 - 46 * 26 * 16, 1e-5));
        QCOMPARE(solidCount(s), 1);
        QVERIFY(!shellSolid(b, {faceWithNormal(b, gp::DZ())}, 20, false, s).ok);   // paroi plus épaisse que la pièce
        QVERIFY(!shellSolid(b, {}, 0, false, s).ok);
    }

    void linearPatternOfHole() {
        std::vector<Feature> h = plateWithHole();
        Feature p;
        p.kind = FeatureKind::LinearPattern;
        p.name = "Répétition linéaire 1";
        p.sources = {h[1].id};
        p.dir1x = 1; p.dir1y = 0; p.dir1z = 0;
        p.distance = 20;
        p.count1 = 4;
        h.push_back(p);
        ensureFeatureIds(h);
        TopoDS_Shape s;
        QVERIFY(rebuildPart(h, s).ok);
        QVERIFY(near(volumeOf(s), kPlate - 4 * kHole, 1e-5));

        // 2e direction (Y, pas 15, 2 rangées) : 4 x 2 trous.
        h[2].twoSided = true;
        h[2].dir2x = 0; h[2].dir2y = 1; h[2].dir2z = 0;
        h[2].side2.distance = 15;
        h[2].count2 = 2;
        h[1].sketch = circleSketch(10, 12, 3);
        QVERIFY(rebuildPart(h, s).ok);
        QVERIFY(near(volumeOf(s), kPlate - 8 * kHole, 1e-5));

        // Direction inversée : les copies sortent de la plaque (-X), recalcul valable mais averti.
        {
            std::vector<Feature> g = h;
            g[2].dir1x = -1;
            std::string warning;
            QVERIFY(rebuildPart(g, s, nullptr, &warning).ok);
            QVERIFY(QString::fromStdString(warning).contains(QStringLiteral("6 copie(s)")));
            QVERIFY(near(volumeOf(s), kPlate - 2 * kHole, 1e-5));
            QVERIFY(rebuildPart(h, s, nullptr, &warning).ok);
            QVERIFY(warning.empty());
        }
        // Modifier l'original met les copies à jour (Ø 6 -> Ø 4).
        h[1].sketch = circleSketch(10, 12, 2);
        QVERIFY(rebuildPart(h, s).ok);
        QVERIFY(near(volumeOf(s), kPlate - 8 * kPi * 4 * 5, 1e-5));
    }

    void circularPatternOfHole() {
        std::vector<Feature> h;
        Feature disc;
        disc.kind = FeatureKind::Cylinder;
        disc.op = FeatureOp::NewBody;
        disc.radius = 40;
        disc.height = 5;
        disc.name = "Cylindre 1";
        h.push_back(disc);
        Frame3 top = frameOf(SketchPlane::XY);
        top.oz = 5;
        h.push_back(makeExtrude(circleSketch(30, 0, 3), top, "face du dessus", FeatureOp::Cut, 1, false, true));
        h.back().name = "Enlèvement 1";
        ensureFeatureIds(h);
        Feature p;
        p.kind = FeatureKind::CircularPattern;
        p.name = "Répétition circulaire 1";
        p.sources = {h[1].id};
        p.dir1x = 0; p.dir1y = 0; p.dir1z = 1;
        p.count1 = 6;
        p.angle = 360;
        p.equalSpacing = true;
        h.push_back(p);
        ensureFeatureIds(h);
        TopoDS_Shape s;
        QVERIFY(rebuildPart(h, s).ok);
        const double discV = kPi * 1600 * 5;
        QVERIFY(near(volumeOf(s), discV - 6 * kHole, 1e-5));
        // 3 positions réparties sur 90° (0°, 45°, 90°) : le trou à 90° est en (0, 30).
        h[2].count1 = 3;
        h[2].angle = 90;
        QVERIFY(rebuildPart(h, s).ok);
        QVERIFY(near(volumeOf(s), discV - 3 * kHole, 1e-5));
        // Angle entre copies (non réparti) : 4 positions à 100° les unes des autres.
        h[2].count1 = 4;
        h[2].angle = 100;
        h[2].equalSpacing = false;
        QVERIFY(rebuildPart(h, s).ok);
        QVERIFY(near(volumeOf(s), discV - 4 * kHole, 1e-5));
        const std::vector<gp_Trsf> ts = circularPatternTransforms(gp_Pnt(0, 0, 0), gp::DZ(), 3, 90, true);
        QCOMPARE(int(ts.size()), 2);
        const gp_Pnt p90 = gp_Pnt(30, 0, 0).Transformed(ts[1]);
        QVERIFY(std::abs(p90.X()) < 1e-9 && std::abs(p90.Y() - 30) < 1e-9);
    }

    void mirrorFeaturesAndBody() {
        // Trou en x = 10 symétrisé par rapport au plan x = 50 : trou en x = 90.
        std::vector<Feature> h = plateWithHole();
        Feature m;
        m.kind = FeatureKind::Mirror;
        m.name = "Symétrie 1";
        m.sources = {h[1].id};
        m.frame = frameOf(SketchPlane::YZ);
        m.frame.ox = 50;
        m.sketchLabel = "Plan 1";
        h.push_back(m);
        ensureFeatureIds(h);
        TopoDS_Shape s;
        QVERIFY(rebuildPart(h, s).ok);
        QVERIFY(near(volumeOf(s), kPlate - 2 * kHole, 1e-5));
        // Répéter la symétrie : la symétrie elle-même est une source valable (copie du trou en x = 90).
        Feature p;
        p.kind = FeatureKind::LinearPattern;
        p.name = "Répétition linéaire 1";
        p.sources = {h[2].id};
        p.dir1x = -1; p.dir1y = 0; p.dir1z = 0;
        p.distance = 20;
        p.count1 = 2;
        h.push_back(p);
        ensureFeatureIds(h);
        QVERIFY(rebuildPart(h, s).ok);
        QVERIFY(near(volumeOf(s), kPlate - 3 * kHole, 1e-5));

        // Toute la pièce : boîte 0..50 symétrisée par rapport au plan x = 0 -> une pièce de -50 à 50.
        std::vector<Feature> b{box(50, 30, 20)};
        Feature mb;
        mb.kind = FeatureKind::Mirror;
        mb.name = "Symétrie 1";
        mb.wholeBody = true;
        mb.frame = frameOf(SketchPlane::YZ);
        b.push_back(mb);
        ensureFeatureIds(b);
        QVERIFY(rebuildPart(b, s).ok);
        QVERIFY(near(volumeOf(s), 2 * 50 * 30 * 20, 1e-6));
        QCOMPARE(solidCount(s), 1);
        double x0, y0, z0, x1, y1, z1;
        bounds(s, x0, y0, z0, x1, y1, z1);
        QVERIFY(near(x0, -50, 1e-4) && near(x1, 50, 1e-4));
        // Plan éloigné : deux corps séparés, volume doublé.
        b[1].frame.ox = 60;
        QVERIFY(rebuildPart(b, s).ok);
        QVERIFY(near(volumeOf(s), 2 * 50 * 30 * 20, 1e-6));
        QCOMPARE(solidCount(s), 2);
    }

    void movedToolsAndAddedMatter() {
        // Bossage ajouté (10 x 10 x 5 sur le dessus), pièce déplacée de +100 en X, puis répétition : les copies
        // suivent la pièce déplacée (toutes posées sur la plaque).
        std::vector<Feature> h{box(100, 40, 5)};
        Frame3 top = frameOf(SketchPlane::XY);
        top.oz = 5;
        h.push_back(makeExtrude(rectangleSketch(5, 15, 10, 10), top, "face du dessus", FeatureOp::Add, 5, false, false));
        h.back().name = "Extrusion 1";
        Feature mv;
        mv.kind = FeatureKind::Move;
        mv.name = "Déplacement 1";
        mv.mx = 100;
        h.push_back(mv);
        ensureFeatureIds(h);
        Feature p;
        p.kind = FeatureKind::LinearPattern;
        p.name = "Répétition linéaire 1";
        p.sources = {h[1].id};
        p.distance = 30;
        p.count1 = 3;
        h.push_back(p);
        ensureFeatureIds(h);
        TopoDS_Shape s;
        QVERIFY(rebuildPart(h, s).ok);
        QVERIFY(near(volumeOf(s), 100 * 40 * 5 + 3 * 500, 1e-6));
        QCOMPARE(solidCount(s), 1);   // aucune copie flottante hors de la plaque
        double x0, y0, z0, x1, y1, z1;
        bounds(s, x0, y0, z0, x1, y1, z1);
        QVERIFY(near(x0, 100, 1e-4) && near(x1, 200, 1e-4));
    }

    void idsAndFailures() {
        std::vector<Feature> h = plateWithHole();
        QVERIFY(h[0].id != 0 && h[1].id != 0 && h[0].id != h[1].id);
        h[1].id = h[0].id;   // doublon (projet abîmé) : corrigé
        ensureFeatureIds(h);
        QVERIFY(h[0].id != h[1].id);
        Feature p;
        p.kind = FeatureKind::LinearPattern;
        p.name = "Répétition linéaire 1";
        p.sources = {h[1].id};
        p.distance = 20;
        p.count1 = 3;
        h.push_back(p);
        ensureFeatureIds(h);
        QCOMPARE(featureIndexById(h, h[2].id), 2);
        QCOMPARE(featureIndexById(h, 999), -1);

        // Source supprimée : la répétition devenue vide est signalée.
        std::vector<Feature> g = h;
        const unsigned holeId = g[1].id;
        g.erase(g.begin() + 1);
        const std::vector<size_t> empty = dropSourceId(g, holeId);
        QCOMPARE(int(empty.size()), 1);
        QCOMPARE(int(empty[0]), 1);

        // Source introuvable ou non reproductible : message clair, recalcul arrêté sur la répétition.
        TopoDS_Shape s;
        size_t failed = 0;
        h[2].sources = {h[0].id};   // la boîte de départ : reproductible (union) -> valable
        QVERIFY(rebuildPart(h, s).ok);
        Feature mv;   // un déplacement n'apporte pas de matière : non reproductible
        mv.kind = FeatureKind::Move;
        mv.name = "Déplacement 1";
        mv.mx = 1;
        h.insert(h.begin() + 2, mv);
        ensureFeatureIds(h);
        h[3].sources = {h[2].id};
        const IoResult r = rebuildPart(h, s, &failed);
        QVERIFY(!r.ok);
        QCOMPARE(int(failed), 3);
        QVERIFY(QString::fromStdString(r.message).contains(QStringLiteral("Déplacement 1")));
        h[3].sources = {12345};
        h.erase(h.begin() + 2);
        const IoResult r2 = rebuildPart(h, s, &failed);
        QVERIFY(!r2.ok);
        QCOMPARE(int(failed), 2);
        QVERIFY(QString::fromStdString(r2.message).contains(QStringLiteral("supprimée")));
        // Moins de 2 positions : refusé.
        h[2].sources = {h[1].id};
        h[2].count1 = 1;
        QVERIFY(!rebuildPart(h, s).ok);
    }
};

QTEST_GUILESS_MAIN(TestPattern)
#include "test_pattern.moc"
