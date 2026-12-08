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
    void namedDimensions() {
        using cao::core::NamedExpression;
        using cao::core::Variables;
        // Cotes nommées citées dans un calcul, nom insensible à la casse, accents admis.
        Variables v;
        v.insert(QStringLiteral("épaisseur"), 10);
        v.insert(QStringLiteral("largeur"), 120);
        QStringList used;
        QString err;
        auto E = [&](const QString& t, bool len = true) {
            used.clear();
            const auto r = evaluateExpression(t, len, &err, &v, &used);
            return r ? *r : -999999.0;
        };
        QCOMPARE(E("épaisseur * 2"), 20.0);
        QCOMPARE(E("Épaisseur"), 10.0);
        QCOMPARE(E("(largeur - 2 × épaisseur) / 2"), 50.0);
        QCOMPARE(used, QStringList({"largeur", "épaisseur"}));
        QCOMPARE(E("largeur x 0,5 + 1 cm"), 70.0);   // « x » reste le signe multiplier
        QCOMPARE(E("épaisseur + 30", false), 40.0);  // champ d'angle
        QCOMPARE(E("hauteur + 1"), -999999.0);
        QVERIFY(err.contains("hauteur"));
        QCOMPARE(used, QStringList({"hauteur"}));
        QVERIFY(cao::core::usesVariables("2 * épaisseur"));
        QVERIFY(!cao::core::usesVariables("2 cm + 3 mm"));
        QVERIFY(!cao::core::usesVariables("12,5 x 4"));
        // Sans table de cotes : un nom reste une erreur (comportement d'avant).
        QVERIFY(!evaluateExpression("épaisseur", true, &err));
        // Noms.
        QVERIFY(cao::core::isValidVariableName("épaisseur_paroi2"));
        for (const char* bad : {"2a", "a b", "mm", "M", "x", "x2", "a-b", ""}) QVERIFY2(!cao::core::isValidVariableName(QString::fromUtf8(bad)), bad);
        // Résolution dans n'importe quel ordre, boucle, inconnue, doublon.
        Variables out;
        QVERIFY(cao::core::resolveVariables({{"largeur", "paroi * 10 + jeu"}, {"paroi", "2,5"}, {"jeu", "1 cm"}}, out, &err));
        QCOMPARE(out.value("largeur"), 35.0);
        QCOMPARE(out.value("jeu"), 10.0);
        QVERIFY(!cao::core::resolveVariables({{"a", "b + 1"}, {"b", "a * 2"}}, out, &err));
        QVERIFY(err.contains("boucle"));
        QVERIFY(!cao::core::resolveVariables({{"a", "z + 1"}}, out, &err));
        QVERIFY(err.contains("z"));
        QVERIFY(!cao::core::resolveVariables({{"a", "1"}, {"A", "2"}}, out, &err));
        QVERIFY(err.contains("deux fois"));
        QVERIFY(!cao::core::resolveVariables({{"a", "1 /"}}, out, &err));
    }
};

QTEST_MAIN(TestExpression)
#include "test_expression.moc"
