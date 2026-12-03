#include <QtTest>
#include <set>

#include "geom/SketchClipboard.h"
#include "geom/SketchModel.h"

using namespace cao::geom;

class TestClipboard : public QObject {
    Q_OBJECT
private slots:
    void copyKeepsInternalConstraints();
    void pasteRemapsIdsAndOffsets();
    void pasteStepValues();
};

// Rectangle 40 × 20 : 4 lignes (id 1..4), horizontales / verticales, coins coïncidents, une cote de longueur,
// plus un cercle (id 5) tangent à la ligne 1.
static Drawing rectangle() {
    Drawing d;
    d.entities = rectangleLines({0, 0}, {40, 20});
    for (size_t i = 0; i < d.entities.size(); ++i) d.entities[i].id = unsigned(i + 1);
    Entity2D c;
    c.kind = EntityKind::Circle;
    c.center = {20, 30};
    c.radius = 10;
    c.id = 5;
    d.entities.push_back(c);
    auto add = [&d](ConstraintType t, unsigned e1, unsigned e2 = 0, int p1 = -1, int p2 = -1, double v = 0) {
        d.constraints.push_back({t, e1, e2, p1, p2, v});
    };
    add(ConstraintType::Horizontal, 1);
    add(ConstraintType::Vertical, 2);
    add(ConstraintType::Horizontal, 3);
    add(ConstraintType::Vertical, 4);
    add(ConstraintType::Coincident, 1, 2, 1, 0);
    add(ConstraintType::Coincident, 2, 3, 1, 0);
    add(ConstraintType::Length, 1, 0, -1, -1, 40);
    add(ConstraintType::Tangent, 3, 5);
    return d;
}

void TestClipboard::copyKeepsInternalConstraints() {
    const Drawing d = rectangle();
    const Drawing all = copyEntities(d, {0, 1, 2, 3, 4});
    QCOMPARE(int(all.entities.size()), 5);
    QCOMPARE(int(all.constraints.size()), 8);
    // Lignes 1 et 2 seulement : H(1), V(2), coïncidence 1-2, longueur(1) ; pas 2-3, pas la tangence 3-5.
    const Drawing two = copyEntities(d, {1, 0, 0});
    QCOMPARE(int(two.entities.size()), 2);
    QCOMPARE(int(two.constraints.size()), 4);
    QVERIFY(copyEntities(d, {}).entities.empty());
    QVERIFY(copyEntities(d, {99}).entities.empty());
}

void TestClipboard::pasteRemapsIdsAndOffsets() {
    Drawing d = rectangle();
    const Drawing clip = copyEntities(d, {0, 1, 2, 3, 4});
    const double step = pasteStep(40.0);
    const std::vector<int> added = pasteEntities(d, clip, step, 0);
    QCOMPARE(int(added.size()), 5);
    QCOMPARE(int(d.entities.size()), 10);
    QCOMPARE(int(d.constraints.size()), 16);
    std::set<unsigned> ids;
    for (const Entity2D& e : d.entities) QVERIFY(ids.insert(e.id).second);   // identifiants uniques
    // Copie décalée de 40 + 5 = 45 mm (10 % de 40 = 4 < 5 mm).
    QCOMPARE(step, 45.0);
    const Entity2D& l = d.entities[size_t(added[0])];
    QCOMPARE(l.a.x, 45.0);
    QCOMPARE(d.entities[size_t(added[4])].center.x, 65.0);
    // Les contraintes collées ne désignent que les copies (identifiants 6..10).
    for (size_t k = 8; k < d.constraints.size(); ++k) {
        QVERIFY(d.constraints[k].e1 >= 6);
        QVERIFY(d.constraints[k].e2 == 0 || d.constraints[k].e2 >= 6);
    }
    QCOMPARE(d.constraints[14].value, 40.0);   // cote de longueur reportée
}

void TestClipboard::pasteStepValues() {
    QCOMPARE(pasteStep(0), 5.0);
    QCOMPARE(pasteStep(100), 110.0);
    QCOMPARE(pasteStep(347), 347 + 34.7);
}

QTEST_APPLESS_MAIN(TestClipboard)
#include "test_clipboard.moc"
