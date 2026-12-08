// Carte de courbure (alpha 0.36) : courbure évaluée aux nœuds du maillage d'affichage.
#include <QtTest>
#include <cmath>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS_Edge.hxx>

#include "geom/Curvature.h"

using namespace cao::geom;

namespace {
// Plus petite / plus grande courbure trouvée, et nombre de nœuds près d'une valeur.
void range(const CurvatureMesh& m, double& lo, double& hi) {
    lo = 1e300;
    hi = -1e300;
    for (double k : m.curvature) { lo = std::min(lo, k); hi = std::max(hi, k); }
}
int near(const CurvatureMesh& m, double k, double tol) {
    int n = 0;
    for (double c : m.curvature) n += std::abs(c - k) <= tol ? 1 : 0;
    return n;
}
} // namespace

class TestCurvature : public QObject {
    Q_OBJECT
private slots:
    void scale() {
        QCOMPARE(curvatureScale(0), 0.0);
        QCOMPARE(curvatureScale(1e-4), 0.0);                       // R 10 m : plat
        QVERIFY(std::abs(curvatureScale(0.01) - 1.0) < 1e-12);     // R 100
        QVERIFY(std::abs(curvatureScale(0.1) - 2.0) < 1e-12);      // R 10
        QCOMPARE(curvatureScale(5.0), kCurvatureScaleMax);         // R 0,2 : plafonné
    }

    void boxIsFlat() {
        CurvatureMesh m;
        QVERIFY(curvatureMesh(BRepPrimAPI_MakeBox(40, 20, 10).Shape(), m).ok);
        QVERIFY(!m.nodes.empty() && m.triangles.size() >= 12);
        QCOMPARE(m.curvature.size(), m.nodes.size());
        double lo, hi;
        range(m, lo, hi);
        QCOMPARE(lo, 0.0);
        QCOMPARE(hi, 0.0);
        QCOMPARE(m.meshFaces, 0);
    }

    void cylinderAndSphere() {
        // Cylindre R 10 : 1/10 sur le côté, 0 sur les bouchons.
        CurvatureMesh c;
        QVERIFY(curvatureMesh(BRepPrimAPI_MakeCylinder(10, 30).Shape(), c).ok);
        double lo, hi;
        range(c, lo, hi);
        QCOMPARE(lo, 0.0);
        QVERIFY(std::abs(hi - 0.1) < 1e-9);
        QVERIFY(near(c, 0.1, 1e-9) > 10);
        // Sphère R 5 : 1/5 partout, pôles compris (courbure indéfinie au pôle : prise juste à côté).
        CurvatureMesh s;
        QVERIFY(curvatureMesh(BRepPrimAPI_MakeSphere(5).Shape(), s).ok);
        QCOMPARE(near(s, 0.2, 1e-6), int(s.nodes.size()));
    }

    void filletShowsSmallRadius() {
        // Boîte percée d'un trou Ø 8 et arêtes du dessus arrondies R 1 : 1/1, 1/4 et 0 présents.
        TopoDS_Shape box = BRepPrimAPI_MakeBox(40, 30, 10).Shape();
        box = BRepAlgoAPI_Cut(box, BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(20, 15, -1), gp::DZ()), 4, 12).Shape()).Shape();
        BRepFilletAPI_MakeFillet f(box);
        for (TopExp_Explorer ex(box, TopAbs_EDGE); ex.More(); ex.Next()) {
            const TopoDS_Edge e = TopoDS::Edge(ex.Current());
            TopExp_Explorer vx(e, TopAbs_VERTEX);
            // Arêtes droites du contour extérieur à z = 10.
            bool top = true;
            for (; vx.More(); vx.Next()) top = top && std::abs(BRep_Tool::Pnt(TopoDS::Vertex(vx.Current())).Z() - 10) < 1e-9;
            if (top && BRepAdaptor_Curve(e).GetType() == GeomAbs_Line) f.Add(1.0, e);
        }
        f.Build();
        QVERIFY(f.IsDone());
        CurvatureMesh m;
        QVERIFY(curvatureMesh(f.Shape(), m).ok);
        QVERIFY(near(m, 1.0, 1e-6) > 0);
        QVERIFY(near(m, 0.25, 1e-9) > 0);
        QVERIFY(near(m, 0.0, 0) > 0);
        // Triangles valides.
        for (const auto& t : m.triangles)
            for (int i : t) QVERIFY(i >= 0 && i < int(m.nodes.size()));
        QVERIFY(!curvatureMesh(TopoDS_Shape(), m).ok);
    }
};

QTEST_GUILESS_MAIN(TestCurvature)
#include "test_curvature.moc"
