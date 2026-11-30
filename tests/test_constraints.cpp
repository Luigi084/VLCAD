// Contraintes d'esquisse : pose, résolution, conflits, degrés de liberté.
#include <QtTest>
#include <cmath>
#include <limits>

#include "geom/SketchEdit.h"
#include "geom/SketchModel.h"
#include "geom/SketchSolver.h"

using namespace cao::geom;

namespace {

const double NaN = std::numeric_limits<double>::quiet_NaN();

Entity2D line(double x1, double y1, double x2, double y2) {
    Entity2D e;
    e.kind = EntityKind::Line;
    e.a = {x1, y1};
    e.b = {x2, y2};
    return e;
}
Entity2D circle(double x, double y, double r) {
    Entity2D e;
    e.kind = EntityKind::Circle;
    e.center = {x, y};
    e.radius = r;
    return e;
}
bool near(double a, double b, double tol = 1e-7) { return std::abs(a - b) <= tol; }
bool same(const Vec2& a, const Vec2& b, double tol = 1e-7) { return near(a.x, b.x, tol) && near(a.y, b.y, tol); }

// Quadrilatère presque rectangulaire (fermé : extrémités confondues), lignes 0 bas, 1 droite, 2 haut, 3 gauche.
Drawing roughRectangle() {
    Drawing d;
    const Vec2 p[4] = {{0, 0}, {50.4, 0.7}, {49.6, 30.3}, {0.2, 29.5}};
    for (int i = 0; i < 4; ++i) d.entities.push_back(line(p[i].x, p[i].y, p[(i + 1) % 4].x, p[(i + 1) % 4].y));
    ensureIds(d);
    return d;
}

bool closedLoop(const Drawing& d) {
    for (size_t i = 0; i < 4; ++i)
        if (!same(d.entities[i].b, d.entities[(i + 1) % 4].a)) return false;
    return true;
}

} // namespace

class TestConstraints : public QObject {
    Q_OBJECT
private slots:
    void idsAreUniqueAndStable() {
        Drawing d;
        d.entities = {line(0, 0, 1, 0), line(1, 0, 1, 1), line(1, 1, 0, 0)};
        d.entities[1].id = 7;
        d.entities[2].id = 7;   // doublon (copie d'entité)
        ensureIds(d);
        QCOMPARE(d.entities[1].id, 7u);
        QVERIFY(d.entities[0].id != 0 && d.entities[2].id != 0);
        QVERIFY(d.entities[0].id != 7 && d.entities[2].id != 7 && d.entities[0].id != d.entities[2].id);
        // Contrainte sur une entité supprimée : retirée par le modèle d'esquisse ; les autres suivent leur entité.
        QVERIFY(addConstraint(d, ConstraintType::Horizontal, {0}, NaN).ok);
        QVERIFY(addConstraint(d, ConstraintType::Vertical, {1}, NaN).ok);
        SketchModel m;
        m.setDrawing(d);
        m.removeAt(0);
        QCOMPARE(m.drawing().constraints.size(), size_t(1));
        QCOMPARE(m.drawing().constraints[0].type, ConstraintType::Vertical);
        QCOMPARE(m.drawing().constraints[0].e1, 7u);
        QVERIFY(m.undo());
        QCOMPARE(m.drawing().constraints.size(), size_t(2));   // l'annulation rétablit aussi les contraintes
    }

