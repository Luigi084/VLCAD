// Tôlerie (bêta 0.12) : plaque et rabats pliés, facteur K (DIN 6935), développé.
#include <QtTest>
#include <cmath>
#include <Bnd_Box.hxx>
#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>
#include "geom/Feature.h"
#include "geom/SheetMetal.h"

using namespace cao::geom;

namespace {
constexpr double kPi = 3.14159265358979323846;

Entity2D line(double ax, double ay, double bx, double by, unsigned id) {
    Entity2D e;
    e.kind = EntityKind::Line;
    e.a = {ax, ay};
    e.b = {bx, by};
    e.id = id;
    return e;
}

// Rectangle 100 × 60 : côtés 1 (bas), 2 (droite), 3 (haut), 4 (gauche).
Drawing rect() {
    Drawing d;
    d.entities = {line(0, 0, 100, 0, 1), line(100, 0, 100, 60, 2), line(100, 60, 0, 60, 3), line(0, 60, 0, 0, 4)};
    return d;
}

double volume(const TopoDS_Shape& s) {
    GProp_GProps g;
    BRepGProp::VolumeProperties(s, g);
    return g.Mass();
}

Bnd_Box box(const TopoDS_Shape& s) {
    Bnd_Box b;
    BRepBndLib::AddOptimal(s, b, false, false);
    return b;
}

SheetFlange flange(unsigned id, double angle, double length, bool down = false) {
    SheetFlange f;
    f.edgeId = id;
    f.angle = angle;
    f.length = length;
    f.down = down;
    return f;
}

int solids(const TopoDS_Shape& s) {
    int n = 0;
    for (TopExp_Explorer ex(s, TopAbs_SOLID); ex.More(); ex.Next()) ++n;
    return n;
}
}

class TestSheetMetal : public QObject {
    Q_OBJECT
private slots:
    void kFactor() {
        QVERIFY(std::abs(dinKFactor(2, 2) - 0.325) < 1e-12);          // R / t = 1 : k = 0,65
        QVERIFY(std::abs(dinKFactor(0.5, 2) - 0.325) < 1e-12);        // en dessous : 0,65 aussi
        QVERIFY(std::abs(dinKFactor(4, 2) - (0.65 + 0.5 * std::log10(2.0)) / 2) < 1e-12);
        QVERIFY(std::abs(dinKFactor(20, 2) - 0.5) < 1e-12);           // R / t ≥ 5 : K = 0,5
        SheetMetalSpec s;
        s.kFactor = 0.42;
        QVERIFY(std::abs(sheetK(s) - 0.42) < 1e-12);
        QVERIFY(std::abs(bendAllowance(90, 2, 2, 0.325) - kPi / 2 * 2.65) < 1e-12);
    }

    void edges() {
        std::vector<SheetEdge> e;
        QVERIFY(sheetEdges(rect(), e).ok);
        QCOMPARE(int(e.size()), 4);
        QVERIFY(std::abs(e[0].out.y + 1) < 1e-9);   // bas : vers -Y
        QVERIFY(std::abs(e[1].out.x - 1) < 1e-9);   // droite : vers +X
        QVERIFY(std::abs(e[2].out.y - 1) < 1e-9);
        QVERIFY(std::abs(e[3].out.x + 1) < 1e-9);
        // Contour dans l'autre sens, et un trou : ses côtés ne sont pas proposés.
        Drawing d;
        d.entities = {line(0, 0, 0, 60, 4), line(0, 60, 100, 60, 3), line(100, 60, 100, 0, 2), line(100, 0, 0, 0, 1),
                      line(40, 20, 60, 20, 5), line(60, 20, 60, 40, 6), line(60, 40, 40, 40, 7), line(40, 40, 40, 20, 8)};
        QVERIFY(sheetEdges(d, e).ok);
        QCOMPARE(int(e.size()), 4);
        QVERIFY(std::abs(e[0].out.x + 1) < 1e-9);
        // Deux contours séparés : refusé.
        Drawing two = rect();
        for (Entity2D x : rect().entities) {
            x.a.x += 200;
            x.b.x += 200;
            x.id += 10;
            two.entities.push_back(x);
        }
        QVERIFY(!sheetEdges(two, e).ok);
    }

