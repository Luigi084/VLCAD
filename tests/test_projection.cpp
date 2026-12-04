// Projection 3D -> 2D (vues, dispositions, DXF) et modification des cotes d'une esquisse.
#include <QtTest>

#include <cmath>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRep_Builder.hxx>
#include <Poly_Triangulation.hxx>
#include <TopoDS_Face.hxx>

#include <BRepAdaptor_Curve.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <HLRAlgo_Projector.hxx>
#include <HLRBRep_Algo.hxx>
#include <HLRBRep_HLRToShape.hxx>
#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <Bnd_Box.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <atomic>

#include "geom/CurveFit.h"
#include "geom/Dxf.h"
#include "geom/Profile.h"
#include "geom/Projection.h"
#include "geom/SketchEdit.h"
#include "geom/SketchModel.h"

using namespace cao::geom;

namespace {

int countOn(const Drawing& d, const std::string& layer) {
    int n = 0;
    for (const auto& e : d.entities) if (e.layer == layer) ++n;
    return n;
}

// Ligne d'axe vertical en x, de y0 à y1 (dans un sens ou l'autre), sur le calque donné.
bool hasVertical(const Drawing& d, double x, double y0, double y1, const std::string& layer) {
    for (const auto& e : d.entities) {
        if (e.kind != EntityKind::Line || e.layer != layer) continue;
        const double lo = std::min(e.a.y, e.b.y), hi = std::max(e.a.y, e.b.y);
        if (std::abs(e.a.x - x) < 1e-6 && std::abs(e.b.x - x) < 1e-6 && std::abs(lo - y0) < 1e-6 && std::abs(hi - y1) < 1e-6)
            return true;
    }
    return false;
}

double width(const Drawing& d) { const Bounds2D b = boundsOf(d); return b.xmax - b.xmin; }
double height(const Drawing& d) { const Bounds2D b = boundsOf(d); return b.ymax - b.ymin; }

Drawing rectangle(double w, double h) {
    Drawing d;
    d.entities = rectangleLines({0, 0}, {w, h});
    return d;
}

bool closesIntoOneProfile(const Drawing& d) {
    ProfileResult p;
    return buildProfile(d, p).ok && p.closedLoops == 1 && p.openChains == 0;
}

int findLine(const Drawing& d, Vec2 a, Vec2 b) {
    for (size_t i = 0; i < d.entities.size(); ++i) {
        const auto& e = d.entities[i];
        if (e.kind != EntityKind::Line) continue;
        auto eq = [](Vec2 p, Vec2 q) { return std::hypot(p.x - q.x, p.y - q.y) < 1e-9; };
        if ((eq(e.a, a) && eq(e.b, b)) || (eq(e.a, b) && eq(e.b, a))) return static_cast<int>(i);
    }
    return -1;
}

double entityLength(const Entity2D& e) {
    switch (e.kind) {
    case EntityKind::Line: return std::hypot(e.b.x - e.a.x, e.b.y - e.a.y);
    case EntityKind::Circle: return 2 * 3.14159265358979323846 * e.radius;
    case EntityKind::Arc: return e.radius * arcSweepDeg(e) * 3.14159265358979323846 / 180.0;
    case EntityKind::Polyline: {
        double t = 0;
        for (size_t i = 1; i < e.points.size(); ++i)
            t += std::hypot(e.points[i].x - e.points[i - 1].x, e.points[i].y - e.points[i - 1].y);
        return t;
    }
    }
    return 0;
}
double layerLength(const Drawing& d, const std::string& layer) {
    double t = 0;
    for (const auto& e : d.entities) if (e.layer == layer) t += entityLength(e);
    return t;
}
double edgesLength(const TopoDS_Shape& s) {
    double t = 0;
    if (s.IsNull()) return 0;
    for (TopExp_Explorer ex(s, TopAbs_EDGE); ex.More(); ex.Next()) {
        BRepAdaptor_Curve c(TopoDS::Edge(ex.Current()));
        t += GCPnts_AbscissaPoint::Length(c);
    }
    return t;
}
// Assemblage de test : plaque, bloc posé dessus, axe traversant, pièce isolée, et une grille de cales.
std::vector<NamedShape> overlappingAssembly(int extra) {
    std::vector<NamedShape> v = {
        {"Plaque", BRepPrimAPI_MakeBox(gp_Pnt(0, 0, 0), 100, 60, 10).Shape()},
        {"Bloc", BRepPrimAPI_MakeBox(gp_Pnt(20, 10, 10), 40, 30, 20).Shape()},
        {"Axe", BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(40, 25, -10), gp::DZ()), 5, 60).Shape()},
        {"Isolée", BRepPrimAPI_MakeBox(gp_Pnt(300, 0, 0), 10, 10, 10).Shape()}};
    for (int i = 0; i < extra; ++i)
        v.push_back({"Cale " + std::to_string(i), BRepPrimAPI_MakeBox(gp_Pnt((i % 6) * 15.0, (i / 6) * 12.0, 30 + i), 12, 10, 4).Shape()});
    return v;
}

} // namespace

class TestProjection : public QObject {
    Q_OBJECT
private slots:
    void standardViewsHaveTheRightSize();
    void observerIsOnTheRightSide();
    void holesAreCirclesAndHiddenLinesAreDashedLayer();
    void cylinderSilhouette();
    void threeViewsEuropeanLayout();
    void sideBySideUsesOneLayerPerPart();
    void meshIsSkipped();
    void projectionSurvivesDxf();
    void parallelMatchesGlobalHiddenLines();
    void resultDoesNotDependOnThreadCount();
    void progressAndCancel();

