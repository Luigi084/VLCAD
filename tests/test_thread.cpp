// Filetages et taraudages modélisés (bêta 0.5).
#include <QtTest>
#include <cmath>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <GProp_GProps.hxx>
#include <gp_Ax2.hxx>

#include <BRepAdaptor_Surface.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>

#include "geom/Feature.h"
#include "geom/HoleWizard.h"
#include "geom/ShapeProps.h"
#include "geom/Thread.h"
#include "project/Project.h"

using namespace cao::geom;

namespace {
double volumeOf(const TopoDS_Shape& s) {
    GProp_GProps p;
    volumeProperties(s, p);   // intégration précise (faces hélicoïdales)
    return p.Mass();
}
constexpr double kPi = 3.14159265358979323846;

// Face cylindrique de rayon r (la première trouvée).
TopoDS_Face cylinderFace(const TopoDS_Shape& s, double r) {
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) {
        BRepAdaptor_Surface a(TopoDS::Face(ex.Current()));
        if (a.GetType() == GeomAbs_Cylinder && std::abs(a.Cylinder().Radius() - r) < 1e-6) return TopoDS::Face(ex.Current());
    }
    return {};
}

// Arbre Ø 8 × 30 (axe Z, de z = 0 à 30) puis filetage.
std::vector<Feature> shaftHistory() {
    Feature c;
    c.kind = FeatureKind::Cylinder;
    c.radius = 4;
    c.height = 30;
    c.name = "Cylindre 1";
    c.id = 1;
    return {c};
}
Feature threadFeature(const ThreadPlacement& p, double d, double pitch, double length) {
    Feature t;
    t.kind = FeatureKind::Thread;
    t.op = FeatureOp::Cut;
    t.name = "Filetage 1";
    t.id = 2;
    t.axisX = p.start.X(); t.axisY = p.start.Y(); t.axisZ = p.start.Z();
    t.dir1x = p.dir.X(); t.dir1y = p.dir.Y(); t.dir1z = p.dir.Z();
    t.thread.diameter = d;
    t.thread.pitch = pitch;
    t.thread.length = length;
    t.thread.internal = p.internal;
    return t;
}
}

class TestThread : public QObject {
    Q_OBJECT
private slots:
    void table() {
        // ISO 261 / 262 : pas gros et fins vérifiés.
        QCOMPARE(coarsePitch(6), 1.0);
        QCOMPARE(coarsePitch(8), 1.25);
        QCOMPARE(coarsePitch(10), 1.5);
        QCOMPARE(coarsePitch(12), 1.75);
        QCOMPARE(coarsePitch(20), 2.5);
        QCOMPARE(coarsePitch(24), 3.0);
        QCOMPARE(coarsePitch(30), 3.5);
        QCOMPARE(coarsePitch(9), 0.0);
        int fineM10 = 0, coarse = 0;
        for (const ThreadSize& t : threadSizes()) {
            if (t.d == 10 && !t.coarse) ++fineM10;
            if (t.coarse) ++coarse;
            QVERIFY(t.pitch <= t.d / 4.0 + 1e-9);
        }
        QCOMPARE(fineM10, 2);   // M10 × 1,25 et M10 × 1
        QCOMPARE(coarse, 20);
        // Diamètres du profil de base (ISO 724) : M6 → D1 4,917, d3 4,773, d2 5,350 ; M8 → D1 6,647, d3 6,466.
        QVERIFY(std::abs(threadMinorInternal(6, 1) - 4.917) < 5e-4);
        QVERIFY(std::abs(threadMinorExternal(6, 1) - 4.773) < 5e-4);
        QVERIFY(std::abs(threadPitchDiameter(6, 1) - 5.350) < 5e-4);
        QVERIFY(std::abs(threadMinorInternal(8, 1.25) - 6.647) < 5e-4);
        QVERIFY(std::abs(threadMinorExternal(8, 1.25) - 6.466) < 5e-4);
        QCOMPARE(QString::fromStdString(threadDesignation(8, 1.25)), QString("M8"));
        QCOMPARE(QString::fromStdString(threadDesignation(8, 1)), QString::fromUtf8("M8 × 1"));
        QCOMPARE(QString::fromStdString(threadDesignation(12, 1.25, true)), QString::fromUtf8("M12 × 1,25"));
        QCOMPARE(QString::fromStdString(threadDesignation(2.5, 0.45, true)), QString::fromUtf8("M2,5"));
    }

