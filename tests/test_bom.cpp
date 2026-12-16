// Nomenclature : regroupement des pièces identiques, masses, encombrements, CSV, tableau et texte DXF (bêta 0.4).
#include <QtTest>
#include <QTemporaryDir>
#include <cmath>

#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <gp_Ax2.hxx>

#include "geom/Bom.h"
#include "geom/Document.h"
#include "geom/Dxf.h"
#include "geom/Feature.h"
#include "geom/Materials.h"

using namespace cao::geom;

namespace {
const double kPi = 3.14159265358979323846;

Part part(const std::string& name, const TopoDS_Shape& s, const std::string& material, bool visible = true) {
    Part p;
    p.name = name;
    p.shape = s;
    p.material = material;
    p.visible = visible;
    return p;
}
TopoDS_Shape box(double x, double y, double z, double dx, double dy, double dz) {
    return BRepPrimAPI_MakeBox(gp_Pnt(x, y, z), dx, dy, dz).Shape();
}
DensityFn library(const std::vector<Part>& parts) {
    return [&parts](int i, std::string& label) {
        const IndustrialMaterial* m = findMaterial(parts[size_t(i)].material);
        if (!m) return 0.0;
        label = m->name;
        return m->density;
    };
}
bool near(double a, double b, double tol = 1e-6) { return std::abs(a - b) <= tol; }
} // namespace

