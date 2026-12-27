// Mise en plan éditable (bêta 0.11) : vues standard, coupe hachurée, détail, cotes manuelles associatives.
#include <QtTest>
#include <cmath>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <gp_Ax2.hxx>
#include "geom/Drafting.h"
#include "geom/DrawingModel.h"
#include "geom/Feature.h"

using namespace cao::geom;

namespace {

// Bloc L × 60 × 40 percé d'un trou Ø20 traversant selon Y, centré en x = L / 2, z = 20.
TopoDS_Shape block(double L = 100) {
    const TopoDS_Shape box = BRepPrimAPI_MakeBox(L, 60, 40).Shape();
    const TopoDS_Shape cyl = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(L / 2, -1, 20), gp_Dir(0, 1, 0)), 10, 62).Shape();
    return BRepAlgoAPI_Cut(box, cyl).Shape();
}

DSheet oneView(ProjView v = ProjView::Front) {
    DSheet s;
    s.paper = 2;   // A3
    s.scale = 1;
    DView view;
    view.view = v;
    view.x = 150;
    view.y = 200;
    s.views.push_back(view);
    return s;
}

bool contains(const Bounds2D& b, double x, double y) { return b.valid && x >= b.xmin && x <= b.xmax && y >= b.ymin && y <= b.ymax; }

const DSnap* snapAt(const ComposedSheet& c, int view, int kind, double x, double y, double z) {
    for (const DSnap& s : c.snaps)
        if (s.view == view && s.anchor.kind == kind && std::abs(s.anchor.p[0] - x) < 1e-6 && std::abs(s.anchor.p[1] - y) < 1e-6 &&
            std::abs(s.anchor.p[2] - z) < 1e-6)
            return &s;
    return nullptr;
}

int countLayer(const Drawing& d, const char* layer) {
    return int(std::count_if(d.entities.begin(), d.entities.end(), [&](const Entity2D& e) { return e.layer == layer; }));
}

bool hasText(const ComposedSheet& c, const std::string& t) {
    return std::any_of(c.texts.begin(), c.texts.end(), [&](const DxfText& x) { return x.text == t; });
}

// Profil de face (XZ) avec un chanfrein 10 × 10 en haut à droite, épaisseur 60 selon Y.
TopoDS_Shape chamfered() {
    BRepBuilderAPI_MakePolygon poly;
    for (auto [x, z] : std::vector<std::pair<double, double>>{{0, 0}, {100, 0}, {100, 30}, {90, 40}, {0, 40}}) poly.Add(gp_Pnt(x, 0, z));
    poly.Close();
    return BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(poly.Wire()).Face(), gp_Vec(0, 60, 0)).Shape();
}

int texts(const ComposedSheet& c, const std::string& t) {
    return int(std::count_if(c.texts.begin(), c.texts.end(), [&](const DxfText& x) { return x.text == t; }));
}

} // namespace

class TestDrawingModel : public QObject {
    Q_OBJECT
private slots:
    void flatPatternView() {
        // Tôle 100 × 60, rabat d'équerre de 20 sur le côté bas, trou Ø 10 percé ensuite au centre ; vue « développé ».
        Feature sheet;
        sheet.kind = FeatureKind::SheetMetal;
        sheet.op = FeatureOp::NewBody;
        sheet.name = "Tôle 1";
        auto line = [](double ax, double ay, double bx, double by, unsigned id) {
            Entity2D e;
            e.kind = EntityKind::Line;
            e.a = {ax, ay};
            e.b = {bx, by};
            e.id = id;
            return e;
        };
        sheet.sketch.entities = {line(0, 0, 100, 0, 1), line(100, 0, 100, 60, 2), line(100, 60, 0, 60, 3), line(0, 60, 0, 0, 4)};
        SheetFlange fl;
        fl.edgeId = 1;
        sheet.sheet.flanges = {fl};
        Feature hole;
        hole.kind = FeatureKind::Hole;
        hole.op = FeatureOp::Cut;
        hole.name = "Perçage 1";
        hole.frame.oz = 2;
        Entity2D c;
        c.kind = EntityKind::Circle;
        c.center = {50, 30};
        c.radius = 1;
        hole.sketch.entities = {c};
        hole.hole.diameter = 10;
        std::vector<Feature> h{sheet, hole};
        TopoDS_Shape shape;
        QVERIFY(rebuildPart(h, shape).ok);
        std::vector<DrawPart> parts{{"Tôle", shape, h}, {"Bloc", block(), {}}};
        DSheet s = oneView();
        s.views[0].kind = DViewKind::Flat;
        s.views[0].parts = {"Bloc", "Tôle"};   // la première pièce de tôle de la vue
        DrawingCache cache;
        ComposedSheet cs = composeSheet(s, parts, {}, cache);
        QVERIFY(cs.views[0].ok);
        const double ba = 3.14159265358979323846 / 2 * (2 + 0.325 * 2);
        QVERIFY(std::abs((cs.views[0].rect.xmax - cs.views[0].rect.xmin) - 100) < 1e-6);
        QVERIFY(std::abs((cs.views[0].rect.ymax - cs.views[0].rect.ymin) - (60 + ba + 20)) < 1e-6);
        QCOMPARE(texts(cs, "D\xC3\x89VELOPP\xC3\x89 \xE2\x80\x94 \xC3\x89P. 2"), 1);
        QCOMPARE(texts(cs, "HAUT 90\xC2\xB0 R2"), 1);
        QVERIFY(countLayer(cs.drawing, kCenterLayer) >= 1);   // ligne de pliage en trait mixte fin
        QVERIFY(isCached(s, parts, {}, cache));
        // Cote associative sur le développé : du coin bas gauche du rabat déplié au coin haut droit de la plaque.
        const DSnap* lo = nullptr;
        const DSnap* hi = nullptr;
        const DSnap* ctr = nullptr;
        for (const DSnap& sn : cs.snaps) {
            if (sn.view != 0) continue;
            if (sn.anchor.kind == 0 && std::abs(sn.anchor.p[0]) < 1e-6 && std::abs(sn.anchor.p[1] + (ba + 20)) < 1e-6) lo = &sn;
            if (sn.anchor.kind == 0 && std::abs(sn.anchor.p[0] - 100) < 1e-6 && std::abs(sn.anchor.p[1] - 60) < 1e-6) hi = &sn;
            if (sn.anchor.kind == 1 && std::abs(sn.anchor.p[0] - 50) < 1e-6 && std::abs(sn.anchor.p[1] - 30) < 1e-6) ctr = &sn;
        }
        QVERIFY(lo && hi && ctr);
        DDim d;
        d.kind = DDimKind::Vertical;
        d.a = lo->anchor;
        d.b = hi->anchor;
        d.px = 70;
        DDim dia;
        dia.kind = DDimKind::Diameter;
        dia.a = ctr->anchor;
        dia.px = 20;
        dia.py = 20;
        s.dims = {d, dia};
        cs = composeSheet(s, parts, {}, cache);
        QCOMPARE(cs.dangling, 0);
        QVERIFY(std::abs(cs.dims[0].value - (60 + ba + 20)) < 1e-6);
        QVERIFY(std::abs(cs.dims[1].value - 10) < 1e-6);
        // Pas de tôle dans la vue : message.
        s.views[0].parts = {"Bloc"};
        s.dims.clear();
        cs = composeSheet(s, parts, {}, cache);
        QVERIFY(!cs.views[0].ok);
    }