    void rectangleFromHorizontalVertical() {
        Drawing d = roughRectangle();
        SolveResult r;
        QVERIFY(addConstraint(d, ConstraintType::Horizontal, {0, 2}, NaN, &r).ok);
        QVERIFY(addConstraint(d, ConstraintType::Vertical, {1, 3}, NaN, &r).ok);
        QVERIFY2(r.ok, r.message.c_str());
        for (int i : {0, 2}) QVERIFY(near(d.entities[size_t(i)].a.y, d.entities[size_t(i)].b.y));
        for (int i : {1, 3}) QVERIFY(near(d.entities[size_t(i)].a.x, d.entities[size_t(i)].b.x));
        QVERIFY(closedLoop(d));
        // 16 paramètres - 8 (sommets communs) - 4 (H, V) = 4 : position (2), largeur, hauteur.
        QCOMPARE(r.dof, 4);
        // Peu de mouvement : le rectangle reste proche du dessin d'origine.
        QVERIFY(std::abs(lineLength(d.entities[0]) - 50.0) < 1.0);

        // Cotes + point fixe : entièrement contrainte.
        QVERIFY(addConstraint(d, ConstraintType::Length, {0}, 80.0, &r).ok);
        QVERIFY(addConstraint(d, ConstraintType::Length, {3}, NaN, &r).ok);   // valeur actuelle
        const double height = d.constraints.back().value;
        d.constraints.push_back({ConstraintType::Fixed, d.entities[0].id, 0, 0, -1, 0});
        r = solveSketch(d);
        QVERIFY2(r.ok, r.message.c_str());
        QCOMPARE(r.dof, 0);
        QCOMPARE(r.message, std::string("Esquisse entièrement contrainte."));
        QVERIFY(near(lineLength(d.entities[0]), 80.0));
        QVERIFY(near(lineLength(d.entities[2]), 80.0));
        QVERIFY(near(lineLength(d.entities[1]), height));
        QVERIFY(closedLoop(d));

        // Nouvelle valeur d'une cote existante : remplacée (pas de doublon), géométrie mise à jour.
        const size_t n = d.constraints.size();
        QVERIFY(addConstraint(d, ConstraintType::Length, {0}, 65.5, &r).ok);
        QCOMPARE(d.constraints.size(), n);
        QVERIFY(near(lineLength(d.entities[2]), 65.5));

        // Conflit : longueur du haut différente de celle du bas -> refus, esquisse inchangée.
        const Drawing before = d;
        const IoResult c = addConstraint(d, ConstraintType::Length, {2}, 40.0, &r);
        QVERIFY(!c.ok);
        QVERIFY(c.message.find("Cote de longueur") != std::string::npos);
        QVERIFY(!r.conflicting.empty());
        QCOMPARE(d.constraints.size(), before.constraints.size());
        QVERIFY(near(lineLength(d.entities[2]), 65.5));
        // Contrainte déjà présente.
        QVERIFY(!addConstraint(d, ConstraintType::Horizontal, {0}, NaN).ok);
    }

    void parallelPerpendicularAngle() {
        Drawing d;
        d.entities = {line(0, 0, 10, 1), line(0, 5, 10, 8), line(20, 0, 23, 9)};
        ensureIds(d);
        QVERIFY(addConstraint(d, ConstraintType::Parallel, {0, 1}, NaN).ok);
        const auto dir = [&](size_t i) {
            const Entity2D& e = d.entities[i];
            const double l = lineLength(e);
            return Vec2{(e.b.x - e.a.x) / l, (e.b.y - e.a.y) / l};
        };
        QVERIFY(near(dir(0).x * dir(1).y - dir(0).y * dir(1).x, 0.0, 1e-9));
        QVERIFY(addConstraint(d, ConstraintType::Perpendicular, {0, 2}, NaN).ok);
        QVERIFY(near(dir(0).x * dir(2).x + dir(0).y * dir(2).y, 0.0, 1e-9));
        // Angle de 30° entre deux lignes raccordées (sommet commun conservé).
        Drawing a;
        a.entities = {line(0, 0, 10, 0), line(0, 0, 8, 6)};
        ensureIds(a);
        QVERIFY(addConstraint(a, ConstraintType::Horizontal, {0}, NaN).ok);
        QVERIFY(addConstraint(a, ConstraintType::Angle, {0, 1}, 30.0).ok);
        QVERIFY(near(*angleBetweenLines(a, 0, 1), 30.0, 1e-6));
        QVERIFY(same(a.entities[0].a, a.entities[1].a));
    }