class TestBom : public QObject {
    Q_OBJECT
private slots:
    void grouping() {
        gp_Trsf t;   // copie tournée de 90° autour de Z et déplacée : même pièce
        t.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), gp::DZ()), kPi / 2);
        gp_Trsf mv;
        mv.SetTranslation(gp_Vec(200, 50, 30));
        mv.Multiply(t);
        std::vector<Part> parts = {
            part("Plaque", box(0, 0, 0, 40, 20, 10), "Acier S235JR"),
            part("Axe", BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 100, 0), gp::DX()), 5, 40).Shape(), "Acier S235JR"),
            part("Plaque copie", rigidMoved(box(0, 0, 0, 40, 20, 10), mv), "Acier S235JR"),
            part("Plaque alu", box(100, 0, 0, 40, 20, 10), "Aluminium 5083"),
            part("Cale", box(0, 0, 50, 40, 20, 11), ""),
            part("Masquée", box(0, 0, 80, 40, 20, 10), "Acier S235JR", false),
        };
        std::vector<BomLine> b = buildBom(parts, library(parts));
        QCOMPARE(int(b.size()), 4);
        QCOMPARE(b[0].name, std::string("Plaque"));
        QCOMPARE(b[0].quantity, 3);   // la copie tournée et la pièce masquée
        QCOMPARE(b[0].parts, (std::vector<int>{0, 2, 5}));
        QVERIFY(near(b[0].unitVolume, 8000, 1e-6));
        QVERIFY(near(b[0].unitMass, 8000 * 7.85e-6, 1e-12));   // 0,0628 kg
        QVERIFY(near(b[0].size[0], 40, 1e-6) && near(b[0].size[1], 20, 1e-6) && near(b[0].size[2], 10, 1e-6));
        QCOMPARE(b[1].name, std::string("Axe"));
        QVERIFY(near(b[1].size[0], 40, 1e-3) && near(b[1].size[1], 10, 1e-3) && near(b[1].size[2], 10, 1e-3));
        QVERIFY(near(b[1].unitMass, kPi * 25 * 40 * 7.85e-6, 1e-9));
        QCOMPARE(b[2].name, std::string("Plaque alu"));   // même géométrie, autre matériau
        QVERIFY(near(b[2].unitMass, 8000 * 2.66e-6, 1e-12));
        QCOMPARE(b[3].name, std::string("Cale"));
        QCOMPARE(b[3].unitMass, -1.0);   // sans matériau
        QCOMPARE(b[3].material, std::string());
        for (int k = 0; k < 4; ++k) QCOMPARE(b[size_t(k)].item, k + 1);
        const BomTotals tot = bomTotals(b);
        QCOMPARE(tot.pieces, 6);
        QCOMPARE(tot.unknownMass, 1);
        QVERIFY(near(tot.mass, 3 * 0.0628 + kPi * 25 * 40 * 7.85e-6 + 8000 * 2.66e-6, 1e-9));

        BomOptions o;
        o.includeHidden = false;
        b = buildBom(parts, library(parts), o);
        QCOMPARE(b[0].quantity, 2);
        o.groupIdentical = false;
        b = buildBom(parts, library(parts), o);
        QCOMPARE(int(b.size()), 5);
        QCOMPARE(b[2].name, std::string("Plaque copie"));
    }

    void indented() {
        // Chariot : Châssis + 2 roues identiques (Jante + 2 écrous) ; Moteur (sous-ensemble unique, contient un écrou).
        auto in = [](Part p, std::vector<std::string> a) { p.assembly = std::move(a); return p; };
        std::vector<Part> parts = {
            in(part("Châssis", box(0, 0, 0, 400, 200, 20), "Acier S235JR"), {}),
            in(part("Jante", box(0, 0, 100, 50, 50, 20), "Aluminium 5083"), {"Roue (1)"}),
            in(part("Écrou", box(0, 0, 200, 10, 10, 5), "Acier S235JR"), {"Roue (1)"}),
            in(part("Écrou (2)", box(30, 0, 200, 10, 10, 5), "Acier S235JR"), {"Roue (1)"}),
            in(part("Jante", box(300, 0, 100, 50, 50, 20), "Aluminium 5083"), {"Roue (2)"}),
            in(part("Écrou", box(300, 0, 200, 10, 10, 5), "Acier S235JR"), {"Roue (2)"}),
            in(part("Écrou (2)", box(330, 0, 200, 10, 10, 5), "Acier S235JR"), {"Roue (2)"}),
            in(part("Carter", box(0, 300, 0, 100, 100, 100), ""), {"Moteur"}),
            in(part("Écrou", box(0, 500, 0, 10, 10, 5), "Acier S235JR"), {"Moteur", "Fixation"}),
        };
        std::vector<BomLine> b = buildIndentedBom(parts, library(parts));
        QCOMPARE(int(b.size()), 8);   // … 3.2 Fixation, 3.2.1 Écrou
        QCOMPARE(b[0].label, std::string("1"));
        QCOMPARE(b[0].name, std::string("Châssis"));
        QVERIFY(!b[0].assembly);
        QCOMPARE(b[1].label, std::string("2"));
        QCOMPARE(b[1].name, std::string("Roue"));   // deux exemplaires : une ligne, nom sans numéro
        QVERIFY(b[1].assembly);
        QCOMPARE(b[1].quantity, 2);
        QCOMPARE(int(b[1].parts.size()), 6);
        QVERIFY(near(b[1].unitMass, 50 * 50 * 20 * 2.66e-6 + 2 * 500 * 7.85e-6, 1e-12));
        QCOMPARE(b[2].label, std::string("2.1"));
        QCOMPARE(b[2].depth, 1);
        QCOMPARE(b[2].name, std::string("Jante"));
        QCOMPARE(b[2].quantity, 1);   // par roue
        QCOMPARE(b[3].label, std::string("2.2"));
        QCOMPARE(b[3].quantity, 2);
        QCOMPARE(b[4].label, std::string("3"));
        QCOMPARE(b[4].name, std::string("Moteur"));
        QCOMPARE(b[4].unitMass, -1.0);   // Carter sans matériau
        QCOMPARE(b[5].label, std::string("3.1"));
        QCOMPARE(b[5].name, std::string("Carter"));
        QCOMPARE(b[6].label, std::string("3.2"));
        QCOMPARE(b[6].name, std::string("Fixation"));
        QVERIFY(b[6].assembly);
        QCOMPARE(b[7].label, std::string("3.2.1"));
        QCOMPARE(b[7].depth, 2);
        const BomTotals tot = bomTotals(b);
        QCOMPARE(tot.pieces, 9);   // 1 + 2 × (1 + 2) + 1 + 1
        QCOMPARE(tot.unknownMass, 1);

        // Une roue modifiée : deux lignes distinctes, numéros gardés.
        parts[6].shape = box(330, 0, 200, 12, 10, 5);
        b = buildIndentedBom(parts, library(parts));
        QCOMPARE(b[1].name, std::string("Roue (1)"));
        QCOMPARE(b[1].quantity, 1);
        QCOMPARE(b[4].name, std::string("Roue (2)"));
        // Sans regroupement : chaque exemplaire a sa ligne.
        parts[6].shape = box(330, 0, 200, 10, 10, 5);
        BomOptions o;
        o.groupIdentical = false;
        b = buildIndentedBom(parts, library(parts), o);
        QCOMPARE(b[1].name, std::string("Roue (1)"));
        QCOMPARE(b[3].name, std::string("Écrou"));
        QCOMPARE(b[5].name, std::string("Roue (2)"));
        // CSV : repère hiérarchique, désignation indentée.
        const std::string text = bomCsv(buildIndentedBom(parts, library(parts)), {"R", "D", "Q", "M", "MU", "MT", "E", "P"}, ';', true);
        QVERIFY(text.find("\r\n2.1;  Jante;1;") != std::string::npos);
    }

    void csv() {
        std::vector<Part> parts = {part("Plaque; percée", box(0, 0, 0, 40, 20, 10), "Acier S235JR"),
                                   part("Plaque 2", box(0, 50, 0, 40, 20, 10), "Acier S235JR")};
        const std::vector<BomLine> b = buildBom(parts, library(parts));
        const std::vector<std::string> h = {"Repère", "Désignation", "Quantité", "Matériau", "Masse unitaire (kg)",
                                            "Masse totale (kg)", "Encombrement (mm)", "Pièces"};
        const std::string fr = bomCsv(b, h, ';', true);
        QVERIFY(fr.rfind("\xEF\xBB\xBF" "Repère;Désignation;", 0) == 0);
        QVERIFY2(fr.find("\r\n1;\"Plaque; percée\";2;Acier S235JR;0,0628;0,1256;40,0 x 20,0 x 10,0;\"Plaque; percée, Plaque 2\"\r\n") != std::string::npos,
                 fr.c_str());
        const std::string en = bomCsv(b, h, ',', false);
        QVERIFY2(en.find("\r\n1,Plaque; percée,2,Acier S235JR,0.0628,0.1256,40.0 x 20.0 x 10.0,\"Plaque; percée, Plaque 2\"\r\n") != std::string::npos,
                 en.c_str());
    }

    void tableAndDxf() {
        std::vector<Part> parts = {part("Plaque", box(0, 0, 0, 40, 20, 10), "Acier S235JR"),
                                   part("Axe", BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 100, 0), gp::DX()), 5, 40).Shape(), "")};
        const std::vector<BomLine> b = buildBom(parts, library(parts));
        Drawing frame;
        std::vector<TableText> texts;
        bomTable(b, {"Rep.", "Qté", "Désignation", "Matériau", "Masse (kg)"}, 200, 0, 3.5, frame, texts);
        QCOMPARE(int(frame.entities.size()), 4 + 6);   // 3 rangées : 4 traits horizontaux, 6 verticaux
        // En-tête en bas (ISO 7573), repère 1 au-dessus, repère 2 en haut ; bord droit en x = 200.
        auto yOf = [&texts](const std::string& s) {
            for (const TableText& t : texts)
                if (t.text == s) return t.y;
            return -1.0;
        };
        QVERIFY(yOf("Rep.") < yOf("Plaque") && yOf("Plaque") < yOf("Axe"));
        QVERIFY(near(yOf("Rep."), 1.75));   // rangée de 7 mm, texte de 3,5 mm centré
        double xmax = -1e9;
        for (const Entity2D& e : frame.entities) xmax = std::max({xmax, e.a.x, e.b.x});
        QVERIFY(near(xmax, 200));
        QVERIFY(std::any_of(texts.begin(), texts.end(), [](const TableText& t) { return t.text == "0.063"; }));
        QVERIFY(std::any_of(texts.begin(), texts.end(), [](const TableText& t) { return t.text == "-"; }));

        QCOMPARE(dxfEscape("Désignation Ø 10"), std::string("D\\U+00E9signation \\U+00D8 10"));
        QCOMPARE(dxfEscape("Qté"), std::string("Qt\\U+00E9"));
        QTemporaryDir dir;
        const std::string path = (dir.path() + "/plan.dxf").toStdString();
        std::vector<DxfText> dt;
        for (const TableText& t : texts) dt.push_back({t.x, t.y, t.height, t.text, "NOMENCLATURE"});
        QVERIFY(writeDxf(path, frame, dt).ok);
        QFile f(QString::fromStdString(path));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray content = f.readAll();
        QCOMPARE(content.count("\nTEXT\n"), qsizetype(texts.size()));
        QVERIFY(content.contains("\n1\nD\\U+00E9signation\n"));
        Drawing back;
        DxfReport rep;
        QVERIFY(readDxf(path, back, rep).ok);   // les textes sont signalés, les traits relus
        QCOMPARE(int(back.entities.size()), int(frame.entities.size()));
        QCOMPARE(rep.skipped["TEXT"], int(texts.size()));
    }
};

QTEST_GUILESS_MAIN(TestBom)
#include "test_bom.moc"
