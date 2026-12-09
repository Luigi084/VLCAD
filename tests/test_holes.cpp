// Assistant de perçage : dimensions normalisées, volumes exacts, projet (bêta 0.2).
#include <QtTest>
#include <cmath>

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>

#include "geom/Feature.h"
#include "geom/HoleWizard.h"
#include "project/Project.h"

using namespace cao::geom;

namespace {
const double kPi = 3.14159265358979323846;

double volume(const TopoDS_Shape& s) {
    GProp_GProps p;
    BRepGProp::VolumeProperties(s, p);
    return p.Mass();
}
bool near(double a, double b, double rel = 1e-6) { return std::abs(a - b) <= rel * std::max(1.0, std::abs(b)); }

Entity2D circle(double x, double y, double r = 3) {
    Entity2D e;
    e.kind = EntityKind::Circle;
    e.center = {x, y};
    e.radius = r;
    return e;
}

// Boîte 40 x 40 x 20 ; perçage sur la face du dessus (z = 20) aux points donnés.
std::vector<Feature> boxWithHole(const HoleSpec& spec, std::vector<Vec2> pts, unsigned holeId = 2) {
    Feature box;
    box.kind = FeatureKind::Box;
    box.sx = 40; box.sy = 40; box.sz = 20;
    box.name = "Boîte";
    box.id = 1;
    Feature h;
    h.kind = FeatureKind::Hole;
    h.op = FeatureOp::Cut;
    h.name = "Perçage 1";
    h.id = holeId;
    h.frame = Frame3{0, 0, 20, 0, 0, 1, 1, 0, 0};
    for (const Vec2& p : pts) h.sketch.entities.push_back(circle(p.x, p.y));
    h.hole = spec;
    return {box, h};
}

double cut(const std::vector<Feature>& hist) {
    TopoDS_Shape out;
    const IoResult r = rebuildPart(hist, out);
    if (!r.ok) qWarning("%s", r.message.c_str());
    if (!r.ok || !BRepCheck_Analyzer(out).IsValid()) return -1;
    return 32000.0 - volume(out);
}
} // namespace

class TestHoles : public QObject {
    Q_OBJECT
private slots:
    void standardTable() {
        // Têtes ISO 4762 (dk max) et vis ISO 10642 : le lamage et la fraisure doivent les loger.
        const double dk4762[] = {5.5, 7, 8.5, 10, 13, 16, 18, 21, 24, 30};
        const auto& sizes = metricSizes();
        QCOMPARE(int(sizes.size()), 10);
        for (size_t i = 0; i < sizes.size(); ++i) {
            const MetricSize& m = sizes[i];
            QVERIFY2(m.cboreDiameter > dk4762[i], m.name);
            QVERIFY2(m.clearFine < m.clearMedium && m.clearFine > m.d, m.name);
            QVERIFY2(m.cskDiameter > m.clearMedium, m.name);
            QVERIFY2(std::abs(m.tapDrill - (m.d - m.pitch)) <= 0.05 + 1e-9, m.name);   // ISO 2306 ≈ d − P
            QCOMPARE(m.cboreDepth, m.d);
        }
        const HoleSpec m6 = standardHole(HoleType::Counterbore, "M6");
        QCOMPARE(m6.diameter, 6.6);
        QCOMPARE(m6.cboreDiameter, 11.0);
        QCOMPARE(m6.cboreDepth, 6.0);
        QVERIFY(m6.through);
        QCOMPARE(standardHole(HoleType::Counterbore, "M6", HoleFit::Fine).diameter, 6.4);
        const HoleSpec t8 = standardHole(HoleType::Tapped, "M8");
        QCOMPARE(t8.diameter, 6.8);
        QCOMPARE(t8.threadPitch, 1.25);
        QVERIFY(!t8.through);
        QCOMPARE(t8.depth, 16.0);
        QCOMPARE(t8.threadDepth, 12.0);
        QCOMPARE(standardHole(HoleType::Countersink, "M10").cskDiameter, 22.4);
        QVERIFY(metricSize("M7") == nullptr);
    }

