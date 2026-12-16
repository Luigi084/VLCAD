// Feuille de dessin, cartouche et PDF du plan (bêta 0.7).
#include <QtTest>
#include <QFile>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <cmath>

#include "geom/Drafting.h"
#include "geom/Sheet.h"
#include "print/DrawingPdf.h"

using namespace cao::geom;

namespace {

Drawing rectangle(double x0, double y0, double x1, double y1) {
    Drawing d;
    for (auto [a, b] : {std::pair{Vec2{x0, y0}, Vec2{x1, y0}}, {Vec2{x1, y0}, Vec2{x1, y1}}, {Vec2{x1, y1}, Vec2{x0, y1}},
                        {Vec2{x0, y1}, Vec2{x0, y0}}}) {
        Entity2D e;
        e.kind = EntityKind::Line;
        e.layer = "CONTOUR";
        e.a = a;
        e.b = b;
        d.entities.push_back(e);
    }
    return d;
}

// Bornes en mm papier.
Bounds2D onPaper(const Bounds2D& b, const SheetPlacement& s) {
    return {true, (b.xmin - s.x0) * s.scale, (b.ymin - s.y0) * s.scale, (b.xmax - s.x0) * s.scale, (b.ymax - s.y0) * s.scale};
}

bool overlaps(const Bounds2D& a, double x0, double y0, double x1, double y1) {
    return a.xmin < x1 && a.xmax > x0 && a.ymin < y1 && a.ymax > y0;
}

} // namespace

class TestSheet : public QObject {
    Q_OBJECT
private slots:
    void formatsAndScales() {
        QCOMPARE(paperCount(), 6);
        QCOMPARE(paperFormat(0).width, 210.0);   // A4 vertical
        QCOMPARE(paperFormat(1).width, 297.0);   // A4 horizontal
        QCOMPARE(paperFormat(2).width, 420.0);   // A3
        QCOMPARE(paperFormat(5).height, 841.0);  // A0
        QCOMPARE(QString::fromStdString(paperFormat(3).name), QString("A2"));
        QCOMPARE(QString::fromStdString(scaleText(1)), QString("1:1"));
        QCOMPARE(QString::fromStdString(scaleText(0.5)), QString("1:2"));
        QCOMPARE(QString::fromStdString(scaleText(0.02)), QString("1:50"));
        QCOMPARE(QString::fromStdString(scaleText(5)), QString("5:1"));
        const auto& s = standardScales();
        QCOMPARE(s.front(), 10.0);
        for (size_t i = 1; i < s.size(); ++i) QVERIFY(s[i] < s[i - 1]);   // de la plus grande à la plus petite
    }

    void placement() {
        // 200 × 100 : sur A4 horizontal à 1:1 (cadre 257 × 190, 150 de haut au-dessus du cartouche), centré au-dessus.
        const Drawing d = rectangle(-50, 30, 150, 130);
        const Bounds2D b = boundsOf(d);
        SheetPlacement s;
        QVERIFY(placeOnSheet(b, 1, 1, 0, 0, s));
        const Bounds2D p = onPaper(b, s);
        QVERIFY(p.xmin >= kFrameLeft + 5 - 1e-9 && p.xmax <= 297 - kFrameMargin - 5 + 1e-9);
        QVERIFY(p.ymin >= kFrameMargin + kTitleBlockHeight + 5 - 1e-9 && p.ymax <= 210 - kFrameMargin - 5 + 1e-9);
        QCOMPARE((p.xmin + p.xmax) / 2, (kFrameLeft + 5 + 297 - kFrameMargin - 5) / 2);
        // 400 × 200 : pas sur A4 à 1:1, mais à 1:2.
        const Bounds2D big = boundsOf(rectangle(0, 0, 400, 200));
        QVERIFY(!placeOnSheet(big, 1, 1, 0, 0, s));
        QVERIFY(placeOnSheet(big, 1, 0.5, 0, 0, s));
        QCOMPARE(s.scale, 0.5);
        // Pièce haute et étroite (60 × 170) : trop haute au-dessus du cartouche, placée à sa gauche (A4 horizontal).
        const Bounds2D tall = boundsOf(rectangle(0, 0, 60, 170));
        QVERIFY(placeOnSheet(tall, 1, 1, 0, 0, s));
        const Bounds2D pt = onPaper(tall, s);
        QVERIFY(!overlaps(pt, 297 - kFrameMargin - kTitleBlockWidth, kFrameMargin, 297 - kFrameMargin, kFrameMargin + kTitleBlockHeight));
        QVERIFY(pt.xmax <= 297 - kFrameMargin - kTitleBlockWidth - 5 + 1e-9);
        // Bloc réservé (nomenclature 200 × 40 mm au-dessus du cartouche) : jamais recouvert.
        QVERIFY(placeOnSheet(b, 2, 1, 200, 40, s));
        const Bounds2D pr = onPaper(b, s);
        QVERIFY(!overlaps(pr, 420 - kFrameMargin - 200, kFrameMargin, 420 - kFrameMargin, kFrameMargin + kTitleBlockHeight + 40));
    }

