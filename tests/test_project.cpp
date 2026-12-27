#include <QtTest>
#include <cmath>
#include "geom/SketchSolver.h"
#include "geom/Feature.h"
#include <QTemporaryDir>
#include <cmath>

#include <BRepBndLib.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <Bnd_Box.hxx>
#include <gp_Trsf.hxx>
#include <TopLoc_Location.hxx>

#include "geom/ShapeProps.h"
#include "geom/Document.h"
#include "geom/ShapeIO.h"
#include "project/Project.h"

using namespace cao;

namespace {

geom::Part part(const std::string& name, const TopoDS_Shape& s, bool visible = true, const std::string& mat = {}) {
    geom::Part p;
    p.name = name;
    p.shape = s;
    p.visible = visible;
    p.material = mat;
    return p;
}

TopoDS_Shape moved(const TopoDS_Shape& s, double x, double y, double z) {
    gp_Trsf t;
    t.SetTranslation(gp_Vec(x, y, z));
    return s.Moved(TopLoc_Location(t));
}

double xmin(const TopoDS_Shape& s) {
    Bnd_Box b;
    BRepBndLib::Add(s, b);
    double x0, y0, z0, x1, y1, z1;
    b.Get(x0, y0, z0, x1, y1, z1);
    return x0;
}

project::ProjectData roundTrip(const project::ProjectData& in) {
    project::ProjectData out;
    const project::ProjectResult r = project::projectFromJson(project::projectToJson(in, QStringLiteral("test")), out);
    if (!r.ok) qWarning("%s", qPrintable(r.message));
    return out;
}

} // namespace

class TestProject : public QObject {
    Q_OBJECT
private slots:
    void partsKeepNamesVisibilityMaterialAndGeometry();
    void instancesStayShared();
    void drawingAndEmptyGroupsAreRestored();
    void assemblyTreeIsSaved();
    void stepProjectStepKeepsTree();
    void sketchIsRestored();
    void sketchConstraintsAreRestored();
    void historyIsRestored();
    void shellPatternsMirrorAreRestored();
    void sheetMetalIsRestored();
    void componentPatternsAreRestored();
    void emptyProject();
    void fileOnDiskWithAccents();
    void invalidFilesAreRejected();
};

void TestProject::partsKeepNamesVisibilityMaterialAndGeometry() {
    project::ProjectData in;
    in.parts.push_back(part("Boîte « été » Ø20", BRepPrimAPI_MakeBox(10, 20, 30).Shape(), false, "Acier S235"));
    in.parts.push_back(part("Cylindre", moved(BRepPrimAPI_MakeCylinder(5, 40).Shape(), 100, 0, 0)));
    in.parts.push_back(part("Vide", TopoDS_Shape()));
    in.parts[0].color = 0x04a0ff;
    const project::ProjectData out = roundTrip(in);
    QCOMPARE(out.parts[0].color, 0x04a0ff);   // couleur relue (« #04a0ff »)
    QCOMPARE(out.parts[1].color, -1);         // pas de couleur : défaut
    QCOMPARE(int(out.parts.size()), 3);
    QCOMPARE(QString::fromStdString(out.parts[0].name), QStringLiteral("Boîte « été » Ø20"));
    QCOMPARE(out.parts[0].visible, false);
    QCOMPARE(QString::fromStdString(out.parts[0].material), QStringLiteral("Acier S235"));
    QCOMPARE(QString::fromStdString(out.parts[1].name), QStringLiteral("Cylindre"));
    QVERIFY(out.parts[1].visible);
    QVERIFY(out.parts[1].material.empty());
    QVERIFY(std::abs(geom::computeProps(out.parts[0].shape).volume - 6000) < 1e-6);
    const double vCyl = 3.14159265358979323846 * 25 * 40;
    QVERIFY(std::abs(geom::computeProps(out.parts[1].shape).volume - vCyl) < 1e-6);
    QVERIFY(std::abs(xmin(out.parts[1].shape) - 95) < 1e-6);   // position (location) conservée
    QCOMPARE(geom::computeProps(out.parts[2].shape).solidCount, 0);
}

void TestProject::instancesStayShared() {
    // Deux instances de la même pièce (même géométrie, deux positions) : toujours partagées après relecture.
    const TopoDS_Shape box = BRepPrimAPI_MakeBox(5, 5, 5).Shape();
    project::ProjectData in;
    in.parts.push_back(part("Vis (1)", moved(box, 0, 0, 0)));
    in.parts.push_back(part("Vis (2)", moved(box, 50, 0, 0)));
    const project::ProjectData out = roundTrip(in);
    QCOMPARE(int(out.parts.size()), 2);
    QVERIFY(out.parts[0].shape.IsPartner(out.parts[1].shape));
    QVERIFY(std::abs(xmin(out.parts[1].shape) - xmin(out.parts[0].shape) - 50) < 1e-6);
}

void TestProject::assemblyTreeIsSaved() {
    // Sous-ensembles et pièce-type (bêta 0.8) : relus tels quels ; format 9 seulement s'il y a des sous-ensembles.
    const TopoDS_Shape vis = BRepPrimAPI_MakeCylinder(3, 20).Shape();
    project::ProjectData in;
    in.parts.push_back(part("Plaque", BRepPrimAPI_MakeBox(100, 50, 10).Shape()));
    in.parts.push_back(part("Vis M6 (1)", moved(vis, 10, 10, 10)));
    in.parts.push_back(part("Vis M6 (2)", moved(vis, 90, 40, 10)));
    in.parts.push_back(part("Socle", BRepPrimAPI_MakeBox(200, 200, 20).Shape()));
    in.parts[0].assembly = in.parts[1].assembly = in.parts[2].assembly = {"Machine", "Bras « avant »"};
    in.parts[3].assembly = {"Machine"};
    in.parts[1].product = in.parts[2].product = "Vis M6";
    in.parts[3].product = "Socle";   // égal au nom : pas écrit
    const QByteArray json = project::projectToJson(in, QStringLiteral("test"));
    QVERIFY(json.contains("\"formatVersion\": 9"));
    QVERIFY(json.contains("\"assembly\""));
    QCOMPARE(json.count("\"product\""), 2);
    const project::ProjectData out = roundTrip(in);
    QCOMPARE(int(out.parts.size()), 4);
    for (size_t i = 0; i < 4; ++i) QCOMPARE(out.parts[i].assembly, in.parts[i].assembly);
    QCOMPARE(QString::fromStdString(out.parts[2].product), QStringLiteral("Vis M6"));
    QVERIFY(out.parts[1].shape.IsPartner(out.parts[2].shape));
    // Sans sous-ensemble : le format reste celui des versions précédentes (lisible par elles).
    for (auto& p : in.parts) p.assembly.clear();
    QVERIFY(!project::projectToJson(in, QStringLiteral("test")).contains("\"formatVersion\": 9"));
}

