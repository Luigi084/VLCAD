#include <QtTest>
#include <cmath>
#include <set>

#include "geom/Materials.h"
#include "quote/Tariffs.h"

using namespace cao::geom;

class TestMaterials : public QObject {
    Q_OBJECT
private slots:
    void libraryIsConsistent();
    void lookupAndMass();
    void tariffLinksExist();
};

// Noms uniques, champs remplis, masses volumiques plausibles par famille, couleurs valides.
void TestMaterials::libraryIsConsistent() {
    const auto& lib = materialLibrary();
    QVERIFY(lib.size() >= 60);
    std::set<std::string> names;
    for (const IndustrialMaterial& m : lib) {
        QVERIFY2(names.insert(m.name).second, m.name.c_str());
        QVERIFY2(!m.designation.empty() && !m.family.empty(), m.name.c_str());
        QVERIFY2(m.rgb >= 0 && m.rgb <= 0xFFFFFF, m.name.c_str());
        double lo = 0.5, hi = 2.3;   // plastiques, bois, élastomères
        if (m.family == "Aciers" || m.family == "Aciers inoxydables" || m.family == "Fontes") { lo = 7.0; hi = 8.1; }
        else if (m.family == "Aluminiums") { lo = 2.6; hi = 2.9; }
        else if (m.family == "Cuivreux") { lo = 7.5; hi = 9.0; }
        else if (m.family == "Titane") { lo = 4.4; hi = 4.6; }
        else if (m.family == "Autres métaux") { lo = 1.7; hi = 7.2; }
        else if (m.family == "Verres") { lo = 2.1; hi = 2.6; }
        if (m.family == "Verres" || m.family == "Plastiques transparents") QVERIFY2(finishOpacity(m.finish) < 1, m.name.c_str());
        QVERIFY2(m.density >= lo && m.density <= hi, m.name.c_str());
    }
    // Familles groupées : une famille n'apparaît qu'en un seul bloc.
    std::set<std::string> seen;
    std::string prev;
    for (const IndustrialMaterial& m : lib) {
        if (m.family != prev) {
            QVERIFY2(seen.insert(m.family).second, m.family.c_str());
            prev = m.family;
        }
    }
}

void TestMaterials::lookupAndMass() {
    const IndustrialMaterial* s = findMaterial("Acier S235JR");
    QVERIFY(s);
    QCOMPARE(s->density, 7.85);
    QVERIFY(!findMaterial(""));
    QVERIFY(!findMaterial("Acier S235"));   // nom des tarifs (projets anciens) : pas dans la bibliothèque
    // Cube de 10 mm d'acier : 1 cm³ -> 7,85 g ; bloc alu 100 × 100 × 10 mm = 100 cm³ -> 270 g.
    QVERIFY(std::abs(massKg(1000.0, 7.85) - 0.00785) < 1e-12);
    QVERIFY(std::abs(massKg(100000.0, findMaterial("Aluminium 6061")->density) - 0.270) < 1e-9);
}

// Chaque matériau relié au devis pointe vers une matière qui existe dans les tarifs par défaut.
void TestMaterials::tariffLinksExist() {
    const cao::quote::Tariffs t = cao::quote::Tariffs::defaults();
    int linked = 0;
    for (const IndustrialMaterial& m : materialLibrary()) {
        if (m.tariff.empty()) continue;
        ++linked;
        QVERIFY2(t.materialIndex(QString::fromStdString(m.tariff)) >= 0, m.name.c_str());
    }
    QVERIFY(linked >= 40);
}

QTEST_APPLESS_MAIN(TestMaterials)
#include "test_materials.moc"