    void flankAngle() {
        // Flancs à 60° (ISO 68-1) : la largeur du creux varie de 2 · tan 30° par mm de rayon, pour le taraudage comme
        // pour le filetage (la bêta 0.5 donnait 51° au taraudage). Mesure sur le volume enlevé par mm de hauteur, dans
        // deux couronnes minces : V/h = 2π/P · w(r) · r · dr.
        for (bool internal : {true, false}) {
            ThreadSpec s;
            s.diameter = 10;
            s.pitch = 1.5;
            s.internal = internal;
            const double r1 = (internal ? threadMinorInternal(10, 1.5) : threadMinorExternal(10, 1.5)) / 2.0 + 0.05;
            const double r2 = 4.95, dr = 1e-4;
            const double w1 = threadToolVolume(s, r1, r1 + dr, 1) * 1.5 / (2 * kPi * (r1 + dr / 2) * dr);
            const double w2 = threadToolVolume(s, r2, r2 + dr, 1) * 1.5 / (2 * kPi * (r2 + dr / 2) * dr);
            const double halfAngle = std::atan(std::abs(w2 - w1) / (r2 - r1) / 2.0) * 180.0 / kPi;
            QVERIFY2(std::abs(halfAngle - 30.0) < 1e-3, qPrintable(QString::number(halfAngle)));
            // Largeurs ISO : taraudage 3P/4 à D1 et P/8 à D ; filetage 7P/8 à d.
            if (internal) {
                const double rD1 = threadMinorInternal(10, 1.5) / 2.0;
                QVERIFY(std::abs(threadToolVolume(s, rD1, rD1 + dr, 1) * 1.5 / (2 * kPi * (rD1 + dr / 2) * dr) - 0.75 * 1.5) < 1e-4);
            }
        }
    }