void TestProject::stepProjectStepKeepsTree() {
    // Chaîne complète : STEP d'assemblage -> pièces -> projet .vlcad sur disque -> relu -> STEP -> relu.
    QTemporaryDir dir;
    const TopoDS_Shape vis = BRepPrimAPI_MakeCylinder(3, 20).Shape();
    std::vector<geom::NamedShape> src = {
        {"Plaque", BRepPrimAPI_MakeBox(100, 50, 10).Shape(), {"Machine", "Bras"}, "Plaque"},
        {"Vis M6 (1)", moved(vis, 10, 10, 30), {"Machine", "Bras"}, "Vis M6"},
        {"Vis M6 (2)", moved(vis, 90, 40, 30), {"Machine", "Bras"}, "Vis M6"},
        {"Socle", BRepPrimAPI_MakeBox(200, 200, 20).Shape(), {"Machine"}, "Socle"},
        {"Capot", moved(BRepPrimAPI_MakeBox(50, 50, 5).Shape(), 0, 0, 100), {}, "Capot"},
    };
    const std::string step1 = (dir.path() + "/machine.step").toStdString();
    QVERIFY(geom::writeStepParts(step1, src).ok);
    std::vector<geom::NamedShape> read1;
    QVERIFY(geom::readStepParts(step1, read1).ok);
    geom::Document doc;
    for (const auto& ns : read1) {
        const int i = doc.add(ns.name, ns.shape);
        doc.setAssembly(i, ns.assembly);
        doc.setProduct(i, ns.product);
    }
    project::ProjectData pd;
    pd.parts = doc.parts();
    const QString file = dir.path() + "/machine.vlcad";
    QVERIFY(project::saveProject(file, pd, QStringLiteral("test")).ok);
    project::ProjectData loaded;
    QVERIFY(project::loadProject(file, loaded).ok);
    geom::Document doc2;
    for (const geom::Part& p : loaded.parts) {
        const int i = doc2.add(p.name, p.shape);
        doc2.setAssembly(i, p.assembly);
        doc2.setProduct(i, p.product);
    }
    const std::string step2 = (dir.path() + "/export.step").toStdString();
    QVERIFY(geom::writeStepParts(step2, doc2.namedShapes()).ok);
    std::vector<geom::NamedShape> read2;
    QVERIFY(geom::readStepParts(step2, read2).ok);
    QCOMPARE(int(read2.size()), 5);
    for (size_t i = 0; i < read2.size(); ++i) {
        QCOMPARE(QString::fromStdString(read2[i].name), QString::fromStdString(src[i].name));
        QCOMPARE(read2[i].assembly, src[i].assembly);
        QCOMPARE(QString::fromStdString(read2[i].product), QString::fromStdString(src[i].product));
        QVERIFY2(std::abs(xmin(read2[i].shape) - xmin(src[i].shape)) < 1e-6, read2[i].name.c_str());
        const geom::ShapeProps a = geom::computeProps(read2[i].shape), b = geom::computeProps(src[i].shape);
        QVERIFY(std::abs(a.volume - b.volume) < 1e-6 && std::abs(a.zmin - b.zmin) < 1e-6 && std::abs(a.ymin - b.ymin) < 1e-6);
    }
    QVERIFY(read2[1].shape.IsPartner(read2[2].shape));   // les deux vis restent deux exemplaires
}

void TestProject::sketchIsRestored() {
    project::ProjectData in;
    in.parts.push_back(part("Socle", BRepPrimAPI_MakeBox(100, 100, 10).Shape()));
    auto& sk = in.sketch;
    sk.exists = true;
    sk.label = "face de « Socle »";
    sk.onFace = true;
    sk.target = 0;
    sk.frame = {1.5, 2.5, 10, 0, 0, 1, 0, 1, 0};
    geom::Entity2D l;  l.kind = geom::EntityKind::Line; l.a = {0, 0}; l.b = {10.25, 0.1}; l.layer = "CONTOUR";
    geom::Entity2D c;  c.kind = geom::EntityKind::Circle; c.center = {5, 5}; c.radius = 2.5;
    geom::Entity2D a;  a.kind = geom::EntityKind::Arc; a.center = {1, 2}; a.radius = 3; a.startDeg = 30; a.endDeg = 300;
    geom::Entity2D p;  p.kind = geom::EntityKind::Polyline; p.closed = true;
    p.points = {{0, 0}, {20, 0}, {20, 10}}; p.bulges = {0, 0.41421356237309503, 0};
    sk.drawing.entities = {l, c, a, p};
    sk.reference.entities = {l};
    const project::ProjectData out = roundTrip(in);
    const auto& s = out.sketch;
    QVERIFY(s.exists);
    QCOMPARE(QString::fromStdString(s.label), QStringLiteral("face de « Socle »"));
    QVERIFY(s.onFace && s.placed);
    QCOMPARE(s.target, 0);
    QCOMPARE(s.frame.ox, 1.5); QCOMPARE(s.frame.oz, 10.0); QCOMPARE(s.frame.xy, 1.0);
    QCOMPARE(int(s.drawing.entities.size()), 4);
    QCOMPARE(int(s.reference.entities.size()), 1);
    const auto& e = s.drawing.entities;
    QCOMPARE(e[0].kind, geom::EntityKind::Line);
    QCOMPARE(e[0].b.x, 10.25); QCOMPARE(e[0].b.y, 0.1);   // valeurs exactes (aller-retour JSON sans perte)
    QCOMPARE(QString::fromStdString(e[0].layer), QStringLiteral("CONTOUR"));
    QCOMPARE(e[1].kind, geom::EntityKind::Circle); QCOMPARE(e[1].radius, 2.5);
    QCOMPARE(e[2].kind, geom::EntityKind::Arc); QCOMPARE(e[2].startDeg, 30.0); QCOMPARE(e[2].endDeg, 300.0);
    QCOMPARE(e[3].kind, geom::EntityKind::Polyline); QVERIFY(e[3].closed);
    QCOMPARE(int(e[3].points.size()), 3); QCOMPARE(e[3].bulges[1], 0.41421356237309503);
    QVERIFY(s.drawing.constraints.empty());
}