    void sixViewsEuropeanLayout();
    void sketchIsPlacedIn3D();
    void fitterRebuildsLinesArcsCircles();
    void fastModeGivesExactCirclesAndSizes();
    void fastModeHidesLikeExactMode();
    void fastModeHandlesInstancedParts();

    void filletBetweenTwoLines();
    void filletRadiusCanBeChangedOrRemoved();
    void chamferAtACorner();
    void revolveAProfile();

    void lineLengthKeepsTheProfileClosed();
    void lineAngleAndFixedEnd();
    void arcFollowsAMovedEndpoint();
    void arcRadiusKeepingEnds();
    void angleBetweenTwoLines();
    void polylineExplodesIntoLinesAndArcs();
    void dimensionLabels();
};

void TestProjection::standardViewsHaveTheRightSize() {
    const TopoDS_Shape box = BRepPrimAPI_MakeBox(100, 50, 10).Shape();
    Drawing top, front, left;
    QVERIFY(projectView(box, ProjView::Top, {}, top).ok);
    QVERIFY(projectView(box, ProjView::Front, {}, front).ok);
    QVERIFY(projectView(box, ProjView::Left, {}, left).ok);
    QVERIFY(std::abs(width(top) - 100) < 1e-6 && std::abs(height(top) - 50) < 1e-6);
    QVERIFY(std::abs(width(front) - 100) < 1e-6 && std::abs(height(front) - 10) < 1e-6);
    QVERIFY(std::abs(width(left) - 50) < 1e-6 && std::abs(height(left) - 10) < 1e-6);
    QCOMPARE(int(top.entities.size()), 4);
    // Vue de gauche : x = -Y, donc la pièce (Y de 0 à 50) occupe x de -50 à 0.
    QVERIFY(std::abs(boundsOf(left).xmin + 50) < 1e-6);
}

void TestProjection::observerIsOnTheRightSide() {
    // Plaque + plot sur le dessus : vu de dessus, le plot est visible ; vu de dessous, il est caché.
    const TopoDS_Shape part = BRepAlgoAPI_Fuse(BRepPrimAPI_MakeBox(100, 50, 10).Shape(),
                                               BRepPrimAPI_MakeBox(gp_Pnt(20, 20, 10), 10, 10, 10).Shape()).Shape();
    ProjOptions opt;
    opt.hiddenLines = true;
    Drawing top, bottom;
    QVERIFY(projectView(part, ProjView::Top, opt, top).ok);
    QVERIFY(projectView(part, ProjView::Bottom, opt, bottom).ok);
    QVERIFY2(hasVertical(top, 20, 20, 30, kVisibleLayer), "le plot doit être visible vu de dessus");
    // Vue de dessous : y = -Y, le plot (Y 20..30) est en y -30..-20, et seulement en arêtes cachées.
    QVERIFY2(hasVertical(bottom, 20, -30, -20, kHiddenLayer), "le plot doit être caché vu de dessous");
    QVERIFY(!hasVertical(bottom, 20, -30, -20, kVisibleLayer));
}

void TestProjection::holesAreCirclesAndHiddenLinesAreDashedLayer() {
    const TopoDS_Shape plate = BRepAlgoAPI_Cut(BRepPrimAPI_MakeBox(100, 50, 10).Shape(),
        BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(30, 25, -5), gp::DZ()), 5, 20).Shape()).Shape();
    Drawing top;
    QVERIFY(projectView(plate, ProjView::Top, {}, top).ok);
    bool circle = false;
    for (const auto& e : top.entities)
        if (e.kind == EntityKind::Circle && std::abs(e.radius - 5) < 1e-9 &&
            std::abs(e.center.x - 30) < 1e-9 && std::abs(e.center.y - 25) < 1e-9) circle = true;
    QVERIFY2(circle, "le trou doit devenir un CERCLE exact, pas une polyligne");

    ProjOptions opt;
    opt.hiddenLines = true;
    Drawing front;
    QVERIFY(projectView(plate, ProjView::Front, opt, front).ok);
    QVERIFY(hasVertical(front, 25, 0, 10, kHiddenLayer));   // génératrices du trou, cachées
    QVERIFY(hasVertical(front, 35, 0, 10, kHiddenLayer));
    Drawing frontNoHidden;
    QVERIFY(projectView(plate, ProjView::Front, {}, frontNoHidden).ok);
    QCOMPARE(countOn(frontNoHidden, kHiddenLayer), 0);
}

void TestProjection::cylinderSilhouette() {
    const TopoDS_Shape cyl = BRepPrimAPI_MakeCylinder(10, 40).Shape();
    Drawing front;
    QVERIFY(projectView(cyl, ProjView::Front, {}, front).ok);
    QVERIFY(std::abs(width(front) - 20) < 1e-6);
    QVERIFY(std::abs(height(front) - 40) < 1e-6);
    QVERIFY(hasVertical(front, -10, 0, 40, kVisibleLayer));   // silhouettes
    QVERIFY(hasVertical(front, 10, 0, 40, kVisibleLayer));
}

