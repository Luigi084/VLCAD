// Symétrie d'esquisse (alpha 0.36) : contrainte « Symétrique », copie miroir liée, géométrie de construction.
#include <QtTest>
#include <cmath>
#include <limits>

#include "geom/Feature.h"
#include "geom/Profile.h"
#include "geom/ShapeProps.h"
#include "geom/SketchClipboard.h"
#include "geom/SketchEdit.h"
#include "geom/SketchModel.h"
#include "geom/SketchSolver.h"
#include "project/Project.h"

using namespace cao::geom;

namespace {

const double NaN = std::numeric_limits<double>::quiet_NaN();
const double kPi = 3.14159265358979323846;

Entity2D line(double x1, double y1, double x2, double y2) {
    Entity2D e;
    e.kind = EntityKind::Line;
    e.a = {x1, y1};
    e.b = {x2, y2};
    return e;
}
Entity2D circle(double x, double y, double r) {
    Entity2D e;
    e.kind = EntityKind::Circle;
    e.center = {x, y};
    e.radius = r;
    return e;
}
Entity2D arc(double x, double y, double r, double a0, double a1) {
    Entity2D e;
    e.kind = EntityKind::Arc;
    e.center = {x, y};
    e.radius = r;
    e.startDeg = a0;
    e.endDeg = a1;
    return e;
}
Entity2D axisLine(double x1, double y1, double x2, double y2) {
    Entity2D e = line(x1, y1, x2, y2);
    e.layer = kAxisLayer;
    return e;
}
bool near(double a, double b, double tol = 1e-6) { return std::abs(a - b) <= tol; }
bool same(const Vec2& a, const Vec2& b, double tol = 1e-6) { return near(a.x, b.x, tol) && near(a.y, b.y, tol); }
// q est le symétrique de p par rapport à la ligne d'axe (dans l'état actuel de l'esquisse).
bool mirrored(const Vec2& p, const Vec2& q, const Entity2D& axis) { return same(reflectPoint(p, axis.a, axis.b), q); }
int count(const Drawing& d, ConstraintType t) {
    int n = 0;
    for (const SketchConstraint& c : d.constraints) n += c.type == t ? 1 : 0;
    return n;
}
double volumeOf(const TopoDS_Shape& s) { return computeProps(s).volume; }

} // namespace

class TestSymmetry : public QObject {
    Q_OBJECT
private slots:
    void reflect() {
        QVERIFY(same(reflectPoint({3, 4}, {0, 0}, {0, 1}), {-3, 4}));
        QVERIFY(same(reflectPoint({3, 4}, {0, 0}, {1, 1}), {4, 3}));
        QVERIFY(same(reflectPoint({2, 0}, {0, 0}, {0, 5}), {-2, 0}));
    }

    void symmetricLinesFollowDimension() {
        // Deux lignes presque symétriques par rapport à un axe vertical fixe (construction).
        Drawing d;
        d.entities = {line(-30, 0, -10, 20), line(11, 19, 29.5, 1), axisLine(0, -10, 0, 40)};   // 2e ligne tracée à l'envers
        ensureIds(d);
        QVERIFY(addConstraint(d, ConstraintType::Fixed, {2}, NaN).ok);
        SolveResult r;
        const IoResult res = addConstraint(d, ConstraintType::Symmetric, {0, 1, 2}, NaN, &r);
        QVERIFY2(res.ok, res.message.c_str());
        QCOMPARE(count(d, ConstraintType::Symmetric), 2);
        // Extrémités appariées au plus près de la symétrie : départ de l'une avec l'arrivée de l'autre.
        const Entity2D& ax = d.entities[2];
        QVERIFY(mirrored(d.entities[0].a, d.entities[1].b, ax));
        QVERIFY(mirrored(d.entities[0].b, d.entities[1].a, ax));
        // L'original change (cote de longueur) : la copie suit.
        QVERIFY(addConstraint(d, ConstraintType::Length, {0}, 40).ok);
        QVERIFY(near(lineLength(d.entities[1]), 40));
        QVERIFY(mirrored(d.entities[0].a, d.entities[1].b, d.entities[2]));
        QVERIFY(mirrored(d.entities[0].b, d.entities[1].a, d.entities[2]));
        // Déjà posée.
        QVERIFY(!addConstraint(d, ConstraintType::Symmetric, {0, 1, 2}, NaN).ok);
        // Supprimer les contraintes de l'axe retire les symétries.
        QVERIFY(removeConstraintsOf(d, {2}) >= 2);
        QCOMPARE(count(d, ConstraintType::Symmetric), 0);
    }

