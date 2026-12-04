// Plans de référence et conditions de fin d'extrusion (alpha 0.27).
#include <QtTest>
#include <cmath>

#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <gp_Ax2.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>

#include "geom/Document.h"
#include "geom/Feature.h"
#include "geom/RefGeometry.h"
#include "geom/ShapeProps.h"
#include "geom/SketchEdit.h"
#include "geom/SketchModel.h"
#include "geom/SketchSolver.h"
#include "project/Project.h"

using namespace cao::geom;

namespace {

Drawing rectangleSketch(double x0, double y0, double w, double h) {
    Drawing d;
    for (const Entity2D& e : rectangleLines({x0, y0}, {x0 + w, y0 + h})) d.entities.push_back(e);
    ensureIds(d);
    return d;
}

bool approx(double a, double b, double tol = 1e-6) { return std::abs(a - b) <= tol * std::max(1.0, std::abs(b)); }

Frame3 frameAt(double ox, double oy, double oz, double nx, double ny, double nz) {
    Frame3 f;
    f.ox = ox; f.oy = oy; f.oz = oz;
    f.nx = nx; f.ny = ny; f.nz = nz;
    normalizeFrame(f);
    return f;
}

// Plan à distance signée de l'origine le long de n : n . o
double planeConst(const Frame3& f) { return f.nx * f.ox + f.ny * f.oy + f.nz * f.oz; }

} // namespace

class TestRefPlanes : public QObject {
    Q_OBJECT
private slots:
    void offsetAndThreePoints() {
        Frame3 out;
        QVERIFY(planeOffset(frameOf(SketchPlane::XY), 20, out).ok);
        QVERIFY(approx(out.oz, 20) && approx(out.nz, 1));
        QVERIFY(planeOffset(frameOf(SketchPlane::XY), -7.5, out).ok);
        QVERIFY(approx(out.oz, -7.5));

        // Trois points du plan z = x (incliné à 45°).
        QVERIFY(planeThreePoints(gp_Pnt(0, 0, 0), gp_Pnt(10, 0, 10), gp_Pnt(0, 10, 0), out).ok);
        QVERIFY(approx(std::abs(out.nx), std::sqrt(0.5)) && approx(std::abs(out.nz), std::sqrt(0.5)) && approx(out.ny, 0, 1e-9));
        QVERIFY(out.nz > 0);   // composante principale positive (égalité X / Z : Z privilégié)
        QVERIFY(!planeThreePoints(gp_Pnt(0, 0, 0), gp_Pnt(1, 1, 1), gp_Pnt(3, 3, 3), out).ok);   // alignés
        QVERIFY(!planeThreePoints(gp_Pnt(0, 0, 0), gp_Pnt(0, 0, 0), gp_Pnt(3, 0, 0), out).ok);   // confondus
    }

    void midPlane() {
        Frame3 out;
        // Parallèles, normales opposées (deux faces en vis-à-vis d'une boîte) : z = 5 entre z = 0 et z = 10.
        QVERIFY(planeMid(frameAt(0, 0, 0, 0, 0, -1), frameAt(3, 4, 10, 0, 0, 1), out).ok);
        QVERIFY(approx(std::abs(planeConst(out)), 5) && approx(std::abs(out.nz), 1));
        QVERIFY(!planeMid(frameAt(0, 0, 2, 0, 0, 1), frameAt(9, 9, 2, 0, 0, -1), out).ok);   // confondus
        // Sécants : plans x = 0 et y = 0 -> bissecteur x = y (à égale distance des deux).
        QVERIFY(planeMid(frameAt(0, 0, 0, 1, 0, 0), frameAt(0, 0, 0, 0, 1, 0), out).ok);
        const gp_Pnt p(7, 7, 3);   // point du plan x = y
        QVERIFY(approx(out.nx * (p.X() - out.ox) + out.ny * (p.Y() - out.oy) + out.nz * (p.Z() - out.oz), 0, 1e-9));
        // Toit : faces inclinées à 45° de normales extérieures (-1, 0, 1) et (1, 0, 1), faîte en x = 3 -> plan x = 3.
        QVERIFY(planeMid(frameAt(0, 0, 7, -1, 0, 1), frameAt(6, 5, 7, 1, 0, 1), out).ok);
        QVERIFY(approx(std::abs(out.nx), 1) && approx(out.ox, 3, 1e-9));
        // Parallèles orientés pareil (Dessus et un plan décalé de 40) : z = 20.
        QVERIFY(planeMid(frameAt(0, 0, 0, 0, 0, 1), frameAt(0, 0, 40, 0, 0, 1), out).ok);
        QVERIFY(approx(out.oz, 20) && approx(out.nz, 1));
    }

