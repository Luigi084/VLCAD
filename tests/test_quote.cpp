// Devis : tarifs (valeurs de base, enregistrement) et calculs de prix, vérifiés à la main.
#include <QtTest>

#include <cmath>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>

#include "geom/QuoteMetrics.h"
#include "quote/Quote.h"
#include "quote/Tariffs.h"

using namespace cao;
using namespace cao::quote;

namespace {
constexpr double kPi = 3.14159265358979323846;
bool close(double a, double b, double tol = 1e-6) { return std::abs(a - b) <= tol; }
}

class TestQuote : public QObject {
    Q_OBJECT
private slots:
    void defaultsAreComplete();
    void tariffsRoundTrip();
    void metricsOfASheetPart();
    void cncPrice();
    void laserPrice();
    void printPrice();
    void unsuitableCombinationsAreRefused();
    void totalsWithVat();
};

void TestQuote::defaultsAreComplete() {
    const Tariffs t = Tariffs::defaults();
    QVERIFY(t.materials.size() >= 15);
    for (const char* name : {"Acier S235", "Inox 304L", "Aluminium 6061", "Laiton CuZn39Pb3", "Cuivre Cu-ETP", "PLA", "PETG"})
        QVERIFY2(t.materialIndex(QString::fromUtf8(name)) >= 0, name);
    QVERIFY(close(t.materials[t.materialIndex("Acier S235")].density, 7.85));
    QVERIFY(close(t.commercial.vatPercent, 20.0));
}

void TestQuote::tariffsRoundTrip() {
    QTemporaryDir dir;
    const QString path = dir.path() + "/sous-dossier/tarifs.json";
    Tariffs t = Tariffs::defaults();
    t.materials[0].pricePerKg = 3.33;
    t.materials.push_back({QStringLiteral("Titane TA6V"), QStringLiteral("Métal"), 4.43, 35.0, 2.0, 3.0, false});
    t.rates.cncHourly = 72.5;
    t.commercial.marginPercent = 30;
    t.commercial.companyName = QStringLiteral("Atelier Éclair");
    t.commercial.nextQuoteNumber = 42;
    QString err;
    QVERIFY2(t.save(path, &err), qPrintable(err));
    Tariffs back;
    QVERIFY2(back.load(path, &err), qPrintable(err));
    QCOMPARE(back.materials.size(), t.materials.size());
    QVERIFY(close(back.materials[0].pricePerKg, 3.33));
    QCOMPARE(back.materials.last().name, QStringLiteral("Titane TA6V"));
    QVERIFY(close(back.rates.cncHourly, 72.5));
    QVERIFY(close(back.commercial.marginPercent, 30));
    QCOMPARE(back.commercial.companyName, QStringLiteral("Atelier Éclair"));
    QCOMPARE(back.commercial.nextQuoteNumber, 42);
    // fichier absent -> valeurs de base
    const Tariffs def = Tariffs::loadOrDefaults(dir.path() + "/absent.json");
    QCOMPARE(def.materials.size(), Tariffs::defaults().materials.size());
}

void TestQuote::metricsOfASheetPart() {
    const TopoDS_Shape plate = BRepAlgoAPI_Cut(BRepPrimAPI_MakeBox(200, 100, 3).Shape(),
        BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(50, 50, -1), gp::DZ()), 10, 5).Shape()).Shape();
    const geom::PartMetrics m = geom::computeMetrics(plate);
    QVERIFY(m.valid && m.solid && m.flat);
    QVERIFY(close(m.thickness, 3));
    QVERIFY(close(m.sheetW * m.sheetH, 20000));
    QVERIFY2(close(m.cutLength, 600 + 2 * kPi * 10, 1e-6), qPrintable(QString::number(m.cutLength, 'f', 6)));
    QCOMPARE(m.pierces, 2);
    const geom::PartMetrics block = geom::computeMetrics(BRepPrimAPI_MakeBox(50, 50, 40).Shape());
    QVERIFY(!block.flat);   // un bloc n'est pas une tôle
}

void TestQuote::cncPrice() {
    const Tariffs t = Tariffs::defaults();
    LineInput in;
    in.metrics = geom::computeMetrics(BRepPrimAPI_MakeBox(100, 50, 20).Shape());
    in.material = t.materialIndex("Aluminium 6061");
    in.process = Process::Cnc;
    in.quantity = 5;
    const LineResult r = computeLine(t, in);
    QVERIFY2(r.ok, qPrintable(r.error));
    // Brut 106 x 56 x 26 = 154 336 mm³ -> 0,4167 kg à 7 €/kg
    QVERIFY(close(r.stockMassKg, 154336 * 2.70e-6));
    QVERIFY(close(r.materialCost, 154336 * 2.70e-6 * 7.0));
    // Ébauche 54,336 cm³ / 30 = 1,81 min + finition 1,6 dm² x 2 = 3,2 min -> sous le minimum de 10 min
    QVERIFY(close(r.machineMinutes, 10.0));
    QVERIFY(close(r.machineCost, 10.0 / 60.0 * 65.0));
    QVERIFY(close(r.setupPerPiece, 45.0 / 5));
    const double cost = 154336 * 2.70e-6 * 7.0 + 10.0 / 60.0 * 65.0 + 9.0;
    QVERIFY(close(r.unitCost, cost));
    QVERIFY(close(r.unitPrice, cost * 1.25));
    QVERIFY(close(r.totalHT, cost * 1.25 * 5));
    QVERIFY(close(r.partMassKg, 100000 * 2.70e-6));
}