    void sheetEntities() {
        SheetPlacement s;
        s.paper = 2;   // A3
        s.scale = 0.5;
        s.x0 = -100;
        s.y0 = -50;
        TitleBlock tb;
        tb.title = "Bride";
        tb.drawingNumber = "VL-001";
        tb.material = "Acier S235";
        Drawing d;
        std::vector<DxfText> t;
        drawSheet(s, tb, d, t);
        // Bord de la feuille : 420 × 297 mm papier = 840 × 594 en unités du modèle à 1:2.
        const Bounds2D b = boundsOf(d);
        QCOMPARE(b.xmin, -100.0);
        QCOMPARE(b.ymin, -50.0);
        QCOMPARE(b.xmax, -100.0 + 840);
        QCOMPARE(b.ymax, -50.0 + 594);
        int frame = 0, circles = 0;
        for (const Entity2D& e : d.entities) {
            frame += e.layer == kFrameLayer;
            circles += e.kind == EntityKind::Circle;
        }
        QCOMPARE(frame, 4 + 4 + 4);   // cadre, repères de centrage, contour du cartouche
        QCOMPARE(circles, 2);         // symbole de projection européenne
        auto find = [&t](const std::string& s) -> const DxfText* {
            for (const DxfText& x : t)
                if (x.text == s) return &x;
            return nullptr;
        };
        QVERIFY(find("Bride") && find("VL-001") && find("Acier S235") && find("A3") && find("1/1"));
        const DxfText* sc = find("1:2");
        QVERIFY(sc);
        QCOMPARE(sc->height, 7.0);   // 3,5 mm papier à 1:2
        QCOMPARE(find("Bride")->height, 10.0);   // titre : 5 mm papier
        // Coin haut droit du cartouche : 10 mm du bord droit, 40 mm du bas (papier).
        const Vec2 tr = titleBlockTopRight(s);
        QCOMPARE(tr.x, -100.0 + (420 - 10) * 2);
        QCOMPARE(tr.y, -50.0 + 40 * 2);
        // Tout le cartouche est dans le cadre.
        for (const DxfText& x : t) {
            const double px = (x.x - s.x0) * s.scale, py = (x.y - s.y0) * s.scale;
            QVERIFY(px > 420 - 10 - kTitleBlockWidth && px < 420 - 10 && py > 10 && py < 40);
        }
    }

    void longValueShrinks() {
        SheetPlacement s;
        s.paper = 1;
        TitleBlock tb;
        tb.material = std::string(60, 'X');   // case de 70 mm
        Drawing d;
        std::vector<DxfText> t;
        drawSheet(s, tb, d, t);
        for (const DxfText& x : t)
            if (!x.text.empty() && x.text[0] == 'X') {
                QCOMPARE(x.height, 2.5);
                QVERIFY(x.text.size() < 60);   // abrégé « … »
                QVERIFY(QString::fromStdString(x.text).size() * 0.7 * 2.5 < 70 - 2.4);
            }
    }

    void paperScaledAnnotations() {
        // Plan à 1:2 : cotes à 20 mm (10 mm papier) de la vue, textes de 7 mm (3,5 mm papier).
        std::vector<ViewPlacement> views(1);
        views[0].view = ProjView::Top;
        views[0].part = 0;
        views[0].xmin = 0; views[0].ymin = 0; views[0].xmax = 100; views[0].ymax = 50;
        std::vector<DraftPart> parts(1);
        DraftOptions o;
        o.paperScale = 2;
        Drawing d;
        std::vector<DxfText> t;
        annotateDrawing(views, ProjLayout::Together, parts, o, d, t);
        QCOMPARE(t.size(), size_t(2));
        for (const DxfText& x : t) QCOMPARE(x.height, 7.0);
        bool widthLine = false, heightLine = false;
        for (const Entity2D& e : d.entities) {
            if (e.kind != EntityKind::Line) continue;
            widthLine |= std::abs(e.a.y + 20) < 1e-9 && std::abs(e.b.y + 20) < 1e-9 && std::abs(e.b.x - e.a.x - 100) < 1e-9;
            heightLine |= std::abs(e.a.x + 20) < 1e-9 && std::abs(e.b.x + 20) < 1e-9 && std::abs(std::abs(e.b.y - e.a.y) - 50) < 1e-9;
        }
        QVERIFY(widthLine && heightLine);
        // Sans échelle : 10 mm et 3,5 mm (inchangé depuis la bêta 0.6).
        o.paperScale = 1;
        d = {};
        t.clear();
        annotateDrawing(views, ProjLayout::Together, parts, o, d, t);
        for (const DxfText& x : t) QCOMPARE(x.height, 3.5);
        // Bornes avec les textes : la cote verticale (texte à gauche de sa ligne) dépasse les lignes.
        const Bounds2D bl = boundsOf(d), bt = drawingBounds(d, t);
        QVERIFY(bt.xmin < bl.xmin - 2);
    }

