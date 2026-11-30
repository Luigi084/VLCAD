#include <QtTest>
#include <cmath>

#include <BRepAdaptor_Surface.hxx>
#include <BRep_Tool.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBndLib.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <Bnd_Box.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gp_Ax2.hxx>

#include "geom/DirectEdit.h"
#include "geom/Hole.h"
#include "geom/ShapeProps.h"

using namespace cao::geom;

namespace {
constexpr double kPi = 3.14159265358979323846;

double volume(const TopoDS_Shape& s) { return computeProps(s).volume; }

void box(const TopoDS_Shape& s, double& x0, double& y0, double& z0, double& x1, double& y1, double& z1) {
    Bnd_Box b;
    BRepBndLib::AddOptimal(s, b, false, false);
    b.Get(x0, y0, z0, x1, y1, z1);
}

// Face plane dont la normale extérieure est n et qui passe par la coordonnée « at » le long de n.
TopoDS_Face planarFace(const TopoDS_Shape& s, const gp_Dir& n, double at) {
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face f = TopoDS::Face(ex.Current());
        BRepAdaptor_Surface a(f, true);
        if (a.GetType() != GeomAbs_Plane) continue;
        gp_Dir fn = a.Plane().Axis().Direction();
        if (!a.Plane().Direct()) fn.Reverse();
        if (f.Orientation() == TopAbs_REVERSED) fn.Reverse();
        const gp_Pnt p = a.Plane().Location();
        if (fn.IsEqual(n, 1e-9) && std::abs(p.X() * n.X() + p.Y() * n.Y() + p.Z() * n.Z() - at) < 1e-6) return f;
    }
    return {};
}

TopoDS_Face cylinderFace(const TopoDS_Shape& s, double radius) {
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) {
        BRepAdaptor_Surface a(TopoDS::Face(ex.Current()), true);
        if (a.GetType() == GeomAbs_Cylinder && std::abs(a.Cylinder().Radius() - radius) < 1e-6) return TopoDS::Face(ex.Current());
    }
    return {};
}

bool inside(const TopoDS_Shape& s, const gp_Pnt& p) {
    BRepClass3d_SolidClassifier c(s, p, 1e-7);
    return c.State() == TopAbs_IN;
}

// Plaque 200 x 50 x 10 percée d'un trou Ø10 débouchant en (20, 25).
TopoDS_Shape plateWithHole(double hx = 20, double hy = 25) {
    const TopoDS_Shape plate = BRepPrimAPI_MakeBox(200, 50, 10).Shape();
    const TopoDS_Shape hole = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(hx, hy, -1), gp::DZ()), 5, 12).Shape();
    return BRepAlgoAPI_Cut(plate, hole).Shape();
}
} // namespace

class TestDirectEdit : public QObject {
    Q_OBJECT
private slots:
    void stretchBoxLongerAndShorter();
    void stretchKeepsHoleShapeAndPosition();
    void shrinkRefusesNonUniformSlice();
    void stretchLShapedSheet();
    void moveThroughHole();
    void moveBlindHoleKeepsDepth();
    void moveHoleOutOfMaterialIsRefused();
    void changeFilletRadius();
    void sheetBendIsDetected();
    void wrongFacesAreRejected();
    void stretchRodFromCylinderFace();
};

void TestDirectEdit::stretchBoxLongerAndShorter() {
    const TopoDS_Shape b = BRepPrimAPI_MakeBox(100, 50, 20).Shape();
    const TopoDS_Face xmax = planarFace(b, gp::DX(), 100);
    QVERIFY(!xmax.IsNull());
    StretchInfo info;
    QVERIFY(analyseStretch(b, xmax, info).ok);
    QVERIFY(std::abs(info.length() - 100) < 1e-6);

    TopoDS_Shape longer;
    IoResult r = stretchPart(b, xmax, 30, std::nan(""), longer);
    QVERIFY2(r.ok, r.message.c_str());
    double x0, y0, z0, x1, y1, z1;
    box(longer, x0, y0, z0, x1, y1, z1);
    QVERIFY(std::abs(x0) < 1e-6 && std::abs(x1 - 130) < 1e-6);   // le côté de la face avance, l'autre reste
    QVERIFY(std::abs(volume(longer) - 130 * 50 * 20) < 1e-3);
    QCOMPARE(computeProps(longer).solidCount, 1);
    int faces = 0;
    for (TopExp_Explorer ex(longer, TopAbs_FACE); ex.More(); ex.Next()) ++faces;
    QCOMPARE(faces, 6);   // faces recollées : toujours une simple boîte

    // Raccourcir depuis la face -X : c'est le côté x = 0 qui recule.
    const TopoDS_Face xmin = planarFace(b, gp::DX().Reversed(), 0);
    QVERIFY(!xmin.IsNull());
    TopoDS_Shape shorter;
    r = stretchPart(b, xmin, -40, std::nan(""), shorter);
    QVERIFY2(r.ok, r.message.c_str());
    box(shorter, x0, y0, z0, x1, y1, z1);
    QVERIFY(std::abs(x0 - 40) < 1e-6 && std::abs(x1 - 100) < 1e-6);
    QVERIFY(std::abs(volume(shorter) - 60 * 50 * 20) < 1e-3);
}