    void standardViewAndSnaps() {
        std::vector<DrawPart> parts{{"Bloc", block(), {}}};
        DSheet s = oneView();
        DrawingCache cache;
        QVERIFY(!isCached(s, parts, {}, cache));
        ComposedSheet c = composeSheet(s, parts, {}, cache);
        QVERIFY(isCached(s, parts, {}, cache));
        QVERIFY(c.status.ok);
        QCOMPARE(int(c.views.size()), 1);
        QVERIFY(c.views[0].ok);
        // Vue de face : 100 × 40 à 1:1, centrée sur (150, 200).
        QVERIFY(std::abs(c.views[0].rect.xmin - 100) < 1e-3 && std::abs(c.views[0].rect.xmax - 200) < 1e-3);
        QVERIFY(std::abs(c.views[0].rect.ymin - 180) < 1e-3 && std::abs(c.views[0].rect.ymax - 220) < 1e-3);
        // Sommet (100, 0, 40) : en face, u = 100, v = 40 -> papier (200, 220). Le sommet de devant (y = 0) est gardé.
        const DSnap* corner = snapAt(c, 0, 0, 100, 0, 40);
        QVERIFY(corner);
        QVERIFY(std::abs(corner->at.x - 200) < 1e-6 && std::abs(corner->at.y - 220) < 1e-6);
        QVERIFY(!snapAt(c, 0, 0, 100, 60, 40));   // même point vu, derrière
        QVERIFY(snapAt(c, 0, 1, 50, 0, 20));       // centre du trou
        // Feuille : cadre et cartouche à l'échelle « 1:1 ».
        QVERIFY(countLayer(c.drawing, kFrameLayer) > 0);
        QVERIFY(hasText(c, "1:1"));
        // Même calcul : vue reprise du cache.
        QCOMPARE(int(cache.views.size()), 1);
        composeSheet(s, parts, {}, cache);
        QCOMPARE(int(cache.views.size()), 1);
    }

    void manualDimsFollowThePart() {
        std::vector<DrawPart> parts{{"Bloc", block(100), {}}};
        DSheet s = oneView();
        DrawingCache cache;
        ComposedSheet c = composeSheet(s, parts, {}, cache);
        const DSnap* a = snapAt(c, 0, 0, 0, 0, 0);
        const DSnap* b = snapAt(c, 0, 0, 100, 0, 0);
        const DSnap* hole = snapAt(c, 0, 1, 50, 0, 20);
        QVERIFY(a && b && hole);
        DDim len;
        len.kind = DDimKind::Horizontal;
        len.a = a->anchor;
        len.b = b->anchor;
        len.py = -35;   // sous la vue
        DDim dia;
        dia.kind = DDimKind::Diameter;
        dia.a = hole->anchor;
        dia.px = 40;
        dia.py = 40;
        dia.text = "<> H7";
        s.dims = {len, dia};
        c = composeSheet(s, parts, {}, cache);
        QCOMPARE(c.dangling, 0);
        QVERIFY(std::abs(c.dims[0].value - 100) < 1e-6);
        QVERIFY(std::abs(c.dims[1].value - 20) < 1e-6);
        QVERIFY(hasText(c, "100"));
        QVERIFY(hasText(c, "\xC3\x98" "20 H7"));
        QVERIFY(c.dims[0].rect.valid && c.dims[0].rect.ymin < 170);

        // La pièce s'allonge (120) : la cote suit (sommet retrouvé par sa place dans la pièce), le trou aussi.
        parts[0].shape = block(120);
        c = composeSheet(s, parts, {}, cache);
        QCOMPARE(c.dangling, 0);
        QVERIFY(std::abs(c.dims[0].value - 120) < 1e-6);
        QVERIFY(std::abs(s.dims[0].b.p[0] - 120) < 1e-6);   // ancre mise à jour
        QVERIFY(std::abs(c.dims[1].value - 20) < 1e-6);
        QVERIFY(std::abs(s.dims[1].a.p[0] - 60) < 1e-6);

        // Plus de trou : la cote de diamètre est « en l'air », l'autre reste.
        parts[0].shape = BRepPrimAPI_MakeBox(120, 60, 40).Shape();
        c = composeSheet(s, parts, {}, cache);
        QCOMPARE(c.dangling, 1);
        QVERIFY(!c.dims[0].dangling);
        QVERIFY(c.dims[1].dangling);
        // Pièce renommée / absente : les deux en l'air.
        parts[0].name = "Autre";
        c = composeSheet(s, parts, {}, cache);
        QVERIFY(!c.views[0].ok || c.dangling == 2);
    }