    void pdf() {
        QTemporaryDir dir;
        const QString path = dir.filePath("plan.pdf");
        Drawing d = rectangle(0, 0, 100, 50);
        Entity2D arc;
        arc.kind = EntityKind::Arc;
        arc.layer = "CONTOUR";
        arc.center = {50, 25};
        arc.radius = 10;
        arc.startDeg = 90;
        arc.endDeg = 360;
        d.entities.push_back(arc);
        Entity2D hidden = d.entities[0];
        hidden.layer = "CACHE";
        d.entities.push_back(hidden);
        std::vector<DxfText> t{{10, 10, 3.5, "\xC3\x98" "6 \xC3\x97 4", "COTES", 90, 1}};
        Bounds2D b = drawingBounds(d, t);
        SheetPlacement s;
        QVERIFY(placeOnSheet(b, 2, 1, 0, 0, s));
        TitleBlock tb;
        tb.title = "Essai";
        drawSheet(s, tb, d, t);
        const auto r = cao::print::writeDrawingPdf(path.toStdString(), d, t, s, "Essai");
        QVERIFY2(r.ok, r.message.c_str());
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray data = f.readAll();
        QVERIFY(data.startsWith("%PDF-"));
        // Page A3 horizontale : 420 × 297 mm = 1190,55 × 841,89 points.
        const QRegularExpression mb(QStringLiteral("/MediaBox\\s*\\[\\s*([0-9.]+)\\s+([0-9.]+)\\s+([0-9.]+)\\s+([0-9.]+)\\s*\\]"));
        const auto m = mb.match(QString::fromLatin1(data));
        QVERIFY(m.hasMatch());
        QVERIFY(std::abs(m.captured(3).toDouble() - 420 / 25.4 * 72) < 1);
        QVERIFY(std::abs(m.captured(4).toDouble() - 297 / 25.4 * 72) < 1);
        // Chemin impossible : erreur.
        QTest::ignoreMessage(QtWarningMsg, "QPainter::begin(): Returned false");
        QVERIFY(!cao::print::writeDrawingPdf("/nonexistent/dir/x.pdf", d, t, s, "x").ok);
    }

    void multiPagePdf() {
        // Bêta 0.10 : une page par feuille, chacune à son format (A3 horizontal, A4 vertical, A2), dans l'ordre.
        QTemporaryDir dir;
        const QString path = dir.filePath("plans.pdf");
        std::vector<cao::print::DrawingPage> pages;
        for (int paper : {2, 0, 3}) {
            cao::print::DrawingPage pg;
            pg.drawing = rectangle(0, 0, 60, 40);
            QVERIFY(placeOnSheet(drawingBounds(pg.drawing, pg.texts), paper, 1, 0, 0, pg.sheet));
            TitleBlock tb;
            tb.title = "Feuille";
            drawSheet(pg.sheet, tb, pg.drawing, pg.texts);
            pages.push_back(std::move(pg));
        }
        const auto r = cao::print::writeDrawingPdf(path.toStdString(), pages, "Ensemble");
        QVERIFY2(r.ok, r.message.c_str());
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString data = QString::fromLatin1(f.readAll());
        const QRegularExpression mb(QStringLiteral("/MediaBox\\s*\\[\\s*([0-9.]+)\\s+([0-9.]+)\\s+([0-9.]+)\\s+([0-9.]+)\\s*\\]"));
        std::vector<std::pair<double, double>> sizes;
        for (auto it = mb.globalMatch(data); it.hasNext();) {
            const auto m = it.next();
            sizes.push_back({m.captured(3).toDouble() * 25.4 / 72, m.captured(4).toDouble() * 25.4 / 72});
        }
        QCOMPARE(int(sizes.size()), 3);
        const double expect[3][2] = {{420, 297}, {210, 297}, {594, 420}};
        for (int k = 0; k < 3; ++k) {
            QVERIFY2(std::abs(sizes[size_t(k)].first - expect[k][0]) < 0.5, qPrintable(QString::number(sizes[size_t(k)].first)));
            QVERIFY(std::abs(sizes[size_t(k)].second - expect[k][1]) < 0.5);
        }
        QVERIFY(!cao::print::writeDrawingPdf(path.toStdString(), std::vector<cao::print::DrawingPage>{}, "x").ok);
    }
};

QTEST_MAIN(TestSheet)
#include "test_sheet.moc"