void TestProjection::threeViewsEuropeanLayout() {
    std::vector<NamedShape> parts = {{"Bloc", BRepPrimAPI_MakeBox(100, 50, 20).Shape()}};
    Drawing d;
    QVERIFY(projectParts(parts, ProjView::Front, ProjLayout::ThreeViews, {}, d).ok);
    // espacement auto = max(10, 15 % de 100) = 15
    QVERIFY2(std::abs(width(d) - (100 + 15 + 50)) < 1e-6, qPrintable(QString::number(width(d))));
    QVERIFY(std::abs(height(d) - (20 + 15 + 50)) < 1e-6);
    // Vue de face en haut à gauche (y de 65 à 85), dessus dessous elle (y de 0 à 50), gauche à droite.
    QVERIFY(hasVertical(d, 0, 65, 85, kVisibleLayer));
    QVERIFY(hasVertical(d, 0, 0, 50, kVisibleLayer));
    QVERIFY(hasVertical(d, 165, 65, 85, kVisibleLayer));
}

void TestProjection::sideBySideUsesOneLayerPerPart() {
    std::vector<NamedShape> parts = {{"Platine percée", BRepPrimAPI_MakeBox(100, 50, 10).Shape()},
                                     {"Axe Ø19", BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(500, 0, 0), gp::DZ()), 9.5, 40).Shape()}};
    ProjOptions opt;
    opt.gap = 20;
    Drawing d;
    QVERIFY(projectParts(parts, ProjView::Top, ProjLayout::SideBySide, opt, d).ok);
    QCOMPARE(dxfLayerName("Platine percée"), std::string("PLATINE_PERCEE"));
    QCOMPARE(dxfLayerName("Axe Ø19"), std::string("AXE_D19"));
    QCOMPARE(countOn(d, "PLATINE_PERCEE"), 4);
    QVERIFY(countOn(d, "AXE_D19") >= 1);
    // Pièces rangées de gauche à droite, calées en bas : 100 + 20 + 19 = 139 de large, 50 de haut
    QVERIFY(std::abs(width(d) - 139) < 1e-6);
    QVERIFY(std::abs(boundsOf(d).ymin) < 1e-6);
}

void TestProjection::meshIsSkipped() {
    // Une face portant seulement un maillage (comme un STL importé)
    Handle(Poly_Triangulation) tri = new Poly_Triangulation(3, 1, false);
    tri->SetNode(1, gp_Pnt(0, 0, 0)); tri->SetNode(2, gp_Pnt(10, 0, 0)); tri->SetNode(3, gp_Pnt(0, 10, 0));
    tri->SetTriangle(1, Poly_Triangle(1, 2, 3));
    TopoDS_Face mesh;
    BRep_Builder().MakeFace(mesh, tri);
    std::vector<NamedShape> parts = {{"Maillage", mesh}, {"Bloc", BRepPrimAPI_MakeBox(10, 10, 10).Shape()}};
    ProjReport rep;
    Drawing d;
    QVERIFY(projectParts(parts, ProjView::Top, ProjLayout::Together, {}, d, &rep).ok);
    QCOMPARE(int(rep.skipped.size()), 1);
    QCOMPARE(QString::fromStdString(rep.skipped[0]), QStringLiteral("Maillage"));
}

void TestProjection::projectionSurvivesDxf() {
    const TopoDS_Shape plate = BRepAlgoAPI_Cut(BRepPrimAPI_MakeBox(100, 50, 10).Shape(),
        BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(30, 25, -5), gp::DZ()), 5, 20).Shape()).Shape();
    ProjOptions opt;
    opt.hiddenLines = true;
    Drawing d;
    QVERIFY(projectParts({{"Plaque", plate}}, ProjView::Front, ProjLayout::ThreeViews, opt, d).ok);
    QTemporaryDir dir;
    const std::string path = (dir.path() + "/plan.dxf").toStdString();
    QVERIFY(writeDxf(path, d).ok);
    Drawing back;
    DxfReport rep;
    QVERIFY(readDxf(path, back, rep).ok);
    QCOMPARE(back.entities.size(), d.entities.size());
    QCOMPARE(countOn(back, kHiddenLayer), countOn(d, kHiddenLayer));
    QVERIFY(countOn(back, kHiddenLayer) > 0);
    QFile f(QString::fromStdString(path));
    QVERIFY(f.open(QIODevice::ReadOnly));
    QVERIFY(f.readAll().contains("DASHED"));   // type de ligne pointillé déclaré pour le calque CACHE
}

void TestProjection::parallelMatchesGlobalHiddenLines() {
    const auto parts = overlappingAssembly(0);
    for (ProjView v : {ProjView::Top, ProjView::Front, ProjView::Right}) {
        ProjOptions opt;
        opt.hiddenLines = true;
        opt.tangentEdges = false;
        Drawing d;
        QVERIFY(projectParts(parts, v, ProjLayout::Together, opt, d).ok);
        // Référence : calcul global d'OpenCASCADE, toutes les pièces ensemble.
        Handle(HLRBRep_Algo) g = new HLRBRep_Algo();
        for (const auto& p : parts) g->Add(p.shape);
        g->Projector(HLRAlgo_Projector(gp_Ax2(gp::Origin(), gp_Dir(viewFrame(v).nx, viewFrame(v).ny, viewFrame(v).nz),
                                              gp_Dir(viewFrame(v).xx, viewFrame(v).xy, viewFrame(v).xz))));
        g->Update();
        g->Hide();
        HLRBRep_HLRToShape h(g);
        const double vis = edgesLength(h.VCompound()) + edgesLength(h.OutLineVCompound());
        const double hid = edgesLength(h.HCompound()) + edgesLength(h.OutLineHCompound());
        QVERIFY2(std::abs(layerLength(d, kVisibleLayer) - vis) < 1e-3,
                 qPrintable(QString("vue %1 : visible %2 / %3").arg(viewName(v)).arg(layerLength(d, kVisibleLayer)).arg(vis)));
        QVERIFY2(std::abs(layerLength(d, kHiddenLayer) - hid) < 1e-3,
                 qPrintable(QString("vue %1 : caché %2 / %3").arg(viewName(v)).arg(layerLength(d, kHiddenLayer)).arg(hid)));
    }
}