    void sectionView() {
        std::vector<DrawPart> parts{{"Bloc", block(), {}}};
        DSheet s = oneView();
        DView cut;
        cut.kind = DViewKind::Section;
        cut.parent = 0;
        cut.horizontal = true;
        cut.cut = 20;   // z = 20 : par l'axe du trou
        cut.label = "A";
        cut.x = 150;
        cut.y = 100;
        s.views.push_back(cut);
        DrawingCache cache;
        ComposedSheet c = composeSheet(s, parts, {}, cache);
        QVERIFY(isCached(s, parts, {}, cache));
        s.views[1].cut = 25;
        QVERIFY(!isCached(s, parts, {}, cache));
        s.views[1].cut = 20;
        QVERIFY2(c.views[1].ok, c.views[1].message.c_str());
        QVERIFY(s.views[1].view == ProjView::Top);   // observateur au-dessus du trait, regarde vers le bas
        QVERIFY(hasText(c, "COUPE A-A"));
        QCOMPARE(int(std::count_if(c.texts.begin(), c.texts.end(), [](const DxfText& t) { return t.text == "A"; })), 2);
        QVERIFY(countLayer(c.drawing, kCutLineLayer) == 2);
        // Hachures : seulement dans la matière (de part et d'autre du trou, x de 0 à 40 et de 60 à 100).
        const Bounds2D r = c.views[1].rect;   // 100 × 60, centrée sur (150, 100)
        QVERIFY(std::abs((r.xmax - r.xmin) - 100) < 1e-3 && std::abs((r.ymax - r.ymin) - 60) < 1e-3);
        int hatches = 0;
        for (const Entity2D& e : c.drawing.entities) {
            if (e.layer != kHatchLayer) continue;
            ++hatches;
            const double x1 = e.a.x - r.xmin, x2 = e.b.x - r.xmin;   // abscisse dans la pièce
            QVERIFY2(!(std::min(x1, x2) < 40 - 1e-6 && std::max(x1, x2) > 60 + 1e-6), "hachure à travers le trou");
            QVERIFY(!(x1 > 40 + 1e-6 && x1 < 60 - 1e-6));
            QVERIFY(std::abs(std::abs(e.b.y - e.a.y) - std::abs(e.b.x - e.a.x)) < 1e-6);   // 45°
        }
        QVERIFY(hatches > 20);
        // Retournée : on regarde du dessous, la vue change.
        s.views[1].flip = true;
        c = composeSheet(s, parts, {}, cache);
        QVERIFY(c.views[1].ok);
        QVERIFY(s.views[1].view == ProjView::Bottom);
        // Trait hors de la pièce : vue impossible, signalée, le reste dessiné.
        s.views[1].cut = 80;
        s.views[1].flip = false;
        c = composeSheet(s, parts, {}, cache);
        QVERIFY(!c.views[1].ok);
        QVERIFY(!c.views[1].message.empty());
        QVERIFY(c.views[0].ok);
        QCOMPARE(sectionDirection(ProjView::Front, false, false), ProjView::Right);   // trait vertical, observateur à +X
    }

    void detailView() {
        std::vector<DrawPart> parts{{"Bloc", block(), {}}};
        DSheet s = oneView();
        DView det;
        det.kind = DViewKind::Detail;
        det.parent = 0;
        det.center = {50, 20};   // le trou, vu de face
        det.radius = 15;
        det.magnify = 2;
        det.label = "B";
        det.x = 300;
        det.y = 150;
        s.views.push_back(det);
        DrawingCache cache;
        ComposedSheet c = composeSheet(s, parts, {}, cache);
        QVERIFY(c.views[1].ok);
        QVERIFY(hasText(c, "D\xC3\x89TAIL B (2:1)"));
        // Le trou (Ø20) agrandi 2 fois : un cercle de rayon 20 centré sur la vue ; rien au-delà du cercle de 30.
        bool hole = false;
        for (const Entity2D& e : c.drawing.entities) {
            if (e.kind == EntityKind::Circle && std::abs(e.center.x - 300) < 1e-6 && std::abs(e.center.y - 150) < 1e-6 &&
                std::abs(e.radius - 20) < 1e-6)
                hole = true;
        }
        QVERIFY(hole);
        QVERIFY(c.views[1].rect.xmax - c.views[1].rect.xmin < 60 + 1e-6);
        // Cote du diamètre dans le détail : vraie valeur (20), dessinée agrandie.
        const DSnap* centre = nullptr;
        for (const DSnap& sn : c.snaps)
            if (sn.view == 1 && sn.anchor.kind == 1) centre = &sn;
        QVERIFY(centre);
        QVERIFY(std::abs(centre->at.x - 300) < 1e-6);
        DDim d;
        d.kind = DDimKind::Diameter;
        d.view = 1;
        d.a = centre->anchor;
        d.px = 30;
        d.py = 30;
        s.dims.push_back(d);
        c = composeSheet(s, parts, {}, cache);
        QVERIFY(std::abs(c.dims[0].value - 20) < 1e-6);
        // Cercle du détail sur la vue de face : rayon 15 à 1:1.
        bool ring = false;
        for (const Entity2D& e : c.drawing.entities)
            if (e.kind == EntityKind::Circle && e.layer == kDimLayer && std::abs(e.radius - 15) < 1e-6) ring = true;
        QVERIFY(ring);
    }