void TestProject::historyIsRestored() {
    // Pièce importée (base) + enlèvement esquissé + modification directe figée ; boîte paramétrique.
    project::ProjectData in;
    geom::Part imported;
    imported.name = "Châssis";
    const TopoDS_Shape block = BRepPrimAPI_MakeBox(40, 30, 20).Shape();
    geom::Feature base;
    base.kind = geom::FeatureKind::Base;
    base.name = "Corps importé";
    base.shape = block;
    geom::Drawing circle;
    geom::Entity2D c; c.kind = geom::EntityKind::Circle; c.center = {20, 15}; c.radius = 5;
    circle.entities = {c};
    geom::ensureIds(circle);
    geom::Frame3 top = geom::frameOf(geom::SketchPlane::XY);
    top.oz = 20;
    geom::Feature cut = geom::makeExtrude(circle, top, "face du dessus", geom::FeatureOp::Cut, 8, false, false);
    cut.name = "Enlèvement 1";
    imported.history = {base, cut};
    QVERIFY(geom::rebuildPart(imported.history, imported.shape).ok);
    geom::Feature frozen;
    frozen.kind = geom::FeatureKind::Frozen;
    frozen.name = "Longueur modifiée";
    frozen.shape = BRepPrimAPI_MakeBox(50, 30, 20).Shape();
    imported.history.push_back(frozen);
    imported.shape = frozen.shape;
    geom::Part box;
    box.name = "Boîte 2";
    geom::Feature bf;
    bf.kind = geom::FeatureKind::Box;
    bf.name = "Boîte 2";
    bf.sx = 1.5; bf.sy = 2.5; bf.sz = 3.5;
    geom::Feature mv;
    mv.kind = geom::FeatureKind::Move;
    mv.name = "Déplacement 1";
    mv.mx = 0; mv.my = -12.5; mv.mz = 3;
    geom::Feature ch;   // chanfrein 0,25 sur l'arête Z (x = 0, y = 0) de la boîte
    ch.kind = geom::FeatureKind::Chamfer;
    ch.op = geom::FeatureOp::Add;
    ch.name = "Chanfrein 1";
    ch.distance = 0.25;
    geom::EdgeRef er;
    er.mid = gp_Pnt(0, 0, 1.75);
    er.length = 3.5;
    er.type = 1;
    er.dir = gp::DZ();
    er.planarFaces = 2;
    er.n1 = gp_Dir(-1, 0, 0);
    er.n2 = gp_Dir(0, -1, 0);
    er.hasSignature = true;
    ch.edges = {er};
    box.history = {bf, ch, mv};
    QVERIFY(geom::rebuildPart(box.history, box.shape).ok);
    geom::Part plain;   // sans historique
    plain.name = "STEP brut";
    plain.shape = BRepPrimAPI_MakeBox(1, 1, 1).Shape();
    in.parts = {imported, box, plain};

    const project::ProjectData out = roundTrip(in);
    QCOMPARE(out.historyDropped, 0);
    QCOMPARE(out.parts.size(), size_t(3));
    const auto& h = out.parts[0].history;
    QCOMPARE(h.size(), size_t(3));
    QCOMPARE(h[0].kind, geom::FeatureKind::Base);
    QCOMPARE(h[1].kind, geom::FeatureKind::Extrude);
    QCOMPARE(h[1].op, geom::FeatureOp::Cut);
    QCOMPARE(h[1].distance, 8.0);
    QCOMPARE(h[1].frame.oz, 20.0);
    QCOMPARE(h[1].sketch.entities.size(), size_t(1));
    QCOMPARE(h[1].sketchLabel, std::string("face du dessus"));
    QCOMPARE(h[2].kind, geom::FeatureKind::Frozen);
    QCOMPARE(h[2].name, std::string("Longueur modifiée"));
    // Rejouer après relecture : même volume.
    TopoDS_Shape again;
    QVERIFY(geom::rebuildPart(std::vector<geom::Feature>(h.begin(), h.begin() + 2), again).ok);
    const double pi = 3.14159265358979323846;
    QVERIFY(std::abs(geom::computeProps(again).volume - (40 * 30 * 20 - pi * 25 * 8)) < 1e-6);
    QCOMPARE(out.parts[1].history.size(), size_t(3));
    QCOMPARE(out.parts[1].history[0].sz, 3.5);
    QCOMPARE(out.parts[1].history[1].kind, geom::FeatureKind::Chamfer);
    QCOMPARE(out.parts[1].history[1].distance, 0.25);
    QCOMPARE(out.parts[1].history[1].edges.size(), size_t(1));
    QCOMPARE(out.parts[1].history[1].edges[0].length, 3.5);
    QCOMPARE(out.parts[1].history[1].edges[0].mid.Z(), 1.75);
    QVERIFY(out.parts[1].history[1].edges[0].hasSignature);
    QCOMPARE(out.parts[1].history[1].edges[0].type, 1);
    QCOMPARE(out.parts[1].history[1].edges[0].planarFaces, 2);
    QVERIFY(out.parts[1].history[1].edges[0].n2.IsEqual(gp_Dir(0, -1, 0), 1e-12));
    QCOMPARE(out.parts[1].history[2].kind, geom::FeatureKind::Move);
    QCOMPARE(out.parts[1].history[2].my, -12.5);
    QCOMPARE(out.parts[1].history[2].mz, 3.0);
    {
        TopoDS_Shape moved;
        QVERIFY(geom::rebuildPart(out.parts[1].history, moved).ok);
        const geom::ShapeProps mp = geom::computeProps(moved);
        QVERIFY(std::abs(mp.ymin - (-12.5)) < 1e-9 && std::abs(mp.zmin - 3.0) < 1e-9);
        QVERIFY(std::abs(mp.volume - (1.5 * 2.5 * 3.5 - 0.5 * 0.25 * 0.25 * 3.5)) < 1e-9);   // chanfrein rejoué
    }
    QVERIFY(out.parts[2].history.empty());
    // Fonction d'un type inconnu : historique de la pièce ignoré, forme conservée, le reste lu.
    QByteArray json = project::projectToJson(in);
    json.replace("\"kind\": \"box\"", "\"kind\": \"inconnu\"");
    project::ProjectData out2;
    QVERIFY(project::projectFromJson(json, out2).ok);
    QCOMPARE(out2.historyDropped, 1);
    QVERIFY(out2.parts[1].history.empty());
    QVERIFY(!out2.parts[1].shape.IsNull());
    QCOMPARE(out2.parts[0].history.size(), size_t(3));
}