    void axisFromSelectionOrder() {
        // Sans ligne de construction : l'axe est la dernière entité sélectionnée (ici la ligne oblique).
        Drawing d;
        d.entities = {line(0, 0, 10, 0), line(0, 0, 10, 10), line(0, 1, 0, 9)};
        ensureIds(d);
        QVERIFY(addConstraint(d, ConstraintType::Symmetric, {2, 0, 1}, NaN).ok);
        const SketchConstraint& c = d.constraints.back();
        QCOMPARE(c.type, ConstraintType::Symmetric);
        QCOMPARE(c.e3, d.entities[1].id);
        // La ligne verticale et l'horizontale sont symétriques par rapport à la diagonale.
        QVERIFY(mirrored(d.entities[0].b, d.entities[2].b, d.entities[1]) || mirrored(d.entities[0].a, d.entities[2].b, d.entities[1]));
    }

    void singleLineCirclesArcs() {
        // Une ligne seule et l'axe : ses extrémités deviennent symétriques (perpendiculaire, centrée sur l'axe).
        Drawing d;
        d.entities = {line(-10, 5, 12, 5.5), axisLine(0, 0, 0, 30)};
        ensureIds(d);
        QVERIFY(addConstraint(d, ConstraintType::Fixed, {1}, NaN).ok);
        QVERIFY(addConstraint(d, ConstraintType::Symmetric, {0, 1}, NaN).ok);
        QVERIFY(near(d.entities[0].a.y, d.entities[0].b.y));
        QVERIFY(near(d.entities[0].a.x, -d.entities[0].b.x));

        // Deux cercles : centres symétriques et rayons égaux ; le diamètre de l'un pilote l'autre.
        Drawing c;
        c.entities = {circle(-20, 10, 5), circle(19, 11, 6), axisLine(0, 0, 0, 30)};
        ensureIds(c);
        QVERIFY(addConstraint(c, ConstraintType::Fixed, {2}, NaN).ok);
        QVERIFY(addConstraint(c, ConstraintType::Symmetric, {0, 1, 2}, NaN).ok);
        QCOMPARE(count(c, ConstraintType::Equal), 1);
        QVERIFY(mirrored(c.entities[0].center, c.entities[1].center, c.entities[2]));
        QVERIFY(addConstraint(c, ConstraintType::Diameter, {0}, 16).ok);
        QVERIFY(near(c.entities[1].radius, 8));

        // Deux arcs : extrémités appariées en sens inverse, rayons égaux.
        Drawing a;
        a.entities = {arc(-20, 0, 10, 0, 90), arc(20.5, 0.3, 10.2, 90, 180), axisLine(0, -20, 0, 20)};
        ensureIds(a);
        QVERIFY(addConstraint(a, ConstraintType::Fixed, {2}, NaN).ok);
        QVERIFY(addConstraint(a, ConstraintType::Symmetric, {0, 1, 2}, NaN).ok);
        QVERIFY(mirrored(arcStart(a.entities[0]), arcEnd(a.entities[1]), a.entities[2]));
        QVERIFY(mirrored(arcEnd(a.entities[0]), arcStart(a.entities[1]), a.entities[2]));
        QVERIFY(near(a.entities[0].radius, a.entities[1].radius));
        QVERIFY(mirrored(a.entities[0].center, a.entities[1].center, a.entities[2]));

        // Refus : types différents, cercle seul, sélection incomplète.
        Drawing m;
        m.entities = {line(-10, 0, -5, 5), circle(8, 2, 2), axisLine(0, 0, 0, 10)};
        ensureIds(m);
        QVERIFY(!addConstraint(m, ConstraintType::Symmetric, {0, 1, 2}, NaN).ok);
        QVERIFY(!addConstraint(m, ConstraintType::Symmetric, {1, 2}, NaN).ok);
        QVERIFY(!addConstraint(m, ConstraintType::Symmetric, {2}, NaN).ok);
    }

