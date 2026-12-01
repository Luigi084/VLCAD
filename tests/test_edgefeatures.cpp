#include <QtTest>
#include <cmath>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <gp_Ax2.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>

#include "geom/EdgeFeatures.h"
#include "geom/Feature.h"
#include "geom/ShapeProps.h"

using namespace cao::geom;

class TestEdgeFeatures : public QObject {
    Q_OBJECT
private slots:
    void filletAndChamferVolumes();
    void faceEdgesAndErrors();
    void featureSurvivesUpstreamChange();
    void signatureFollowsMovedEdges();
};

static const double kPi = 3.14159265358979323846;

// Arête de la boîte dont le milieu est le plus proche de p.
static TopoDS_Edge edgeNear(const TopoDS_Shape& s, const gp_Pnt& p) {
    TopoDS_Edge best;
    double bd = 1e300;
    for (TopExp_Explorer ex(s, TopAbs_EDGE); ex.More(); ex.Next()) {
        const TopoDS_Edge e = TopoDS::Edge(ex.Current());
        const double d = edgeRef(e).mid.Distance(p);
        if (d < bd) { bd = d; best = e; }
    }
    return best;
}

static double vol(const TopoDS_Shape& s) { return computeProps(s).volume; }

void TestEdgeFeatures::filletAndChamferVolumes() {
    const TopoDS_Shape box = BRepPrimAPI_MakeBox(10, 20, 30).Shape();   // 6000 mm³
    const TopoDS_Edge vertical = edgeNear(box, gp_Pnt(0, 0, 15));        // arête Z de 30 mm
    const EdgeRef ref = edgeRef(vertical);
    QVERIFY(ref.mid.Distance(gp_Pnt(0, 0, 15)) < 1e-9);
    QVERIFY(std::abs(ref.length - 30) < 1e-9);

    TopoDS_Shape out;
    QVERIFY(filletEdges(box, {vertical}, 2.0, out).ok);
    QVERIFY(std::abs(vol(out) - (6000 - (4 - kPi) * 30)) < 1e-3);        // quart de rond retiré : (r² − πr²/4)·L
    QVERIFY(chamferEdges(box, {vertical}, 2.0, out).ok);
    QVERIFY(std::abs(vol(out) - (6000 - 0.5 * 2 * 2 * 30)) < 1e-6);      // triangle 2 x 2 retiré sur 30 mm

    // Même arête donnée deux fois : comptée une fois.
    QVERIFY(filletEdges(box, {vertical, vertical}, 2.0, out).ok);
    QVERIFY(std::abs(vol(out) - (6000 - (4 - kPi) * 30)) < 1e-3);

    // Rayon trop grand (plus grand que la boîte) : refus propre, pas de plantage.
    const IoResult big = filletEdges(box, {vertical}, 15.0, out);
    QVERIFY(!big.ok);
    QVERIFY(!big.message.empty());
}

void TestEdgeFeatures::faceEdgesAndErrors() {
    const TopoDS_Shape box = BRepPrimAPI_MakeBox(10, 20, 30).Shape();
    TopoDS_Shape top;
    for (TopExp_Explorer ex(box, TopAbs_FACE); ex.More(); ex.Next())
        if (std::abs(computeProps(ex.Current()).zmin - 30) < 1e-9) top = ex.Current();
    QVERIFY(!top.IsNull());
    const std::vector<TopoDS_Edge> fe = faceEdges(top);
    QCOMPARE(int(fe.size()), 4);
    TopoDS_Shape out;
    QVERIFY(filletEdges(box, fe, 1.0, out).ok);   // tout le contour du dessus
    QVERIFY(vol(out) < 6000 && vol(out) > 6000 - 4 * 30);

    // Face latérale d'un cylindre : la couture n'est pas une arête à arrondir (2 cercles seulement).
    const TopoDS_Shape cyl = BRepPrimAPI_MakeCylinder(5, 20).Shape();
    for (TopExp_Explorer ex(cyl, TopAbs_FACE); ex.More(); ex.Next()) {
        const std::vector<TopoDS_Edge> e = faceEdges(ex.Current());
        if (e.size() == 2) {
            QVERIFY(filletEdges(cyl, e, 1.0, out).ok);
            QVERIFY(vol(out) < kPi * 25 * 20);
        }
    }

    QVERIFY(!filletEdges(box, {}, 1.0, out).ok);                                   // aucune arête
    QVERIFY(!filletEdges(box, {edgeNear(box, gp_Pnt(0, 0, 15))}, 0.0, out).ok);    // rayon nul
    const TopoDS_Shape other = BRepPrimAPI_MakeBox(5, 5, 5).Shape();
    QVERIFY(!chamferEdges(box, {edgeNear(other, gp_Pnt(0, 0, 2.5))}, 1.0, out).ok); // arête d'une autre pièce
}