    void plateAndFlanges() {
        SheetMetalSpec s;   // t = 2, R = 2, K auto
        TopoDS_Shape out;
        QVERIFY(sheetMetalSolid(rect(), s, out).ok);
        QVERIFY(std::abs(volume(out) - 12000) < 1e-6);
        // Rabat d'équerre vers le haut sur le côté bas : pli (quart de couronne R2 / R4) et paroi de 20.
        s.flanges = {flange(1, 90, 20)};
        QVERIFY(sheetMetalSolid(rect(), s, out).ok);
        QVERIFY(BRepCheck_Analyzer(out).IsValid());
        QCOMPARE(solids(out), 1);
        const double bend = kPi / 4 * (16 - 4) * 100;
        QVERIFY(std::abs(volume(out) - (12000 + bend + 20 * 2 * 100)) < 1e-3);
        Bnd_Box b = box(out);
        double x0, y0, z0, x1, y1, z1;
        b.Get(x0, y0, z0, x1, y1, z1);
        QVERIFY(std::abs(y0 + 4) < 1e-6);    // R + t devant le bord
        QVERIFY(std::abs(z1 - 24) < 1e-6);   // t + R + 20
        QVERIFY(std::abs(z0) < 1e-6);
        // Vers le bas.
        s.flanges = {flange(1, 90, 20, true)};
        QVERIFY(sheetMetalSolid(rect(), s, out).ok);
        box(out).Get(x0, y0, z0, x1, y1, z1);
        QVERIFY(std::abs(z0 + 22) < 1e-6);
        QVERIFY(std::abs(z1 - 2) < 1e-6);
        QVERIFY(std::abs(y0 + 4) < 1e-6);
        // Épaisseur inversée : la plaque est sous le plan d'esquisse, le pli vers le haut part de z = 0.
        s.reverse = true;
        s.flanges = {flange(1, 90, 20)};
        QVERIFY(sheetMetalSolid(rect(), s, out).ok);
        box(out).Get(x0, y0, z0, x1, y1, z1);
        QVERIFY(std::abs(z0 + 2) < 1e-6);
        QVERIFY(std::abs(z1 - 22) < 1e-6);
        s.reverse = false;
        // Bac : quatre rabats d'équerre, un seul solide valide.
        s.flanges = {flange(1, 90, 20), flange(2, 90, 20), flange(3, 90, 20), flange(4, 90, 20)};
        QVERIFY(sheetMetalSolid(rect(), s, out).ok);
        QCOMPARE(solids(out), 1);
        QVERIFY(std::abs(volume(out) - (12000 + 2 * (bend + 4000) + 2 * (kPi / 4 * 12 * 60 + 20 * 2 * 60))) < 1e-2);
        // Ourlet (180°) : la paroi revient au-dessus de la plaque, entre z = t + 2R et t + 2R + t.
        s.flanges = {flange(1, 180, 10)};
        QVERIFY(sheetMetalSolid(rect(), s, out).ok);
        QCOMPARE(solids(out), 1);
        box(out).Get(x0, y0, z0, x1, y1, z1);
        QVERIFY(std::abs(z1 - 8) < 1e-6);
        QVERIFY(std::abs(y0 + 4) < 1e-6);
        QVERIFY(std::abs(volume(out) - (12000 + kPi / 2 * 12 * 100 + 10 * 2 * 100)) < 1e-3);
        // Pli à 45° : la paroi monte à 45°, son extrémité haute à z = t + R + (R + t + L) sin 45°… moins le
        // retrait de l'angle intérieur ; on vérifie la hauteur atteinte par l'arête extérieure.
        s.flanges = {flange(3, 45, 15)};
        QVERIFY(sheetMetalSolid(rect(), s, out).ok);
        box(out).Get(x0, y0, z0, x1, y1, z1);
        const double c = std::sqrt(0.5);
        // Arête haute de l'extrémité : point de la face intérieure (rayon R) tourné de 45°, puis + L le long de la paroi.
        QVERIFY(std::abs(z1 - (4 - 2 * c + 15 * c)) < 1e-6);
        QVERIFY(std::abs(y1 - (60 + 4 * c + 15 * c)) < 1e-6);
    }

