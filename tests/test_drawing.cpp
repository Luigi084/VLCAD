#include <QtTest>
#include <QTemporaryDir>
#include <cmath>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include "geom/Dxf.h"
#include "geom/FaceOutline.h"
#include "geom/Profile.h"
#include "geom/Boolean.h"
#include "geom/ShapeProps.h"
#include "geom/SketchModel.h"

using namespace cao::geom;

namespace {
constexpr double kPi = 3.14159265358979323846;

Entity2D line(double x1, double y1, double x2, double y2) {
    Entity2D e;
    e.kind = EntityKind::Line;
    e.a = {x1, y1};
    e.b = {x2, y2};
    return e;
}

Entity2D circle(double cx, double cy, double r) {
    Entity2D e;
    e.kind = EntityKind::Circle;
    e.center = {cx, cy};
    e.radius = r;
    return e;
}

// Face dont la normale est la plus proche de +Z (dessus d'une pièce).
TopoDS_Face topFace(const TopoDS_Shape& s) {
    TopoDS_Face best;
    double bestZ = -1e30;
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face f = TopoDS::Face(ex.Current());
        BRepAdaptor_Surface a(f);
        if (a.GetType() != GeomAbs_Plane) continue;
        GProp_GProps g;
        BRepGProp::SurfaceProperties(f, g);
        gp_Dir n = a.Plane().Axis().Direction();
        if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
        if (n.Z() > 0.99 && g.CentreOfMass().Z() > bestZ) { bestZ = g.CentreOfMass().Z(); best = f; }
    }
    return best;
}
// Face plane dont la normale sortante est la direction voulue.
TopoDS_Face faceFacing(const TopoDS_Shape& s, const gp_Dir& want) {
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face f = TopoDS::Face(ex.Current());
        BRepAdaptor_Surface a(f);
        if (a.GetType() != GeomAbs_Plane) continue;
        gp_Dir n = a.Plane().Axis().Direction();
        if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
        if (n.Dot(want) > 0.99) return f;
    }
    return TopoDS_Face();
}
} // namespace