void TestProject::sheetMetalIsRestored() {
    // Tôle (bêta 0.12) : plaque 100 × 60, deux rabats (un désigné par identifiant, un par rang), facteur K imposé.
    geom::Feature f;
    f.kind = geom::FeatureKind::SheetMetal;
    f.op = geom::FeatureOp::NewBody;
    f.name = "Tôle 1";
    f.sketchLabel = "plan Dessus";
    auto line = [](double ax, double ay, double bx, double by) {
        geom::Entity2D e;
        e.kind = geom::EntityKind::Line;
        e.a = {ax, ay};
        e.b = {bx, by};
        return e;
    };
    f.sketch.entities = {line(0, 0, 100, 0), line(100, 0, 100, 60), line(100, 60, 0, 60), line(0, 60, 0, 0)};
    geom::ensureIds(f.sketch);
    f.sheet.thickness = 1.5;
    f.sheet.radius = 3;
    f.sheet.kFactor = 0.4;
    f.sheet.reverse = true;
    geom::SheetFlange a;
    a.edgeId = f.sketch.entities[0].id;
    a.angle = 120;
    a.length = 25;
    a.down = true;
    a.radius = 0.5;   // bêta 0.13 : rayon propre au pli
    geom::SheetFlange b;
    b.edgeIndex = 2;
    b.angle = 90;
    b.length = 0;
    f.sheet.flanges = {a, b};
    std::vector<geom::Feature> h{f};
    geom::ensureFeatureIds(h);
    TopoDS_Shape s0;
    QVERIFY(geom::rebuildPart(h, s0).ok);
    project::ProjectData in;
    geom::Part p = part("Tôle", s0);
    p.history = h;
    in.parts.push_back(p);
    QVERIFY(project::projectToJson(in).contains("\"formatVersion\": 12"));   // rayon propre à un pli
    in.parts[0].history[0].sheet.flanges[0].radius = -1;
    QVERIFY(project::projectToJson(in).contains("\"formatVersion\": 11"));   // tôle de la bêta 0.12
    in.parts[0].history[0].sheet.flanges[0].radius = 0.5;
    const project::ProjectData out = roundTrip(in);
    QCOMPARE(out.parts.size(), size_t(1));
    const geom::Feature& g = out.parts[0].history.at(0);
    QCOMPARE(int(g.kind), int(geom::FeatureKind::SheetMetal));
    QVERIFY(g.sheet.thickness == 1.5 && g.sheet.radius == 3 && g.sheet.kFactor == 0.4 && g.sheet.reverse);
    QCOMPARE(int(g.sheet.flanges.size()), 2);
    QVERIFY(g.sheet.flanges[0].edgeId == a.edgeId && g.sheet.flanges[0].angle == 120 && g.sheet.flanges[0].length == 25 &&
            g.sheet.flanges[0].down && g.sheet.flanges[0].radius == 0.5);
    QVERIFY(g.sheet.flanges[1].radius < 0);
    QVERIFY(g.sheet.flanges[1].edgeId == 0 && g.sheet.flanges[1].edgeIndex == 2 && g.sheet.flanges[1].length == 0 &&
            !g.sheet.flanges[1].down);
    TopoDS_Shape s1;
    QVERIFY(geom::rebuildPart(out.parts[0].history, s1).ok);
    QVERIFY(std::abs(geom::computeProps(s1).volume - geom::computeProps(s0).volume) < 1e-6 * geom::computeProps(s0).volume);
    // Facteur K automatique : pas écrit, relu négatif.
    in.parts[0].history[0].sheet.kFactor = -1;
    QVERIFY(!project::projectToJson(in).contains("kFactor"));
    QVERIFY(roundTrip(in).parts[0].history[0].sheet.kFactor < 0);
    // Bêta 0.14 : rabat en retrait et dégagements (format 13), relus à l'identique.
    geom::SheetMetalSpec& sm = in.parts[0].history[0].sheet;
    sm.flanges[0].offsetStart = 5;
    sm.flanges[0].offsetEnd = 7.5;
    sm.bendRelief = geom::BendRelief::Obround;
    sm.reliefDepth = 6;
    sm.cornerRelief = geom::CornerRelief::Square;
    sm.cornerSize = 9;
    QVERIFY(project::projectToJson(in).contains("\"formatVersion\": 13"));
    const geom::SheetMetalSpec back = roundTrip(in).parts[0].history[0].sheet;
    QVERIFY(back.flanges[0].offsetStart == 5 && back.flanges[0].offsetEnd == 7.5 && back.flanges[1].offsetStart == 0);
    QVERIFY(back.bendRelief == geom::BendRelief::Obround && back.reliefDepth == 6 && back.reliefWidth == 0);
    QVERIFY(back.cornerRelief == geom::CornerRelief::Square && back.cornerSize == 9);
    // Bêta 0.15 : rabats sur le rabat (format 14).
    sm.flanges[0].next = {{90, 12, -1, false}, {45, 8, 3.5, true}};
    QVERIFY(project::projectToJson(in).contains("\"formatVersion\": 14"));
    {
        const geom::SheetMetalSpec b2 = roundTrip(in).parts[0].history[0].sheet;
        QCOMPARE(int(b2.flanges[0].next.size()), 2);
        QVERIFY(b2.flanges[0].next[0].angle == 90 && b2.flanges[0].next[0].length == 12 && b2.flanges[0].next[0].radius < 0 &&
                !b2.flanges[0].next[0].down);
        QVERIFY(b2.flanges[0].next[1].angle == 45 && b2.flanges[0].next[1].radius == 3.5 && b2.flanges[0].next[1].down);
    }
    // Bêta 0.16 : longueur à l'arête vive, facteur K du matériau (format 15).
    sm.lengthRef = geom::FlangeLength::InnerSharp;
    sm.kByMaterial = true;
    sm.kMaterial = "Aciers inoxydables";
    sm.kTable[0] = 0.4;
    sm.kTable[1] = 0.45;
    sm.kTable[2] = 0.5;
    QVERIFY(project::projectToJson(in).contains("\"formatVersion\": 15"));
    {
        const geom::SheetMetalSpec b3 = roundTrip(in).parts[0].history[0].sheet;
        QVERIFY(b3.lengthRef == geom::FlangeLength::InnerSharp && b3.kByMaterial);
        QCOMPARE(b3.kMaterial, std::string("Aciers inoxydables"));
        QVERIFY(b3.kTable[0] == 0.4 && b3.kTable[1] == 0.45 && b3.kTable[2] == 0.5);
    }
    sm.lengthRef = geom::FlangeLength::Tangent;
    sm.kByMaterial = false;
    sm.flanges[0].next.clear();
    sm = geom::SheetMetalSpec{sm.thickness, sm.radius, sm.kFactor, sm.reverse, sm.flanges};
    sm.flanges[0].offsetStart = sm.flanges[0].offsetEnd = 0;
    QVERIFY(!project::projectToJson(in).contains("\"formatVersion\": 13"));   // réglages par défaut : format inchangé
}

