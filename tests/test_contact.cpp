// Déplacement jusqu'au contact (assemblages).
#include <QtTest>
#include <cmath>

#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <gp_Ax2.hxx>

#include "geom/Contact.h"
#include "geom/Feature.h"
#include "geom/MeshIO.h"

using namespace cao::geom;

namespace {
TopoDS_Shape box(double x, double y, double z, double dx, double dy, double dz) {
    return BRepPrimAPI_MakeBox(gp_Pnt(x, y, z), dx, dy, dz).Shape();
}
} // namespace

class TestContact : public QObject {
    Q_OBJECT
private slots:
    void boxesFaceToFace() {
        const TopoDS_Shape a = box(0, 0, 0, 10, 10, 10);
        const TopoDS_Shape wall = box(30, -5, -5, 5, 20, 20);
        ContactResult r = contactAlong(a, {wall}, gp::DX());
        QVERIFY(r.hit);
        QCOMPARE(r.obstacle, 0);
        QVERIFY(std::abs(r.distance - 20.0) < 1e-9);
        // Sens opposé : rien.
        QVERIFY(!contactAlong(a, {wall}, -gp::DX()).hit);
        // Obstacle décalé hors du couloir : rien.
        QVERIFY(!contactAlong(a, {box(30, 50, 0, 5, 5, 5)}, gp::DX()).hit);
        // Plus petit obstacle face au centre (aucun sommet de A ne le touche) : trouvé par les rayons inverses.
        r = contactAlong(a, {box(25, 4, 4, 2, 2, 2)}, gp::DX());
        QVERIFY(r.hit);
        QVERIFY(std::abs(r.distance - 15.0) < 1e-9);
        // Le plus proche de plusieurs obstacles.
        r = contactAlong(a, {wall, box(18, 0, 0, 1, 1, 1)}, gp::DX());
        QCOMPARE(r.obstacle, 1);
        QVERIFY(std::abs(r.distance - 8.0) < 1e-9);
        // Déjà en contact sur la face avant : course nulle ; contact latéral seul : libre.
        QVERIFY(std::abs(contactAlong(a, {box(10, 0, 0, 5, 5, 5)}, gp::DX()).distance) < 1e-9);
        QVERIFY(!contactAlong(a, {box(0, 10, 0, 50, 5, 5)}, gp::DX()).hit);
        // Direction quelconque (diagonale) : contact avec la paroi en x = 30.
        const gp_Dir diag(1, 1, 0);
        r = contactAlong(a, {box(30, -100, -5, 5, 200, 20)}, diag);
        QVERIFY(r.hit);
        QVERIFY(std::abs(r.distance - 20.0 * std::sqrt(2.0)) < 1e-6);
    }

    void curvedAndMesh() {
        // Cylindre (axe Z, R 5) qui descend sur une plaque : contact exact (face plane du bas).
        const TopoDS_Shape cyl = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, 20), gp::DZ()), 5, 10).Shape();
        const TopoDS_Shape plate = box(-20, -20, 0, 40, 40, 2);
        ContactResult r = contactAlong(cyl, {plate}, -gp::DZ());
        QVERIFY(r.hit);
        QVERIFY(std::abs(r.distance - 18.0) < 1e-9);
        // Sphère R 10 (centre x = 0) poussée vers une paroi en x = 25 : 15 mm, à la flèche du maillage près.
        const TopoDS_Shape sphere = BRepPrimAPI_MakeSphere(gp_Pnt(0, 0, 0), 10).Shape();
        r = contactAlong(sphere, {box(25, -30, -30, 5, 60, 60)}, gp::DX());
        QVERIFY(r.hit);
        QVERIFY2(std::abs(r.distance - 15.0) < 0.05, qPrintable(QString::number(r.distance, 'f', 6)));
        QVERIFY(r.distance >= 15.0 - 1e-9);   // un maillage inscrit ne s'arrête jamais avant la vraie surface
        // Maillage (STL / OBJ / 3MF) : cube triangulé déplacé contre une boîte.
        TriMesh m;
        for (int i = 0; i < 8; ++i) m.nodes.emplace_back(i & 1 ? 10 : 0, i & 2 ? 10 : 0, i & 4 ? 10 : 0);
        const int q[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
        for (const auto& f : q) {
            m.triangles.push_back({f[0], f[1], f[2]});
            m.triangles.push_back({f[0], f[2], f[3]});
        }
        const TopoDS_Shape meshCube = meshToShape(m);
        r = contactAlong(meshCube, {box(-5, -5, -40, 20, 20, 3)}, -gp::DZ());
        QVERIFY(r.hit);
        QVERIFY(std::abs(r.distance - 37.0) < 1e-9);
        // Et le déplacement lui-même (fonction Déplacement) : la copie est au bon endroit.
        const TopoDS_Shape moved = translated(meshCube, 0, 0, -r.distance);
        QVERIFY(std::abs(contactAlong(moved, {box(-5, -5, -40, 20, 20, 3)}, -gp::DZ()).distance) < 1e-9);
    }
};

QTEST_GUILESS_MAIN(TestContact)
#include "test_contact.moc"
