// Cotes nommées (alpha 0.35) : calcul, liens des paramètres et des cotes d'esquisse, recalcul, projet.
#include <QtTest>
#include <cmath>

#include "geom/Feature.h"
#include "geom/ShapeProps.h"
#include "geom/SketchModel.h"
#include "geom/SketchSolver.h"
#include "project/Equations.h"
#include "project/Project.h"

using namespace cao;

namespace {
const double kPi = 3.14159265358979323846;
bool near(double a, double b, double rel = 1e-6) { return std::abs(a - b) <= rel * std::max(1.0, std::abs(b)); }
double volumeOf(const TopoDS_Shape& s) { return geom::computeProps(s).volume; }

geom::NamedValue nv(const char* n, const char* e) {
    geom::NamedValue v;
    v.name = n;
    v.expr = e;
    return v;
}

// Plaque esquissée 100 x 40 (largeur liée), extrudée de « épaisseur », trou Ø 6 répété « nb » fois au pas « pas ».
std::vector<geom::Feature> plate() {
    std::vector<geom::Feature> h;
    geom::Drawing r;
    for (const geom::Entity2D& e : geom::rectangleLines({0, 0}, {100, 40})) r.entities.push_back(e);
    geom::ensureIds(r);
    // Bas horizontal, gauche vertical, longueur du bas = « largeur » (liée), hauteur fixée à 40.
    geom::addConstraint(r, geom::ConstraintType::Horizontal, {0}, std::nan(""));
    geom::addConstraint(r, geom::ConstraintType::Horizontal, {2}, std::nan(""));
    geom::addConstraint(r, geom::ConstraintType::Vertical, {1}, std::nan(""));
    geom::addConstraint(r, geom::ConstraintType::Vertical, {3}, std::nan(""));
    geom::addConstraint(r, geom::ConstraintType::Fixed, {3}, std::nan(""));
    geom::addConstraint(r, geom::ConstraintType::Length, {0}, 100);
    r.constraints.back().expr = "largeur";
    geom::addConstraint(r, geom::ConstraintType::Length, {3}, 40);
    h.push_back(geom::makeExtrude(r, geom::frameOf(geom::SketchPlane::XY), "plan Dessus", geom::FeatureOp::NewBody, 10, false, false));
    h.back().name = "Extrusion 1";
    h.back().exprs["distance"] = "épaisseur";
    geom::Drawing c;
    geom::Entity2D ci;
    ci.kind = geom::EntityKind::Circle;
    ci.center = {10, 20};
    ci.radius = 3;
    c.entities.push_back(ci);
    geom::ensureIds(c);
    geom::Frame3 top = geom::frameOf(geom::SketchPlane::XY);
    top.oz = 50;   // au-dessus : à travers tout vers le bas
    h.push_back(geom::makeExtrude(c, top, "plan", geom::FeatureOp::Cut, 1, false, true));
    h.back().name = "Enlèvement 1";
    geom::ensureFeatureIds(h);
    geom::Feature p;
    p.kind = geom::FeatureKind::LinearPattern;
    p.name = "Répétition linéaire 1";
    p.sources = {h[1].id};
    p.distance = 20;
    p.count1 = 2;
    p.exprs["spacing"] = "pas";
    p.exprs["count"] = "nb";
    h.push_back(p);
    geom::ensureFeatureIds(h);
    return h;
}
} // namespace