    void normalToEdgeAndAngled() {
        const TopoDS_Edge e = BRepBuilderAPI_MakeEdge(gp_Pnt(0, 0, 0), gp_Pnt(100, 0, 0)).Edge();
        Frame3 out;
        QVERIFY(planeNormalToEdge(e, 0.25, out).ok);
        QVERIFY(approx(out.ox, 25) && approx(out.nx, 1));
        QVERIFY(approx(edgeFractionAt(e, gp_Pnt(60, 5, 0)), 0.6));
        // Arête inversée : fraction et normale comptées dans son sens.
        const TopoDS_Edge r = TopoDS::Edge(e.Reversed());
        QVERIFY(planeNormalToEdge(r, 0.25, out).ok);
        QVERIFY(approx(out.ox, 75) && approx(out.nx, -1));
        QVERIFY(approx(edgeFractionAt(r, gp_Pnt(60, 0, 0)), 0.4));

        // Plan Dessus tourné de 90° autour de l'arête (axe X) : plan vertical y = 0 contenant l'arête.
        QVERIFY(planeAngled(frameOf(SketchPlane::XY), e, 90, out).ok);
        QVERIFY(approx(std::abs(out.ny), 1) && approx(out.oy, 0, 1e-9));
        QVERIFY(planeAngled(frameOf(SketchPlane::XY), e, 30, out).ok);
        QVERIFY(approx(out.nz, std::cos(30 * 3.14159265358979323846 / 180)));
        // Sans pièce : plan Dessus tourné de 30° autour de l'axe X de l'origine ; axe Z (normal au plan) refusé.
        QVERIFY(planeAngledAboutLine(frameOf(SketchPlane::XY), gp_Pnt(0, 0, 0), gp_Vec(1, 0, 0), 30, out).ok);
        QVERIFY(approx(out.nz, std::cos(30 * 3.14159265358979323846 / 180)) && approx(out.ny, -0.5) && approx(out.xx, 1));
        QVERIFY(!planeAngledAboutLine(frameOf(SketchPlane::XY), gp_Pnt(0, 0, 0), gp_Vec(0, 0, 1), 30, out).ok);
        // Arête non parallèle au plan : refusé.
        const TopoDS_Edge up = BRepBuilderAPI_MakeEdge(gp_Pnt(0, 0, 0), gp_Pnt(0, 0, 10)).Edge();
        QVERIFY(!planeAngled(frameOf(SketchPlane::XY), up, 30, out).ok);
    }

    void planeOfBoxFaces() {
        const TopoDS_Shape box = BRepPrimAPI_MakeBox(10, 20, 30).Shape();
        int found = 0;
        for (TopExp_Explorer ex(box, TopAbs_FACE); ex.More(); ex.Next()) {
            Frame3 f;
            QVERIFY(planeOfFace(TopoDS::Face(ex.Current()), f));
            // Normale vers l'extérieur : le centre de la boîte est derrière chaque face.
            const double behind = f.nx * (5 - f.ox) + f.ny * (10 - f.oy) + f.nz * (15 - f.oz);
            QVERIFY(behind < 0);
            if (approx(f.nz, 1)) { QVERIFY(approx(f.oz, 30)); ++found; }
        }
        QCOMPARE(found, 1);
    }

