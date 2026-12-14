// Mise en plan cotée (bêta 0.6) : cotes d'encombrement, repères de perçage, positions, filets ISO 6410.
#include <QtTest>
#include <QFile>
#include <cmath>

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>

#include "geom/Drafting.h"
#include "geom/Dxf.h"
#include "geom/Feature.h"
#include "geom/HoleWizard.h"
#include "geom/Projection.h"

using namespace cao::geom;

namespace {
// Plaque 60 × 40 × 10, 4 taraudages M6 borgnes (profondeur 12 → débouchants dans 10 mm ? non : 8 de profondeur).
std::vector<Feature> plate() {
    Feature box;
    box.kind = FeatureKind::Box;
    box.sx = 60; box.sy = 40; box.sz = 10;
    box.name = "Boîte";
    box.id = 1;
    Feature hole;
    hole.kind = FeatureKind::Hole;
    hole.op = FeatureOp::Cut;
    hole.name = "Perçage 1";
    hole.id = 2;
    hole.frame = Frame3{0, 0, 10, 0, 0, 1, 1, 0, 0};
    for (Vec2 c : {Vec2{10, 10}, Vec2{50, 10}, Vec2{10, 30}, Vec2{50, 30}}) {
        Entity2D e;
        e.kind = EntityKind::Circle;
        e.center = c;
        e.radius = 1;
        hole.sketch.entities.push_back(e);
    }
    hole.hole = standardHole(HoleType::Tapped, "M6");
    hole.hole.through = false;
    hole.hole.depth = 8;
    hole.hole.threadDepth = 6;
    hole.hole.tipAngle = 0;
    return {box, hole};
}
// Tige Ø 8 × 40 (axe Z, z de 0 à 40), filetage M8 modélisé sur 20 mm depuis le haut.
std::vector<Feature> shaft() {
    Feature c;
    c.kind = FeatureKind::Cylinder;
    c.radius = 4;
    c.height = 40;
    c.name = "Cylindre 1";
    c.id = 1;
    Feature t;
    t.kind = FeatureKind::Thread;
    t.op = FeatureOp::Cut;
    t.name = "Filetage 1";
    t.id = 2;
    t.axisX = 0; t.axisY = 0; t.axisZ = 40;
    t.dir1x = 0; t.dir1y = 0; t.dir1z = -1;
    t.thread.diameter = 8;
    t.thread.pitch = 1.25;
    t.thread.length = 20;
    t.distance = 40;
    t.reverse = true;
    t.radius = 4;
    return {c, t};
}
int countTexts(const std::vector<DxfText>& t, const std::string& s) {
    int n = 0;
    for (const DxfText& x : t) n += x.text == s;
    return n;
}
}

class TestDrafting : public QObject {
    Q_OBJECT
private slots:
    void numbers() {
        QCOMPARE(QString::fromStdString(dimText(60, false)), QString("60"));
        QCOMPARE(QString::fromStdString(dimText(6.6, true)), QString("6,6"));
        QCOMPARE(QString::fromStdString(dimText(12.256, false)), QString("12.26"));
        QCOMPARE(QString::fromStdString(dimText(-0.001, false)), QString("0"));
    }