class TestEquations : public QObject {
    Q_OBJECT
private slots:
    void applyAndRebuild() {
        std::vector<geom::NamedValue> vars{nv("largeur", "pas * (nb + 1)"), nv("épaisseur", "8"), nv("pas", "25"), nv("nb", "3")};
        core::Variables table;
        QString err;
        QVERIFY2(project::recomputeVariables(vars, table, &err), qPrintable(err));
        QCOMPARE(vars[0].value, 100.0);
        std::vector<geom::Feature> h = plate();
        bool changed = false;
        QVERIFY2(project::applyExpressions(h, table, &changed, &err), qPrintable(err));
        QVERIFY(changed);
        QCOMPARE(h[0].distance, 8.0);
        QCOMPARE(h[2].count1, 3);
        QCOMPARE(h[2].distance, 25.0);
        TopoDS_Shape s;
        QVERIFY(geom::rebuildPart(h, s).ok);
        QVERIFY(near(volumeOf(s), 100 * 40 * 8 - 3 * kPi * 9 * 8, 1e-6));
        // Rien à changer la deuxième fois.
        QVERIFY(project::applyExpressions(h, table, &changed, &err));
        QVERIFY(!changed);

        // Une seule cote change : plaque, trous et pas suivent (largeur = 30 x 5 = 150, 4 trous).
        vars[2].expr = "30";
        vars[3].expr = "4";
        QVERIFY(project::recomputeVariables(vars, table, &err));
        QVERIFY(project::applyExpressions(h, table, &changed, &err));
        QVERIFY(geom::rebuildPart(h, s).ok);
        const geom::ShapeProps pr = geom::computeProps(s);
        QVERIFY(near(pr.xmax - pr.xmin, 150, 1e-6));   // cote d'esquisse liée, esquisse résolue
        QVERIFY(near(pr.volume, 150 * 40 * 8 - 4 * kPi * 9 * 8, 1e-6));

        // Erreurs : cote inconnue, nombre hors limites, cote d'esquisse impossible.
        core::Variables partial = table;
        partial.remove("pas");
        QVERIFY(!project::applyExpressions(h, partial, nullptr, &err));
        QVERIFY(err.contains("Répétition linéaire 1") && err.contains("pas"));
        core::Variables big = table;
        big["nb"] = 5000;
        QVERIFY(!project::applyExpressions(h, big, nullptr, &err));
        core::Variables neg = table;
        neg["largeur"] = -5;
        QVERIFY(!project::applyExpressions(h, neg, nullptr, &err));
        QVERIFY(err.contains("Extrusion 1"));

        // Qui utilise quoi.
        QCOMPARE(project::featuresUsing(h, "Épaisseur"), QStringList{"Extrusion 1"});
        QCOMPARE(project::featuresUsing(h, "largeur"), QStringList{"Extrusion 1"});
        QCOMPARE(project::featuresUsing(h, "nb"), QStringList{"Répétition linéaire 1"});
        QVERIFY(project::featuresUsing(h, "lar").isEmpty());
    }

    void projectRoundTrip() {
        project::ProjectData in;
        in.variables = {nv("épaisseur", "8"), nv("largeur", "épaisseur * 12,5")};
        core::Variables table;
        QVERIFY(project::recomputeVariables(in.variables, table));
        std::vector<geom::Feature> h = plate();
        in.variables.push_back(nv("pas", "25"));
        in.variables.push_back(nv("nb", "3"));
        QVERIFY(project::recomputeVariables(in.variables, table));
        QVERIFY(project::applyExpressions(h, table));
        TopoDS_Shape s;
        QVERIFY(geom::rebuildPart(h, s).ok);
        geom::Part p;
        p.name = "Plaque";
        p.shape = s;
        p.history = h;
        in.parts.push_back(p);
        const QByteArray json = project::projectToJson(in);
        QVERIFY(json.contains("\"formatVersion\": 5"));
        project::ProjectData out;
        QVERIFY(project::projectFromJson(json, out).ok);
        QCOMPARE(out.variables.size(), size_t(4));
        QCOMPARE(QString::fromStdString(out.variables[1].expr), QStringLiteral("épaisseur * 12,5"));
        QCOMPARE(out.variables[1].value, 100.0);
        const auto& g = out.parts[0].history;
        QCOMPARE(QString::fromStdString(g[0].exprs.at("distance")), QStringLiteral("épaisseur"));
        QCOMPARE(QString::fromStdString(g[2].exprs.at("count")), QStringLiteral("nb"));
        bool linked = false;
        for (const geom::SketchConstraint& c : g[0].sketch.constraints) linked = linked || c.expr == "largeur";
        QVERIFY(linked);
    }
};

QTEST_GUILESS_MAIN(TestEquations)
#include "test_equations.moc"