void TestProject::shellPatternsMirrorAreRestored() {
    // Plaque 100 x 40 x 10, trou Ø 6, répétition linéaire (2 directions), circulaire, symétrie de fonctions,
    // symétrie de la pièce puis coque : relu à l'identique (format 4), même volume recalculé.
    std::vector<geom::Feature> h;
    geom::Feature b;
    b.kind = geom::FeatureKind::Box;
    b.op = geom::FeatureOp::NewBody;
    b.sx = 100; b.sy = 40; b.sz = 10;
    b.name = "Boîte 1";
    h.push_back(b);
    geom::Drawing circle;
    geom::Entity2D c;
    c.kind = geom::EntityKind::Circle;
    c.center = {10, 10};
    c.radius = 3;
    circle.entities.push_back(c);
    geom::ensureIds(circle);
    geom::Frame3 top = geom::frameOf(geom::SketchPlane::XY);
    top.oz = 10;
    h.push_back(geom::makeExtrude(circle, top, "face du dessus", geom::FeatureOp::Cut, 1, false, true));
    h.back().name = "Enlèvement 1";
    geom::ensureFeatureIds(h);
    geom::Feature lp;
    lp.kind = geom::FeatureKind::LinearPattern;
    lp.name = "Répétition linéaire 1";
    lp.sources = {h[1].id};
    lp.dir1x = 1; lp.dir1y = 0; lp.dir1z = 0;
    lp.dirLabel = "axe X";
    lp.distance = 15; lp.count1 = 3;
    lp.twoSided = true;
    lp.dir2x = 0; lp.dir2y = 1; lp.dir2z = 0;
    lp.dir2Label = "axe Y";
    lp.side2.distance = 20; lp.count2 = 2;
    h.push_back(lp);
    geom::Feature cp;
    cp.kind = geom::FeatureKind::CircularPattern;
    cp.name = "Répétition circulaire 1";
    cp.sources = {h[1].id};
    cp.axisX = 70; cp.axisY = 20; cp.axisZ = 0;
    cp.dir1x = 0; cp.dir1y = 0; cp.dir1z = 1;
    cp.dirLabel = "Axe 1";
    cp.count1 = 3; cp.angle = 40; cp.equalSpacing = false;
    h.push_back(cp);
    geom::Feature mf;
    mf.kind = geom::FeatureKind::Mirror;
    mf.name = "Symétrie 1";
    mf.frame = geom::frameOf(geom::SketchPlane::YZ);
    mf.frame.ox = 50;
    mf.sketchLabel = "Plan 1";
    h.push_back(mf);
    geom::ensureFeatureIds(h);
    h.back().sources = {h[2].id};
    geom::Feature mb;
    mb.kind = geom::FeatureKind::Mirror;
    mb.name = "Symétrie 2";
    mb.wholeBody = true;
    mb.frame = geom::frameOf(geom::SketchPlane::XZ);
    mb.sketchLabel = "plan Face";
    h.push_back(mb);
    geom::Feature sh;
    sh.kind = geom::FeatureKind::Shell;
    sh.name = "Coque 1";
    sh.distance = 1.5;
    sh.reverse = true;
    geom::FaceRef fr;
    fr.center = gp_Pnt(50, 0, 10);
    fr.area = 8000;
    fr.type = 1;
    fr.dir = gp::DZ();
    sh.faces = {fr};
    h.push_back(sh);
    geom::ensureFeatureIds(h);

    project::ProjectData in;
    TopoDS_Shape s0;
    // Coque : sa face de référence est approximative ; on compare le recalcul avant / après relecture.
    const geom::IoResult r0 = geom::rebuildPart(h, s0);
    geom::Part p = part("Plaque", s0.IsNull() ? TopoDS_Shape(BRepPrimAPI_MakeBox(1, 1, 1).Shape()) : s0);
    p.history = h;
    in.parts.push_back(p);
    const QByteArray json = project::projectToJson(in);
    QVERIFY(json.contains("\"formatVersion\": 4"));
    const project::ProjectData out = roundTrip(in);
    QCOMPARE(out.parts.size(), size_t(1));
    const auto& g = out.parts[0].history;
    QCOMPARE(g.size(), h.size());
    for (size_t i = 0; i < h.size(); ++i) {
        QCOMPARE(g[i].id, h[i].id);
        QCOMPARE(int(g[i].kind), int(h[i].kind));
        QCOMPARE(g[i].sources, h[i].sources);
    }
    QCOMPARE(g[2].count1, 3); QCOMPARE(g[2].count2, 2);
    QVERIFY(g[2].twoSided && g[2].side2.distance == 20 && g[2].dir2y == 1 && g[2].dirLabel == "axe X" && g[2].dir2Label == "axe Y");
    QVERIFY(g[3].axisX == 70 && g[3].axisY == 20 && g[3].dir1z == 1 && g[3].angle == 40 && !g[3].equalSpacing && g[3].dirLabel == "Axe 1");
    QVERIFY(g[4].frame.ox == 50 && g[4].sketchLabel == "Plan 1" && !g[4].wholeBody);
    QVERIFY(g[5].wholeBody && g[5].sources.empty() && std::abs(g[5].frame.ny) == 1);
    QVERIFY(g[6].reverse && g[6].distance == 1.5 && g[6].faces.size() == 1 && g[6].faces[0].type == 1 && g[6].faces[0].area == 8000);
    TopoDS_Shape s1;
    const geom::IoResult r1 = geom::rebuildPart(g, s1);
    QCOMPARE(r1.ok, r0.ok);
    QVERIFY(r0.ok);
    QVERIFY(std::abs(geom::computeProps(s1).volume - geom::computeProps(s0).volume) < 1e-6 * geom::computeProps(s0).volume);
    // Ancien projet sans identifiants : attribués à la lecture.
    QByteArray old = project::projectToJson(in);
    old.replace("\"id\":", "\"ancien\":");
    project::ProjectData out2;
    QVERIFY(project::projectFromJson(old, out2).ok);
}