    void holesAndThreadsFromHistory() {
        TopoDS_Shape p;
        QVERIFY(rebuildPart(plate(), p).ok);
        const DraftPart d = draftInfo(p, plate(), false);
        QCOMPARE(int(d.holes.size()), 4);
        for (const DraftHole& h : d.holes) {
            QCOMPARE(QString::fromStdString(h.label), QString::fromUtf8("M6, prof. 6"));
            QCOMPARE(h.diameter, 5.0);
            QVERIFY(!h.through);
            QVERIFY(std::abs(h.depth - 8) < 1e-6);
            QVERIFY(h.dir.IsEqual(gp_Dir(0, 0, -1), 1e-9) && std::abs(h.start.Z() - 10) < 1e-6);
        }
        QCOMPARE(int(d.threads.size()), 4);
        for (const DraftThread& t : d.threads) QVERIFY(t.spec.internal && t.length == 6 && t.spec.diameter == 6);

        // Tige : filet modélisé retiré pour le dessin (cylindre plein), filetage extérieur repéré « M8 ».
        TopoDS_Shape s;
        QVERIFY(rebuildPart(shaft(), s).ok);
        TopoDS_Shape plain;
        QVERIFY(drawingShape(shaft(), plain));
        GProp_GProps g;
        BRepGProp::VolumeProperties(plain, g);
        QVERIFY(std::abs(g.Mass() - 3.14159265358979 * 16 * 40) < 1e-6);
        QVERIFY(!drawingShape(plate(), plain));   // rien à retirer
        const DraftPart ds = draftInfo(plain, shaft(), false);
        QCOMPARE(int(ds.holes.size()), 0);
        QCOMPARE(int(ds.threads.size()), 1);
        QCOMPARE(QString::fromStdString(ds.threads[0].label), QString("M8"));
        QCOMPARE(ds.threads[0].length, 20.0);
        // Pièce déplacée après le filetage : le filet suit le déplacement.
        std::vector<Feature> moved = shaft();
        Feature mv;
        mv.kind = FeatureKind::Move;
        mv.mx = -30;
        mv.my = 25;
        mv.id = 3;
        moved.push_back(mv);
        const DraftPart dm = draftInfo(plain, moved, false);
        QVERIFY(dm.threads[0].start.Distance(gp_Pnt(-30, 25, 40)) < 1e-9);

        // Trou lisse sans historique : « Ø… » ; lamage : un seul repère (le plus petit Ø) avec le libellé du lamage.
        std::vector<Feature> cb = plate();
        cb[1].hole = standardHole(HoleType::Counterbore, "M6");
        TopoDS_Shape pc;
        QVERIFY(rebuildPart(cb, pc).ok);
        const DraftPart dc = draftInfo(pc, cb, true);
        QCOMPARE(int(dc.holes.size()), 4);
        QCOMPARE(QString::fromStdString(dc.holes[0].label), QString::fromUtf8("Ø6,6, lamage Ø11 × 6"));
        QCOMPARE(int(dc.threads.size()), 0);
        const DraftPart bare = draftInfo(pc, {}, false);
        QCOMPARE(int(bare.holes.size()), 4);
        QCOMPARE(QString::fromStdString(bare.holes[0].label), QString::fromUtf8("Ø6.6"));
    }