// Boîte paramétrique + congé : modifier la largeur (sx) garde l'arête x = 0 -> congé recalculé ;
// modifier la hauteur (sz) change la longueur de l'arête -> recalcul arrêté avec un message clair.
void TestEdgeFeatures::featureSurvivesUpstreamChange() {
    std::vector<Feature> h(2);
    h[0].kind = FeatureKind::Box;
    h[0].name = "Boîte 1";
    h[0].sx = 10; h[0].sy = 20; h[0].sz = 30;
    TopoDS_Shape s;
    QVERIFY(rebuildPart({h[0]}, s).ok);
    h[1].kind = FeatureKind::Fillet;
    h[1].op = FeatureOp::Add;
    h[1].name = "Congé 1";
    h[1].radius = 2;
    h[1].edges = {edgeRef(edgeNear(s, gp_Pnt(0, 0, 15)))};
    QVERIFY(rebuildPart(h, s).ok);
    QVERIFY(std::abs(vol(s) - (6000 - (4 - kPi) * 30)) < 1e-3);
    QVERIFY(featureSummary(h[1]).find("R 2 mm, 1 arête") != std::string::npos);

    h[0].sx = 25;   // largeur : l'arête x = 0, y = 0 ne bouge pas
    QVERIFY(rebuildPart(h, s).ok);
    QVERIFY(std::abs(vol(s) - (15000 - (4 - kPi) * 30)) < 1e-3);

    h[1].radius = 3;   // rayon modifié après coup
    QVERIFY(rebuildPart(h, s).ok);
    QVERIFY(std::abs(vol(s) - (15000 - (9 - 9 * kPi / 4) * 30)) < 1e-3);

    h[0].sz = 40;   // hauteur : l'arête fait maintenant 40 mm -> introuvable
    size_t failed = 99;
    const IoResult r = rebuildPart(h, s, &failed);
    QVERIFY(!r.ok);
    QCOMPARE(failed, size_t(1));
    QVERIFY(r.message.find("introuvable") != std::string::npos);

    // Chanfrein paramétrique
    h[0].sz = 30;
    h[1].kind = FeatureKind::Chamfer;
    h[1].distance = 1.5;
    QVERIFY(rebuildPart(h, s).ok);
    QVERIFY(std::abs(vol(s) - (15000 - 0.5 * 1.5 * 1.5 * 30)) < 1e-6);
}

// Référence avec signature (type, direction, normales des faces planes voisines) : l'arête est retrouvée
// même allongée ou déplacée ; une ambiguïté (deux candidates à égale distance) est refusée.
static TopoDS_Shape plateWithHoles(const std::vector<double>& xs, double r) {
    TopoDS_Shape s = BRepPrimAPI_MakeBox(40, 20, 10).Shape();
    for (double x : xs) s = BRepAlgoAPI_Cut(s, BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(x, 10, -1), gp::DZ()), r, 12).Shape()).Shape();
    return s;
}