    void validation() {
        SheetMetalSpec s;
        s.flanges = {flange(9, 90, 20)};
        QVERIFY(!validateSheet(rect(), s).ok);   // côté inexistant
        s.flanges = {flange(1, 90, 20), flange(1, 45, 10)};
        QVERIFY(!validateSheet(rect(), s).ok);   // deux fois le même côté
        s.flanges = {flange(1, 200, 20)};
        QVERIFY(!validateSheet(rect(), s).ok);
        s.flanges = {flange(1, 90, -1)};
        QVERIFY(!validateSheet(rect(), s).ok);
        s.flanges.clear();
        s.thickness = 0;
        QVERIFY(!validateSheet(rect(), s).ok);
        // Esquisse sans identifiants : désignation par le rang.
        Drawing d = rect();
        for (Entity2D& e : d.entities) e.id = 0;
        SheetMetalSpec t;
        SheetFlange f;
        f.edgeIndex = 2;
        t.flanges = {f};
        TopoDS_Shape out;
        QVERIFY(sheetMetalSolid(d, t, out).ok);
    }

    void flat() {
        SheetMetalSpec s;
        s.flanges = {flange(1, 90, 20), flange(2, 90, 15, true)};
        FlatPattern fp;
        QVERIFY(flatPattern(rect(), s, fp, true).ok);
        const double ba = kPi / 2 * (2 + 0.325 * 2);
        QCOMPARE(fp.bends, 2);
        QVERIFY(!fp.overlap);
        QVERIFY(std::abs(fp.bounds.ymin + (ba + 20)) < 1e-9);
        QVERIFY(std::abs(fp.bounds.xmax - (100 + ba + 15)) < 1e-9);
        QVERIFY(std::abs(fp.bounds.ymax - 60) < 1e-9);
        int bendLines = 0, outline = 0;
        for (const Entity2D& e : fp.drawing.entities) {
            if (e.layer == kBendLayer) {
                ++bendLines;
                QVERIFY(std::abs(e.a.y + ba / 2) < 1e-9 || std::abs(e.a.x - (100 + ba / 2)) < 1e-9);
            } else {
                ++outline;
            }
        }
        QCOMPARE(bendLines, 2);
        QCOMPARE(outline, 2 + 3 * 2);   // côtés 3 et 4 gardés, 3 segments par rabat
        QCOMPARE(int(fp.texts.size()), 2);
        bool up = false, down = false;
        for (const DxfText& t : fp.texts) {
            up = up || t.text == "HAUT 90\xC2\xB0 R2";
            down = down || t.text == "BAS 90\xC2\xB0 R2";
        }
        QVERIFY(up && down);
        // Contour fermé : chaque extrémité de segment du contour est partagée par exactement deux segments.
        std::vector<Vec2> ends;
        for (const Entity2D& e : fp.drawing.entities)
            if (e.layer != kBendLayer) {
                ends.push_back(e.a);
                ends.push_back(e.b);
            }
        for (const Vec2& p : ends) {
            int n = 0;
            for (const Vec2& q : ends) n += std::hypot(p.x - q.x, p.y - q.y) < 1e-9;
            QCOMPARE(n, 2);
        }
        // Coin rentrant (profil en L) : les rabats des deux côtés du coin se chevauchent à plat.
        Drawing l;
        l.entities = {line(0, 0, 100, 0, 1), line(100, 0, 100, 40, 2), line(100, 40, 40, 40, 3), line(40, 40, 40, 100, 4),
                      line(40, 100, 0, 100, 5), line(0, 100, 0, 0, 6)};
        s.flanges = {flange(3, 90, 20), flange(4, 90, 20)};
        QVERIFY(flatPattern(l, s, fp).ok);
        QVERIFY(fp.overlap);
    }

    void feature() {
        // Fonction « Tôle » placée sur un plan vertical (repère : origine (0, 0, 10), normale -Y, X horizontal).
        Feature f;
        f.kind = FeatureKind::SheetMetal;
        f.op = FeatureOp::NewBody;
        f.name = "Tôle 1";
        f.sketch = rect();
        f.frame.oz = 10;
        f.frame.nx = 0; f.frame.ny = -1; f.frame.nz = 0;
        f.sheet.flanges = {flange(1, 90, 20)};
        std::vector<Feature> h{f};
        TopoDS_Shape out;
        QVERIFY(rebuildPart(h, out).ok);
        QVERIFY(std::abs(volume(out) - (12000 + kPi / 4 * 12 * 100 + 4000)) < 1e-3);
        QVERIFY(featureSummary(f).find("2 mm") != std::string::npos);
        QCOMPARE(int(featureParams(f).size()), 2);
    }
};

QTEST_GUILESS_MAIN(TestSheetMetal)
#include "test_sheetmetal.moc"