void TestProjection::resultDoesNotDependOnThreadCount() {
    const auto parts = overlappingAssembly(30);
    ProjOptions opt;
    opt.hiddenLines = true;
    Drawing one, many;
    ProjControl c1, c8;
    c1.threads = 1;
    c8.threads = 64;   // beaucoup de cœurs : force le calcul pièce par pièce, qui doit donner le même résultat
    QVERIFY(projectParts(parts, ProjView::Front, ProjLayout::ThreeViews, opt, one, nullptr, &c1).ok);
    QVERIFY(projectParts(parts, ProjView::Front, ProjLayout::ThreeViews, opt, many, nullptr, &c8).ok);
    QCOMPARE(many.entities.size(), one.entities.size());
    QVERIFY(std::abs(layerLength(many, kVisibleLayer) - layerLength(one, kVisibleLayer)) < 1e-6);
    QVERIFY(std::abs(layerLength(many, kHiddenLayer) - layerLength(one, kHiddenLayer)) < 1e-6);
}

void TestProjection::progressAndCancel() {
    const auto parts = overlappingAssembly(10);
    std::atomic_int last{-1}, total{-1}, calls{0};
    ProjControl c;
    // Appelé depuis plusieurs threads : maximum atomique (un « if (d > last) last = d » peut perdre la plus grande valeur).
    c.progress = [&](int d, int t) {
        ++calls;
        int prev = last.load();
        while (d > prev && !last.compare_exchange_weak(prev, d)) {}
        total = t;
    };
    Drawing d;
    QVERIFY(projectParts(parts, ProjView::Front, ProjLayout::ThreeViews, {}, d, nullptr, &c).ok);
    QCOMPARE(total.load(), 3 * 14);          // 3 vues x 14 pièces
    QCOMPARE(last.load(), total.load());     // la progression atteint 100 %
    QCOMPARE(calls.load(), total.load() + 1);
    std::atomic_bool cancel{true};
    ProjControl cc;
    cc.cancel = &cancel;
    const IoResult r = projectParts(parts, ProjView::Top, ProjLayout::Together, {}, d, nullptr, &cc);
    QVERIFY(!r.ok);
    QVERIFY(QString::fromStdString(r.message).contains("annulée"));
}

void TestProjection::sixViewsEuropeanLayout() {
    // Bloc 100 (X) x 50 (Y) x 20 (Z), espacement fixé à 10
    ProjOptions opt;
    opt.gap = 10;
    Drawing d;
    QVERIFY(projectParts({{"Bloc", BRepPrimAPI_MakeBox(100, 50, 20).Shape()}}, ProjView::Front, ProjLayout::SixViews, opt, d).ok);
    // Largeur : droite (50) + face (100) + gauche (50) + arrière (100) + 3 espaces ; hauteur : dessous (50) + face (20) + dessus (50) + 2 espaces
    QVERIFY2(std::abs(width(d) - (50 + 100 + 50 + 100 + 30)) < 1e-6, qPrintable(QString::number(width(d))));
    QVERIFY2(std::abs(height(d) - (50 + 20 + 50 + 20)) < 1e-6, qPrintable(QString::number(height(d))));
    // Vue de face entre x = 60 et 160, y = 60 à 80 ; vue arrière à l'extrême droite (x = 230 à 330)
    QVERIFY(hasVertical(d, 60, 60, 80, kVisibleLayer));
    QVERIFY(hasVertical(d, 330, 60, 80, kVisibleLayer));
}

void TestProjection::sketchIsPlacedIn3D() {
    Drawing d = rectangle(40, 20);
    Entity2D c;
    c.kind = EntityKind::Circle; c.center = {20, 10}; c.radius = 5;
    d.entities.push_back(c);
    Entity2D hidden;
    hidden.a = {0, 0}; hidden.b = {5, 5}; hidden.layer = kHiddenLayer;
    d.entities.push_back(hidden);
    // Esquisse sur le plan de face (XZ) : tout doit être à Y = 0, de X 0..40 et Z 0..20.
    const TopoDS_Shape edges = drawingToEdges(d, frameOf(SketchPlane::XZ));
    int n = 0;
    for (TopExp_Explorer ex(edges, TopAbs_EDGE); ex.More(); ex.Next()) ++n;
    QCOMPARE(n, 5);   // 4 côtés + cercle, arête cachée ignorée
    Bnd_Box b;
    BRepBndLib::AddOptimal(edges, b, false, false);
    double x0, y0, z0, x1, y1, z1;
    b.Get(x0, y0, z0, x1, y1, z1);
    QVERIFY(std::abs(x0) < 1e-6 && std::abs(x1 - 40) < 1e-6);
    QVERIFY(std::abs(y0) < 1e-6 && std::abs(y1) < 1e-6);
    QVERIFY(std::abs(z0) < 1e-6 && std::abs(z1 - 20) < 1e-6);
}