void TestDirectEdit::stretchKeepsHoleShapeAndPosition() {
    // Le plan automatique évite le trou : le trou (côté fixe) garde sa forme et sa place.
    const TopoDS_Shape p = plateWithHole();
    const TopoDS_Face xmax = planarFace(p, gp::DX(), 200);
    TopoDS_Shape out;
    double plane = 0;
    const IoResult r = stretchPart(p, xmax, 50, std::nan(""), out, &plane);
    QVERIFY2(r.ok, r.message.c_str());
    QVERIFY(plane > 30);   // pas à travers le trou
    QVERIFY(std::abs(volume(out) - (250.0 * 50 - kPi * 25) * 10) < 1e-3);
    QVERIFY(!inside(out, gp_Pnt(20, 25, 5)));      // toujours percé au même endroit
    QVERIFY(inside(out, gp_Pnt(20, 25 + 5.5, 5)));
    const TopoDS_Face cyl = cylinderFace(out, 5);
    QVERIFY(!cyl.IsNull());   // trou toujours rond (pas oblong)

    // Trou du côté de la face qui bouge : il se déplace avec elle.
    const TopoDS_Shape q = plateWithHole(180, 25);
    TopoDS_Shape out2;
    QVERIFY(stretchPart(q, planarFace(q, gp::DX(), 200), 50, std::nan(""), out2).ok);
    QVERIFY(!inside(out2, gp_Pnt(230, 25, 5)));
    QVERIFY(inside(out2, gp_Pnt(180, 25, 5)));
}

void TestDirectEdit::shrinkRefusesNonUniformSlice() {
    // Plan imposé à x = 95 et tranche de 20 mm : elle contient le trou situé en x = 100 -> refus clair.
    const TopoDS_Shape p = plateWithHole(100, 25);
    TopoDS_Shape out;
    const IoResult r = stretchPart(p, planarFace(p, gp::DX(), 200), -20, 95.0, out);
    QVERIFY(!r.ok);
    QVERIFY(QString::fromStdString(r.message).contains(QStringLiteral("uniforme")));
    // En automatique, une tranche sans trou est trouvée.
    const IoResult r2 = stretchPart(p, planarFace(p, gp::DX(), 200), -20, std::nan(""), out);
    QVERIFY2(r2.ok, r2.message.c_str());
    QVERIFY(std::abs(volume(out) - (180.0 * 50 - kPi * 25) * 10) < 1e-3);
}

void TestDirectEdit::stretchLShapedSheet() {
    // Tôle en L (épaisseur 3, angle intérieur arrondi R5 / extérieur R8), longueur 100 : allonger de 25.
    BRepBuilderAPI_MakePolygon poly;
    poly.Add(gp_Pnt(0, 0, 0)); poly.Add(gp_Pnt(60, 0, 0)); poly.Add(gp_Pnt(60, 3, 0)); poly.Add(gp_Pnt(3, 3, 0));
    poly.Add(gp_Pnt(3, 40, 0)); poly.Add(gp_Pnt(0, 40, 0)); poly.Close();
    TopoDS_Shape l = BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(poly.Wire()).Face(), gp_Vec(0, 0, 100)).Shape();
    const double v0 = volume(l);
    const TopoDS_Face top = planarFace(l, gp::DZ(), 100);
    TopoDS_Shape out;
    const IoResult r = stretchPart(l, top, 25, std::nan(""), out);
    QVERIFY2(r.ok, r.message.c_str());
    QVERIFY(std::abs(volume(out) - v0 * 1.25) < 1e-3);
}

void TestDirectEdit::moveThroughHole() {
    const TopoDS_Shape p = plateWithHole(50, 25);
    const double v0 = volume(p);
    TopoDS_Shape out;
    HoleInfo h;
    const IoResult r = moveHole(p, cylinderFace(p, 5), gp_Vec(30, 5, 7), out, &h);   // Z (axe du trou) ignoré
    QVERIFY2(r.ok, r.message.c_str());
    QVERIFY(h.through());
    QVERIFY(std::abs(volume(out) - v0) < 1e-3);
    QVERIFY(inside(out, gp_Pnt(50, 25, 5)));     // ancien trou rebouché
    QVERIFY(!inside(out, gp_Pnt(80, 30, 5)));    // nouveau trou
    QVERIFY(!inside(out, gp_Pnt(80, 30 + 4.9, 5)));
    QVERIFY(inside(out, gp_Pnt(80, 30 + 5.1, 5)));
}