    void simpleThroughAndBlind() {
        HoleSpec s;
        s.type = HoleType::Simple;
        s.diameter = 10;
        s.through = true;
        double v = cut(boxWithHole(s, {{20, 20}}));
        QVERIFY(near(v, kPi * 25 * 20, 1e-5));
        QVERIFY(near(v, holeVolume(s, 20), 1e-5));
        // Borgne 8 mm, pointe 118° : cylindre + cône de hauteur 5 / tan 59°.
        s.through = false;
        s.depth = 8;
        v = cut(boxWithHole(s, {{20, 20}}));
        const double expect = kPi * 25 * 8 + kPi * 25 * (5 / std::tan(59 * kPi / 180)) / 3;
        QVERIFY(near(v, expect, 1e-5));
        QVERIFY(near(holeVolume(s, 20), expect, 1e-9));
        // Fond plat.
        s.tipAngle = 0;
        QVERIFY(near(cut(boxWithHole(s, {{20, 20}})), kPi * 25 * 8, 1e-5));
    }

    void counterboreCountersinkTapped() {
        const HoleSpec cb = standardHole(HoleType::Counterbore, "M6");
        QVERIFY(near(cut(boxWithHole(cb, {{20, 20}})), kPi * 3.3 * 3.3 * 14 + kPi * 5.5 * 5.5 * 6, 1e-5));
        const HoleSpec ck = standardHole(HoleType::Countersink, "M6");
        const double h = 6.72 - 3.3;   // 90° : profondeur = différence des rayons
        const double vck = kPi * h / 3 * (6.72 * 6.72 + 6.72 * 3.3 + 3.3 * 3.3) + kPi * 3.3 * 3.3 * (20 - h);
        QVERIFY(near(cut(boxWithHole(ck, {{20, 20}})), vck, 1e-5));
        const HoleSpec tp = standardHole(HoleType::Tapped, "M6");   // Ø 5, profondeur 12, pointe 118°
        const double vtp = kPi * 6.25 * 12 + kPi * 6.25 * (2.5 / std::tan(59 * kPi / 180)) / 3;
        QVERIFY(near(cut(boxWithHole(tp, {{20, 20}})), vtp, 1e-5));
        // Borgne lamé : lamage + perçage jusqu'à 15 mm.
        HoleSpec cbb = cb;
        cbb.through = false;
        cbb.depth = 15;
        cbb.tipAngle = 0;
        QVERIFY(near(cut(boxWithHole(cbb, {{20, 20}})), kPi * 3.3 * 3.3 * 9 + kPi * 5.5 * 5.5 * 6, 1e-5));
    }

    void severalCentersAndReverse() {
        HoleSpec s;
        s.diameter = 6;
        // Trois cercles dont deux au même centre (concentriques) : deux trous.
        std::vector<Feature> h = boxWithHole(s, {{10, 10}, {30, 30}});
        h[1].sketch.entities.push_back(circle(10, 10, 5));
        QCOMPARE(int(holeCenters(h[1].sketch).size()), 2);
        QVERIFY(near(cut(h), 2 * kPi * 9 * 20, 1e-5));
        // Esquisse sur la face du dessous, normale +Z (vers la matière) : « inverser » perce vers le haut.
        std::vector<Feature> r = boxWithHole(s, {{20, 20}});
        r[1].frame = Frame3{0, 0, 0, 0, 0, 1, 1, 0, 0};
        r[1].hole.through = false;
        r[1].hole.depth = 5;
        r[1].hole.tipAngle = 0;
        TopoDS_Shape out;
        QVERIFY(rebuildPart(r, out).ok);
        QVERIFY(near(32000 - volume(out), 0, 1e-9));   // vers -Z : hors de la matière
        r[1].reverse = true;
        QVERIFY(near(cut(r), kPi * 9 * 5, 1e-5));
        QVERIFY(featureSummary(r[1]).find("profondeur 5") != std::string::npos);
        // Plan d'esquisse à mi-épaisseur (matière des deux côtés) : rien n'est enlevé au-dessus du plan.
        r[1].frame = Frame3{0, 0, 10, 0, 0, 1, 1, 0, 0};
        r[1].reverse = false;
        QVERIFY(near(cut(r), kPi * 9 * 5, 1e-5));
    }