void TestQuote::laserPrice() {
    const Tariffs t = Tariffs::defaults();
    LineInput in;
    in.metrics = geom::computeMetrics(BRepAlgoAPI_Cut(BRepPrimAPI_MakeBox(200, 100, 3).Shape(),
        BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(50, 50, -1), gp::DZ()), 10, 5).Shape()).Shape());
    in.material = t.materialIndex("Acier S235");
    in.process = Process::Laser;
    in.quantity = 10;
    const LineResult r = computeLine(t, in);
    QVERIFY2(r.ok, qPrintable(r.error));
    const double meters = (600 + 2 * kPi * 10) / 1000.0;
    const double perM = 0.9 + 0.6 * 3;                    // 2,70 €/m en 3 mm acier
    QVERIFY(close(r.machineCost, meters * perM + 2 * 0.08));
    const double sheet = 210.0 * 110.0 * 3.0 * 1.15;      // marge 5 mm, chute 15 %
    QVERIFY(close(r.stockMassKg, sheet * 7.85e-6));
    QVERIFY(close(r.materialCost, sheet * 7.85e-6 * 2.0));
    QVERIFY(close(r.setupPerPiece, 2.5));
}

void TestQuote::printPrice() {
    const Tariffs t = Tariffs::defaults();
    LineInput in;
    in.metrics = geom::computeMetrics(BRepPrimAPI_MakeBox(20, 20, 20).Shape());
    in.material = t.materialIndex("PLA");
    in.process = Process::Print3D;
    in.quantity = 1;
    const LineResult r = computeLine(t, in);
    QVERIFY2(r.ok, qPrintable(r.error));
    // 8 cm³ x 50 % = 4 cm³ -> 4,96 g de PLA ; 4 / 15 h = 16 min
    QVERIFY(close(r.stockMassKg, 4.96e-3));
    QVERIFY(close(r.materialCost, 4.96e-3 * 20.0));
    QVERIFY(close(r.machineMinutes, 16.0));
    QVERIFY(close(r.machineCost, 16.0 / 60.0 * 4.0));
    QVERIFY(close(r.labourCost, 5.0 / 60.0 * 45.0));   // retrait des supports
    QVERIFY(close(r.unitCost, 4.96e-3 * 20.0 + 16.0 / 60.0 * 4.0 + 5.0 + 5.0 / 60.0 * 45.0));
}

void TestQuote::unsuitableCombinationsAreRefused() {
    const Tariffs t = Tariffs::defaults();
    LineInput in;
    in.metrics = geom::computeMetrics(BRepPrimAPI_MakeBox(50, 50, 40).Shape());
    in.material = t.materialIndex("PLA");
    in.process = Process::Cnc;
    QVERIFY(!computeLine(t, in).ok);                     // filament : pas d'usinage
    in.material = t.materialIndex("Acier S235");
    in.process = Process::Laser;
    QVERIFY(!computeLine(t, in).ok);                     // bloc : pas de découpe de tôle
    in.process = Process::Print3D;
    QVERIFY(!computeLine(t, in).ok);                     // acier : pas d'impression FDM
    LineInput empty;
    QVERIFY(!computeLine(t, empty).ok);                  // pas de solide
}

void TestQuote::totalsWithVat() {
    Tariffs t = Tariffs::defaults();
    LineResult a, b, bad;
    a.ok = true; a.unitCost = 80; a.unitPrice = 100; a.totalHT = 300;   // 3 pièces
    b.ok = true; b.unitCost = 40; b.unitPrice = 50; b.totalHT = 50;
    bad.ok = false; bad.totalHT = 1000;                                 // ligne en erreur : ignorée
    const Totals s = computeTotals(t, {a, b, bad});
    QVERIFY(close(s.ht, 350));
    QVERIFY(close(s.vat, 70));
    QVERIFY(close(s.ttc, 420));
    QVERIFY(close(s.costTotal, 280));
    QVERIFY(close(s.margin, 70));
}

QTEST_GUILESS_MAIN(TestQuote)
#include "test_quote.moc"