void TestProjection::fitterRebuildsLinesArcsCircles() {
    auto kinds = [](const std::vector<Entity2D>& es, EntityKind k) {
        int n = 0;
        for (const auto& e : es) if (e.kind == k) ++n;
        return n;
    };
    // Rectangle (coins vifs) : 4 droites
    auto rect = fitPolyline({{0, 0}, {50, 0}, {50, 20}, {0, 20}, {0, 0}}, true, 1e-4, 1e-3, "C");
    QCOMPARE(int(rect.size()), 4);
    QCOMPARE(kinds(rect, EntityKind::Line), 4);
    // Cercle discrétisé (36 points exactement sur le cercle) : un CERCLE exact
    std::vector<Vec2> circ;
    for (int i = 0; i < 36; ++i) circ.push_back({7 + 4 * std::cos(i * 10 * 3.14159265358979323846 / 180), 3 + 4 * std::sin(i * 10 * 3.14159265358979323846 / 180)});
    auto c = fitPolyline(circ, true, 1e-4, 1e-3, "C");
    QCOMPARE(int(c.size()), 1);
    QCOMPARE(int(c[0].kind), int(EntityKind::Circle));
    QVERIFY(std::abs(c[0].radius - 4) < 1e-9 && std::abs(c[0].center.x - 7) < 1e-9);
    // Oblong : droite, demi-cercle, droite, demi-cercle
    std::vector<Vec2> slot = {{0, 0}, {40, 0}};
    for (int i = 1; i < 18; ++i) slot.push_back({40 + 10 * std::sin(i * 10 * 3.14159265358979323846 / 180), 10 - 10 * std::cos(i * 10 * 3.14159265358979323846 / 180)});
    slot.push_back({40, 20});
    slot.push_back({0, 20});
    for (int i = 1; i < 18; ++i) slot.push_back({-10 * std::sin(i * 10 * 3.14159265358979323846 / 180), 10 + 10 * std::cos(i * 10 * 3.14159265358979323846 / 180)});
    slot.push_back({0, 0});
    auto o = fitPolyline(slot, true, 1e-4, 1e-3, "C");
    QCOMPARE(kinds(o, EntityKind::Line), 2);
    QCOMPARE(kinds(o, EntityKind::Arc), 2);
    for (const auto& e : o) if (e.kind == EntityKind::Arc) QVERIFY(std::abs(e.radius - 10) < 1e-9);
    Drawing od;
    od.entities = o;
    QVERIFY(closesIntoOneProfile(od));
    // Courbe ondulée : ni droite ni arc -> polyligne
    std::vector<Vec2> wave;
    for (int i = 0; i <= 40; ++i) wave.push_back({i * 1.0, 3 * std::sin(i * 0.3)});
    auto w = fitPolyline(wave, false, 1e-4, 1e-3, "C");
    QVERIFY(kinds(w, EntityKind::Polyline) >= 1);
    // Chaînage de segments en vrac et à l'envers
    auto chains = chainSegments({{{10, 0}, {10, 5}}, {{0, 0}, {10, 0}}, {{0, 5}, {0, 0}}, {{10, 5}, {0, 5}}}, 1e-6);
    QCOMPARE(int(chains.size()), 1);
    QVERIFY(chains[0].closed);
}

void TestProjection::fastModeGivesExactCirclesAndSizes() {
    ProjOptions fast;
    fast.exact = false;
    const TopoDS_Shape plate = BRepAlgoAPI_Cut(BRepPrimAPI_MakeBox(100, 50, 10).Shape(),
        BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(30, 25, -5), gp::DZ()), 5, 20).Shape()).Shape();
    Drawing top, front;
    QVERIFY(projectView(plate, ProjView::Top, fast, top).ok);
    QVERIFY(projectView(plate, ProjView::Front, fast, front).ok);
    QVERIFY(std::abs(width(top) - 100) < 1e-6 && std::abs(height(top) - 50) < 1e-6);
    QVERIFY(std::abs(width(front) - 100) < 1e-6 && std::abs(height(front) - 10) < 1e-6);
    bool circle = false;
    for (const auto& e : top.entities)
        if (e.kind == EntityKind::Circle && std::abs(e.radius - 5) < 1e-6 &&
            std::abs(e.center.x - 30) < 1e-6 && std::abs(e.center.y - 25) < 1e-6) circle = true;
    QVERIFY2(circle, "le trou doit être reconstruit en cercle exact");
    int lines = 0;
    for (const auto& e : top.entities) if (e.kind == EntityKind::Line) ++lines;
    QCOMPARE(lines, 4);   // le contour reste 4 droites, pas une poussière de segments
    // Cylindre vu de face : silhouettes droites exactes
    Drawing cyl;
    QVERIFY(projectView(BRepPrimAPI_MakeCylinder(10, 40).Shape(), ProjView::Front, fast, cyl).ok);
    QVERIFY(hasVertical(cyl, -10, 0, 40, kVisibleLayer) && hasVertical(cyl, 10, 0, 40, kVisibleLayer));
    // 3 vues : même encombrement qu'en mode exact
    Drawing three;
    QVERIFY(projectParts({{"Bloc", BRepPrimAPI_MakeBox(100, 50, 20).Shape()}}, ProjView::Front, ProjLayout::ThreeViews, fast, three).ok);
    QVERIFY(std::abs(width(three) - 165) < 1e-6 && std::abs(height(three) - 85) < 1e-6);
}