    void names() {
        std::vector<RefPlane> v;
        QCOMPARE(nextPlaneName(v), std::string("Plan 1"));
        v.push_back({"Plan 1", {}, {}, true});
        v.push_back({"Plan 3", {}, {}, true});
        QCOMPARE(nextPlaneName(v), std::string("Plan 2"));
    }

    void documentUndo() {
        Document d;
        d.checkpoint();
        RefPlane p;
        p.name = "Plan 1";
        d.addRefPlane(p);
        QCOMPARE(int(d.refPlanes().size()), 1);
        QVERIFY(d.undo());
        QVERIFY(d.refPlanes().empty());
        QVERIFY(d.redo());
        QCOMPARE(d.refPlanes().front().name, std::string("Plan 1"));
    }

    void extrudeMidPlane() {
        Feature f = makeExtrude(rectangleSketch(0, 0, 10, 20), frameOf(SketchPlane::XY), "plan Dessus", FeatureOp::NewBody, 30, false, false);
        f.end = ExtrudeEnd::MidPlane;
        TopoDS_Shape s;
        QVERIFY(featureSolid(f, {}, s).ok);
        const ShapeProps p = computeProps(s);
        QVERIFY(approx(p.volume, 10 * 20 * 30));
        QVERIFY(approx(p.zmin, -15, 1e-5) && approx(p.zmax, 15, 1e-5));
    }

    void extrudeTwoDirections() {
        Feature f = makeExtrude(rectangleSketch(0, 0, 10, 10), frameOf(SketchPlane::XY), "", FeatureOp::NewBody, 12, false, false);
        f.twoSided = true;
        f.side2.distance = 3;
        TopoDS_Shape s;
        QVERIFY(featureSolid(f, {}, s).ok);
        ShapeProps p = computeProps(s);
        QVERIFY(approx(p.zmin, -3, 1e-5) && approx(p.zmax, 12, 1e-5) && approx(p.volume, 10 * 10 * 15));
        f.reverse = true;   // les deux directions s'échangent
        QVERIFY(featureSolid(f, {}, s).ok);
        p = computeProps(s);
        QVERIFY(approx(p.zmin, -12, 1e-5) && approx(p.zmax, 3, 1e-5));
        QVERIFY(featureSummary(f).find("2e direction") != std::string::npos);
    }

    void extrudeUpToParallelPlane() {
        Feature f = makeExtrude(rectangleSketch(0, 0, 10, 10), frameOf(SketchPlane::XY), "", FeatureOp::NewBody, 5, false, false);
        f.end = ExtrudeEnd::UpToPlane;
        f.upTo = frameAt(0, 0, 42, 0, 0, -1);   // normale du plan visé sans importance
        f.upToLabel = "Plan 1";
        TopoDS_Shape s;
        QVERIFY(featureSolid(f, {}, s).ok);
        ShapeProps p = computeProps(s);
        QVERIFY(approx(p.zmax, 42, 1e-5) && approx(p.volume, 100 * 42));
        f.upToOffset = 2;   // s'arrête 2 mm avant
        QVERIFY(featureSolid(f, {}, s).ok);
        p = computeProps(s);
        QVERIFY(approx(p.zmax, 40, 1e-5));
        // Plan derrière l'esquisse : message clair, sens inverse proposé.
        f.upToOffset = 0;
        f.upTo = frameAt(0, 0, -10, 0, 0, 1);
        const IoResult r = featureSolid(f, {}, s);
        QVERIFY(!r.ok && r.message.find("Sens inverse") != std::string::npos);
        f.reverse = true;
        QVERIFY(featureSolid(f, {}, s).ok);
        QVERIFY(approx(computeProps(s).zmin, -10, 1e-5));
        // Plan parallèle à la direction : jamais atteint.
        f.upTo = frameAt(50, 0, 0, 1, 0, 0);
        QVERIFY(!featureSolid(f, {}, s).ok);
        // Décalage trop grand.
        f.reverse = false;
        f.upTo = frameAt(0, 0, 10, 0, 0, 1);
        f.upToOffset = 15;
        QVERIFY(!featureSolid(f, {}, s).ok);
    }