void TestDirectEdit::moveBlindHoleKeepsDepth() {
    const TopoDS_Shape plate = BRepPrimAPI_MakeBox(100, 100, 20).Shape();
    const TopoDS_Shape hole = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(30, 30, 12), gp::DZ()), 4, 10).Shape();   // 8 mm de profondeur
    const TopoDS_Shape p = BRepAlgoAPI_Cut(plate, hole).Shape();
    TopoDS_Shape out;
    HoleInfo h;
    const IoResult r = moveHole(p, cylinderFace(p, 4), gp_Vec(40, 0, 0), out, &h);
    QVERIFY2(r.ok, r.message.c_str());
    QVERIFY(!h.through());
    QVERIFY(std::abs(volume(out) - volume(p)) < 1e-3);
    QVERIFY(!inside(out, gp_Pnt(70, 30, 13)));   // dans le nouveau trou
    QVERIFY(inside(out, gp_Pnt(70, 30, 11)));    // sous son fond
    QVERIFY(inside(out, gp_Pnt(30, 30, 15)));    // ancien trou rebouché
}

void TestDirectEdit::moveHoleOutOfMaterialIsRefused() {
    const TopoDS_Shape p = plateWithHole(50, 25);
    TopoDS_Shape out;
    const IoResult r = moveHole(p, cylinderFace(p, 5), gp_Vec(0, 500, 0), out);
    QVERIFY(!r.ok);
    QVERIFY(QString::fromStdString(r.message).contains(QStringLiteral("matière")));
}

void TestDirectEdit::changeFilletRadius() {
    // Bloc 100 x 60 x 30 avec un congé R5 sur l'arête verticale (100, 60).
    const TopoDS_Shape b = BRepPrimAPI_MakeBox(100, 60, 30).Shape();
    BRepFilletAPI_MakeFillet mf(b);
    for (TopExp_Explorer ex(b, TopAbs_EDGE); ex.More(); ex.Next()) {
        const TopoDS_Edge e = TopoDS::Edge(ex.Current());
        TopoDS_Vertex v1, v2;
        TopExp::Vertices(e, v1, v2);
        const gp_Pnt a = BRep_Tool::Pnt(v1), c = BRep_Tool::Pnt(v2);
        if (std::abs(a.X() - 100) < 1e-9 && std::abs(c.X() - 100) < 1e-9 && std::abs(a.Y() - 60) < 1e-9 && std::abs(c.Y() - 60) < 1e-9)
            mf.Add(5, e);
    }
    const TopoDS_Shape f5 = mf.Shape();
    const double full = 100.0 * 60 * 30;
    auto expected = [&](double r) { return full - (1 - kPi / 4) * r * r * 30; };
    QVERIFY(std::abs(volume(f5) - expected(5)) < 1e-3);

    BlendInfo info;
    QVERIFY(analyseBlend(f5, cylinderFace(f5, 5), info).ok);
    QVERIFY(std::abs(info.radius - 5) < 1e-9);
    QVERIFY(!info.concave);
    QVERIFY(std::abs(info.length - 30) < 1e-6);

    TopoDS_Shape f12;
    IoResult r = changeBlendRadius(f5, cylinderFace(f5, 5), 12, f12);
    QVERIFY2(r.ok, r.message.c_str());
    QVERIFY(std::abs(volume(f12) - expected(12)) < 1e-3);
    QVERIFY(!cylinderFace(f12, 12).IsNull());
    TopoDS_Shape f2;
    r = changeBlendRadius(f12, cylinderFace(f12, 12), 2, f2);
    QVERIFY2(r.ok, r.message.c_str());
    QVERIFY(std::abs(volume(f2) - expected(2)) < 1e-3);
    // Rayon impossible (plus grand que la pièce) : refus, rien n'est modifié.
    TopoDS_Shape bad;
    QVERIFY(!changeBlendRadius(f5, cylinderFace(f5, 5), 80, bad).ok);
}