void TestProjection::fastModeHidesLikeExactMode() {
    const auto parts = overlappingAssembly(0);
    for (ProjView v : {ProjView::Top, ProjView::Front}) {
        ProjOptions exact, fast;
        exact.hiddenLines = fast.hiddenLines = true;
        fast.exact = false;
        Drawing de, df;
        QVERIFY(projectParts(parts, v, ProjLayout::Together, exact, de).ok);
        QVERIFY(projectParts(parts, v, ProjLayout::Together, fast, df).ok);
        const double ve = layerLength(de, kVisibleLayer), vf = layerLength(df, kVisibleLayer);
        const double he = layerLength(de, kHiddenLayer), hf = layerLength(df, kHiddenLayer);
        QVERIFY2(std::abs(ve - vf) < 0.01 * ve, qPrintable(QString("vue %1 visible exact %2 rapide %3").arg(viewName(v)).arg(ve).arg(vf)));
        QVERIFY2(std::abs(he - hf) < 0.01 * std::max(he, 1.0), qPrintable(QString("vue %1 caché exact %2 rapide %3").arg(viewName(v)).arg(he).arg(hf)));
    }
    // plot sur plaque : visible vu de dessus, caché vu de dessous
    const TopoDS_Shape part = BRepAlgoAPI_Fuse(BRepPrimAPI_MakeBox(100, 50, 10).Shape(),
                                               BRepPrimAPI_MakeBox(gp_Pnt(20, 20, 10), 10, 10, 10).Shape()).Shape();
    ProjOptions fast;
    fast.exact = false;
    fast.hiddenLines = true;
    Drawing top, bottom;
    QVERIFY(projectView(part, ProjView::Top, fast, top).ok);
    QVERIFY(projectView(part, ProjView::Bottom, fast, bottom).ok);
    QVERIFY(hasVertical(top, 20, 20, 30, kVisibleLayer));
    QVERIFY(hasVertical(bottom, 20, -30, -20, kHiddenLayer));
}

void TestProjection::fastModeHandlesInstancedParts() {
    // La même géométrie placée 6 fois (comme une vis dans un assemblage) : maillage parallèle sans conflit.
    const TopoDS_Shape screw = BRepPrimAPI_MakeCylinder(3, 20).Shape();
    std::vector<NamedShape> parts;
    for (int i = 0; i < 6; ++i) {
        gp_Trsf t;
        t.SetTranslation(gp_Vec(i * 15.0, 0, 0));
        parts.push_back({"Vis", screw.Moved(TopLoc_Location(t))});
    }
    ProjOptions fast;
    fast.exact = false;
    ProjControl c;
    c.threads = 6;
    Drawing d;
    QVERIFY(projectParts(parts, ProjView::Top, ProjLayout::Together, fast, d, nullptr, &c).ok);
    int circles = 0;
    for (const auto& e : d.entities) if (e.kind == EntityKind::Circle && std::abs(e.radius - 3) < 1e-6) ++circles;
    QCOMPARE(circles, 6);
}

void TestProjection::filletBetweenTwoLines() {
    Drawing d = rectangle(100, 50);
    int arc = -1;
    QVERIFY(filletAtCorner(d, {0.5, 0.3}, 2.0, 10, &arc).ok);   // clic près du coin (0, 0)
    QCOMPARE(int(d.entities.size()), 5);
    QVERIFY(arc >= 0);
    const Entity2D& a = d.entities[size_t(arc)];
    QCOMPARE(int(a.kind), int(EntityKind::Arc));
    QVERIFY(std::abs(a.radius - 10) < 1e-9);
    QVERIFY(std::hypot(a.center.x - 10, a.center.y - 10) < 1e-9);
    QVERIFY(std::abs(arcSweepDeg(a) - 90) < 1e-9);
    QVERIFY(isFillet(d, size_t(arc)));
    QVERIFY(findLine(d, {10, 0}, {100, 0}) >= 0);   // les lignes s'arrêtent aux points de tangence
    QVERIFY(findLine(d, {0, 10}, {0, 50}) >= 0);
    QVERIFY(closesIntoOneProfile(d));
    // Aire du rectangle à coin arrondi : 5000 - (1 - π/4) x 100
    ProfileResult p;
    QVERIFY(buildProfile(d, p).ok);
    TopoDS_Shape solid;
    QVERIFY(extrude(p, 1.0, solid).ok);
    GProp_GProps g;
    BRepGProp::VolumeProperties(solid, g);
    QVERIFY2(std::abs(g.Mass() - (5000 - (1 - 3.14159265358979323846 / 4) * 100)) < 1e-6, qPrintable(QString::number(g.Mass(), 'f', 6)));
    // Rayon trop grand : message avec le maximum, dessin inchangé
    Drawing d2 = rectangle(100, 50);
    const IoResult r = filletAtCorner(d2, {100, 50}, 1.0, 60);
    QVERIFY(!r.ok);
    QVERIFY(QString::fromStdString(r.message).contains("50.000"));
    QCOMPARE(int(d2.entities.size()), 4);
    // Coin non anguleux (angle de 120°) : congé tangent quand même
    Drawing tri;
    Entity2D l1, l2;
    l1.a = {0, 0}; l1.b = {50, 0};
    l2.a = {0, 0}; l2.b = {50 * std::cos(2.0943951023931953), 50 * std::sin(2.0943951023931953)};
    tri.entities = {l1, l2};
    QVERIFY(filletLines(tri, 0, 1, 5, &arc).ok);
    QVERIFY(isFillet(tri, size_t(arc)));
    QVERIFY(std::abs(arcSweepDeg(tri.entities[size_t(arc)]) - 60) < 1e-9);
}