    void screwFitsNut() {
        // Vis M6 et taraudage M6 partis du même plan (z = 0), dans le même sens : dans la couronne D1 < r < d, chaque
        // point est dans l'une des deux pièces et une seule (la dent de la vis remplit le creux du taraudage).
        ThreadSpec ext;
        ext.diameter = 6;
        ext.pitch = 1;
        ext.length = 20;
        ThreadSpec in = ext;
        in.internal = true;
        in.length = 21;
        TopoDS_Shape screw = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, -20), gp_Dir(0, 0, 1)), 3, 20).Shape();
        TopoDS_Shape nut = BRepPrimAPI_MakeBox(gp_Pnt(-8, -8, -20), gp_Pnt(8, 8, 0)).Shape();
        nut = BRepAlgoAPI_Cut(nut, BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, -21), gp_Dir(0, 0, 1)), 2.5, 22).Shape()).Shape();
        for (bool left : {false, true}) {
            ext.leftHand = in.leftHand = left;
            TopoDS_Shape te, ti;
            QVERIFY(threadTool(ext, te, 6).ok);
            QVERIFY(threadTool(in, ti, 5).ok);
            const TopoDS_Shape s = BRepAlgoAPI_Cut(screw, te).Shape(), n = BRepAlgoAPI_Cut(nut, ti).Shape();
            BRepClass3d_SolidClassifier cs(s), cn(n);
            int both = 0, none = 0, total = 0;
            for (int i = 0; i < 1500; ++i) {
                // points pseudo-aléatoires (suite de Weyl) dans 2,51 < r < 2,99 (au-delà du perçage Ø 5), −15 < z < −5
                const double u = std::fmod(i * 0.6180339887, 1.0), v = std::fmod(i * 0.7548776662, 1.0),
                             w = std::fmod(i * 0.5698402910, 1.0);
                const double r = 2.51 + 0.48 * u, a = 2 * kPi * v, z = -15 + 10 * w;
                const gp_Pnt p(r * std::cos(a), r * std::sin(a), z);
                cs.Perform(p, 1e-7);
                cn.Perform(p, 1e-7);
                const bool inS = cs.State() == TopAbs_IN, inN = cn.State() == TopAbs_IN;
                if (cs.State() == TopAbs_ON || cn.State() == TopAbs_ON) continue;
                ++total;
                if (inS && inN) ++both;
                if (!inS && !inN) ++none;
            }
            // Le classement d'OpenCASCADE (lancer de rayon) se trompe sur environ 1 point sur 1 500 près des surfaces
            // gauches, avec ou sans filet en contact (vérifié contre la géométrie exacte) : seuil de 0,2 %.
            QVERIFY(total > 1450);
            QVERIFY2(both + none <= total / 500, qPrintable(QStringLiteral("gauche %1 : dans les deux %2, dans aucune %3 sur %4")
                                                           .arg(left).arg(both).arg(none).arg(total)));
        }
    }

    void validation() {
        ThreadSpec s;
        QVERIFY(validateThread(s).ok);
        s.pitch = 2;   // > d/4
        QVERIFY(!validateThread(s).ok);
        s.pitch = 1;
        s.length = 0.5;
        QVERIFY(!validateThread(s).ok);
        s.length = 12;
        s.diameter = 0.5;
        QVERIFY(!validateThread(s).ok);
    }

    void ridgeVolume() {
        // Filet trapézoïdal : volume exact = spires · 2π · aire · rayon du centre de gravité.
        TopoDS_Shape r;
        const double rIn = 2.4, wIn = 0.7, rOut = 3.0, wOut = 0.125, P = 1.0, turns = 7.5;
        QVERIFY(helicalRidge(rIn, wIn, rOut, wOut, P, 0, turns, r).ok);
        QVERIFY(BRepCheck_Analyzer(r).IsValid());
        const double h = rOut - rIn, A = (wIn + wOut) / 2 * h, rc = rIn + h * (wIn + 2 * wOut) / (3 * (wIn + wOut));
        QVERIFY(std::abs(volumeOf(r) - turns * 2 * kPi * A * rc) < 1e-5);
        QVERIFY(!helicalRidge(rIn, 1.1, rOut, wOut, P, 0, 2, r).ok);   // plus large que le pas
    }

    void externalThread() {
        // Arbre Ø 8 × 30, filetage M8 sur 15 mm depuis le haut (z = 30).
        TopoDS_Shape shaft = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), 4, 30).Shape();
        ThreadSpec s;
        s.diameter = 8;
        s.pitch = 1.25;
        s.length = 15;
        TopoDS_Shape tool;
        QVERIFY(threadTool(s, tool).ok);
        gp_Trsf t;
        t.SetTranslation(gp_Vec(0, 0, 30));
        tool.Move(TopLoc_Location(t));
        BRepAlgoAPI_Cut cut(shaft, tool);
        QVERIFY(cut.IsDone());
        QVERIFY(BRepCheck_Analyzer(cut.Shape()).IsValid());
        const double removed = volumeOf(shaft) - volumeOf(cut.Shape());
        // Hauteur entièrement filetée : 15 mm moins la fin du filet (moins d'un pas) ; bornes exactes.
        const double perMm = threadToolVolume(s, 0, 4, 1);
        QVERIFY(removed > perMm * (15 - 1.25) && removed < perMm * 15);
        // La section la plus étroite est d3 : un plan à mi-hauteur du filet ne coupe rien en dessous de d3.
        TopoDS_Shape core = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)),
                                                     threadMinorExternal(8, 1.25) / 2 - 1e-3, 30).Shape();
        BRepAlgoAPI_Cut inside(core, cut.Shape());
        QVERIFY(volumeOf(inside.Shape()) < 1e-6);
        // Rien n'est enlevé au-dessous de la longueur filetée.
        TopoDS_Shape low = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), 4, 15 - 1e-3).Shape();
        BRepAlgoAPI_Cut lowCut(low, cut.Shape());
        QVERIFY(volumeOf(lowCut.Shape()) < 1e-6);
    }

    void tappedHoleModeled() {
        // Bloc 20 × 20 × 15, taraudage M6 borgne : perçage Ø 5 profondeur 12, filet 9 mm.
        HoleSpec h = standardHole(HoleType::Tapped, "M6");
        QCOMPARE(h.diameter, 5.0);
        h.depth = 12;
        h.threadDepth = 9;
        h.tipAngle = 0;
        h.threadModeled = true;
        QVERIFY(validateHole(h).ok);
        TopoDS_Shape tool;
        QVERIFY(holeTool(h, 0, tool).ok);
        TopoDS_Shape block = BRepPrimAPI_MakeBox(gp_Pnt(-10, -10, -15), gp_Pnt(10, 10, 0)).Shape();
        BRepAlgoAPI_Cut cut(block, tool);
        QVERIFY(cut.IsDone());
        QVERIFY(BRepCheck_Analyzer(cut.Shape()).IsValid());
        const double removed = volumeOf(block) - volumeOf(cut.Shape());
        ThreadSpec t;
        QVERIFY(holeThreadSpec(h, 0, t));
        QCOMPARE(t.diameter, 6.0);
        const double drill = kPi * 2.5 * 2.5 * 12;
        const double perMm = threadToolVolume(t, 2.5, 10, 1);
        QVERIFY2(removed > drill + perMm * (9 - 1.0) && removed < drill + perMm * 9, qPrintable(QStringLiteral("%1 %2 %3").arg(removed - drill).arg(perMm * 8).arg(perMm * 9)));
        // Pas fin : M6 × 0,75, perçage d − P = 5,25.
        h.threadPitch = 0.75;
        h.diameter = 5.25;
        QVERIFY(validateHole(h).ok);
        h.diameter = 4.5;   // < D1 : refusé
        QVERIFY(!validateHole(h).ok);
        h.diameter = 6.2;   // > d : refusé
        QVERIFY(!validateHole(h).ok);
        h.diameter = 5.25;
        h.size.clear();
        QVERIFY(!validateHole(h).ok);
        // Description.
        HoleSpec d = standardHole(HoleType::Tapped, "M8");
        d.threadModeled = true;
        QVERIFY(QString::fromStdString(holeDescription(d)).contains(QString::fromUtf8("filet modélisé")));
    }

    void placementAndFeature() {
        // Arbre : cylindre extérieur, libre aux deux bouts : départ en haut (z = 30), vers le bas.
        std::vector<Feature> h = shaftHistory();
        TopoDS_Shape shaft;
        QVERIFY(rebuildPart(h, shaft).ok);
        ThreadPlacement p;
        QVERIFY(threadPlacement(shaft, cylinderFace(shaft, 4), false, p).ok);
        QVERIFY(!p.internal);
        QCOMPARE(p.faceDiameter, 8.0);
        QVERIFY(p.start.Distance(gp_Pnt(0, 0, 30)) < 1e-6);
        QVERIFY(p.dir.IsEqual(gp_Dir(0, 0, -1), 1e-9));
        QVERIFY(std::abs(p.available - 30) < 1e-6);
        QVERIFY(p.farOpen);
        ThreadPlacement q;
        QVERIFY(threadPlacement(shaft, cylinderFace(shaft, 4), true, q).ok);   // autre extrémité
        QVERIFY(q.start.Distance(gp_Pnt(0, 0, 0)) < 1e-6 && q.dir.IsEqual(gp_Dir(0, 0, 1), 1e-9));
        double d = 0, pitch = 0;
        QVERIFY(suggestThread(8, false, d, pitch));
        QCOMPARE(d, 8.0);
        QCOMPARE(pitch, 1.25);
        QVERIFY(suggestThread(7.95, false, d, pitch) && d == 8.0);
        h.push_back(threadFeature(p, 8, 1.25, 15));
        TopoDS_Shape threaded;
        QVERIFY(rebuildPart(h, threaded).ok);
        QVERIFY(BRepCheck_Analyzer(threaded).IsValid());
        const double removed = kPi * 16 * 30 - volumeOf(threaded);
        const double perMm = threadToolVolume(h[1].thread, 0, 4, 1);
        QVERIFY(removed > perMm * (15 - 1.25) && removed < perMm * 15);
        // Le bas de l'arbre (z < 15) est intact.
        TopoDS_Shape low = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), 4, 15 - 1e-3).Shape();
        QVERIFY(volumeOf(BRepAlgoAPI_Cut(low, threaded).Shape()) < 1e-6);
        QVERIFY(QString::fromStdString(featureSummary(h[1])).contains(QStringLiteral("M8, 15 mm")));

        // Trou borgne Ø 5 × 12 dans un bloc : taraudage proposé M6, départ en haut, fond fermé.
        Feature box;
        box.kind = FeatureKind::Box;
        box.sx = 20; box.sy = 20; box.sz = 15;
        box.name = "Boîte";
        box.id = 1;
        Feature hole;
        hole.kind = FeatureKind::Hole;
        hole.op = FeatureOp::Cut;
        hole.name = "Perçage 1";
        hole.id = 2;
        hole.frame = Frame3{0, 0, 15, 0, 0, 1, 1, 0, 0};
        Entity2D c;
        c.kind = EntityKind::Circle;
        c.center = {10, 10};
        c.radius = 1;
        hole.sketch.entities.push_back(c);
        hole.hole = standardHole(HoleType::Simple, "");
        hole.hole.diameter = 5;
        hole.hole.through = false;
        hole.hole.depth = 12;
        hole.hole.tipAngle = 0;
        std::vector<Feature> bh{box, hole};
        TopoDS_Shape block;
        QVERIFY(rebuildPart(bh, block).ok);
        ThreadPlacement ph;
        QVERIFY(threadPlacement(block, cylinderFace(block, 2.5), false, ph).ok);
        QVERIFY(ph.internal);
        QVERIFY(ph.start.Distance(gp_Pnt(10, 10, 15)) < 1e-6);
        QVERIFY(ph.dir.IsEqual(gp_Dir(0, 0, -1), 1e-9));
        QVERIFY(!ph.farOpen);
        QVERIFY(suggestThread(5, true, d, pitch));
        QCOMPARE(d, 6.0);
        QCOMPARE(pitch, 1.0);
        QVERIFY(suggestThread(7, true, d, pitch) && d == 8.0 && pitch == 1.0);    // M8 × 1 (foret 7)
        QVERIFY(suggestThread(6.8, true, d, pitch) && d == 8.0 && pitch == 1.25);  // M8 (foret 6,8)
        ThreadSpec big;
        big.diameter = 6;
        big.pitch = 1;
        big.internal = true;
        QVERIFY(checkThreadFits(big, 5).ok);
        QVERIFY(!checkThreadFits(big, 6.2).ok);
        QVERIFY(!checkThreadFits(big, 4.5).ok);
        QVERIFY(checkThreadFits(big, 5.5).ok && !checkThreadFits(big, 5.6).ok);   // au moins la moitié du filet : d − 0,5 P
        ThreadSpec m7;
        m7.diameter = 7;
        m7.pitch = 1;
        m7.internal = true;
        QVERIFY(!checkThreadFits(m7, 6.8).ok);   // trou de M8 : filet M7 trop peu profond, non proposé
        ThreadSpec shaft8;
        shaft8.diameter = 8;
        shaft8.pitch = 1.25;
        QVERIFY(checkThreadFits(shaft8, 7.5).ok && checkThreadFits(shaft8, 8.1).ok);
        QVERIFY(!checkThreadFits(shaft8, 7.3).ok && !checkThreadFits(shaft8, 8.2).ok);
        Feature tap = threadFeature(ph, 6, 1, 9);
        tap.name = "Taraudage 1";
        tap.id = 3;
        bh.push_back(tap);
        TopoDS_Shape tapped;
        QVERIFY(rebuildPart(bh, tapped).ok);
        QVERIFY(BRepCheck_Analyzer(tapped).IsValid());
        const double holeRemoved = volumeOf(block) - volumeOf(tapped);
        const double perMmTap = threadToolVolume(tap.thread, 2.5, 10, 1);
        QVERIFY(holeRemoved > perMmTap * (9 - 1) && holeRemoved < perMmTap * 9);

        // Projet : format 8, relu à l'identique ; taraudage modélisé du perçage conservé.
        cao::project::ProjectData data;
        Part a;
        a.name = "Vis";
        a.history = h;
        a.shape = threaded;
        Part b;
        b.name = "Bloc";
        b.history = bh;
        b.history[1].hole = standardHole(HoleType::Tapped, "M6");
        b.history[1].hole.threadModeled = true;
        b.history[1].hole.threadLeftHand = true;
        b.history.pop_back();
        QVERIFY(rebuildPart(b.history, b.shape).ok);
        data.parts = {a, b};
        const QByteArray json = cao::project::projectToJson(data);
        QVERIFY(json.contains("\"formatVersion\": 8"));
        cao::project::ProjectData back;
        const auto res = cao::project::projectFromJson(json, back);
        QVERIFY2(res.ok, qPrintable(res.message));
        const Feature& t = back.parts[0].history.at(1);
        QCOMPARE(int(t.kind), int(FeatureKind::Thread));
        QCOMPARE(t.thread.pitch, 1.25);
        QCOMPARE(t.thread.length, 15.0);
        QVERIFY(!t.thread.internal);
        QCOMPARE(t.dir1z, -1.0);
        QVERIFY(back.parts[1].history.at(1).hole.threadModeled);
        QVERIFY(back.parts[1].history.at(1).hole.threadLeftHand);
        for (int k = 0; k < 2; ++k) {
            TopoDS_Shape again;
            QVERIFY(rebuildPart(back.parts[size_t(k)].history, again).ok);
            QVERIFY(std::abs(volumeOf(again) - volumeOf(data.parts[size_t(k)].shape)) < 1e-6);
        }
        // Sans filetage, le projet reste au format 7 ou moins.
        data.parts[0].history.pop_back();
        data.parts.pop_back();
        QVERIFY(!cao::project::projectToJson(data).contains("\"formatVersion\": 8"));
    }

    void preciseVolume() {
        // Tige Ø 3 × 50 entièrement filetée M3 (100 spires) : volume exact = cylindre − creux (formule de l'outil).
        // L'intégration rapide d'OpenCASCADE se trompe ici de plusieurs % ; computeProps doit être exact.
        TopoDS_Shape rod = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), 1.5, 50).Shape();
        ThreadSpec s;
        s.diameter = 3;
        s.pitch = 0.5;
        s.length = 60;   // dépasse la tige des deux côtés : filet complet sur toute la hauteur
        TopoDS_Shape tool;
        QVERIFY(threadTool(s, tool).ok);
        gp_Trsf t;
        t.SetTranslation(gp_Vec(0, 0, 55));
        tool.Move(TopLoc_Location(t));
        BRepAlgoAPI_Cut cut(rod, tool);
        QVERIFY(cut.IsDone());
        QVERIFY(hasFreeformFaces(cut.Shape()));
        QVERIFY(!hasFreeformFaces(rod));
        const double expected = kPi * 2.25 * 50 - threadToolVolume(s, 0, 1.5, 50);
        const ShapeProps p = computeProps(cut.Shape());
        QVERIFY2(std::abs(p.volume - expected) < 1e-6 * expected, qPrintable(QString::number(p.volume - expected)));
        QVERIFY(std::abs(p.cz - 25) < 1e-3);   // centre de gravité au milieu (filet uniforme)
    }

    void patternOfTappedHoles() {
        // Plaque 60 × 20 × 10 (12 000 mm³), taraudage M5 modélisé débouchant, répété 3 fois au pas de 15 : 3 fois le même volume enlevé.
        Feature box;
        box.kind = FeatureKind::Box;
        box.sx = 60; box.sy = 20; box.sz = 10;
        box.name = "Boîte";
        box.id = 1;
        Feature hole;
        hole.kind = FeatureKind::Hole;
        hole.op = FeatureOp::Cut;
        hole.name = "Perçage 1";
        hole.id = 2;
        hole.frame = Frame3{0, 0, 10, 0, 0, 1, 1, 0, 0};
        Entity2D c;
        c.kind = EntityKind::Circle;
        c.center = {10, 10};
        c.radius = 1;
        hole.sketch.entities.push_back(c);
        hole.hole = standardHole(HoleType::Tapped, "M5");
        hole.hole.through = true;
        hole.hole.threadModeled = true;
        std::vector<Feature> one{box, hole};
        TopoDS_Shape single;
        QVERIFY(rebuildPart(one, single).ok);
        const double v1 = 12000 - volumeOf(single);
        Feature pat;
        pat.kind = FeatureKind::LinearPattern;
        pat.name = "Répétition linéaire 1";
        pat.id = 3;
        pat.sources = {2};
        pat.dir1x = 1; pat.dir1y = 0; pat.dir1z = 0;
        pat.distance = 15;
        pat.count1 = 3;
        std::vector<Feature> three{box, hole, pat};
        TopoDS_Shape out;
        const IoResult r = rebuildPart(three, out);
        QVERIFY2(r.ok, r.message.c_str());
        QVERIFY(BRepCheck_Analyzer(out).IsValid());
        QVERIFY2(std::abs((12000 - volumeOf(out)) - 3 * v1) < 1e-6 * 12000, qPrintable(QStringLiteral("%1 %2").arg(12000 - volumeOf(out), 0, 'f', 6).arg(3 * v1, 0, 'f', 6)));
        // Le filet M5 enlève bien de la matière autour du perçage Ø 4,2.
        QVERIFY(v1 > kPi * 2.1 * 2.1 * 10 + 1);
    }

    void leftHand() {
        // Un filet à gauche est le symétrique du filet à droite : même volume, hélice inverse.
        ThreadSpec s;
        s.diameter = 10;
        s.pitch = 1.5;
        s.length = 6;
        TopoDS_Shape r, l;
        QVERIFY(threadTool(s, r).ok);
        s.leftHand = true;
        QVERIFY(threadTool(s, l).ok);
        QVERIFY(std::abs(volumeOf(r) - volumeOf(l)) < 1e-6);
        BRepAlgoAPI_Cut diff(r, l);
        QVERIFY(volumeOf(diff.Shape()) > 0.2 * volumeOf(r));
    }
};

QTEST_MAIN(TestThread)
#include "test_thread.moc"