    void angleChamferAndTolerances() {
        std::vector<DrawPart> parts{{"Bloc", chamfered(), {}}};
        DSheet s = oneView();
        DrawingCache cache;
        ComposeOptions opt;
        opt.decimalComma = true;
        ComposedSheet c = composeSheet(s, parts, opt, cache);
        auto anchor = [&](double x, double z) {
            const DSnap* sn = snapAt(c, 0, 0, x, 0, z);
            return sn ? sn->anchor : DAnchor{};
        };
        QVERIFY(snapAt(c, 0, 0, 100, 0, 30) && snapAt(c, 0, 0, 90, 0, 40) && snapAt(c, 0, 0, 100, 0, 0));
        DDim ang;
        ang.kind = DDimKind::Angle;
        ang.a = anchor(100, 30);   // sommet
        ang.b = anchor(100, 0);
        ang.c = anchor(90, 40);
        ang.px = 30;
        ang.py = 5;
        DDim sup = ang;   // au-dessus du sommet : secteur entre le prolongement du côté vertical et le chanfrein
        sup.px = 48;
        sup.py = 22;
        DDim opp = ang;   // à droite du sommet : secteur opposé (135°) entre le prolongement du chanfrein et le haut
        opp.px = 60;
        opp.py = 10;
        DDim ch;
        ch.kind = DDimKind::Chamfer;
        ch.a = anchor(100, 30);
        ch.b = anchor(90, 40);
        ch.px = 70;
        ch.py = 40;
        DDim sym;
        sym.kind = DDimKind::Horizontal;
        sym.a = anchor(0, 0);
        sym.b = anchor(100, 0);
        sym.py = -30;
        sym.tol.kind = 1;
        sym.tol.upper = 0.1;
        DDim dev = sym;
        dev.py = -45;
        dev.tol = {2, 0.1, -0.05, {}};
        DDim lim = sym;
        lim.py = -60;
        lim.tol = {4, 0.1, -0.05, {}};
        DDim fit;
        fit.kind = DDimKind::Vertical;
        fit.a = anchor(0, 0);
        fit.b = anchor(0, 40);
        fit.px = -70;
        fit.tol.kind = 3;
        fit.tol.fit = "h9";
        s.dims = {ang, ch, sym, dev, lim, fit, sup, opp};
        c = composeSheet(s, parts, opt, cache);
        QCOMPARE(c.dangling, 0);
        QVERIFY(std::abs(c.dims[6].value - 45) < 1e-6);
        QCOMPARE(texts(c, "45\xC2\xB0"), 1);
        QVERIFY(std::abs(c.dims[7].value - 135) < 1e-6);
        QVERIFY(std::abs(c.dims[0].value - 135) < 1e-6);
        QCOMPARE(texts(c, "135\xC2\xB0"), 2);
        QVERIFY(std::any_of(c.drawing.entities.begin(), c.drawing.entities.end(),
                            [](const Entity2D& e) { return e.kind == EntityKind::Arc && e.layer == kDimLayer && std::abs(e.radius - std::hypot(20, 5)) < 1e-6; }));   // sommet en (200, 210), arc par (180, 205)
        QVERIFY(std::abs(c.dims[1].value - 10) < 1e-6);
        QCOMPARE(texts(c, "10 \xC3\x97 45\xC2\xB0"), 1);
        QCOMPARE(texts(c, "100 \xC2\xB1" "0,1"), 1);
        QCOMPARE(texts(c, "+0,1"), 1);          // écarts superposés
        QCOMPARE(texts(c, "-0,05"), 1);
        QCOMPARE(texts(c, "100,1"), 1);         // cotes limites
        QCOMPARE(texts(c, "99,95"), 1);
        QCOMPARE(texts(c, "100"), 1);           // la cote à écarts seulement
        QCOMPARE(texts(c, "40 h9"), 1);
        QCOMPARE(chamferLabel(2, 1.1547005, false), std::string("2 \xC3\x97 30\xC2\xB0"));
        QCOMPARE(dimTolerance(dev, 100, true).upper, std::string("+0,1"));
        // Écart nul : « 0 ».
        dev.tol.lower = 0;
        QCOMPARE(dimTolerance(dev, 100, true).lower, std::string("0"));
    }