void TestProjection::filletRadiusCanBeChangedOrRemoved() {
    Drawing d = rectangle(100, 50);
    int arc = -1;
    QVERIFY(filletAtCorner(d, {100, 50}, 1.0, 5, &arc).ok);
    QVERIFY(setFilletRadius(d, size_t(arc), 20).ok);
    int arcs = 0;
    for (size_t k = 0; k < d.entities.size(); ++k)
        if (d.entities[k].kind == EntityKind::Arc) {
            ++arcs;
            QVERIFY(std::abs(d.entities[k].radius - 20) < 1e-9);
            QVERIFY(std::hypot(d.entities[k].center.x - 80, d.entities[k].center.y - 30) < 1e-9);
            QVERIFY(isFillet(d, k));
            arc = int(k);
        }
    QCOMPARE(arcs, 1);
    QVERIFY(closesIntoOneProfile(d));
    QVERIFY(!setFilletRadius(d, size_t(arc), 80).ok);   // trop grand : refusé, congé conservé
    QCOMPARE(int(d.entities.size()), 5);
    QVERIFY(setFilletRadius(d, size_t(arc), 0).ok);     // 0 : coin vif rétabli
    QCOMPARE(int(d.entities.size()), 4);
    QVERIFY(findLine(d, {100, 0}, {100, 50}) >= 0 && findLine(d, {0, 50}, {100, 50}) >= 0);
}

void TestProjection::chamferAtACorner() {
    Drawing d = rectangle(100, 50);
    QVERIFY(chamferAtCorner(d, {0, 0}, 1.0, 5).ok);
    QCOMPARE(int(d.entities.size()), 5);
    QVERIFY(findLine(d, {5, 0}, {0, 5}) >= 0);
    QVERIFY(closesIntoOneProfile(d));
    QVERIFY(!chamferAtCorner(d, {100, 50}, 1.0, 60).ok);
}

void TestProjection::revolveAProfile() {
    // Rectangle 10 x 30 collé à l'axe Y : cylindre R10 x 30 en révolution complète
    Drawing d;
    d.entities = rectangleLines({0, 0}, {10, 30});
    ProfileResult p;
    QVERIFY(buildProfile(d, p).ok);
    TopoDS_Shape s;
    QVERIFY(revolve(p, {0, 0}, {0, 1}, 360, s).ok);
    GProp_GProps g;
    BRepGProp::VolumeProperties(s, g);
    QVERIFY2(std::abs(g.Mass() - 3.14159265358979323846 * 100 * 30) < 1e-6, qPrintable(QString::number(g.Mass(), 'f', 6)));
    // Demi-tour : moitié du volume
    QVERIFY(revolve(p, {0, 0}, {0, 1}, 180, s).ok);
    BRepGProp::VolumeProperties(s, g);
    QVERIFY(std::abs(g.Mass() - 3.14159265358979323846 * 100 * 30 / 2) < 1e-6);
    // Rectangle décalé (5 à 10 de l'axe) : tube
    d.entities = rectangleLines({5, 0}, {10, 30});
    QVERIFY(buildProfile(d, p).ok);
    QVERIFY(revolve(p, {0, 0}, {0, 1}, 360, s).ok);
    BRepGProp::VolumeProperties(s, g);
    QVERIFY(std::abs(g.Mass() - 3.14159265358979323846 * (100 - 25) * 30) < 1e-6);
    // Profil qui traverse l'axe : refusé
    d.entities = rectangleLines({-5, 0}, {10, 30});
    QVERIFY(buildProfile(d, p).ok);
    QVERIFY(!revolve(p, {0, 0}, {0, 1}, 360, s).ok);
}

void TestProjection::lineLengthKeepsTheProfileClosed() {
    Drawing d = rectangle(100, 50);
    const int bottom = findLine(d, {0, 0}, {100, 0});
    QVERIFY(bottom >= 0);
    const bool startIsOrigin = std::hypot(d.entities[bottom].a.x, d.entities[bottom].a.y) < 1e-9;
    QVERIFY(setLineLength(d, size_t(bottom), 120, startIsOrigin ? FixedEnd::Start : FixedEnd::End).ok);
    QVERIFY(std::abs(lineLength(d.entities[bottom]) - 120) < 1e-9);
    QVERIFY(findLine(d, {120, 0}, {100, 50}) >= 0);   // le côté droit a suivi
    QVERIFY(closesIntoOneProfile(d));
    QVERIFY(!setLineLength(d, size_t(bottom), 0).ok);
}

void TestProjection::lineAngleAndFixedEnd() {
    Drawing d;
    Entity2D l;
    l.a = {0, 0}; l.b = {10, 0};
    d.entities.push_back(l);
    QVERIFY(setLineAngle(d, 0, 90, FixedEnd::Start).ok);
    QVERIFY(std::abs(d.entities[0].b.x) < 1e-9 && std::abs(d.entities[0].b.y - 10) < 1e-9);
    QVERIFY(std::abs(lineAngleDeg(d.entities[0]) - 90) < 1e-9);
    QVERIFY(setLineAngle(d, 0, 0, FixedEnd::End).ok);   // l'arrivée (0,10) reste en place
    QVERIFY(std::abs(d.entities[0].a.x + 10) < 1e-9 && std::abs(d.entities[0].a.y - 10) < 1e-9);
}

