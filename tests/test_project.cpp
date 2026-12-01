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
    void sketchIsRestored();
    void sketchConstraintsAreRestored();
    void historyIsRestored();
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