void TestProject::sketchConstraintsAreRestored() {
    // Contraintes et cotes pilotantes : identifiants des entités et valeurs exactes conservés.
    project::ProjectData in;
    auto& sk = in.sketch;
    sk.exists = true;
    geom::Entity2D l;  l.kind = geom::EntityKind::Line; l.a = {0, 0}; l.b = {30, 0};
    geom::Entity2D c;  c.kind = geom::EntityKind::Circle; c.center = {10, 4}; c.radius = 4;
    sk.drawing.entities = {l, c};
    geom::ensureIds(sk.drawing);
    const unsigned lid = sk.drawing.entities[0].id, cid = sk.drawing.entities[1].id;
    QVERIFY(geom::addConstraint(sk.drawing, geom::ConstraintType::Horizontal, {0}, std::nan("")).ok);
    QVERIFY(geom::addConstraint(sk.drawing, geom::ConstraintType::Tangent, {0, 1}, std::nan("")).ok);
    QVERIFY(geom::addConstraint(sk.drawing, geom::ConstraintType::Diameter, {1}, 8.125).ok);
    QVERIFY(geom::addConstraint(sk.drawing, geom::ConstraintType::Fixed, {0}, std::nan("")).ok);
    const project::ProjectData out = roundTrip(in);
    const geom::Drawing& d = out.sketch.drawing;
    QCOMPARE(d.entities[0].id, lid);
    QCOMPARE(d.entities[1].id, cid);
    QCOMPARE(d.constraints.size(), in.sketch.drawing.constraints.size());
    for (size_t i = 0; i < d.constraints.size(); ++i) {
        const auto& a = in.sketch.drawing.constraints[i];
        const auto& b = d.constraints[i];
        QCOMPARE(b.type, a.type);
        QCOMPARE(b.e1, a.e1);
        QCOMPARE(b.e2, a.e2);
        QCOMPARE(b.p1, a.p1);
        QCOMPARE(b.p2, a.p2);
        if (geom::isDimension(a.type)) QCOMPARE(b.value, a.value);
    }
    // Relue puis résolue : déjà satisfaite, rien ne bouge.
    geom::Drawing again = d;
    QVERIFY(geom::solveSketch(again).ok);
    QCOMPARE(again.entities[1].radius, d.entities[1].radius);
    // Type inconnu (fichier d'une version future) : contrainte ignorée, le reste est lu.
    QByteArray json = project::projectToJson(in);
    json.replace("\"horizontal\"", "\"inconnue\"");
    project::ProjectData out2;
    QVERIFY(project::projectFromJson(json, out2).ok);
    QCOMPARE(out2.sketch.drawing.constraints.size(), in.sketch.drawing.constraints.size() - 1);
}