void TestProjection::arcFollowsAMovedEndpoint() {
    Drawing d;
    Entity2D l;
    l.a = {0, 0}; l.b = {10, 0};
    Entity2D a;
    a.kind = EntityKind::Arc; a.center = {10, 5}; a.radius = 5; a.startDeg = 270; a.endDeg = 90;   // demi-cercle
    d.entities = {l, a};
    QVERIFY(setLineLength(d, 0, 12).ok);
    const Entity2D& na = d.entities[1];
    const Vec2 s = arcStart(na), e = arcEnd(na);
    QVERIFY(std::hypot(s.x - 12, s.y) < 1e-9);          // l'arc part maintenant du nouveau bout de ligne
    QVERIFY(std::hypot(e.x - 10, e.y - 10) < 1e-9);     // son autre extrémité n'a pas bougé
    QVERIFY(std::abs(arcSweepDeg(na) - 180) < 1e-9);    // ouverture conservée
}

void TestProjection::arcRadiusKeepingEnds() {
    Drawing d;
    Entity2D a;
    a.kind = EntityKind::Arc; a.center = {0, 0}; a.radius = 10; a.startDeg = 0; a.endDeg = 90;
    d.entities = {a};
    QVERIFY(setArcRadiusKeepEnds(d, 0, 20).ok);
    const Entity2D& na = d.entities[0];
    QVERIFY(std::abs(na.radius - 20) < 1e-9);
    QVERIFY(std::hypot(arcStart(na).x - 10, arcStart(na).y) < 1e-9);
    QVERIFY(std::hypot(arcEnd(na).x, arcEnd(na).y - 10) < 1e-9);
    QVERIFY(!setArcRadiusKeepEnds(d, 0, 5).ok);   // plus petit que la demi-corde (7,07)
    // Changer le rayon en gardant le centre : la ligne raccordée suit
    Entity2D l;
    l.a = {10, 0}; l.b = {10, -30};
    Drawing d2;
    d2.entities = {a, l};
    QVERIFY(setArc(d2, 0, {0, 0}, 15, 0, 90).ok);
    QVERIFY(std::hypot(d2.entities[1].a.x - 15, d2.entities[1].a.y) < 1e-9);
}

void TestProjection::angleBetweenTwoLines() {
    Drawing d = rectangle(100, 50);
    const int bottom = findLine(d, {0, 0}, {100, 0});
    const int left = findLine(d, {0, 0}, {0, 50});
    QVERIFY(bottom >= 0 && left >= 0);
    std::optional<double> ang = angleBetweenLines(d, size_t(bottom), size_t(left));
    QVERIFY(ang && std::abs(*ang - 90) < 1e-9);
    QVERIFY(setAngleBetweenLines(d, size_t(bottom), size_t(left), 60).ok);
    ang = angleBetweenLines(d, size_t(bottom), size_t(left));
    QVERIFY(ang && std::abs(*ang - 60) < 1e-9);
    QVERIFY(std::abs(lineLength(d.entities[left]) - 50) < 1e-9);   // longueur conservée
    QVERIFY(closesIntoOneProfile(d));                              // le haut a suivi
    // Le bas et le côté droit (100,0)-(100,50) n'ont pas bougé ; le bas et le côté droit se touchent,
    // mais le côté gauche et le côté droit, non : pas d'angle.
    const int right = findLine(d, {100, 0}, {100, 50});
    QVERIFY(right >= 0);
    QVERIFY(!angleBetweenLines(d, size_t(left), size_t(right)).has_value());
}

void TestProjection::polylineExplodesIntoLinesAndArcs() {
    // Oblong : deux droites et deux demi-cercles (bulge 1)
    Drawing d;
    Entity2D p;
    p.kind = EntityKind::Polyline;
    p.points = {{0, 0}, {40, 0}, {40, 20}, {0, 20}};
    p.bulges = {0, 1, 0, 1};
    p.closed = true;
    d.entities = {p};
    QVERIFY(explodePolyline(d, 0).ok);
    QCOMPARE(int(d.entities.size()), 4);
    int arcs = 0;
    for (const auto& e : d.entities)
        if (e.kind == EntityKind::Arc) { ++arcs; QVERIFY(std::abs(e.radius - 10) < 1e-9); }
    QCOMPARE(arcs, 2);
    QVERIFY(closesIntoOneProfile(d));
}

void TestProjection::dimensionLabels() {
    Drawing d = rectangle(100, 50);
    Entity2D c;
    c.kind = EntityKind::Circle; c.center = {50, 25}; c.radius = 5;
    d.entities.push_back(c);
    const auto labels = sketchDimensions(d, 2.0);
    int lengths = 0, angles = 0, diam = 0;
    for (const auto& l : labels) {
        if (l.kind == SketchDimLabel::Kind::Length) ++lengths;
        if (l.kind == SketchDimLabel::Kind::Angle) { ++angles; QCOMPARE(QString::fromStdString(l.text), QStringLiteral("90.0°")); }
        if (l.kind == SketchDimLabel::Kind::Diameter) { ++diam; QCOMPARE(QString::fromStdString(l.text), QStringLiteral("Ø 10.00")); }
    }
    QCOMPARE(lengths, 4);
    QCOMPARE(angles, 4);
    QCOMPARE(diam, 1);
}

QTEST_GUILESS_MAIN(TestProjection)
#include "test_projection.moc"