    void gdtDatumWeldMidBom() {
        std::vector<DrawPart> parts{{"Bloc", block(), {}}};
        DSheet s = oneView();
        DrawingCache cache;
        ComposeOptions opt;
        opt.decimalComma = true;
        ComposedSheet c = composeSheet(s, parts, opt, cache);
        // Milieu de l'arête du bas (vue de face : de (0, 0, 0) à (100, 0, 0)) : point accrochable « milieu ».
        const DSnap* mid = snapAt(c, 0, 2, 50, 0, 0);
        const DSnap* corner = snapAt(c, 0, 0, 100, 0, 0);
        const DSnap* top = snapAt(c, 0, 2, 50, 0, 40);
        QVERIFY(mid && corner && top);
        QVERIFY(std::abs(mid->at.x - 150) < 1e-6 && std::abs(mid->at.y - 180) < 1e-6);
        DDim half;
        half.kind = DDimKind::Horizontal;
        half.a = mid->anchor;
        half.b = corner->anchor;
        half.py = -30;
        s.dims = {half};
        DNote gdt;
        gdt.kind = DNoteKind::Gdt;
        gdt.view = 0;
        gdt.leader = true;
        gdt.anchor = top->anchor;
        gdt.symbol = "position";
        gdt.text = "0,1";
        gdt.diameter = true;
        gdt.modifier = 'M';
        gdt.datums = "A|B";
        gdt.px = 10;
        gdt.py = 45;
        DNote form = gdt;   // planéité : forme, pas de référence même si on en donne
        form.symbol = "flatness";
        form.text = "0,02";
        form.diameter = false;
        form.modifier = 0;
        form.datums = "C";
        form.py = 60;
        DNote datum;
        datum.kind = DNoteKind::Datum;
        datum.view = 0;
        datum.anchor = mid->anchor;
        datum.text = "A";
        datum.px = 0;
        datum.py = -45;
        DNote weld;
        weld.kind = DNoteKind::Weld;
        weld.view = 0;
        weld.anchor = corner->anchor;
        weld.symbol = "fillet";
        weld.text = "a5";
        weld.extra = "100";
        weld.allAround = true;
        weld.fieldWeld = true;
        weld.px = 80;
        weld.py = -40;
        s.notes = {gdt, form, datum, weld};
        QVERIFY(usesDrawingBeta13(DrawingModel{{s}}));
        c = composeSheet(s, parts, opt, cache);
        QCOMPARE(c.dangling, 0);
        QVERIFY(std::abs(c.dims[0].value - 50) < 1e-6);
        for (int i = 0; i < 4; ++i) QVERIFY(!c.notes[size_t(i)].dangling && c.notes[size_t(i)].rect.valid);
        QCOMPARE(texts(c, "\xC3\x98" "0,1"), 1);
        QCOMPARE(texts(c, "M"), 1);
        QCOMPARE(texts(c, "B"), 1);
        QCOMPARE(texts(c, "0,02"), 1);
        QCOMPARE(texts(c, "C"), 0);          // planéité : la référence n'est pas dessinée
        QCOMPARE(texts(c, "A"), 2);          // case de référence du cadre + lettre de la référence
        QCOMPARE(texts(c, "a5"), 1);
        QCOMPARE(texts(c, "100"), 1);
        // Cadre : 2 × 3,5 = 7 mm de haut, bord gauche au point posé (160, 245).
        const Bounds2D& fr = c.notes[0].rect;
        QVERIFY(fr.xmin <= 160 + 1e-6 && fr.ymax >= 248.5 - 1e-6);
        // Triangle de référence noirci (polyligne fermée du calque des cotes) posé sur le milieu de l'arête.
        QVERIFY(std::any_of(c.drawing.entities.begin(), c.drawing.entities.end(), [](const Entity2D& e) {
            return e.kind == EntityKind::Polyline && e.closed && e.points.size() == 3 &&
                   std::abs((e.points[0].x + e.points[1].x) / 2 - 150) < 1e-6 && std::abs((e.points[0].y + e.points[1].y) / 2 - 180) < 1e-6;
        }));
        // Soudure : cercle « tout autour » de rayon 0,6 h au début de la ligne de référence (230, 160).
        QVERIFY(std::any_of(c.drawing.entities.begin(), c.drawing.entities.end(), [](const Entity2D& e) {
            return e.kind == EntityKind::Circle && std::abs(e.center.x - 230) < 1e-6 && std::abs(e.center.y - 160) < 1e-6 &&
                   std::abs(e.radius - 2.1) < 1e-9;
        }));
        // Nomenclature déplacée : coin bas droit à (200, 100) mm papier.
        BomLine bl;
        bl.item = 1;
        bl.name = "Bloc";
        bl.quantity = 1;
        opt.bom = {bl};
        s.bom = true;
        c = composeSheet(s, parts, opt, cache);
        QVERIFY(c.bom.valid);
        const Bounds2D home = c.bom;
        s.bomMoved = true;
        s.bomX = 200;
        s.bomY = 100;
        c = composeSheet(s, parts, opt, cache);
        QVERIFY(std::abs(c.bom.xmax - 200) < 1e-6 && std::abs(c.bom.ymin - 100) < 1e-6);
        QVERIFY(std::abs((c.bom.xmax - c.bom.xmin) - (home.xmax - home.xmin)) < 1e-6);
    }

    void notes() {
        std::vector<DrawPart> parts{{"Bloc", block(), {}}};
        DSheet s = oneView();
        DrawingCache cache;
        ComposeOptions opt;
        opt.decimalComma = true;
        opt.partItems["Bloc"] = 3;
        ComposedSheet c = composeSheet(s, parts, opt, cache);
        const DSnap* corner = snapAt(c, 0, 0, 0, 0, 40);
        QVERIFY(corner);
        DNote balloon;
        balloon.kind = DNoteKind::Balloon;
        balloon.view = 0;
        balloon.anchor = corner->anchor;
        balloon.px = -70;
        balloon.py = 40;
        DNote surf;
        surf.kind = DNoteKind::Surface;
        surf.view = 0;
        surf.leader = true;
        surf.anchor = corner->anchor;
        surf.text = "Ra 1,6";
        surf.px = -30;
        surf.py = 35;
        DNote txt;
        txt.text = "Arêtes vives cassées\nTolérances générales ISO 2768-m";
        txt.px = 30;
        txt.py = 60;
        DNote lost = balloon;
        lost.anchor.part = "Absente";
        s.notes = {balloon, surf, txt, lost};
        c = composeSheet(s, parts, opt, cache);
        QCOMPARE(int(c.notes.size()), 4);
        QVERIFY(!c.notes[0].dangling && !c.notes[1].dangling && !c.notes[2].dangling);
        QVERIFY(c.notes[3].dangling);
        QCOMPARE(texts(c, "3"), 1);
        QCOMPARE(texts(c, "?"), 1);   // pièce inconnue : bulle sans numéro, signalée
        QCOMPARE(texts(c, "Ra 1,6"), 1);
        QCOMPARE(texts(c, "Arêtes vives cassées"), 1);
        QCOMPARE(texts(c, "Tolérances générales ISO 2768-m"), 1);
        // Bulle : cercle au point posé (view 0 centrée en (150, 200)).
        QVERIFY(std::any_of(c.drawing.entities.begin(), c.drawing.entities.end(), [](const Entity2D& e) {
            return e.kind == EntityKind::Circle && std::abs(e.center.x - 80) < 1e-6 && std::abs(e.center.y - 240) < 1e-6;
        }));
        // Note de feuille : posée en (30, 60) mm de la feuille, quelle que soit la vue.
        QVERIFY(c.notes[2].rect.xmin >= 30 - 1e-6 && c.notes[2].rect.xmin < 31);
        QVERIFY(contains(c.notes[0].rect, 80, 240));
    }