void TestProject::drawingAndEmptyGroupsAreRestored() {
    project::ProjectData in;
    in.parts.push_back(part("Bloc", BRepPrimAPI_MakeBox(10, 20, 30).Shape()));
    QVERIFY(!project::projectToJson(in).contains("\"formatVersion\": 10"));
    geom::DSheet sh;
    sh.paper = 3;
    sh.scale = 0.5;
    sh.bom = true;
    sh.title.title = "Bâti";
    sh.title.drawingNumber = "B-12";
    sh.title.sheet = "1/2";
    geom::DView v;
    v.view = geom::ProjView::Top;
    v.parts = {"Bloc"};
    v.x = 120;
    v.y = 80;
    v.autoDims = true;
    sh.views.push_back(v);
    geom::DView c;
    c.kind = geom::DViewKind::Section;
    c.parent = 0;
    c.horizontal = false;
    c.cut = 12.5;
    c.flip = true;
    c.label = "A";
    sh.views.push_back(c);
    geom::DView d;
    d.kind = geom::DViewKind::Detail;
    d.parent = 1;
    d.center = {3, 4};
    d.radius = 7;
    d.magnify = 5;
    d.label = "B";
    d.hiddenLines = true;
    sh.views.push_back(d);
    geom::DDim dim;
    dim.kind = geom::DDimKind::Aligned;
    dim.view = 0;
    dim.a.part = "Bloc";
    dim.a.p[0] = 10;
    dim.a.rel[0] = 1;
    dim.b.part = "Bloc";
    dim.b.kind = 0;
    dim.b.p[2] = 30;
    dim.px = -12;
    dim.py = 4.5;
    dim.text = "<> ±0,1";
    sh.dims.push_back(dim);
    geom::DDim r = dim;
    r.kind = geom::DDimKind::Radius;
    r.a.kind = 1;
    r.a.radius = 2.5;
    r.text.clear();
    sh.dims.push_back(r);
    // Bêta 0.12 : rappel de projection, coupe brisée, vue auxiliaire, angle, tolérances, annotations.
    sh.views[0].align = -1;
    geom::DView al = v;
    al.align = 0;
    al.alignX = false;
    sh.views.push_back(al);   // vue 3
    sh.views[1].path = {{-5, 2}, {10, 2}, {10, 6}, {40, 6}};
    geom::DView aux;
    aux.kind = geom::DViewKind::Auxiliary;
    aux.parent = 0;
    aux.auxA = {1, 2};
    aux.auxB = {3, 5};
    aux.flip = true;
    aux.label = "C";
    sh.views.push_back(aux);   // vue 4
    geom::DDim an = dim;
    an.kind = geom::DDimKind::Angle;
    an.c.part = "Bloc";
    an.c.p[1] = 7;
    an.tol = {1, 0.5, 0, {}};
    an.text.clear();
    sh.dims.push_back(an);
    geom::DDim lim = dim;
    lim.kind = geom::DDimKind::Horizontal;
    lim.tol = {4, 0.1, -0.2, {}};
    sh.dims.push_back(lim);
    geom::DDim fit = r;
    fit.kind = geom::DDimKind::Diameter;
    fit.tol = {3, 0, 0, "H7"};
    sh.dims.push_back(fit);
    geom::DNote b;
    b.kind = geom::DNoteKind::Balloon;
    b.view = 0;
    b.anchor.part = "Bloc";
    b.anchor.p[0] = 3;
    b.px = -20;
    b.py = 15;
    geom::DNote su;
    su.kind = geom::DNoteKind::Surface;
    su.view = 0;
    su.leader = true;
    su.anchor.part = "Bloc";
    su.text = "Ra 0,8";
    su.removal = false;
    geom::DNote tx;
    tx.text = "Ligne 1\nLigne 2";
    tx.height = 5;
    tx.px = 30;
    tx.py = 40;
    sh.notes = {b, su, tx};
    in.drawing.sheets = {sh, geom::DSheet{}};
    in.emptyGroups = {{"Machine", "Carter"}, {"Vide"}};
    const QByteArray json = project::projectToJson(in);
    QVERIFY(json.contains("\"formatVersion\": 11"));   // annotations (bêta 0.12)
    project::ProjectData out = roundTrip(in);
    QCOMPARE(int(out.drawing.sheets.size()), 2);
    const geom::DSheet& o = out.drawing.sheets[0];
    QCOMPARE(o.paper, 3);
    QCOMPARE(o.scale, 0.5);
    QVERIFY(o.bom);
    QCOMPARE(o.title.title, std::string("Bâti"));
    QCOMPARE(o.title.drawingNumber, std::string("B-12"));
    QCOMPARE(o.title.sheet, std::string("1/2"));
    QVERIFY(o.views[0].kind == geom::DViewKind::Standard && o.views[0].view == geom::ProjView::Top && o.views[0].autoDims);
    QCOMPARE(o.views[0].parts, std::vector<std::string>{"Bloc"});
    QCOMPARE(o.views[0].x, 120.0);
    QVERIFY(o.views[1].kind == geom::DViewKind::Section && !o.views[1].horizontal && o.views[1].flip);
    QCOMPARE(o.views[1].cut, 12.5);
    QCOMPARE(o.views[1].parent, 0);
    QCOMPARE(o.views[1].label, std::string("A"));
    QVERIFY(o.views[2].kind == geom::DViewKind::Detail && o.views[2].hiddenLines);
    QCOMPARE(o.views[2].magnify, 5.0);
    QCOMPARE(o.views[2].radius, 7.0);
    QCOMPARE(o.views[2].center.y, 4.0);
    QVERIFY(o.dims[0].kind == geom::DDimKind::Aligned);
    QCOMPARE(o.dims[0].a.p[0], 10.0);
    QCOMPARE(o.dims[0].a.rel[0], 1.0);
    QCOMPARE(o.dims[0].b.p[2], 30.0);
    QCOMPARE(o.dims[0].py, 4.5);
    QCOMPARE(o.dims[0].text, std::string("<> ±0,1"));
    QVERIFY(o.dims[1].kind == geom::DDimKind::Radius && o.dims[1].a.kind == 1);
    QCOMPARE(o.dims[1].a.radius, 2.5);
    QCOMPARE(int(o.views.size()), 5);
    QCOMPARE(o.views[3].align, 0);
    QVERIFY(!o.views[3].alignX);
    QCOMPARE(o.views[0].align, -1);
    QCOMPARE(int(o.views[1].path.size()), 4);
    QCOMPARE(o.views[1].path[2].y, 6.0);
    QVERIFY(o.views[4].kind == geom::DViewKind::Auxiliary && o.views[4].flip);
    QCOMPARE(o.views[4].auxB.y, 5.0);
    QCOMPARE(o.views[4].label, std::string("C"));
    QCOMPARE(int(o.dims.size()), 5);
    QVERIFY(o.dims[2].kind == geom::DDimKind::Angle);
    QCOMPARE(o.dims[2].c.p[1], 7.0);
    QCOMPARE(o.dims[2].tol.kind, 1);
    QCOMPARE(o.dims[2].tol.upper, 0.5);
    QCOMPARE(o.dims[3].tol.kind, 4);
    QCOMPARE(o.dims[3].tol.lower, -0.2);
    QCOMPARE(o.dims[4].tol.fit, std::string("H7"));
    QCOMPARE(int(o.notes.size()), 3);
    QVERIFY(o.notes[0].kind == geom::DNoteKind::Balloon && o.notes[0].view == 0);
    QCOMPARE(o.notes[0].anchor.p[0], 3.0);
    QCOMPARE(o.notes[0].px, -20.0);
    QVERIFY(o.notes[1].kind == geom::DNoteKind::Surface && o.notes[1].leader && !o.notes[1].removal);
    QCOMPARE(o.notes[1].text, std::string("Ra 0,8"));
    QVERIFY(o.notes[2].kind == geom::DNoteKind::Text && o.notes[2].view == -1);
    QCOMPARE(o.notes[2].text, std::string("Ligne 1\nLigne 2"));
    QCOMPARE(o.notes[2].height, 5.0);
    QCOMPARE(int(out.emptyGroups.size()), 2);
    QCOMPARE(out.emptyGroups[0], (std::vector<std::string>{"Machine", "Carter"}));

    // Bêta 0.13 : tolérance géométrique, référence, soudure, accroche au milieu, développé, nomenclature déplacée.
    geom::DSheet& s13 = in.drawing.sheets[1];
    geom::DView flat;
    flat.kind = geom::DViewKind::Flat;
    flat.parts = {"Tôle"};
    flat.x = 100;
    flat.y = 90;
    s13.views = {flat};
    geom::DNote g;
    g.kind = geom::DNoteKind::Gdt;
    g.view = 0;
    g.leader = true;
    g.anchor.part = "Tôle";
    g.anchor.kind = 2;
    g.symbol = "perpendicularity";
    g.text = "0,05";
    g.diameter = true;
    g.modifier = 'L';
    g.datums = "A|B-C";
    geom::DNote w;
    w.kind = geom::DNoteKind::Weld;
    w.view = 0;
    w.symbol = "v";
    w.text = "5";
    w.extra = "3 \xC3\x97 50";
    w.otherSide = w.allAround = w.fieldWeld = true;
    geom::DNote dt;
    dt.kind = geom::DNoteKind::Datum;
    dt.view = 0;
    dt.text = "B";
    s13.notes = {g, w, dt};
    s13.bomMoved = true;
    s13.bomX = 210.5;
    s13.bomY = 44;
    QVERIFY(project::projectToJson(in).contains("\"formatVersion\": 12"));
    out = roundTrip(in);
    const geom::DSheet& o13 = out.drawing.sheets[1];
    QVERIFY(o13.views.size() == 1 && o13.views[0].kind == geom::DViewKind::Flat && o13.views[0].parts == std::vector<std::string>{"Tôle"});
    QVERIFY(o13.bomMoved && o13.bomX == 210.5 && o13.bomY == 44);
    QCOMPARE(int(o13.notes.size()), 3);
    const geom::DNote& og = o13.notes[0];
    QVERIFY(og.kind == geom::DNoteKind::Gdt && og.symbol == "perpendicularity" && og.text == "0,05" && og.diameter && og.modifier == 'L' &&
            og.datums == "A|B-C" && og.anchor.kind == 2);
    const geom::DNote& ow = o13.notes[1];
    QVERIFY(ow.kind == geom::DNoteKind::Weld && ow.symbol == "v" && ow.text == "5" && ow.extra == "3 \xC3\x97 50" && ow.otherSide &&
            ow.allAround && ow.fieldWeld);
    QVERIFY(o13.notes[2].kind == geom::DNoteKind::Datum && o13.notes[2].text == "B");

    // Bêta 0.15 : cote entre arêtes parallèles, coupe oblique.
    geom::DView ob;
    ob.kind = geom::DViewKind::Section;
    ob.parent = 0;
    ob.angle = 30;
    ob.center = {12.5, -4};
    ob.label = "D";
    s13.views.push_back(ob);
    geom::DDim par;
    par.kind = geom::DDimKind::Parallel;
    par.a.part = par.b.part = "Tôle";
    par.a.kind = par.b.kind = 2;
    par.b.p[0] = 40;
    s13.dims = {par};
    QVERIFY(project::projectToJson(in).contains("\"formatVersion\": 14"));
    out = roundTrip(in);
    const geom::DSheet& o15 = out.drawing.sheets[1];
    QCOMPARE(int(o15.views.size()), 2);
    QVERIFY(o15.views[1].kind == geom::DViewKind::Section && o15.views[1].path.empty());
    QCOMPARE(o15.views[1].angle, 30.0);
    QCOMPARE(o15.views[1].center.x, 12.5);
    QCOMPARE(o15.views[1].center.y, -4.0);
    QCOMPARE(int(o15.dims.size()), 1);
    QVERIFY(o15.dims[0].kind == geom::DDimKind::Parallel && o15.dims[0].a.kind == 2 && o15.dims[0].b.kind == 2);
    QCOMPARE(o15.dims[0].b.p[0], 40.0);

    // Bêta 0.16 : feuille de nomenclature, cote arête-point (format 15).
    s13.bomSheet = true;
    s13.dims[0].kind = geom::DDimKind::EdgePoint;
    s13.dims[0].b.kind = 0;
    QVERIFY(project::projectToJson(in).contains("\"formatVersion\": 15"));
    out = roundTrip(in);
    QVERIFY(out.drawing.sheets[1].bomSheet && !out.drawing.sheets[0].bomSheet);
    QVERIFY(out.drawing.sheets[1].dims[0].kind == geom::DDimKind::EdgePoint && out.drawing.sheets[1].dims[0].b.kind == 0);
}