class TestDrawing : public QObject {
    Q_OBJECT
private slots:
    void dxfRoundTrip() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::string path = dir.filePath("t.dxf").toStdString();
        Drawing d;
        d.entities.push_back(line(0, 0, 100.5, 0));
        d.entities.push_back(circle(50, 25, 10));
        Entity2D arc;
        arc.kind = EntityKind::Arc; arc.center = {0, 0}; arc.radius = 5; arc.startDeg = 30; arc.endDeg = 120;
        d.entities.push_back(arc);
        QVERIFY(writeDxf(path, d).ok);
        Drawing back;
        DxfReport rep;
        const IoResult r = readDxf(path, back, rep);
        QVERIFY2(r.ok, r.message.c_str());
        QCOMPARE_EQ(back.entities.size(), size_t(3));
        QVERIFY(qAbs(back.entities[0].b.x - 100.5) < 1e-9);
        QVERIFY(back.entities[1].kind == EntityKind::Circle && qAbs(back.entities[1].radius - 10) < 1e-9);
        QVERIFY(qAbs(back.entities[2].startDeg - 30) < 1e-9 && qAbs(back.entities[2].endDeg - 120) < 1e-9);
    }
    void rectangleWithHoleExtrudesToExpectedVolume() {
        Drawing d;   // rectangle 100 x 50 dessine en vrac et a l'envers, plus un trou de rayon 10
        d.entities.push_back(line(100, 50, 100, 0));
        d.entities.push_back(line(0, 0, 100, 0));
        d.entities.push_back(line(0, 50, 0, 0));
        d.entities.push_back(line(100, 50, 0, 50));
        d.entities.push_back(circle(50, 25, 10));
        ProfileResult p;
        const IoResult r = buildProfile(d, p);
        QVERIFY2(r.ok, r.message.c_str());
        QCOMPARE_EQ(int(p.faces.size()), 1);
        TopoDS_Shape solid;
        const IoResult e = extrude(p, 5.0, solid);
        QVERIFY2(e.ok, e.message.c_str());
        const ShapeProps props = computeProps(solid);
        QVERIFY(props.hasVolume);
        const double expected = (100.0 * 50.0 - kPi * 100.0) * 5.0;
        QVERIFY(qAbs(props.volume - expected) / expected < 1e-6);
    }
    void islandInsideHoleBecomesSeparateSolid() {
        Drawing d;   // carre 100, trou carre 60, ilot carre 20 => 2 faces
        auto sq = [&](double x0, double y0, double s) {
            d.entities.push_back(line(x0, y0, x0 + s, y0));
            d.entities.push_back(line(x0 + s, y0, x0 + s, y0 + s));
            d.entities.push_back(line(x0 + s, y0 + s, x0, y0 + s));
            d.entities.push_back(line(x0, y0 + s, x0, y0));
        };
        sq(0, 0, 100); sq(20, 20, 60); sq(40, 40, 20);
        ProfileResult p;
        QVERIFY(buildProfile(d, p).ok);
        QCOMPARE_EQ(int(p.faces.size()), 2);
        TopoDS_Shape solid;
        QVERIFY(extrude(p, 1.0, solid).ok);
        const double expected = (100.0 * 100.0 - 60.0 * 60.0 + 20.0 * 20.0) * 1.0;
        QVERIFY(qAbs(computeProps(solid).volume - expected) / expected < 1e-6);
    }
    void slotWithBulgesHasExpectedArea() {
        Drawing d;   // stade : 20 de long entre centres, largeur 10
        Entity2D pl;
        pl.kind = EntityKind::Polyline;
        pl.closed = true;
        pl.points = {{0, 0}, {20, 0}, {20, 10}, {0, 10}};
        pl.bulges = {0, 1, 0, 1};
        d.entities.push_back(pl);
        ProfileResult p;
        QVERIFY(buildProfile(d, p).ok);
        TopoDS_Shape solid;
        QVERIFY(extrude(p, 2.0, solid).ok);
        const double expected = (20.0 * 10.0 + kPi * 25.0) * 2.0;
        QVERIFY(qAbs(computeProps(solid).volume - expected) / expected < 1e-6);
    }
    void openProfileIsReportedNotSilentlyDropped() {
        Drawing d;
        d.entities.push_back(line(0, 0, 10, 0));
        d.entities.push_back(line(10, 0, 10, 10));
        ProfileResult p;
        const IoResult r = buildProfile(d, p);
        QVERIFY(!r.ok);
        QCOMPARE_EQ(p.openChains, 1);
    }
    void topFaceOfBoxToDxf() {
        const TopoDS_Shape box = BRepPrimAPI_MakeBox(10, 20, 30).Shape();
        const TopoDS_Face f = topFace(box);
        QVERIFY(!f.IsNull());
        Drawing d;
        const IoResult r = faceToDrawing(f, d);
        QVERIFY2(r.ok, r.message.c_str());
        QCOMPARE_EQ(int(d.entities.size()), 4);
        const Bounds2D b = boundsOf(d);
        QVERIFY(qAbs(b.xmin) < 1e-9 && qAbs(b.ymin) < 1e-9);
        const double w = b.xmax - b.xmin, h = b.ymax - b.ymin;
        QVERIFY((qAbs(w - 10) < 1e-6 && qAbs(h - 20) < 1e-6) || (qAbs(w - 20) < 1e-6 && qAbs(h - 10) < 1e-6));
    }
    void drilledPlateFaceKeepsTheHole() {
        const TopoDS_Shape plate = BRepPrimAPI_MakeBox(40, 40, 10).Shape();
        const TopoDS_Shape drill = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(20, 20, -1), gp::DZ()), 5, 20).Shape();
        const TopoDS_Shape part = BRepAlgoAPI_Cut(plate, drill).Shape();
        Drawing d;
        const IoResult r = faceToDrawing(topFace(part), d);
        QVERIFY2(r.ok, r.message.c_str());
        int lines = 0, circles = 0;
        for (const Entity2D& e : d.entities) {
            if (e.kind == EntityKind::Line) ++lines;
            if (e.kind == EntityKind::Circle) ++circles;
        }
        QCOMPARE_EQ(lines, 4);
        QCOMPARE_EQ(circles, 1);
    }
    void sketchModelUndoSnapAndHit() {
        SketchModel m;
        m.append(rectangleLines({0, 0}, {40, 20}));
        m.append({circle(20, 10, 5)});
        QCOMPARE_EQ(int(m.drawing().entities.size()), 5);
        QVERIFY(m.undo());
        QCOMPARE_EQ(int(m.drawing().entities.size()), 4);
        QVERIFY(m.redo());
        QCOMPARE_EQ(m.hitTest({20, 0.5}, 1.0), 0);
        const auto s = m.snap({39.6, 0.3}, 1.0);
        QVERIFY(s.has_value());
        QVERIFY(s->kind == SnapKind::Endpoint && qAbs(s->point.x - 40) < 1e-9);
        const auto a = arcFromThreePoints({10, 0}, {std::sqrt(0.5) * 10, std::sqrt(0.5) * 10}, {0, 10});
        QVERIFY(a.has_value());
        QVERIFY(qAbs(a->radius - 10) < 1e-9 && qAbs(a->endDeg - 90) < 1e-6);
        QVERIFY(!arcFromThreePoints({0, 0}, {5, 0}, {10, 0}).has_value());
    }
    void sketchPlanesPlaceTheSolidWhereExpected() {
        Drawing d;
        for (const Entity2D& l : rectangleLines({0, 0}, {10, 20})) d.entities.push_back(l);
        ProfileResult p;
        QVERIFY(buildProfile(d, p).ok);
        TopoDS_Shape solid;
        QVERIFY(extrude(p, 5.0, solid).ok);
        const ShapeProps xz = computeProps(placeOnPlane(solid, SketchPlane::XZ));
        QVERIFY(qAbs(xz.xmin) < 1e-6 && qAbs(xz.xmax - 10) < 1e-6);
        QVERIFY(qAbs(xz.ymin + 5) < 1e-6 && qAbs(xz.ymax) < 1e-6);   // extrusion vers -Y
        QVERIFY(qAbs(xz.zmin) < 1e-6 && qAbs(xz.zmax - 20) < 1e-6);
        const ShapeProps yz = computeProps(placeOnPlane(solid, SketchPlane::YZ));
        QVERIFY(qAbs(yz.xmin) < 1e-6 && qAbs(yz.xmax - 5) < 1e-6);   // extrusion vers +X
        QVERIFY(qAbs(yz.ymax - 10) < 1e-6 && qAbs(yz.zmax - 20) < 1e-6);
        QVERIFY(qAbs(xz.volume - 1000.0) < 1e-6 && qAbs(yz.volume - 1000.0) < 1e-6);
    }
    void sketchOnFaceCutsAndBossesInTheRightDirection() {
        // Esquisse sur trois faces differentes d'une plaque : coupe vers l'interieur, ajout vers l'exterieur.
        const TopoDS_Shape box = BRepPrimAPI_MakeBox(40, 40, 10).Shape();
        const double v0 = computeProps(box).volume;
        const gp_Dir dirs[3] = {gp_Dir(0, 0, 1), gp_Dir(0, -1, 0), gp_Dir(1, 0, 0)};
        for (const gp_Dir& dir : dirs) {
            const TopoDS_Face face = faceFacing(box, dir);
            QVERIFY(!face.IsNull());
            Drawing outline;
            Frame3 frame;
            QVERIFY(faceToDrawing(face, outline, false, &frame).ok);
            const Bounds2D b = boundsOf(outline);
            Drawing sk;
            sk.entities.push_back(circle((b.xmin + b.xmax) / 2, (b.ymin + b.ymax) / 2, 2.0));
            ProfileResult p;
            QVERIFY(buildProfile(sk, p).ok);

            TopoDS_Shape toolCut;
            QVERIFY(extrude(p, -3.0, toolCut).ok);
            TopoDS_Shape cut;
            const IoResult cr = combine(box, placeOnFrame(toolCut, frame), BoolOp::Cut, cut);
            QVERIFY2(cr.ok, cr.message.c_str());
            QVERIFY(qAbs(computeProps(cut).volume - (v0 - kPi * 4.0 * 3.0)) < 1e-6 * v0);

            TopoDS_Shape toolBoss;
            QVERIFY(extrude(p, 3.0, toolBoss).ok);
            TopoDS_Shape fused;
            const IoResult fr = combine(box, placeOnFrame(toolBoss, frame), BoolOp::Fuse, fused);
            QVERIFY2(fr.ok, fr.message.c_str());
            QVERIFY(qAbs(computeProps(fused).volume - (v0 + kPi * 4.0 * 3.0)) < 1e-6 * v0);
        }
    }
    void outlineSurvivesDxfAndReextrusion() {
        // boucle complete : piece 3D -> contour DXF -> reimport -> extrusion = meme volume
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::string path = dir.filePath("contour.dxf").toStdString();
        const TopoDS_Shape plate = BRepPrimAPI_MakeBox(40, 30, 8).Shape();
        const TopoDS_Shape drill = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(20, 15, -1), gp::DZ()), 4, 20).Shape();
        const TopoDS_Shape part = BRepAlgoAPI_Cut(plate, drill).Shape();
        Drawing d;
        QVERIFY(faceToDrawing(topFace(part), d).ok);
        QVERIFY(writeDxf(path, d).ok);
        Drawing back;
        DxfReport rep;
        QVERIFY(readDxf(path, back, rep).ok);
        ProfileResult p;
        const IoResult br = buildProfile(back, p);
        QVERIFY2(br.ok, br.message.c_str());
        TopoDS_Shape solid;
        QVERIFY(extrude(p, 8.0, solid).ok);
        const double v0 = computeProps(part).volume, v1 = computeProps(solid).volume;
        QVERIFY(qAbs(v1 - v0) / v0 < 1e-6);
    }
};

QTEST_GUILESS_MAIN(TestDrawing)
#include "test_drawing.moc"