    void mirrorHalfProfileGivesClosedSolid() {
        // Demi-profil ouvert (lignes + un arc), extrémités sur l'axe x = 0 ; l'axe est une ligne ordinaire.
        Drawing d;
        d.entities = {line(0, 0, 30, 0), line(30, 0, 30, 10), arc(30, 20, 10, 270, 360), line(40, 20, 0, 40), line(-0, -5, 0, 50)};
        ensureIds(d);
        MirrorReport rep;
        const IoResult res = mirrorEntities(d, {0, 1, 2, 3}, 4, &rep);
        QVERIFY2(res.ok, res.message.c_str());
        QCOMPARE(int(rep.added.size()), 4);
        QCOMPARE(rep.linked, 4);
        QVERIFY(rep.axisConverted);
        QVERIFY(isConstruction(d.entities[4]));
        // Copies : lignes et arc symétriques (l'arc est parcouru en sens inverse).
        QVERIFY(same(d.entities[5].a, {0, 0}) && same(d.entities[5].b, {-30, 0}));
        QVERIFY(same(arcStart(d.entities[7]), {-40, 20}) && same(arcEnd(d.entities[7]), {-30, 10}));
        // Points sur l'axe : posés dessus (2), pas de symétrie avec eux-mêmes ; un seul lien par jonction (3).
        QCOMPARE(count(d, ConstraintType::PointOnEntity), 2);
        QCOMPARE(count(d, ConstraintType::Symmetric), 3);
        QCOMPARE(count(d, ConstraintType::Equal), 1);

        // Profil complet fermé (l'axe de construction n'y entre pas) : volume = 2 x demi-surface x 10.
        std::vector<Feature> h{makeExtrude(d, frameOf(SketchPlane::XY), "plan XY", FeatureOp::NewBody, 10, false, false)};
        TopoDS_Shape s;
        const IoResult rb = rebuildPart(h, s);
        QVERIFY2(rb.ok, rb.message.c_str());
        // Demi-surface exacte : polygone (0,0) (30,0) (30,10) (40,20) (0,40) = 1050, plus le segment de l'arc
        // (quart de cercle R 10 bombé vers l'extérieur) = R²/2 (π/2 - 1).
        const double half = 1050 + 50 * (kPi / 2 - 1);
        QVERIFY2(near(volumeOf(s), 2 * half * 10, 1e-6 * half), qPrintable(QString::number(volumeOf(s))));

        // L'original change : la copie suit, le profil reste fermé et symétrique, sans contrainte redondante.
        SolveResult sr;
        QVERIFY(addConstraint(d, ConstraintType::Length, {1}, 15, &sr).ok);
        QCOMPARE(sr.redundant, 0);
        QVERIFY(near(lineLength(d.entities[6]), 15));
        for (int k = 0; k < 4; ++k) {
            const Entity2D& o = d.entities[size_t(k)];
            const Entity2D& m = d.entities[size_t(5 + k)];
            if (o.kind == EntityKind::Line) QVERIFY(mirrored(o.a, m.a, d.entities[4]) && mirrored(o.b, m.b, d.entities[4]));
        }
        h[0].sketch = d;
        QVERIFY(rebuildPart(h, s).ok);

        // Projet : symétries relues à l'identique (axe compris), calque de construction gardé.
        cao::project::ProjectData in;
        Part part;
        part.name = "Symétrique";
        part.shape = s;
        part.history = h;
        in.parts.push_back(part);
        const QByteArray json = cao::project::projectToJson(in);
        QVERIFY(json.contains("\"symmetric\"") && json.contains("\"e3\""));
        cao::project::ProjectData out;
        QVERIFY(cao::project::projectFromJson(json, out).ok);
        const Drawing& back = out.parts[0].history[0].sketch;
        QCOMPARE(count(back, ConstraintType::Symmetric), 3);
        QCOMPARE(back.entities[4].layer, std::string(kAxisLayer));
        for (const SketchConstraint& c : back.constraints)
            if (c.type == ConstraintType::Symmetric) QCOMPARE(c.e3, d.entities[4].id);
        TopoDS_Shape s2;
        QVERIFY(rebuildPart(out.parts[0].history, s2).ok);
        QVERIFY(near(volumeOf(s2), volumeOf(s), 1e-6));
    }

