// Calculs saisis dans les champs de valeur (« Nouvelle longueur », distances, rayons…).
#include <QtTest>

#include "core/Expression.h"

using cao::core::evaluateExpression;
using cao::core::looksLikeExpression;

class TestExpression : public QObject {
    Q_OBJECT
    static double L(const QString& t) {
        QString err;
        const auto v = evaluateExpression(t, true, &err);
        if (!v) qWarning() << t << err;
        return v ? *v : -999999;
    }
private slots:
    void lengths() {
        QCOMPARE(L("200 mm - 50 mm"), 150.0);   // exemple de la demande
        QCOMPARE(L("200mm-50mm"), 150.0);
        QCOMPARE(L("200 - 50"), 150.0);
        QCOMPARE(L("20 cm + 5"), 205.0);        // nombre sans unité = mm
        QCOMPARE(L("1,5 cm"), 15.0);            // virgule décimale
        QCOMPARE(L("1.5cm"), 15.0);
        QCOMPARE(L("0,25 m"), 250.0);
        QCOMPARE(L("(120 - 2 × 4) / 2"), 56.0);
        QCOMPARE(L("(120 - 2 * 4) / 2"), 56.0);
        QCOMPARE(L("12,5 x 4"), 50.0);
        QCOMPARE(L("100 ÷ 8"), 12.5);
        QCOMPARE(L("-5 + 10"), 5.0);
        QCOMPARE(L("2 − 3"), -1.0);             // vrai signe moins (U+2212)
        QCOMPARE(L("(10 + 5) cm"), 150.0);
        QCOMPARE(L("3 - -2"), 5.0);
        QCOMPARE(L("10 + 2 * 3"), 16.0);        // priorités
        QCOMPARE(L("  42  "), 42.0);
    }
    void errors() {
        QString err;
        QVERIFY(!evaluateExpression("100 / 0", true, &err) && err.contains("zéro"));
        QVERIFY(!evaluateExpression("(10 + 5", true, &err) && err.contains("parenthèse"));
        QVERIFY(!evaluateExpression("10 +", true, &err));
        QVERIFY(!evaluateExpression("10 pouces", true, &err) && err.contains("unité"));
        QVERIFY(!evaluateExpression("", true, &err));
        QVERIFY(!evaluateExpression("abc", true, &err));
        QVERIFY(!evaluateExpression("5 cm", false, &err));   // champ d'angle : pas d'unité de longueur
    }
    void angles() {
        QCOMPARE(*evaluateExpression("45° + 10°", false), 55.0);
        QCOMPARE(*evaluateExpression("90 / 4", false), 22.5);
    }
    void detection() {
        QVERIFY(!looksLikeExpression("150"));
        QVERIFY(!looksLikeExpression("-12,5"));
        QVERIFY(looksLikeExpression("200 - 50"));
        QVERIFY(looksLikeExpression("200 mm"));
        QVERIFY(looksLikeExpression("(3)"));
        QVERIFY(looksLikeExpression("2×3"));
    }
};

QTEST_MAIN(TestExpression)
#include "test_expression.moc"