    void alignmentAndAuxiliary() {
        std::vector<DrawPart> parts{{"Bloc", chamfered(), {}}};
        DSheet s = oneView();
        DView top;
        top.view = ProjView::Top;
        top.x = 999;   // rappel de projection : abscisse de la vue de face
        top.y = 100;
        top.align = 0;
        top.alignX = true;
        s.views.push_back(top);
        DView aux;
        aux.kind = DViewKind::Auxiliary;
        aux.parent = 0;
        aux.auxA = {100, 30};   // l'arête du chanfrein, vue de face
        aux.auxB = {90, 40};
        aux.label = "C";
        aux.x = 330;
        aux.y = 250;
        s.views.push_back(aux);
        DrawingCache cache;
        ComposedSheet c = composeSheet(s, parts, {}, cache);
        QVERIFY(c.views[1].ok);
        QVERIFY(std::abs((c.views[1].rect.xmin + c.views[1].rect.xmax) / 2 - 150) < 1e-6);   // alignée sous la face
        QCOMPARE(s.views[1].x, 150.0);
        QVERIFY2(c.views[2].ok, c.views[2].message.c_str());
        // Vue perpendiculaire au chanfrein : largeur = étendue du profil le long de l'arête (99,0), hauteur = 60.
        const double w = c.views[2].rect.xmax - c.views[2].rect.xmin, h = c.views[2].rect.ymax - c.views[2].rect.ymin;
        QVERIFY2(std::abs(w - (100 + 40) / std::sqrt(2.0) + 0.0) < 0.05 || std::abs(h - (100 + 40) / std::sqrt(2.0)) < 0.05,
                 qPrintable(QString("%1 x %2").arg(w).arg(h)));
        QVERIFY(std::abs(w - 60) < 1e-3 || std::abs(h - 60) < 1e-3);
        QCOMPARE(texts(c, "VUE C"), 1);
        QCOMPARE(texts(c, "C"), 1);
        QVERIFY(std::any_of(c.snaps.begin(), c.snaps.end(), [](const DSnap& sn) { return sn.view == 2; }));
        QVERIFY(isCached(s, parts, {}, cache));
        // Vues projetées, méthode européenne : à droite de la face, vue de gauche ; dessous : vue de dessus.
        QCOMPARE(viewFrame(projectedDirection(ProjView::Front, 1, 0)).nx, -1.0);
        QCOMPARE(viewFrame(projectedDirection(ProjView::Front, 0, -1)).nz, 1.0);
    }

    void steppedAndHalfSections() {
        std::vector<DrawPart> parts{{"Bloc", block(), {}}};
        DSheet s = oneView();
        DView cut;
        cut.kind = DViewKind::Section;
        cut.parent = 0;
        cut.horizontal = true;
        cut.path = {{-10, 20}, {50, 20}, {50, 30}, {110, 30}};   // brisée : par l'axe du trou à gauche, 10 mm plus haut à droite
        cut.label = "A";
        cut.x = 150;
        cut.y = 100;
        s.views.push_back(cut);
        DrawingCache cache;
        ComposedSheet c = composeSheet(s, parts, {}, cache);
        QVERIFY2(c.views[1].ok, c.views[1].message.c_str());
        const Bounds2D r = c.views[1].rect;
        QVERIFY(std::abs((r.xmax - r.xmin) - 100) < 1e-3);
        int left = 0, right = 0;
        for (const Entity2D& e : c.drawing.entities) {
            if (e.layer != kHatchLayer || e.a.y < r.ymin - 1e-6 || e.a.y > r.ymax + 1e-6) continue;
            const double x = (e.a.x + e.b.x) / 2 - r.xmin;
            if (x < 40) ++left;
            QVERIFY(!(x > 40 + 1e-6 && x < 50 - 1e-6));   // trou coupé par son axe : pas de matière
            if (x > 50) ++right;
        }
        QVERIFY(left > 5 && right > 5);
        // Marche du trait (x = 50) : pas d'arête dessinée dans la coupe.
        for (const Entity2D& e : c.drawing.entities)
            if (e.kind == EntityKind::Line && e.layer == kVisibleLayer && e.a.y >= r.ymin - 1e-6 && e.a.y <= r.ymax + 1e-6 &&
                e.b.y >= r.ymin - 1e-6)
                QVERIFY(!(std::abs(e.a.x - r.xmin - 50) < 1e-6 && std::abs(e.b.x - r.xmin - 50) < 1e-6));
        QCOMPARE(countLayer(c.drawing, kCutLineLayer), 2 + 4);   // bouts et deux changements de direction
        // Demi-coupe : la moitié gauche coupée, limite en trait d'axe.
        s.views[1].path = {{-10, 20}, {50, 20}, {50, -10}};
        c = composeSheet(s, parts, {}, cache);
        QVERIFY(c.views[1].ok);
        const Bounds2D r2 = c.views[1].rect;
        bool axis = false;
        for (const Entity2D& e : c.drawing.entities)
            if (e.kind == EntityKind::Line && e.layer == kCenterLayer && std::abs(e.a.x - r2.xmin - 50) < 1e-6 &&
                std::abs(e.b.x - r2.xmin - 50) < 1e-6 && e.a.y >= r2.ymin - 1e-6 && e.a.y <= r2.ymax + 1e-6)
                axis = true;
        QVERIFY(axis);
        int hatchRight = 0;
        for (const Entity2D& e : c.drawing.entities)
            if (e.layer == kHatchLayer && e.a.y >= r2.ymin - 1e-6 && e.a.y <= r2.ymax + 1e-6 && (e.a.x + e.b.x) / 2 - r2.xmin > 50) ++hatchRight;
        QCOMPARE(hatchRight, 0);   // moitié droite : vue extérieure, sans hachures
    }