    void circlesTangentConcentricEqual() {
        Drawing d;
        d.entities = {line(-20, 0, 20, 0), circle(0, 3, 2), circle(10, 8, 4), circle(1, 4, 1)};
        ensureIds(d);
        // Ligne horizontale tangente au cercle 1 : distance centre - ligne = rayon, du même côté.
        QVERIFY(addConstraint(d, ConstraintType::Horizontal, {0}, NaN).ok);
        QVERIFY(addConstraint(d, ConstraintType::Tangent, {0, 1}, NaN).ok);
        QVERIFY(near(d.entities[1].center.y - d.entities[0].a.y, d.entities[1].radius));
        // Cercles tangents extérieurement.
        QVERIFY(addConstraint(d, ConstraintType::Tangent, {1, 2}, NaN).ok);
        const auto cd = [&](size_t i, size_t j) {
            return std::hypot(d.entities[i].center.x - d.entities[j].center.x, d.entities[i].center.y - d.entities[j].center.y);
        };
        QVERIFY(near(cd(1, 2), d.entities[1].radius + d.entities[2].radius));
        // Concentrique + Ø imposé + rayons égaux.
        QVERIFY(addConstraint(d, ConstraintType::Concentric, {1, 3}, NaN).ok);
        QVERIFY(same(d.entities[1].center, d.entities[3].center));
        QVERIFY(addConstraint(d, ConstraintType::Diameter, {3}, 1.5).ok);
        QVERIFY(near(d.entities[3].radius, 0.75));
        QVERIFY(addConstraint(d, ConstraintType::Equal, {2, 1}, NaN).ok);
        QVERIFY(near(d.entities[2].radius, d.entities[1].radius));
        // Toutes les contraintes restent satisfaites ensemble.
        QVERIFY(near(d.entities[1].center.y - d.entities[0].a.y, d.entities[1].radius));
        QVERIFY(near(cd(1, 2), d.entities[1].radius + d.entities[2].radius));
        // Ligne + ligne : refusé.
        QVERIFY(!addConstraint(d, ConstraintType::Tangent, {0, 0}, NaN).ok);
    }

    void filletArcFollowsRadius() {
        // Coin arrondi : l'arc reste raccordé aux deux lignes et tangent quand on impose son rayon.
        Drawing d;
        d.entities = {line(0, 0, 40, 0), line(40, 0, 40, 30)};
        int arc = -1;
        QVERIFY(filletLines(d, 0, 1, 5.0, &arc).ok);
        ensureIds(d);
        const size_t ai = size_t(arc);
        QVERIFY(addConstraint(d, ConstraintType::Horizontal, {0}, NaN).ok);
        QVERIFY(addConstraint(d, ConstraintType::Vertical, {1}, NaN).ok);
        QVERIFY(addConstraint(d, ConstraintType::Tangent, {0, ai}, NaN).ok);
        QVERIFY(addConstraint(d, ConstraintType::Tangent, {1, ai}, NaN).ok);
        SolveResult r;
        QVERIFY(addConstraint(d, ConstraintType::Radius, {ai}, 12.0, &r).ok);
        const Entity2D& a = d.entities[ai];
        QVERIFY(near(a.radius, 12.0));
        // Extrémités de l'arc sur les extrémités des lignes (raccord conservé).
        const Vec2 s = arcStart(a), e = arcEnd(a);
        const bool joined = (same(s, d.entities[0].b) && same(e, d.entities[1].a)) ||
                            (same(e, d.entities[0].b) && same(s, d.entities[1].a));
        QVERIFY(joined);
        QVERIFY(near(a.center.y - d.entities[0].a.y, 12.0));
        QVERIFY(near(d.entities[1].a.x - a.center.x, 12.0));
    }

    void pointsMidpointDistances() {
        Drawing d;
        d.entities = {line(0, 0, 20, 0), line(9, 1, 9, 10), circle(30, 5, 2), circle(40, 7, 3)};
        ensureIds(d);
        QVERIFY(addConstraint(d, ConstraintType::Midpoint, {0, 1}, NaN).ok);
        QVERIFY(same(d.entities[1].a, {0.5 * (d.entities[0].a.x + d.entities[0].b.x), 0.5 * (d.entities[0].a.y + d.entities[0].b.y)}));
        QVERIFY(addConstraint(d, ConstraintType::Distance, {2, 3}, 15.0).ok);   // entraxe
        QVERIFY(near(std::hypot(d.entities[2].center.x - d.entities[3].center.x, d.entities[2].center.y - d.entities[3].center.y), 15.0));
        QVERIFY(addConstraint(d, ConstraintType::PointLineDistance, {0, 2}, 7.0).ok);   // centre à 7 mm de la ligne
        const Entity2D& l = d.entities[0];
        const double len = lineLength(l);
        const double dist = std::abs((l.b.x - l.a.x) * (d.entities[2].center.y - l.a.y) - (l.b.y - l.a.y) * (d.entities[2].center.x - l.a.x)) / len;
        QVERIFY(near(dist, 7.0));
        QVERIFY(addConstraint(d, ConstraintType::PointOnEntity, {3, 1}, NaN).ok);   // extrémité de la ligne 1 sur le cercle 3
        const double onCircle = std::min(std::hypot(d.entities[1].b.x - d.entities[3].center.x, d.entities[1].b.y - d.entities[3].center.y),
                                         std::hypot(d.entities[1].a.x - d.entities[3].center.x, d.entities[1].a.y - d.entities[3].center.y));
        QVERIFY(near(onCircle, d.entities[3].radius));
        QVERIFY(addConstraint(d, ConstraintType::Coincident, {1, 2}, NaN).ok);
    }