    void threeViewsAnnotated() {
        TopoDS_Shape p, s, plain;
        QVERIFY(rebuildPart(plate(), p).ok);
        QVERIFY(rebuildPart(shaft(), s).ok);
        QVERIFY(drawingShape(shaft(), plain));
        // Plaque seule en 3 vues.
        ProjOptions o;
        o.hiddenLines = true;
        Drawing d;
        ProjReport rep;
        QVERIFY(projectParts({{"Plaque", p}}, ProjView::Front, ProjLayout::ThreeViews, o, d, &rep).ok);
        QCOMPARE(int(rep.placements.size()), 3);
        const ViewPlacement& front = rep.placements[0];
        const ViewPlacement& top = rep.placements[1];
        QCOMPARE(int(front.view), int(ProjView::Front));
        QVERIFY(std::abs((front.xmax - front.xmin) - 60) < 1e-6 && std::abs((front.ymax - front.ymin) - 10) < 1e-6);
        QVERIFY(std::abs((top.xmax - top.xmin) - 60) < 1e-6 && std::abs((top.ymax - top.ymin) - 40) < 1e-6);
        // La place d'une vue transforme bien un point 3D : coin (0, 0, 0) de la boîte en bas à gauche de la vue de dessus.
        QVERIFY(std::abs(top.dx - top.xmin) < 1e-6 && std::abs(top.dy - top.ymin) < 1e-6);

        std::vector<DraftPart> parts{draftInfo(p, plate(), false)};
        DraftOptions opt;
        Drawing ann;
        std::vector<DxfText> texts;
        annotateDrawing(rep.placements, ProjLayout::ThreeViews, parts, opt, ann, texts);
        // Encombrement : 60 et 10 sur la face, 40 sur le dessus (une seule fois chacune).
        QCOMPARE(countTexts(texts, "60"), 1);
        QCOMPARE(countTexts(texts, "40"), 1);
        // « 10 » : hauteur de la face, plus les positions x = 10 et y = 10 dans la vue de dessus.
        QCOMPARE(countTexts(texts, "10"), 3);
        QCOMPARE(countTexts(texts, "50"), 1);
        QCOMPARE(countTexts(texts, "30"), 1);
        // Un seul repère regroupé, dans la vue de dessus (entrée des trous vers l'observateur).
        QCOMPARE(countTexts(texts, "4 \xC3\x97 M6, prof. 6"), 1);
        for (const DxfText& t : texts)
            if (t.text.find("M6") != std::string::npos) QVERIFY(t.y > top.ymin && t.y < top.ymax + 20);
        int quarter = 0, hidden = 0, axes = 0;
        for (const Entity2D& e : ann.entities) {
            if (e.layer == kThreadLayer && e.kind == EntityKind::Arc) {
                ++quarter;
                QVERIFY(std::abs(e.radius - 3) < 1e-9 && e.startDeg == 90 && e.endDeg == 360);   // ¾ de cercle à D/2
                QVERIFY(e.center.y > top.ymin && e.center.y < top.ymax);
            }
            if (e.layer == kHiddenLayer) ++hidden;
            if (e.layer == kCenterLayer) ++axes;
        }
        QCOMPARE(quarter, 4);
        QCOMPARE(hidden, 4 * 3 * 2);   // 4 taraudages vus de côté dans la face et la gauche : 3 traits chacun
        QCOMPARE(axes, 4 * 2 + 4 * 2);  // croix d'axe dans le dessus, axe de chaque trou dans la face et la gauche

        // Tige en vue de face seule : traits fins à d3, trait fort de fin de filetage, repère « M8 » ; dessus : ¾ de
        // cercle à d3 (entrée en haut, vers l'observateur).
        for (ProjView v : {ProjView::Front, ProjView::Top}) {
            Drawing dv;
            ProjReport rv;
            QVERIFY(projectParts({{"Tige", plain}}, v, ProjLayout::Together, o, dv, &rv).ok);
            std::vector<DraftPart> sp{draftInfo(plain, shaft(), false)};
            Drawing av;
            std::vector<DxfText> tv;
            annotateDrawing(rv.placements, ProjLayout::Together, sp, opt, av, tv);
            const double d3 = threadMinorExternal(8, 1.25);
            int thin = 0, endLine = 0, arcs = 0;
            for (const Entity2D& e : av.entities) {
                if (e.layer == kThreadLayer && e.kind == EntityKind::Line) {
                    ++thin;
                    QVERIFY(std::abs(std::abs(e.a.x) - d3 / 2) < 1e-6 && std::abs(e.a.x - e.b.x) < 1e-9);
                    QVERIFY(std::abs(std::abs(e.a.y - e.b.y) - 20) < 1e-6);
                }
                if (e.layer == kVisibleLayer) {
                    ++endLine;
                    QVERIFY(std::abs(e.a.y - 20) < 1e-6 && std::abs(e.b.y - 20) < 1e-6 && std::abs(std::abs(e.a.x - e.b.x) - 8) < 1e-6);
                }
                if (e.layer == kThreadLayer && e.kind == EntityKind::Arc) {
                    ++arcs;
                    QVERIFY(std::abs(e.radius - d3 / 2) < 1e-9);
                }
            }
            if (v == ProjView::Front) {
                QCOMPARE(thin, 2);
                QCOMPARE(endLine, 1);
                QCOMPARE(countTexts(tv, "M8"), 1);
                QCOMPARE(countTexts(tv, "40"), 1);   // hauteur de la tige
                QCOMPARE(countTexts(tv, "8"), 1);    // largeur
            } else {
                QCOMPARE(arcs, 1);
                QCOMPARE(countTexts(tv, "M8"), 0);
            }
        }

        // DXF : textes tournés et centrés écrits avec leurs codes (50, 72, 11/21).
        const QString path = QDir::temp().filePath("vlcad_drafting.dxf");
        QVERIFY(writeDxf(path.toStdString(), ann, texts).ok);
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray dxf = f.readAll();
        QVERIFY(dxf.contains("\n50\n90"));
        QVERIFY(dxf.contains("\n72\n1\n"));
        QVERIFY(dxf.contains("CENTER"));
        QVERIFY(dxf.contains("COTES") && dxf.contains("AXES") && dxf.contains("FILETAGE"));
        Drawing back;
        DxfReport dr;
        QVERIFY(readDxf(path.toStdString(), back, dr).ok);   // les textes sont ignorés à la lecture
        QCOMPARE(back.entities.size(), ann.entities.size());
    }
};

QTEST_MAIN(TestDrafting)
#include "test_drafting.moc"