void TestDirectEdit::sheetBendIsDetected() {
    // Tôle en L avec pli : intérieur R5, extérieur R8 (épaisseur 3).
    BRepBuilderAPI_MakePolygon poly;
    poly.Add(gp_Pnt(0, 0, 0)); poly.Add(gp_Pnt(60, 0, 0)); poly.Add(gp_Pnt(60, 3, 0)); poly.Add(gp_Pnt(3, 3, 0));
    poly.Add(gp_Pnt(3, 40, 0)); poly.Add(gp_Pnt(0, 40, 0)); poly.Close();
    const TopoDS_Shape l = BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(poly.Wire()).Face(), gp_Vec(0, 0, 50)).Shape();
    BRepFilletAPI_MakeFillet mf(l);
    for (TopExp_Explorer ex(l, TopAbs_EDGE); ex.More(); ex.Next()) {
        const TopoDS_Edge e = TopoDS::Edge(ex.Current());
        TopoDS_Vertex v1, v2;
        TopExp::Vertices(e, v1, v2);
        const gp_Pnt a = BRep_Tool::Pnt(v1), c = BRep_Tool::Pnt(v2);
        if (std::abs(a.X() - c.X()) > 1e-9 || std::abs(a.Y() - c.Y()) > 1e-9) continue;   // arêtes verticales
        if (std::abs(a.X()) < 1e-9 && std::abs(a.Y()) < 1e-9) mf.Add(8, e);
        if (std::abs(a.X() - 3) < 1e-9 && std::abs(a.Y() - 3) < 1e-9) mf.Add(5, e);
    }
    const TopoDS_Shape bent = mf.Shape();
    BlendInfo info;
    const IoResult r = analyseBlend(bent, cylinderFace(bent, 5), info);
    QVERIFY(!r.ok);
    QVERIFY(QString::fromStdString(r.message).contains(QStringLiteral("pli")));
}

void TestDirectEdit::wrongFacesAreRejected() {
    const TopoDS_Shape p = plateWithHole();
    BlendInfo bi;
    QVERIFY(!analyseBlend(p, cylinderFace(p, 5), bi).ok);                 // un trou n'est pas un arrondi
    QVERIFY(!analyseBlend(p, planarFace(p, gp::DX(), 200), bi).ok);       // face plane
    StretchInfo si;
    QVERIFY(!analyseStretch(p, cylinderFace(p, 5), si).ok);              // étirer : un trou n'est pas un axe
    TopoDS_Shape out;
    QVERIFY(!moveHole(p, planarFace(p, gp::DX(), 200), gp_Vec(1, 0, 0), out).ok);
    QVERIFY(!stretchPart(p, planarFace(p, gp::DX(), 200), -200, std::nan(""), out).ok);   // longueur nulle
}

// Axe Ø8 x 300 selon X (comme les axes de la Zortrax M200) : allongement depuis la face cylindrique,
// du côté du point cliqué, ou du côté imposé.
void TestDirectEdit::stretchRodFromCylinderFace() {
    const TopoDS_Shape rod = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 10, 20), gp::DX()), 4, 300).Shape();
    const TopoDS_Face side = cylinderFace(rod, 4);
    QVERIFY(!side.IsNull());
    const double v0 = volume(rod);
    double x0, y0, z0, x1, y1, z1;

    // Clic près de x = 280 : l'extrémité x = 300 avance.
    const gp_Pnt nearEnd(280, 10, 24);
    StretchInfo si;
    QVERIFY(analyseStretch(rod, side, si, &nearEnd).ok);
    QVERIFY(si.alongAxis);
    QVERIFY(si.direction.IsEqual(gp::DX(), 1e-9));
    QCOMPARE(qRound(si.length() * 1000), 300000);
    TopoDS_Shape out;
    QVERIFY(stretchPart(rod, side, 25, std::nan(""), out, nullptr, &nearEnd).ok);
    box(out, x0, y0, z0, x1, y1, z1);
    QVERIFY(std::abs(x0) < 1e-6 && std::abs(x1 - 325) < 1e-6);
    QVERIFY(std::abs(volume(out) - v0 - kPi * 16 * 25) < 1e-4);

    // Clic près de x = 10 : c'est l'extrémité x = 0 qui recule ; raccourcir de 50.
    const gp_Pnt nearStart(10, 6, 20);
    QVERIFY(analyseStretch(rod, side, si, &nearStart).ok);
    QVERIFY(si.direction.IsEqual(gp::DX().Reversed(), 1e-9));
    QVERIFY(stretchPart(rod, side, -50, std::nan(""), out, nullptr, &nearStart).ok);
    box(out, x0, y0, z0, x1, y1, z1);
    QVERIFY(std::abs(x0 - 50) < 1e-6 && std::abs(x1 - 300) < 1e-6);

    // Sens imposé (« Allonger de l'autre côté ») ; une direction non parallèle à l'axe est refusée.
    const gp_Dir minusX = gp::DX().Reversed();
    QVERIFY(stretchPart(rod, side, 10, std::nan(""), out, nullptr, &nearEnd, &minusX).ok);
    box(out, x0, y0, z0, x1, y1, z1);
    QVERIFY(std::abs(x0 + 10) < 1e-6 && std::abs(x1 - 300) < 1e-6);
    const gp_Dir dz = gp::DZ();
    QVERIFY(!analyseStretch(rod, side, si, nullptr, &dz).ok);
}

QTEST_GUILESS_MAIN(TestDirectEdit)
#include "test_directedit.moc"