    void extrudeUpToInclinedPlane() {
        // Carré 10 x 10 extrudé jusqu'au plan z = 20 + x (incliné à 45°) : volume = aire x hauteur moyenne.
        Feature f = makeExtrude(rectangleSketch(0, 0, 10, 10), frameOf(SketchPlane::XY), "", FeatureOp::NewBody, 5, false, false);
        f.end = ExtrudeEnd::UpToPlane;
        f.upTo = frameAt(0, 0, 20, -1, 0, 1);
        TopoDS_Shape s;
        QVERIFY(featureSolid(f, {}, s).ok);
        const ShapeProps p = computeProps(s);
        QVERIFY(approx(p.volume, 100 * 25, 1e-5));
        QVERIFY(approx(p.zmax, 30, 1e-5));
    }

    void cutUpToPlaneAndThroughBoth() {
        // Bloc 40 x 40 x 40 ; poche carrée esquissée sur le dessus (z = 40), enlevée jusqu'au plan z = 15.
        std::vector<Feature> h;
        h.push_back(makeExtrude(rectangleSketch(0, 0, 40, 40), frameOf(SketchPlane::XY), "", FeatureOp::NewBody, 40, false, false));
        Frame3 top = frameOf(SketchPlane::XY);
        top.oz = 40;
        Feature cut = makeExtrude(rectangleSketch(10, 10, 20, 20), top, "dessus", FeatureOp::Cut, 1, false, false);
        cut.end = ExtrudeEnd::UpToPlane;
        cut.upTo = frameAt(0, 0, 15, 0, 0, 1);
        h.push_back(cut);
        TopoDS_Shape s;
        QVERIFY(rebuildPart(h, s).ok);
        QVERIFY(approx(computeProps(s).volume, 40 * 40 * 40 - 20 * 20 * 25));

        // Enlèvement à travers tout dans les deux sens depuis le plan milieu z = 20.
        Frame3 mid = frameOf(SketchPlane::XY);
        mid.oz = 20;
        Feature both = makeExtrude(rectangleSketch(10, 10, 5, 5), mid, "Plan 1", FeatureOp::Cut, 1, false, true);
        both.twoSided = true;
        both.side2.end = ExtrudeEnd::ThroughAll;
        h.back() = both;
        QVERIFY(rebuildPart(h, s).ok);
        QVERIFY(approx(computeProps(s).volume, 40 * 40 * 40 - 5 * 5 * 40));

        // « À travers tout » refusé pour un ajout.
        Feature add = makeExtrude(rectangleSketch(0, 0, 5, 5), frameOf(SketchPlane::XY), "", FeatureOp::Add, 1, false, false);
        add.end = ExtrudeEnd::ThroughAll;
        QVERIFY(!featureSolid(add, s, s).ok);
    }