    void mirrorEdgeCases() {
        // Entité sur l'axe : pas copiée ; polyligne : copiée (bombés inversés) sans lien ; axe invalide refusé.
        Drawing d;
        Entity2D poly;
        poly.kind = EntityKind::Polyline;
        poly.points = {{5, 0}, {10, 0}, {10, 5}};
        poly.bulges = {0.5, 0, 0};
        d.entities = {line(0, 2, 0, 8), poly, axisLine(0, -10, 0, 10), circle(5, 5, 1)};
        ensureIds(d);
        MirrorReport rep;
        QVERIFY(mirrorEntities(d, {0, 1, 3}, 2, &rep).ok);
        QCOMPARE(rep.onAxis, 1);
        QCOMPARE(int(rep.added.size()), 2);
        QCOMPARE(rep.linked, 1);       // le cercle seulement
        QVERIFY(!rep.axisConverted);   // déjà une ligne de construction
        const Entity2D& pm = d.entities[size_t(rep.added[0])];
        QCOMPARE(pm.kind, EntityKind::Polyline);
        QVERIFY(same(pm.points[1], {-10, 0}));
        QVERIFY(near(pm.bulges[0], -0.5));
        QVERIFY(same(d.entities[size_t(rep.added[1])].center, {-5, 5}));
        // Rien d'autre que l'axe, ou un axe qui n'est pas une ligne : refus, esquisse inchangée.
        const Drawing before = d;
        QVERIFY(!mirrorEntities(d, {2}, 2).ok);
        QVERIFY(!mirrorEntities(d, {0}, 3).ok);
        QCOMPARE(d.entities.size(), before.entities.size());

        // Copier-coller : la symétrie suit si l'axe est copié aussi, disparaît sinon.
        Drawing c;
        c.entities = {circle(-5, 0, 2), axisLine(0, -5, 0, 5)};
        ensureIds(c);
        QVERIFY(mirrorEntities(c, {0}, 1).ok);
        QCOMPARE(count(c, ConstraintType::Symmetric), 1);
        const Drawing withAxis = copyEntities(c, {0, 1, 2});
        QCOMPARE(count(withAxis, ConstraintType::Symmetric), 1);
        const Drawing withoutAxis = copyEntities(c, {0, 2});
        QCOMPARE(count(withoutAxis, ConstraintType::Symmetric), 0);
        Drawing target = c;
        pasteEntities(target, withAxis, 50, 0);
        QCOMPARE(count(target, ConstraintType::Symmetric), 2);
        const SketchConstraint& pasted = target.constraints.back().type == ConstraintType::Symmetric
                                             ? target.constraints.back() : target.constraints[target.constraints.size() - 2];
        QVERIFY(pasted.e3 != c.entities[1].id);
        QVERIFY(solveSketch(target).ok);
    }

    void revolveHalfProfileAgainstConstructionAxis() {
        // Demi-profil ouvert, extrémités sur un axe de construction : la révolution le referme le long de l'axe.
        Drawing d;
        d.entities = {line(0, 0, 30, 0), line(30, 0, 30, 10), arc(30, 20, 10, 270, 360), line(40, 20, 0, 40), axisLine(0, -5, 0, 50)};
        ensureIds(d);
        Feature f;
        f.kind = FeatureKind::Revolve;
        f.op = FeatureOp::NewBody;
        f.name = "Révolution";
        f.sketch = d;
        f.frame = frameOf(SketchPlane::XY);
        f.axisId = d.entities[4].id;
        f.angle = 360;
        TopoDS_Shape s;
        const IoResult r = rebuildPart({f}, s);
        QVERIFY2(r.ok, r.message.c_str());
        // Pappus : V = 2π ∫ x dA (polygone + segment d'arc, intégré à part : 106 957,789 mm³).
        QVERIFY2(near(volumeOf(s), 106957.789, 0.01), qPrintable(QString::number(volumeOf(s), 'f', 3)));
        // closeOnAxis seul : extrémités hors de l'axe -> rien d'ajouté.
        Drawing open;
        open.entities = {line(5, 0, 30, 0), line(30, 0, 30, 10)};
        QVERIFY(!closeOnAxis(open, {0, -5}, {0, 50}));
        QCOMPARE(open.entities.size(), size_t(2));
        Drawing half;
        half.entities = {line(0, 0, 30, 0), line(30, 0, 30, 10), line(30, 10, 0, 10)};
        QVERIFY(closeOnAxis(half, {0, -5}, {0, 50}));
        QCOMPARE(half.entities.size(), size_t(4));
    }

    void constructionNotInProfile() {
        // Rectangle + ligne de construction qui le traverse et touche ses sommets : profil inchangé.
        Drawing d;
        for (const Entity2D& e : rectangleLines({0, 0}, {40, 20})) d.entities.push_back(e);
        d.entities.push_back(axisLine(0, 0, 40, 20));
        Entity2D ref = circle(20, 10, 30);
        ref.layer = kAxisLayer;   // cercle de construction (cercle de perçage d'un DXF…)
        d.entities.push_back(ref);
        ensureIds(d);
        std::vector<Feature> h{makeExtrude(d, frameOf(SketchPlane::XY), "plan XY", FeatureOp::NewBody, 5, false, false)};
        TopoDS_Shape s;
        QVERIFY(rebuildPart(h, s).ok);
        QVERIFY(near(volumeOf(s), 40 * 20 * 5, 1e-6));
    }
};

QTEST_GUILESS_MAIN(TestSymmetry)
#include "test_symmetry.moc"
