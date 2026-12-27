// Tôlerie (bêta 0.12) : plaque et rabats pliés, facteur K (DIN 6935), développé.
#include <QtTest>
#include <cmath>
#include <Bnd_Box.hxx>
#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <BRep_Tool.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Vertex.hxx>
#include "geom/Feature.h"
#include "geom/Materials.h"
#include "geom/Profile.h"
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

// Aire du contour à plat (calque 0, trous compris).
double flatArea(const FlatPattern& fp) {
    Drawing d;
    for (const Entity2D& e : fp.drawing.entities)
        if (e.layer != kBendLayer) d.entities.push_back(e);
    ProfileResult pr;
    if (!buildProfile(d, pr).ok) return -1;
    double a = 0;
    for (const TopoDS_Face& f : pr.faces) {
        GProp_GProps g;
        BRepGProp::SurfaceProperties(f, g);
        a += g.Mass();
    }
    return a;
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

    // Bêta 0.16 : longueur à l'arête vive, facteur K selon le matériau.
    void sharpLengthAndMaterialK() {
        QVERIFY(std::abs(flangeSetback(FlangeLength::Tangent, 90, 2, 2)) < 1e-12);
        QVERIFY(std::abs(flangeSetback(FlangeLength::OuterSharp, 90, 2, 2) - 4) < 1e-12);
        QVERIFY(std::abs(flangeSetback(FlangeLength::InnerSharp, 90, 2, 2) - 2) < 1e-12);
        QVERIFY(std::abs(flangeSetback(FlangeLength::OuterSharp, 60, 2, 2) - 4 * std::tan(kPi / 6)) < 1e-12);
        QVERIFY(std::abs(flangeSetback(FlangeLength::OuterSharp, 135, 2, 2) - 4) < 1e-12);   // au-delà de 90° : tangente
        // Rabat de 24 à l'arête vive extérieure = paroi droite de 20 : même pièce (sommet à 24).
        SheetMetalSpec s;
        s.flanges = {flange(1, 90, 24)};
        s.lengthRef = FlangeLength::OuterSharp;
        TopoDS_Shape out;
        QVERIFY(sheetMetalSolid(rect(), s, out).ok);
        double x0, y0, z0, x1, y1, z1;
        box(out).Get(x0, y0, z0, x1, y1, z1);
        QVERIFY(std::abs(z1 - 24) < 1e-6);
        const double v20 = 12000 + kPi / 4 * 12 * 100 + 20 * 2 * 100;
        QVERIFY(std::abs(volume(out) - v20) < 1e-3);
        s.lengthRef = FlangeLength::InnerSharp;   // 22 à l'arête vive intérieure : 20 aussi
        s.flanges = {flange(1, 90, 22)};
        QVERIFY(sheetMetalSolid(rect(), s, out).ok);
        QVERIFY(std::abs(volume(out) - v20) < 1e-3);
        FlatPattern fs, ft;
        QVERIFY(flatPattern(rect(), s, fs, false).ok);
        SheetMetalSpec t = s;
        t.lengthRef = FlangeLength::Tangent;
        t.flanges = {flange(1, 90, 20)};
        QVERIFY(flatPattern(rect(), t, ft, false).ok);
        QVERIFY(std::abs(fs.bounds.ymin - ft.bounds.ymin) < 1e-9);
        // Profil en C mesuré d'arête vive à arête vive : paroi intermédiaire = 30 - 2 × 4.
        s.lengthRef = FlangeLength::OuterSharp;
        s.flanges = {flange(1, 90, 30)};
        s.flanges[0].next = {SheetFlange::Next{90, 10, -1, false}};
        QVERIFY(flatPattern(rect(), s, fs, false).ok);
        t.flanges = {flange(1, 90, 22)};
        t.flanges[0].next = {SheetFlange::Next{90, 6, -1, false}};
        QVERIFY(flatPattern(rect(), t, ft, false).ok);
        QVERIFY(std::abs(fs.bounds.ymin - ft.bounds.ymin) < 1e-9);
        // Rabat plus court que le recul : refusé.
        s.flanges = {flange(1, 90, 3)};
        QVERIFY(!validateSheet(rect(), s).ok);
        QVERIFY(usesSheetBeta16(s));
        // K du matériau : selon R / t.
        SheetMetalSpec k;
        k.kByMaterial = true;
        k.kTable[0] = 0.30;
        k.kTable[1] = 0.40;
        k.kTable[2] = 0.50;
        QVERIFY(std::abs(sheetKAt(k, 2) - 0.30) < 1e-12);    // R = t
        QVERIFY(std::abs(sheetKAt(k, 5) - 0.40) < 1e-12);    // R = 2,5 t
        QVERIFY(std::abs(sheetKAt(k, 10) - 0.50) < 1e-12);   // R = 5 t
        k.flanges = {flange(1, 90, 20)};
        SheetMetalSpec imposed = k;
        imposed.kByMaterial = false;
        imposed.kFactor = 0.30;
        QVERIFY(flatPattern(rect(), k, fs, false).ok);
        QVERIFY(flatPattern(rect(), imposed, ft, false).ok);
        QVERIFY(std::abs(fs.bounds.ymin - ft.bounds.ymin) < 1e-9);
        QVERIFY(std::abs(fs.bounds.ymin + (kPi / 2 * (2 + 0.3 * 2) + 20)) < 1e-9);
        k.flanges[0].radius = 10;   // pli de R10 : K = 0,5
        QVERIFY(flatPattern(rect(), k, fs, false).ok);
        QVERIFY(std::abs(fs.bounds.ymin + (kPi / 2 * (10 + 0.5 * 2) + 20)) < 1e-9);
        k.kTable[1] = 1.5;
        QVERIFY(!validateSheet(rect(), k).ok);
        QVERIFY(usesSheetBeta16(k) && !usesSheetBeta16(SheetMetalSpec{}));
        // Table : nom exact, sinon famille de la bibliothèque.
        const std::vector<KFactorRow> table = defaultKTable();
        QCOMPARE(int(table.size()), 5);
        for (const IndustrialMaterial& m : materialLibrary()) {
            int want = -1;
            for (size_t i = 0; i < table.size(); ++i)
                if (table[i].name == m.family) want = int(i);
            QCOMPARE(matchKRow(table, m.name), want);
        }
        std::vector<KFactorRow> mine = table;
        mine.push_back({"Inox 304", {0.45, 0.47, 0.5}});
        QCOMPARE(matchKRow(mine, "Inox 304"), 5);   // nom exact : prioritaire sur la famille
        QCOMPARE(matchKRow(table, "Matériau inconnu"), -1);
        QCOMPARE(matchKRow(table, ""), -1);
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
        // Côtés alignés fusionnés : gauche (côté 4 + flanc du rabat 1), bas et flanc droit du rabat 1, bas et bout du
        // rabat 2, haut (côté 3 + flanc du rabat 2).
        QCOMPARE(outline, 6);
        QCOMPARE(fp.pieces, 1);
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

    // Bêta 0.14 : rabat sur une partie d'un côté, dégagements de pliage rectangulaires ou oblongs.
    void partialFlangeAndBendRelief() {
        SheetMetalSpec s;   // t = 2, R = 2
        SheetFlange f = flange(1, 90, 20);
        f.offsetStart = 10;
        f.offsetEnd = 15;
        s.flanges = {f};
        const double w = 100 - 25;   // longueur pliée
        std::vector<SheetEdge> edges;
        QVERIFY(sheetEdges(rect(), edges).ok);
        const FlangeSpan sp = flangeSpan(edges, s, 0);
        QVERIFY(std::abs(sp.from - 10) < 1e-12 && std::abs(sp.to - 85) < 1e-12 && sp.cornerStart == 0);
        TopoDS_Shape sh;
        QVERIFY(sheetMetalSolid(rect(), s, sh).ok);
        QVERIFY(BRepCheck_Analyzer(sh).IsValid());
        QCOMPARE(solids(sh), 1);
        // Plaque moins deux entailles 2 × 4 (t × (R + t)), pli (quart d'anneau R 2 à 4), paroi droite.
        const double v = 100 * 60 * 2 - 2 * (2 * 4 * 2) + kPi / 4 * (16 - 4) * w + 2 * 20 * w;
        QVERIFY2(std::abs(volume(sh) - v) < 1e-6 * v, qPrintable(QString::number(volume(sh) - v)));
        // Développé : même contour (aire), un seul morceau.
        FlatPattern fp;
        QVERIFY(flatPattern(rect(), s, fp).ok);
        QCOMPARE(fp.pieces, 1);
        const double ba = kPi / 2 * (2 + 0.325 * 2);
        QVERIFY(std::abs(flatArea(fp) - (100 * 60 - 2 * 2 * 4 + w * (ba + 20))) < 1e-6);
        QVERIFY(std::abs(fp.bounds.xmin) < 1e-9 && std::abs(fp.bounds.xmax - 100) < 1e-9);
        for (const Entity2D& e : fp.drawing.entities)
            if (e.layer == kBendLayer) QVERIFY(std::abs(e.a.x - 10) < 1e-9 || std::abs(e.a.x - 85) < 1e-9);
        // Zone de la paroi : la partie pliée seulement.
        const std::vector<SheetZone> z = sheetZones(rect(), s);
        QCOMPARE(int(z.size()), 2);
        QVERIFY(std::abs(z[1].length - w) < 1e-12 && std::abs(z[1].a.x - 10) < 1e-12);
        QVERIFY(!inZone(rect(), z[0], {9, 1}));    // dans l'entaille : plus de plaque
        QVERIFY(inZone(rect(), z[0], {7, 1}));     // à côté
        // Oblong : fond rond (entaille droite de profondeur 3 et demi-disque de rayon 1).
        s.bendRelief = BendRelief::Obround;
        QVERIFY(sheetMetalSolid(rect(), s, sh).ok);
        const double vo = 100 * 60 * 2 - 2 * 2 * (2 * 3 + kPi / 2) + kPi / 4 * (16 - 4) * w + 2 * 20 * w;
        QVERIFY2(std::abs(volume(sh) - vo) < 1e-6 * vo, qPrintable(QString::number(volume(sh) - vo)));
        QVERIFY(flatPattern(rect(), s, fp).ok);
        QVERIFY(std::abs(flatArea(fp) - (100 * 60 - 2 * (2 * 3 + kPi / 2) + w * (ba + 20))) < 1e-6);
        // Sans dégagement : la plaque reste entière.
        s.bendRelief = BendRelief::None;
        QVERIFY(sheetMetalSolid(rect(), s, sh).ok);
        QVERIFY(std::abs(volume(sh) - (100 * 60 * 2 + kPi / 4 * 12 * w + 40 * w)) < 1e-6 * v);
        // Retrait plus petit que la largeur : entaille limitée au retrait.
        s.bendRelief = BendRelief::Rectangular;
        s.flanges[0].offsetStart = 1;
        QVERIFY(sheetMetalSolid(rect(), s, sh).ok);
        const double w2 = 100 - 16;
        QVERIFY(std::abs(volume(sh) - (100 * 60 * 2 - (1 * 4 * 2) - (2 * 4 * 2) + kPi / 4 * 12 * w2 + 40 * w2)) < 1e-6 * v);
        // Refus : retraits qui mangent tout le côté, retrait négatif, entaille qui coupe la plaque en deux.
        s.flanges[0].offsetStart = 60;
        s.flanges[0].offsetEnd = 40;
        QVERIFY(!validateSheet(rect(), s).ok);
        s.flanges[0].offsetStart = -1;
        QVERIFY(!validateSheet(rect(), s).ok);
        s.flanges[0].offsetStart = 10;
        s.flanges[0].offsetEnd = 15;
        s.reliefDepth = 70;
        QVERIFY(!sheetMetalSolid(rect(), s, sh).ok);
        QVERIFY(!flatPattern(rect(), s, fp).ok);
    }

    // Bêta 0.14 : dégagement d'angle où deux rabats se rejoignent (rond ou carré).
    void cornerRelief() {
        SheetMetalSpec s;
        s.flanges = {flange(1, 90, 20), flange(2, 90, 15)};
        s.cornerRelief = CornerRelief::Round;   // Ø 2 (R + t) = 8
        std::vector<SheetEdge> edges;
        QVERIFY(sheetEdges(rect(), edges).ok);
        FlangeSpan a = flangeSpan(edges, s, 0), b = flangeSpan(edges, s, 1);
        QVERIFY(std::abs(a.from) < 1e-12 && std::abs(a.to - 96) < 1e-12 && std::abs(a.cornerEnd - 4) < 1e-12 && a.cornerStart == 0);
        QVERIFY(std::abs(b.from - 4) < 1e-12 && std::abs(b.to - 60) < 1e-12);
        TopoDS_Shape sh;
        QVERIFY(sheetMetalSolid(rect(), s, sh).ok);
        QVERIFY(BRepCheck_Analyzer(sh).IsValid());
        QCOMPARE(solids(sh), 1);
        const double bend = kPi / 4 * 12;
        const double v = (100 * 60 - 4 * kPi) * 2 + (bend + 40) * 96 + (bend + 30) * 56;
        QVERIFY2(std::abs(volume(sh) - v) < 1e-6 * v, qPrintable(QString::number(volume(sh) - v)));
        FlatPattern fp;
        QVERIFY(flatPattern(rect(), s, fp).ok);
        const double ba = kPi / 2 * (2 + 0.325 * 2);
        QVERIFY(std::abs(flatArea(fp) - (100 * 60 - 4 * kPi + 96 * (ba + 20) + 56 * (ba + 15))) < 1e-6);
        // Carré de côté 8 : un quart (4 × 4) dans la plaque.
        s.cornerRelief = CornerRelief::Square;
        QVERIFY(sheetMetalSolid(rect(), s, sh).ok);
        const double vs = (100 * 60 - 16) * 2 + (bend + 40) * 96 + (bend + 30) * 56;
        QVERIFY(std::abs(volume(sh) - vs) < 1e-6 * vs);
        QVERIFY(flatPattern(rect(), s, fp).ok);
        QVERIFY(std::abs(flatArea(fp) - (100 * 60 - 16 + 96 * (ba + 20) + 56 * (ba + 15))) < 1e-6);
        // Pas de dégagement au sommet d'un rabat en retrait, ni à un sommet sans second rabat.
        s.flanges[1].offsetStart = 6;
        b = flangeSpan(edges, s, 1);
        a = flangeSpan(edges, s, 0);
        QVERIFY(b.cornerStart == 0 && std::abs(b.from - 6) < 1e-12 && a.cornerEnd == 0 && std::abs(a.to - 100) < 1e-12);
        QVERIFY(usesSheetBeta14(s));
        QVERIFY(!usesSheetBeta14(SheetMetalSpec{}));
    }

    // Bêta 0.15 : rabat sur un rabat (retour en C, marche en Z), en 3D, à plat et dans les zones du développé.
    void flangeOnFlange() {
        SheetMetalSpec s;   // t = 2, R = 2
        SheetFlange f = flange(1, 90, 20);
        f.next.push_back({90, 10, -1, false});   // retour vers l'intérieur : profil en C
        s.flanges = {f};
        QVERIFY(validateSheet(rect(), s).ok);
        TopoDS_Shape sh;
        QVERIFY(sheetMetalSolid(rect(), s, sh).ok);
        QVERIFY(BRepCheck_Analyzer(sh).IsValid());
        QCOMPARE(solids(sh), 1);
        const double bend = kPi / 4 * (16 - 4) * 100;
        const double v = 100 * 60 * 2 + 2 * bend + 2 * 20 * 100 + 2 * 10 * 100;
        QVERIFY2(std::abs(volume(sh) - v) < 1e-6 * v, qPrintable(QString::number(volume(sh) - v)));
        Bnd_Box b = box(sh);
        double x0, y0, z0, x1, y1, z1;
        b.Get(x0, y0, z0, x1, y1, z1);
        QVERIFY(std::abs(y0 + 4) < 1e-3 && std::abs(z1 - 28) < 1e-3 && std::abs(y1 - 60) < 1e-3);
        // Développé : deux plis, deux lignes, largeur 60 + (BA + 20) + (BA + 10).
        const double ba = kPi / 2 * (2 + 0.325 * 2);
        FlatPattern fp;
        QVERIFY(flatPattern(rect(), s, fp).ok);
        QCOMPARE(fp.bends, 2);
        QVERIFY(std::abs(fp.bounds.ymin + (2 * ba + 30)) < 1e-9 && std::abs(fp.bounds.ymax - 60) < 1e-9);
        QVERIFY(std::abs(flatArea(fp) - 100 * (60 + 2 * ba + 30)) < 1e-6);
        int lines = 0;
        for (const Entity2D& e : fp.drawing.entities)
            if (e.layer == kBendLayer) {
                ++lines;
                QVERIFY(std::abs(e.a.y + ba / 2) < 1e-9 || std::abs(e.a.y + (ba + 20 + ba / 2)) < 1e-9);
            }
        QCOMPARE(lines, 2);
        // Zones : plaque, paroi, retour ; un point de la face « haut » du retour (z = 26, y = 5) se déplie à
        // y = -(2 BA + 25) sur le dessus de la plaque.
        const std::vector<SheetZone> z = sheetZones(rect(), s);
        QCOMPARE(int(z.size()), 3);
        QVERIFY(std::abs(z[2].from - (2 * ba + 20)) < 1e-9 && std::abs(z[2].to - (2 * ba + 30)) < 1e-9);
        QVERIFY(std::abs(z[2].normal.Z() + 1) < 1e-9 && std::abs(z[2].surface + 26) < 1e-6);
        const gp_Pnt flatP = gp_Pnt(50, 5, 26).Transformed(z[2].unfold);
        QVERIFY2(flatP.Distance(gp_Pnt(50, -(2 * ba + 25), 2)) < 1e-6,
                 qPrintable(QStringLiteral("%1 %2 %3").arg(flatP.X()).arg(flatP.Y()).arg(flatP.Z())));
        // Marche en Z : le retour part vers l'extérieur.
        s.flanges[0].next[0].down = true;
        QVERIFY(sheetMetalSolid(rect(), s, sh).ok);
        QVERIFY(std::abs(volume(sh) - v) < 1e-6 * v);
        b = box(sh);
        b.Get(x0, y0, z0, x1, y1, z1);
        QVERIFY(std::abs(y0 + 16) < 1e-3 && std::abs(z1 - 28) < 1e-3);
        QVERIFY(flatPattern(rect(), s, fp).ok);
        bool bas = false;
        for (const DxfText& tx : fp.texts) bas = bas || tx.text.rfind("BAS", 0) == 0;
        QVERIFY(bas);
        // Deux rabats suivants (profil en « chapeau ») ; angle hors bornes refusé.
        s.flanges[0].next.push_back({90, 15, 3, true});
        QVERIFY(sheetMetalSolid(rect(), s, sh).ok);
        QCOMPARE(solids(sh), 1);
        QVERIFY(flatPattern(rect(), s, fp).ok);
        QCOMPARE(fp.bends, 3);
        s.flanges[0].next[1].angle = 200;
        QVERIFY(!validateSheet(rect(), s).ok);
        QVERIFY(usesSheetBeta15(s) && !usesSheetBeta15(SheetMetalSpec{}));
    }

    void flangeRadiusAndHem() {
        // Rayon propre à un pli : R 6 sur le côté bas (R 2 pour la tôle) ; ourlet écrasé (R 0, 180°) sur le haut.
        SheetMetalSpec s;
        SheetFlange a = flange(1, 90, 20);
        a.radius = 6;
        SheetFlange h = flange(3, 180, 15);
        h.radius = 0;
        s.flanges = {a, h};
        QVERIFY(std::abs(flangeRadius(s, a) - 6) < 1e-12 && std::abs(flangeRadius(s, h)) < 1e-12);
        QVERIFY(std::abs(flangeK(s, a) - dinKFactor(6, 2)) < 1e-12);
        TopoDS_Shape out;
        QVERIFY(sheetMetalSolid(rect(), s, out).ok);
        QCOMPARE(solids(out), 1);
        double x0, y0, z0, x1, y1, z1;
        box(out).Get(x0, y0, z0, x1, y1, z1);
        QVERIFY(std::abs(y0 + 8) < 1e-6);    // R 6 + t
        QVERIFY(std::abs(z1 - 28) < 1e-6);   // t + 6 + 20
        QVERIFY(std::abs(y1 - 62) < 1e-6);   // ourlet : demi-disque de rayon t au bord
        FlatPattern fp;
        QVERIFY(flatPattern(rect(), s, fp).ok);
        const double baA = kPi / 2 * (6 + dinKFactor(6, 2) * 2), baH = kPi * (0 + 0.325 * 2);
        QVERIFY(std::abs(fp.bounds.ymin + (baA + 20)) < 1e-9);
        QVERIFY(std::abs(fp.bounds.ymax - (60 + baH + 15)) < 1e-9);
        bool r6 = false, r0 = false;
        for (const DxfText& t : fp.texts) {
            r6 = r6 || t.text == "HAUT 90\xC2\xB0 R6";
            r0 = r0 || t.text == "HAUT 180\xC2\xB0 R0";
        }
        QVERIFY(r6 && r0);
    }

    void cutsInFlat() {
        // Tôle 100 × 60 (plan XY), rabat d'équerre de 20 vers le haut sur le côté bas (paroi dans le plan y = -4,
        // de z = 4 à 24), puis perçages et enlèvements.
        Feature sheet;
        sheet.kind = FeatureKind::SheetMetal;
        sheet.op = FeatureOp::NewBody;
        sheet.name = "Tôle 1";
        sheet.sketch = rect();
        sheet.sheet.flanges = {flange(1, 90, 20)};
        auto circle = [](double x, double y, double r) {
            Entity2D e;
            e.kind = EntityKind::Circle;
            e.center = {x, y};
            e.radius = r;
            return e;
        };
        auto holeOn = [&](const char* name, Frame3 f, double x, double y, bool through, double depth) {
            Feature h;
            h.kind = FeatureKind::Hole;
            h.op = FeatureOp::Cut;
            h.name = name;
            h.frame = f;
            h.sketch.entities = {circle(x, y, 1)};
            h.hole.diameter = 10;
            h.hole.through = through;
            h.hole.depth = depth;
            return h;
        };
        Frame3 top;   // plan de la face supérieure de la plaque, perçage vers -Z
        top.oz = 2;
        Frame3 wall;  // face intérieure de la paroi (y = -4 + … : plan y = -4), normale +Y, X global, Y d'esquisse = -Z
        wall.oy = -2;
        wall.nx = 0; wall.ny = 1; wall.nz = 0;
        const Feature h1 = holeOn("Perçage 1", top, 50, 30, true, 0);
        const Feature h2 = holeOn("Perçage 2", wall, 30, -14, true, 0);        // sur la paroi, à 10 mm au-dessus du pli
        const Feature h3 = holeOn("Perçage 3", top, 50, -1, true, 0);          // à cheval sur le pli : non repris
        const Feature h4 = holeOn("Perçage 4", top, 20, 30, false, 1);         // borgne moins profond que la tôle
        // Enlèvement débouchant : fente rectangulaire 30 × 8 au centre de la plaque.
        Drawing slot;
        slot.entities = {line(35, 40, 65, 40, 0), line(65, 40, 65, 48, 0), line(65, 48, 35, 48, 0), line(35, 48, 35, 40, 0)};
        Feature c1 = makeExtrude(slot, top, "plan", FeatureOp::Cut, 5, false, true);
        c1.name = "Enlèvement 1";
        Feature fil;
        fil.kind = FeatureKind::Fillet;
        fil.name = "Congé 1";
        std::vector<Feature> h{sheet, h1, h2, h3, h4, c1, fil};
        FlatPattern fp;
        std::vector<std::string> skipped;
        QVERIFY(partFlatPattern(h, 0, fp, false, &skipped).ok);
        QCOMPARE(int(skipped.size()), 3);
        QCOMPARE(QString::fromStdString(skipped[0]), QStringLiteral("Perçage 3"));
        QCOMPARE(QString::fromStdString(skipped[1]), QStringLiteral("Perçage 4"));
        QCOMPARE(QString::fromStdString(skipped[2]), QStringLiteral("Congé 1"));
        const double ba = kPi / 2 * (2 + 0.325 * 2);
        int circles = 0, slotLines = 0;
        for (const Entity2D& e : fp.drawing.entities) {
            if (e.kind == EntityKind::Circle || (e.kind == EntityKind::Arc && std::abs(e.radius - 5) < 1e-6)) {
                QVERIFY(std::abs(e.radius - 5) < 1e-6);
                const bool plate = std::abs(e.center.x - 50) < 1e-6 && std::abs(e.center.y - 30) < 1e-6;
                const bool onWall = std::abs(e.center.x - 30) < 1e-6 && std::abs(e.center.y + (ba + 10)) < 1e-6;
                QVERIFY2(plate || onWall, qPrintable(QStringLiteral("%1 %2").arg(e.center.x).arg(e.center.y)));
                ++circles;
            }
            if (e.kind == EntityKind::Line && e.layer == "0" && e.a.x > 34 && e.a.x < 66 && e.a.y > 39 && e.a.y < 49) ++slotLines;
        }
        QCOMPARE(circles, 2);
        QCOMPARE(slotLines, 4);
        // La pièce déplacée de 100 en Z après la tôle : le perçage tracé sur la pièce déplacée retombe au même endroit.
        Feature mv;
        mv.kind = FeatureKind::Move;
        mv.name = "Déplacement 1";
        mv.mz = 100;
        Frame3 top2 = top;
        top2.oz = 102;
        std::vector<Feature> h2v{sheet, mv, holeOn("Perçage 5", top2, 50, 30, true, 0)};
        skipped.clear();
        QVERIFY(partFlatPattern(h2v, 0, fp, false, &skipped).ok);
        QVERIFY(skipped.empty());
        bool found = false;
        for (const Entity2D& e : fp.drawing.entities)
            found = found || (e.kind == EntityKind::Circle && std::abs(e.center.x - 50) < 1e-6 && std::abs(e.center.y - 30) < 1e-6);
        QVERIFY(found);
        // Enlèvement qui coupe la tôle en deux : deux morceaux signalés.
        Drawing band;
        band.entities = {line(0, 25, 100, 25, 0), line(100, 25, 100, 35, 0), line(100, 35, 0, 35, 0), line(0, 35, 0, 25, 0)};
        Feature c2 = makeExtrude(band, top, "plan", FeatureOp::Cut, 5, false, true);
        c2.name = "Enlèvement 2";
        skipped.clear();
        QVERIFY(partFlatPattern({sheet, c2}, 0, fp, false, &skipped).ok);
        QVERIFY(skipped.empty());
        QCOMPARE(fp.pieces, 2);
        // Profil qui dépasse de la plaque : non repris.
        band.entities = {line(-10, 25, 110, 25, 0), line(110, 25, 110, 35, 0), line(110, 35, -10, 35, 0), line(-10, 35, -10, 25, 0)};
        Feature c3 = makeExtrude(band, top, "plan", FeatureOp::Cut, 5, false, true);
        c3.name = "Enlèvement 3";
        skipped.clear();
        QVERIFY(partFlatPattern({sheet, c3}, 0, fp, false, &skipped).ok);
        QCOMPARE(int(skipped.size()), 1);
        QCOMPARE(fp.pieces, 1);
    }

    void edgeOf3D() {
        // Arêtes de la pièce terminée (tôle sur le plan XY, déplacée de 50 en X) : bord supérieur du côté droit -> côté 2.
        Feature sheet;
        sheet.kind = FeatureKind::SheetMetal;
        sheet.op = FeatureOp::NewBody;
        sheet.name = "Tôle 1";
        sheet.sketch = rect();
        sheet.sheet.flanges = {flange(1, 90, 20)};
        Feature mv;
        mv.kind = FeatureKind::Move;
        mv.name = "Déplacement 1";
        mv.mx = 50;
        std::vector<Feature> h{sheet, mv};
        TopoDS_Shape shape;
        QVERIFY(rebuildPart(h, shape).ok);
        int right = -2, vertical = -2, left = -2;
        for (TopExp_Explorer ex(shape, TopAbs_EDGE); ex.More(); ex.Next()) {
            const TopoDS_Edge e = TopoDS::Edge(ex.Current());
            TopoDS_Vertex v0, v1;
            TopExp::Vertices(e, v0, v1);
            const gp_Pnt p = BRep_Tool::Pnt(v0), q = BRep_Tool::Pnt(v1);
            auto is = [&](double x0, double y0, double z0, double x1, double y1, double z1) {
                return (p.Distance(gp_Pnt(x0, y0, z0)) < 1e-6 && q.Distance(gp_Pnt(x1, y1, z1)) < 1e-6) ||
                       (q.Distance(gp_Pnt(x0, y0, z0)) < 1e-6 && p.Distance(gp_Pnt(x1, y1, z1)) < 1e-6);
            };
            if (is(150, 0, 2, 150, 60, 2)) right = sheetEdgeAt(h, 0, e);
            if (is(150, 60, 0, 150, 60, 2)) vertical = sheetEdgeAt(h, 0, e);
            if (is(50, 0, 0, 50, 60, 0)) left = sheetEdgeAt(h, 0, e);
        }
        QCOMPARE(right, 1);
        QCOMPARE(vertical, -1);
        QCOMPARE(left, 3);   // bord inférieur du côté gauche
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