    void parallelDimsAndObliqueSection() {
        // Bêta 0.15. Parallélogramme de face (XZ) : (0,0) (60,0) (80,40) (20,40), épaisseur 60 selon Y. Côtés inclinés
        // parallèles, de direction (20, 40) : distance perpendiculaire 60 × 40 / √2000.
        BRepBuilderAPI_MakePolygon poly;
        for (auto [x, z] : std::vector<std::pair<double, double>>{{0, 0}, {60, 0}, {80, 40}, {20, 40}}) poly.Add(gp_Pnt(x, 0, z));
        poly.Close();
        std::vector<DrawPart> parts{{"Para", BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(poly.Wire()).Face(), gp_Vec(0, 60, 0)).Shape(), {}}};
        DSheet s = oneView();
        DrawingCache cache;
        ComposedSheet c = composeSheet(s, parts, {}, cache);
        auto mid = [&](double x, double z) -> const DSnap* {
            const DSnap* sn = snapAt(c, 0, 2, x, 0, z);
            return sn ? sn : snapAt(c, 0, 2, x, 60, z);
        };
        const DSnap* left = mid(10, 20);
        const DSnap* right = mid(70, 20);
        const DSnap* bottom = mid(30, 0);
        QVERIFY(left && right && bottom);
        // Extrémités de l'arête sur la feuille (échelle 1) : longueur √2000.
        QVERIFY(std::abs(std::hypot(left->e1.x - left->e0.x, left->e1.y - left->e0.y) - std::sqrt(2000.0)) < 1e-6);
        // Arête vue en bout (selon Y) : extrémités confondues.
        const DSnap* endOn = nullptr;
        for (const DSnap& sn : c.snaps)
            if (sn.view == 0 && sn.anchor.kind == 2 && std::abs(sn.anchor.p[1] - 30) < 1e-6) endOn = &sn;
        QVERIFY(endOn && std::hypot(endOn->e1.x - endOn->e0.x, endOn->e1.y - endOn->e0.y) < 1e-9);
        DDim d;
        d.kind = DDimKind::Parallel;
        d.a = left->anchor;
        d.b = right->anchor;
        d.px = 60;
        d.py = 40;
        DDim notParallel = d;
        notParallel.b = bottom->anchor;
        DDim seenEndOn = d;
        seenEndOn.b = endOn->anchor;
        s.dims = {d, notParallel, seenEndOn};
        c = composeSheet(s, parts, {}, cache);
        QVERIFY(!c.dims[0].dangling);
        QVERIFY(std::abs(c.dims[0].value - 2400 / std::sqrt(2000.0)) < 1e-6);
        QVERIFY(hasText(c, "53.67"));
        QVERIFY(c.dims[1].dangling && c.dims[2].dangling);
        QCOMPARE(c.dangling, 2);
        DrawingModel m;
        m.sheets.push_back(s);
        QVERIFY(usesDrawingBeta15(m));