    void fixedAndRedundantAndRefusals() {
        Drawing d;
        d.entities = {line(0, 0, 10, 0.5), line(0, 5, 10, 5.2)};
        ensureIds(d);
        QVERIFY(addConstraint(d, ConstraintType::Fixed, {0}, NaN).ok);
        // Ligne fixe : une contrainte qui voudrait la tourner est refusée.
        const IoResult h = addConstraint(d, ConstraintType::Horizontal, {0}, NaN);
        QVERIFY(!h.ok);
        QVERIFY(same(d.entities[0].b, {10, 0.5}));
        // Redondance compatible : parallèle + deux horizontales -> accepté, signalé.
        SolveResult r;
        QVERIFY(addConstraint(d, ConstraintType::Horizontal, {1}, NaN, &r).ok);
        Drawing e;
        e.entities = {line(0, 0, 10, 0), line(0, 5, 10, 5)};
        ensureIds(e);
        QVERIFY(addConstraint(e, ConstraintType::Horizontal, {0, 1}, NaN).ok);
        QVERIFY(addConstraint(e, ConstraintType::Parallel, {0, 1}, NaN, &r).ok);
        QCOMPARE(r.redundant, 1);
        // Polyligne : refus explicite ; mauvais types : refus.
        Drawing p;
        Entity2D pl;
        pl.kind = EntityKind::Polyline;
        pl.points = {{0, 0}, {1, 0}, {1, 1}};
        pl.bulges = {0, 0, 0};
        p.entities = {pl};
        ensureIds(p);
        QVERIFY(!addConstraint(p, ConstraintType::Fixed, {0}, NaN).ok);
        QVERIFY(!addConstraint(e, ConstraintType::Concentric, {0, 1}, NaN).ok);
        QVERIFY(!addConstraint(e, ConstraintType::Radius, {0}, NaN).ok);
        QVERIFY(!addConstraint(e, ConstraintType::Length, {0}, -5.0).ok);
    }

    void dimensionFollowsDirectEdit() {
        Drawing d = roughRectangle();
        QVERIFY(addConstraint(d, ConstraintType::Length, {0}, 50.0).ok);
        // L'utilisateur modifie la ligne au dialogue « Modifier » : la cote prend la nouvelle valeur.
        QVERIFY(setLineLength(d, 0, 70.0).ok);
        syncDimensionsOf(d, d.entities[0].id);
        QVERIFY(near(d.constraints[0].value, 70.0));
        QVERIFY(solveSketch(d).ok);
        QVERIFY(near(lineLength(d.entities[0]), 70.0));
        QCOMPARE(constraintSymbol(d.constraints[0]), std::string("70.00"));
    }

    void largeSketchStaysFast() {
        // 60 rectangles contraints (240 lignes, 960 inconnues) : résolution en un temps raisonnable.
        Drawing d;
        for (int k = 0; k < 60; ++k) {
            const double x = (k % 10) * 20.0, y = (k / 10) * 20.0;
            for (const Entity2D& e : rectangleLines({x, y}, {x + 10.3, y + 5.2})) d.entities.push_back(e);
        }
        ensureIds(d);
        for (size_t k = 0; k < 60; ++k) {
            d.constraints.push_back({ConstraintType::Length, d.entities[4 * k].id, 0, -1, -1, 12.0});
            d.constraints.push_back({ConstraintType::Horizontal, d.entities[4 * k].id, 0, -1, -1, 0});
            d.constraints.push_back({ConstraintType::Vertical, d.entities[4 * k + 1].id, 0, -1, -1, 0});
        }
        QElapsedTimer t;
        t.start();
        const SolveResult r = solveSketch(d);
        QVERIFY2(r.ok, r.message.c_str());
        QVERIFY(near(lineLength(d.entities[4]), 12.0));
        qInfo() << "60 rectangles :" << t.elapsed() << "ms," << r.equations << "équations";
        QVERIFY(t.elapsed() < 20000);
    }
};

QTEST_GUILESS_MAIN(TestConstraints)
#include "test_constraints.moc"