void TestEdgeFeatures::signatureFollowsMovedEdges() {
    // Boîte + congé sur 5 arêtes (contour du dessus + arête verticale avant droite), puis boîte agrandie
    // dans les 3 directions : les 5 arêtes sont retrouvées.
    std::vector<Feature> h(2);
    h[0].kind = FeatureKind::Box;
    h[0].name = "Boîte 1";
    h[0].sx = 50; h[0].sy = 30; h[0].sz = 20;
    TopoDS_Shape s;
    QVERIFY(rebuildPart({h[0]}, s).ok);
    h[1].kind = FeatureKind::Fillet;
    h[1].name = "Congé 1";
    h[1].radius = 2;
    for (const gp_Pnt& p : {gp_Pnt(25, 0, 20), gp_Pnt(25, 30, 20), gp_Pnt(0, 15, 20), gp_Pnt(50, 15, 20), gp_Pnt(50, 0, 10)})
        h[1].edges.push_back(edgeRef(edgeNear(s, p), s));
    QVERIFY(h[1].edges[4].hasSignature && h[1].edges[4].type == 1 && h[1].edges[4].planarFaces == 2);
    QVERIFY(rebuildPart(h, s).ok);
    const double v0 = vol(s);
    h[0].sx = 80; h[0].sy = 45; h[0].sz = 35;
    int missing = -1;
    TopoDS_Shape bigger;
    QVERIFY(rebuildPart({h[0]}, bigger).ok);
    const std::vector<TopoDS_Edge> found = findEdges(bigger, h[1].edges, &missing);
    QCOMPARE(missing, 0);
    QCOMPARE(int(found.size()), 5);
    QVERIFY(edgeRef(found[3]).mid.Distance(gp_Pnt(80, 22.5, 35)) < 1e-9);   // arête du dessus x = max, suivie
    QVERIFY(edgeRef(found[4]).mid.Distance(gp_Pnt(80, 0, 17.5)) < 1e-9);    // verticale avant droite, suivie
    QVERIFY(rebuildPart(h, s).ok);
    // Même congé, boîte plus grande : on retire les mêmes « quarts de rond », allongés (volume retiré plus grand).
    QVERIFY(80 * 45 * 35 - vol(s) > 50 * 30 * 20 - v0);

    // Trou Ø 6 -> Ø 8 : le cercle du dessus (axe Z, face plane +Z) est retrouvé.
    const TopoDS_Shape p6 = plateWithHoles({20}, 3), p8 = plateWithHoles({20}, 4);
    const EdgeRef top6 = edgeRef(edgeNear(p6, gp_Pnt(20, 7, 10)), p6);
    QCOMPARE(top6.type, 2);
    QCOMPARE(top6.planarFaces, 1);
    std::vector<TopoDS_Edge> f8 = findEdges(p8, {top6}, &missing);
    QCOMPARE(missing, 0);
    QVERIFY(std::abs(edgeRef(f8[0]).mid.Z() - 10) < 1e-9);   // cercle du dessus, pas celui du dessous
    TopoDS_Shape out;
    QVERIFY(filletEdges(p8, f8, 0.5, out).ok);

    // Deux trous symétriques (x = 10 et x = 30), référence prise sur un trou en x = 20 : deux candidates à égale
    // distance -> ambiguïté, refusée.
    const TopoDS_Shape two = plateWithHoles({10, 30}, 3);
    findEdges(two, {top6}, &missing);
    QCOMPARE(missing, 1);
    // Trou décalé de 4 mm seulement (x = 24, l'autre en x = 36) : la plus proche est nettement la bonne.
    const TopoDS_Shape shifted = plateWithHoles({24, 36}, 3);
    f8 = findEdges(shifted, {top6}, &missing);
    QCOMPARE(missing, 0);
    QVERIFY(std::abs(edgeRef(f8[0]).mid.X() - 24) < 3.01);
}

QTEST_GUILESS_MAIN(TestEdgeFeatures)
#include "test_edgefeatures.moc"