        // Coupe oblique à 45° par l'axe du trou du bloc (x = 50, z = 20 dans la vue de face).
        std::vector<DrawPart> bp{{"Bloc", block(), {}}};
        DSheet t = oneView();
        DView cut;
        cut.kind = DViewKind::Section;
        cut.parent = 0;
        cut.angle = 45;
        cut.center = {50, 20};
        cut.label = "B";
        cut.x = 150;
        cut.y = 90;
        t.views.push_back(cut);
        DrawingModel mt;
        mt.sheets.push_back(t);
        QVERIFY(usesDrawingBeta15(mt));
        c = composeSheet(t, bp, {}, cache);
        QVERIFY2(c.views[1].ok, c.views[1].message.c_str());
        QVERIFY(hasText(c, "COUPE B-B"));
        QCOMPARE(countLayer(c.drawing, kCutLineLayer), 2);
        QVERIFY(countLayer(c.drawing, kHatchLayer) > 10);
        // Trait de coupe incliné à 45° sur la vue de face, au-delà de la pièce.
        bool slanted = false;
        for (const Entity2D& e : c.drawing.entities)
            if (e.layer == kCenterLayer && e.kind == EntityKind::Line) {
                const double dx = e.b.x - e.a.x, dy = e.b.y - e.a.y;
                if (std::hypot(dx, dy) > 56 && std::abs(std::abs(dx) - std::abs(dy)) < 1e-6) slanted = true;
            }
        QVERIFY(slanted);
        // Hachures : face coupée 40√2 de long (le long du trait) sur 60 (selon Y), l'axe du trou étant dans le plan.
        double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
        for (const Entity2D& e : c.drawing.entities)
            if (e.layer == kHatchLayer)
                for (const Vec2& q : {e.a, e.b}) {
                    x0 = std::min(x0, q.x);
                    x1 = std::max(x1, q.x);
                    y0 = std::min(y0, q.y);
                    y1 = std::max(y1, q.y);
                }
        const double w = x1 - x0, h = y1 - y0;
        QVERIFY2((std::abs(w - 40 * std::sqrt(2.0)) < 0.5 && std::abs(h - 60) < 0.5) || (std::abs(h - 40 * std::sqrt(2.0)) < 0.5 && std::abs(w - 60) < 0.5),
                 (std::to_string(w) + " x " + std::to_string(h)).c_str());
        QVERIFY(isCached(t, bp, {}, cache));
        t.views[1].angle = 30;
        QVERIFY(!isCached(t, bp, {}, cache));
        c = composeSheet(t, bp, {}, cache);
        QVERIFY(c.views[1].ok);
        t.views[1].flip = true;
        c = composeSheet(t, bp, {}, cache);
        QVERIFY(c.views[1].ok);
        // Trait hors de la pièce : impossible, signalé.
        t.views[1].center = {500, 500};
        c = composeSheet(t, bp, {}, cache);
        QVERIFY(!c.views[1].ok);
    }

    // Bêta 0.16 : feuille de nomenclature (colonnes, débordement), cote d'un point à une arête.
    void bomSheetAndEdgePoint() {
        std::vector<DrawPart> parts{{"Bloc", block(), {}}};
        DSheet s;
        s.bomSheet = true;
        s.paper = 0;   // A4 vertical : 297 de haut
        ComposeOptions opt;
        opt.bomHeaders = {"Rep.", "Qté", "Désignation", "Matériau", "Masse"};
        auto lines = [](int n) {
            std::vector<BomLine> v;
            for (int i = 1; i <= n; ++i) {
                BomLine l;
                l.item = i;
                l.quantity = 1;
                l.name = "Pièce " + std::to_string(i);
                v.push_back(l);
            }
            return v;
        };
        // Lignes par colonne : (297 - 10 - 5 - (10 + 30 + 5)) / 7 - 1 = 32.
        opt.bom = lines(10);
        DrawingCache cache;
        ComposedSheet c = composeSheet(s, parts, opt, cache);
        QVERIFY(c.status.ok);
        QCOMPARE(c.bomColumns, 1);
        QCOMPARE(c.bomOverflow, 0);
        QVERIFY(c.bom.valid && std::abs(c.bom.ymax - (297 - 10 - 5)) < 1e-6 && std::abs(c.bom.xmax - (210 - 10 - 5)) < 1e-6);
        // En-tête en haut : « Rep. » au-dessus de « 1 ».
        double yHead = -1, yOne = -1, yTen = -1;
        for (const DxfText& t : c.texts) {
            if (t.text == "Rep.") yHead = t.y;
            if (t.text == "Pièce 1") yOne = t.y;
            if (t.text == "Pièce 10") yTen = t.y;
        }
        QVERIFY(yHead > yOne && yOne > yTen && yTen > 0);
        opt.bom = lines(40);   // A4 vertical : une colonne de 32 lignes, la suite ne tient pas à sa gauche
        c = composeSheet(s, parts, opt, cache);
        QCOMPARE(c.bomColumns, 1);
        QCOMPARE(c.bomOverflow, 8);
        s.paper = 2;   // A3 paysage : deux colonnes
        c = composeSheet(s, parts, opt, cache);
        QCOMPARE(c.bomColumns, 2);
        QCOMPARE(c.bomOverflow, 0);
        QVERIFY(c.bom.xmin >= 20 + 5 - 1e-6);
        opt.bom = lines(400);   // trop pour l'A3 : lignes non dessinées signalées
        c = composeSheet(s, parts, opt, cache);
        QVERIFY(c.bomColumns >= 2 && c.bomOverflow > 0 && c.bomOverflow < 400);
        QVERIFY(c.bom.xmin >= 20 + 5 - 1e-6);
        // Nomenclature au-dessus du cartouche trop haute : signalée.
        DSheet n = oneView();
        n.paper = 0;
        n.bom = true;
        c = composeSheet(n, parts, opt, cache);
        QVERIFY(c.bomTooTall);
        opt.bom = lines(3);
        c = composeSheet(n, parts, opt, cache);
        QVERIFY(!c.bomTooTall);
        DrawingModel m;
        m.sheets = {s};
        QVERIFY(usesDrawingBeta16(m));

        // Cote d'un point à une arête : sommet (100, 0, 40) du bloc à l'arête du bas de la vue de face (z = 0) : 40.
        DSheet f = oneView();
        c = composeSheet(f, parts, {}, cache);
        const DSnap* bottom = snapAt(c, 0, 2, 50, 0, 0);
        if (!bottom) bottom = snapAt(c, 0, 2, 50, 60, 0);
        const DSnap* corner = snapAt(c, 0, 0, 100, 0, 40);
        if (!corner) corner = snapAt(c, 0, 0, 100, 60, 40);
        QVERIFY(bottom && corner);
        DDim d;
        d.kind = DDimKind::EdgePoint;
        d.a = bottom->anchor;
        d.b = corner->anchor;
        d.px = 120;
        d.py = 60;
        DDim wrong = d;   // premier point pas un milieu d'arête : en l'air
        wrong.a = corner->anchor;
        wrong.b = bottom->anchor;
        f.dims = {d, wrong};
        c = composeSheet(f, parts, {}, cache);
        QVERIFY(!c.dims[0].dangling);
        QVERIFY(std::abs(c.dims[0].value - 40) < 1e-6);
        QVERIFY(c.dims[1].dangling);
        m.sheets = {f};
        QVERIFY(usesDrawingBeta16(m));
    }

    void helpers() {
        DrawingModel m;
        QCOMPARE(nextViewLabel(m), std::string("A"));
        m.sheets.push_back({});
        DView v;
        v.label = "A";
        m.sheets[0].views.push_back(v);
        v.label = "B";
        m.sheets[0].views.push_back(v);
        QCOMPARE(nextViewLabel(m), std::string("C"));
        DDim d;
        d.kind = DDimKind::Radius;
        QCOMPARE(dimLabel(d, 5, true), std::string("R5"));
        d.kind = DDimKind::Horizontal;
        d.text = "<> \xC2\xB1" "0,1";
        QCOMPARE(dimLabel(d, 12.5, true), std::string("12,5 \xC2\xB1" "0,1"));
        d.text = "Ref.";
        QCOMPARE(dimLabel(d, 12.5, true), std::string("Ref."));

        // Feuille par défaut : 3 vues alignées (face, dessus dessous, gauche à droite), petit bloc à 1:1 sur A4.
        std::vector<DrawPart> parts{{"Bloc", block(), {}}};
        TitleBlock tb;
        tb.title = "Bloc";
        const DSheet sh = defaultSheet(parts, {}, tb, false);
        QCOMPARE(int(sh.views.size()), 3);
        QCOMPARE(sh.scale, 1.0);
        QVERIFY(sh.paper <= 1);   // A4
        QVERIFY(std::abs(sh.views[0].x - sh.views[1].x) < 1e-6);   // face et dessus alignés
        QVERIFY(sh.views[1].y < sh.views[0].y);
        QVERIFY(std::abs(sh.views[0].y - sh.views[2].y) < 1e-6);   // face et gauche alignées
        QVERIFY(sh.views[2].x > sh.views[0].x);
        QVERIFY(sh.views[1].align == 0 && sh.views[1].alignX && sh.views[2].align == 0 && !sh.views[2].alignX);
        DSheet copy = sh;
        DrawingCache cache;
        const ComposedSheet c = composeSheet(copy, parts, {}, cache);
        for (const DViewBox& b : c.views) {
            QVERIFY(b.ok);
            const PaperFormat& f = paperFormat(sh.paper);
            QVERIFY(b.rect.xmin > 20 && b.rect.xmax < f.width - 10 && b.rect.ymin > 10 && b.rect.ymax < f.height - 10);
        }
        // DXF en vraie grandeur.
        Drawing d2 = c.drawing;
        std::vector<DxfText> t2 = c.texts;
        scaleDrawing(d2, t2, 0.5);
        QVERIFY(std::abs(boundsOf(d2).xmax - boundsOf(c.drawing).xmax * 0.5) < 1e-9);
    }
};

QTEST_GUILESS_MAIN(TestDrawingModel)
#include "test_drawingmodel.moc"