// Bêta 0.16 : répétition de composants paramétrique enregistrée (format 15), copies refaites à la lecture.
void TestProject::componentPatternsAreRestored() {
    geom::Document d;
    d.add("Vis", BRepPrimAPI_MakeCylinder(3, 20).Shape());
    geom::ComponentPattern p;
    p.sources = {d.part(0).id};
    p.circular = true;
    p.ox = 50;
    p.dx = 0;
    p.dz = 1;
    p.step = 360;
    p.count = 4;
    p.axisLabel = "axe Z";
    QCOMPARE(d.addPattern(p), 3);
    d.remove(2);   // une copie supprimée : place vide gardée
    project::ProjectData in;
    in.parts = d.parts();
    in.patterns = d.patterns();
    QVERIFY(project::projectToJson(in).contains("\"formatVersion\": 15"));
    const project::ProjectData out = roundTrip(in);
    QCOMPARE(int(out.patterns.size()), 1);
    const geom::ComponentPattern& q = out.patterns[0];
    QVERIFY(q.circular && q.count == 4 && std::abs(q.step - 360) < 1e-12 && q.equal);
    QCOMPARE(q.ox, 50.0);
    QCOMPARE(q.axisLabel, std::string("axe Z"));
    QCOMPARE(q.sources, std::vector<unsigned>({d.part(0).id}));
    QCOMPARE(int(q.copies.size()), 3);
    QCOMPARE(q.copies[1][0], 0u);
    QCOMPARE(q.copies[2][0], d.part(2).id);
    geom::Document back;
    back.setParts(out.parts);
    back.setPatterns(out.patterns);
    QCOMPARE(back.count(), 3);   // la copie supprimée n'est pas refaite
    QCOMPARE(back.part(2).name, std::string("Vis (4)"));
    QCOMPARE(back.patternOfCopy(back.part(1).id), 0);
    // Sans répétition : format inchangé.
    in.patterns.clear();
    QVERIFY(!project::projectToJson(in).contains("\"formatVersion\": 15"));
    // Pièce répétée absente : répétition ignorée.
    in.patterns = d.patterns();
    in.parts.erase(in.parts.begin());
    QVERIFY(roundTrip(in).patterns.empty());
}

void TestProject::emptyProject() {
    project::ProjectData out;
    out.parts.push_back(part("à effacer", BRepPrimAPI_MakeBox(1, 1, 1).Shape()));
    const project::ProjectResult r = project::projectFromJson(project::projectToJson({}), out);
    QVERIFY(r.ok);
    QVERIFY(out.parts.empty());
    QVERIFY(!out.sketch.exists);
}

void TestProject::fileOnDiskWithAccents() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("Pièce d'essai été.vlcad"));
    project::ProjectData in;
    in.parts.push_back(part("Bloc", BRepPrimAPI_MakeBox(10, 10, 10).Shape()));
    QVERIFY(project::saveProject(path, in, QStringLiteral("test")).ok);
    QVERIFY(QFile::exists(path));
    QFile f(path);
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QByteArray head = f.read(200);
    QVERIFY(head.contains("\"format\": \"VLCAD\""));   // en-tête JSON lisible
    f.close();
    project::ProjectData out;
    QVERIFY(project::loadProject(path, out).ok);
    QCOMPARE(int(out.parts.size()), 1);
    QVERIFY(std::abs(geom::computeProps(out.parts[0].shape).volume - 1000) < 1e-6);
}

void TestProject::invalidFilesAreRejected() {
    project::ProjectData out;
    auto msg = [&](const QByteArray& json) {
        const project::ProjectResult r = project::projectFromJson(json, out);
        return r.ok ? QString() : r.message;
    };
    QVERIFY(msg("pas du json").contains(QStringLiteral("pas un projet")));
    QVERIFY(msg(R"({"format":"AUTRE","formatVersion":1})").contains(QStringLiteral("pas un projet")));
    QVERIFY(msg(R"({"format":"VLCAD","formatVersion":99})").contains(QStringLiteral("plus récente")));

    project::ProjectData in;
    in.parts.push_back(part("Bloc", BRepPrimAPI_MakeBox(10, 10, 10).Shape()));
    QByteArray good = project::projectToJson(in);
    QByteArray badCount = good;
    badCount.replace("\"count\": 1", "\"count\": 2");
    QVERIFY(msg(badCount).contains(QStringLiteral("incohérent")));
    // géométrie tronquée
    const int at = good.indexOf("\"data\": \"") + 9;
    QByteArray truncated = good;
    truncated.remove(at + 20, good.indexOf('"', at) - at - 40);
    QVERIFY(msg(truncated).contains(QStringLiteral("abîmé")));
    QVERIFY(!project::loadProject(QStringLiteral("/chemin/inexistant.vlcad"), out).ok);
}

QTEST_GUILESS_MAIN(TestProject)
#include "test_project.moc"