    void patternedHole() {
        HoleSpec s;
        s.diameter = 4;
        std::vector<Feature> h = boxWithHole(s, {{5, 20}});
        Feature lp;
        lp.kind = FeatureKind::LinearPattern;
        lp.name = "Répétition";
        lp.id = 3;
        lp.sources = {2};
        lp.dir1x = 1; lp.dir1y = 0; lp.dir1z = 0;
        lp.distance = 10;
        lp.count1 = 4;
        h.push_back(lp);
        QVERIFY(near(cut(h), 4 * kPi * 4 * 20, 1e-5));
    }

    void errors() {
        HoleSpec s;
        s.diameter = 6;
        std::vector<Feature> h = boxWithHole(s, {});
        TopoDS_Shape out;
        size_t at = 99;
        IoResult r = rebuildPart(h, out, &at);
        QVERIFY(!r.ok);
        QCOMPARE(int(at), 1);
        QVERIFY(r.message.find("aucun cercle") != std::string::npos);
        HoleSpec bad = standardHole(HoleType::Counterbore, "M8");
        bad.cboreDiameter = 8;
        QVERIFY(!validateHole(bad).ok);
        bad = standardHole(HoleType::Tapped, "M8");
        bad.threadDepth = 30;
        QVERIFY(!validateHole(bad).ok);
        bad = standardHole(HoleType::Countersink, "M8");
        bad.cskAngle = 200;
        QVERIFY(!validateHole(bad).ok);
        // Lamage plus profond que la pièce débouchante.
        HoleSpec deep = standardHole(HoleType::Counterbore, "M20");
        deep.cboreDepth = 25;
        QVERIFY(!rebuildPart(boxWithHole(deep, {{20, 20}}), out).ok);
    }

    void projectRoundTrip() {
        cao::project::ProjectData d;
        Part p;
        p.name = "Plaque";
        HoleSpec ck = standardHole(HoleType::Countersink, "M5", HoleFit::Fine);
        p.history = boxWithHole(ck, {{12, 12}, {28, 12}});
        p.history[1].reverse = false;
        QVERIFY(rebuildPart(p.history, p.shape).ok);
        d.parts.push_back(p);
        const QByteArray json = cao::project::projectToJson(d);
        QVERIFY(json.contains("\"formatVersion\": 6"));
        cao::project::ProjectData back;
        const auto res = cao::project::projectFromJson(json, back);
        QVERIFY2(res.ok, qPrintable(res.message));
        QCOMPARE(int(back.parts.size()), 1);
        const Feature& f = back.parts[0].history.at(1);
        QCOMPARE(int(f.kind), int(FeatureKind::Hole));
        QCOMPARE(int(f.hole.type), int(HoleType::Countersink));
        QCOMPARE(QString::fromStdString(f.hole.size), QStringLiteral("M5"));
        QCOMPARE(int(f.hole.fit), int(HoleFit::Fine));
        QCOMPARE(f.hole.diameter, 5.3);
        QCOMPARE(f.hole.cskDiameter, 11.2);
        QCOMPARE(int(holeCenters(f.sketch).size()), 2);
        TopoDS_Shape again;
        QVERIFY(rebuildPart(back.parts[0].history, again).ok);
        QVERIFY(near(volume(again), volume(p.shape), 1e-9));
    }
};

QTEST_GUILESS_MAIN(TestHoles)
#include "test_holes.moc"