    void axesAndPoints() {
        RefAxis a;
        QVERIFY(axisTwoPoints(gp_Pnt(0, 0, 0), gp_Pnt(0, 0, 5), a).ok && approx(a.dz, 1));
        QVERIFY(!axisTwoPoints(gp_Pnt(1, 1, 1), gp_Pnt(1, 1, 1), a).ok);
        // Arête droite et arête circulaire.
        QVERIFY(axisOfEdge(BRepBuilderAPI_MakeEdge(gp_Pnt(0, 2, 0), gp_Pnt(10, 2, 0)).Edge(), a).ok && approx(a.dx, 1) && approx(a.oy, 2));
        const TopoDS_Shape cyl = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(5, 6, 0), gp::DZ()), 4, 20).Shape();
        int circles = 0, cylFaces = 0;
        for (TopExp_Explorer ex(cyl, TopAbs_EDGE); ex.More(); ex.Next()) {
            RefAxis c;
            if (axisOfEdge(TopoDS::Edge(ex.Current()), c).ok && approx(std::abs(c.dz), 1) && approx(c.ox, 5) && approx(c.oy, 6)) ++circles;
            gp_Pnt ctr;
            if (pointCenterOfEdge(TopoDS::Edge(ex.Current()), ctr).ok && approx(ctr.X(), 5) && approx(ctr.Y(), 6)) {}
        }
        QVERIFY(circles >= 2);
        for (TopExp_Explorer ex(cyl, TopAbs_FACE); ex.More(); ex.Next()) {
            RefAxis c;
            if (axisOfFace(TopoDS::Face(ex.Current()), c).ok) {
                ++cylFaces;
                QVERIFY(approx(c.ox, 5) && approx(c.oy, 6) && approx(std::abs(c.dz), 1));
                QVERIFY(approx(c.oz, 10, 1e-6));   // au droit du centre de la face
            } else {
                gp_Pnt ctr;   // disques : centre de la face = centre du disque
                QVERIFY(pointCenterOfFace(TopoDS::Face(ex.Current()), ctr).ok && approx(ctr.X(), 5) && approx(ctr.Y(), 6));
            }
        }
        QCOMPARE(cylFaces, 1);
        // Intersection des plans Face (y = 0) et Droite (x = 0) : axe Z.
        QVERIFY(axisTwoPlanes(frameOf(SketchPlane::XZ), frameOf(SketchPlane::YZ), a).ok);
        QVERIFY(approx(std::abs(a.dz), 1) && approx(a.ox, 0, 1e-9) && approx(a.oy, 0, 1e-9));
        // Plans décalés : x = 3 et z = 7 -> droite parallèle à Y passant par (3, ?, 7).
        QVERIFY(axisTwoPlanes(frameAt(3, 0, 0, 1, 0, 0), frameAt(0, 0, 7, 0, 0, 1), a).ok);
        QVERIFY(approx(std::abs(a.dy), 1) && approx(a.ox, 3) && approx(a.oz, 7));
        QVERIFY(!axisTwoPlanes(frameOf(SketchPlane::XY), frameAt(0, 0, 5, 0, 0, 1), a).ok);   // parallèles
        // Segment d'axe utilisable comme arête : plan incliné autour d'un axe de référence.
        const TopoDS_Edge e = axisEdge(a, 50, gp_Pnt(3, 10, 7));
        Frame3 f;
        QVERIFY(planeAngled(frameAt(0, 0, 7, 0, 0, 1), e, 90, f).ok && approx(std::abs(f.nx), 1));
        QVERIFY(planeNormalToAxis(a, gp_Pnt(1, 2, 3), f).ok && approx(std::abs(f.ny), 1) && approx(f.oy, 2));
        std::vector<RefAxis> axes(1);
        axes[0].name = "Axe 1";
        QCOMPARE(nextAxisName(axes), std::string("Axe 2"));
        QCOMPARE(nextPointName({}), std::string("Point 1"));
    }

    void extrudeUpToCurvedFace() {
        // Carré 10 x 10 sous un cylindre horizontal R 20 d'axe X à z = 50 : extrusion jusqu'à la face cylindrique.
        const TopoDS_Shape cyl = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(-5, 0, 50), gp::DX()), 20, 10).Shape();
        TopoDS_Face side;
        for (TopExp_Explorer ex(cyl, TopAbs_FACE); ex.More(); ex.Next())
            if (BRepAdaptor_Surface(TopoDS::Face(ex.Current())).GetType() == GeomAbs_Cylinder) side = TopoDS::Face(ex.Current());
        QVERIFY(!side.IsNull());
        Feature f = makeExtrude(rectangleSketch(-5, -5, 10, 10), frameOf(SketchPlane::XY), "", FeatureOp::NewBody, 5, false, false);
        f.end = ExtrudeEnd::UpToFace;
        f.upToFace = side;
        f.upToLabel = "face cylindrique";
        TopoDS_Shape s;
        const IoResult r = featureSolid(f, {}, s);
        QVERIFY2(r.ok, r.message.c_str());
        // Volume exact : 10 x intégrale de (50 - sqrt(400 - y²)) dy pour y de -5 à 5.
        auto F = [](double y) { return 0.5 * (y * std::sqrt(400 - y * y) + 400 * std::asin(y / 20)); };
        const double expected = 10 * (50 * 10 - (F(5) - F(-5)));
        QVERIFY2(approx(computeProps(s).volume, expected, 1e-5), qPrintable(QString::number(computeProps(s).volume) + " / " + QString::number(expected)));
        QVERIFY(approx(computeProps(s).zmax, 50 - std::sqrt(375.0), 1e-5));
        // La face réelle ne fait que 10 mm de long : elle est prolongée (profil plus large que la face).
        f.sketch = rectangleSketch(-30, -5, 60, 10);
        QVERIFY(featureSolid(f, {}, s).ok);
        QVERIFY(approx(computeProps(s).xmin, -30, 1e-6) && approx(computeProps(s).xmax, 30, 1e-6));
        // Dans l'autre sens : jamais atteinte.
        f.reverse = true;
        const IoResult back = featureSolid(f, {}, s);
        QVERIFY(!back.ok && back.message.find("Sens inverse") != std::string::npos);
        // Sphère de rayon 30 centrée à z = 60 : arrêt sur la calotte inférieure.
        f.reverse = false;
        f.sketch = rectangleSketch(-2, -2, 4, 4);
        const TopoDS_Shape sph = BRepPrimAPI_MakeSphere(gp_Pnt(0, 0, 60), 30).Shape();
        f.upToFace = TopExp_Explorer(sph, TopAbs_FACE).Current();
        QVERIFY(featureSolid(f, {}, s).ok);
        QVERIFY(approx(computeProps(s).zmax, 60 - std::sqrt(900 - 8.0), 1e-5));
        QVERIFY(usesUpToFace(f) && featureSummary(f).find("jusqu'à") != std::string::npos);
    }

    void projectAxesPointsAndFace() {
        using namespace cao::project;
        ProjectData data;
        RefAxis a;
        a.name = "Axe 1";
        a.ox = 1; a.oy = 2; a.oz = 3;
        a.dx = 0; a.dy = 1; a.dz = 0;
        a.definition = "Par 2 points";
        data.refAxes.push_back(a);
        RefPoint p;
        p.name = "Point 1";
        p.x = 4; p.y = 5; p.z = 6;
        p.visible = false;
        data.refPoints.push_back(p);
        const TopoDS_Shape cyl = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(-5, 0, 50), gp::DX()), 20, 10).Shape();
        Feature f = makeExtrude(rectangleSketch(-5, -5, 10, 10), frameOf(SketchPlane::XY), "", FeatureOp::NewBody, 5, false, false);
        for (TopExp_Explorer ex(cyl, TopAbs_FACE); ex.More(); ex.Next())
            if (BRepAdaptor_Surface(TopoDS::Face(ex.Current())).GetType() == GeomAbs_Cylinder) f.upToFace = ex.Current();
        f.end = ExtrudeEnd::UpToFace;
        f.upToLabel = "face du tube";
        Part part;
        part.name = "Cale";
        QVERIFY(featureSolid(f, {}, part.shape).ok);
        part.history = {f};
        data.parts.push_back(part);
        const QByteArray json = projectToJson(data);
        QVERIFY(json.contains("\"formatVersion\": 3"));
        ProjectData back;
        QVERIFY(projectFromJson(json, back).ok);
        QCOMPARE(int(back.refAxes.size()), 1);
        QVERIFY(back.refAxes[0].name == "Axe 1" && approx(back.refAxes[0].oz, 3) && approx(back.refAxes[0].dy, 1));
        QVERIFY(back.refPoints.size() == 1 && !back.refPoints[0].visible && approx(back.refPoints[0].y, 5));
        const Feature& g = back.parts[0].history.at(0);
        QVERIFY(g.end == ExtrudeEnd::UpToFace && !g.upToFace.IsNull() && g.upToLabel == "face du tube");
        TopoDS_Shape rebuilt;
        QVERIFY(rebuildPart(back.parts[0].history, rebuilt).ok);
        QVERIFY(approx(computeProps(rebuilt).volume, computeProps(part.shape).volume, 1e-6));
        // Document : annuler / rétablir des axes et points.
        Document d;
        d.checkpoint();
        d.setRefAxes(data.refAxes);
        d.setRefPoints(data.refPoints);
        QVERIFY(d.undo() && d.refAxes().empty() && d.refPoints().empty());
        QVERIFY(d.redo() && d.refAxes().size() == 1 && d.refPoints().size() == 1);
    }

    void projectRoundTrip() {
        using namespace cao::project;
        ProjectData data;
        Feature f = makeExtrude(rectangleSketch(0, 0, 10, 10), frameOf(SketchPlane::XY), "plan Dessus", FeatureOp::NewBody, 5, true, false);
        f.name = "Extrusion 1";
        f.end = ExtrudeEnd::UpToPlane;
        f.upTo = frameAt(0, 0, -30, 0, 0, 1);
        f.upToOffset = 1.5;
        f.upToLabel = "Plan 2";
        f.twoSided = true;
        f.side2.distance = 4;
        Part part;
        part.name = "Pièce";
        QVERIFY(featureSolid(f, {}, part.shape).ok);
        part.history = {f};
        data.parts.push_back(part);
        RefPlane rp;
        rp.name = "Plan 2";
        rp.frame = frameAt(0, 0, -30, 0, 0, 1);
        rp.definition = "Décalé de -30 mm du plan Dessus";
        rp.visible = false;
        data.refPlanes.push_back(rp);
        const QByteArray json = projectToJson(data);
        QVERIFY(json.contains("\"formatVersion\": 2"));
        ProjectData back;
        QVERIFY(projectFromJson(json, back).ok);
        QCOMPARE(int(back.refPlanes.size()), 1);
        QCOMPARE(back.refPlanes[0].name, std::string("Plan 2"));
        QVERIFY(!back.refPlanes[0].visible && approx(back.refPlanes[0].frame.oz, -30));
        QCOMPARE(back.refPlanes[0].definition, rp.definition);
        const Feature& g = back.parts[0].history[0];
        QVERIFY(g.end == ExtrudeEnd::UpToPlane && approx(g.upTo.oz, -30) && approx(g.upToOffset, 1.5) && g.upToLabel == "Plan 2");
        QVERIFY(g.twoSided && g.side2.end == ExtrudeEnd::Blind && approx(g.side2.distance, 4) && g.reverse);
        TopoDS_Shape rebuilt;
        QVERIFY(rebuildPart(back.parts[0].history, rebuilt).ok);
        QVERIFY(approx(computeProps(rebuilt).volume, computeProps(part.shape).volume));

        // Sans option nouvelle : format 1, toujours lisible par les versions précédentes ; « à travers tout » relu.
        ProjectData simple;
        Part p2 = part;
        Feature t = makeExtrude(rectangleSketch(0, 0, 10, 10), frameOf(SketchPlane::XY), "", FeatureOp::Cut, 5, false, true);
        p2.history = {f, t};
        p2.history[0] = makeExtrude(rectangleSketch(0, 0, 10, 10), frameOf(SketchPlane::XY), "", FeatureOp::NewBody, 5, false, false);
        simple.parts.push_back(p2);
        const QByteArray j1 = projectToJson(simple);
        QVERIFY(j1.contains("\"formatVersion\": 1"));
        QVERIFY(projectFromJson(j1, back).ok);
        QVERIFY(back.parts[0].history[1].end == ExtrudeEnd::ThroughAll);
    }
};

QTEST_GUILESS_MAIN(TestRefPlanes)
#include "test_refplanes.moc"
