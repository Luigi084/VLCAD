#include "DrawingPdf.h"
#include <cmath>
#include <QFont>
#include <QFontMetricsF>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>
#include "geom/Drafting.h"
#include "geom/DrawingModel.h"
#include "geom/Projection.h"
#include "geom/Text.h"

namespace cao::print {

namespace {

constexpr double kPi = 3.14159265358979323846;

struct Style {
    double width;               // mm papier
    QVector<qreal> dashes;      // en multiples de l'épaisseur ; vide : trait continu
};

Style styleOf(const std::string& layer) {
    const double thin = 0.25, thick = 0.5;
    if (layer == geom::kHiddenLayer) return {thin, {12, 6}};                                   // 3 mm, jour 1,5 mm
    if (layer == geom::kCenterLayer || layer == geom::kAxisLayer) return {thin, {32, 6, 2, 6}};  // 8 / 1,5 / 0,5 / 1,5 mm
    if (layer == geom::kFrameLayer) return {0.7, {}};
    if (layer == geom::kDimLayer || layer == geom::kThreadLayer || layer == geom::kTitleLayer || layer == "NOMENCLATURE" ||
        layer == "TEXTE" || layer == geom::kHatchLayer)
        return {thin, {}};
    return {thick, {}};   // contours (CONTOUR, calques des pièces)
}

void addArc(QPainterPath& path, geom::Vec2 c, double r, double a0, double a1, bool move) {
    // Angles mathématiques (sens trigonométrique, y vers le haut) : QPainterPath compte y vers le bas, d'où le signe.
    double sweep = a1 - a0;
    while (sweep <= 0) sweep += 360;
    while (sweep > 360) sweep -= 360;
    const QRectF rect(c.x - r, c.y - r, 2 * r, 2 * r);
    if (move) path.arcMoveTo(rect, -a0);
    path.arcTo(rect, -a0, -sweep);
}

QPainterPath polylinePath(const geom::Entity2D& e) {
    QPainterPath path;
    const size_t n = e.points.size();
    if (n == 0) return path;
    path.moveTo(e.points[0].x, e.points[0].y);
    const size_t segs = e.closed ? n : n - 1;
    for (size_t i = 0; i < segs; ++i) {
        const geom::Vec2 p = e.points[i], q = e.points[(i + 1) % n];
        const double b = i < e.bulges.size() ? e.bulges[i] : 0.0;
        if (std::abs(b) < 1e-12) {
            path.lineTo(q.x, q.y);
            continue;
        }
        // Arc de « bulge » b : angle 4·atan(b), centre à gauche de la corde si b > 0.
        const double theta = 4 * std::atan(b);
        const double cx = q.x - p.x, cy = q.y - p.y, chord = std::hypot(cx, cy);
        if (chord < 1e-12) continue;
        const double off = chord / 2 / std::tan(theta / 2);
        const geom::Vec2 m{(p.x + q.x) / 2, (p.y + q.y) / 2}, nrm{-cy / chord, cx / chord};
        const geom::Vec2 c{m.x + nrm.x * off, m.y + nrm.y * off};
        const double r = std::hypot(p.x - c.x, p.y - c.y);
        const double a0 = std::atan2(p.y - c.y, p.x - c.x) * 180 / kPi;
        const double a1 = a0 + theta * 180 / kPi;
        const QRectF rect(c.x - r, c.y - r, 2 * r, 2 * r);
        path.arcTo(rect, -a0, -(a1 - a0));
    }
    if (e.closed) path.closeSubpath();
    return path;
}

} // namespace

namespace {
QPageLayout layoutOf(const geom::PaperFormat& f) {
    return QPageLayout(QPageSize(QSizeF(f.width, f.height), QPageSize::Millimeter, QString::fromLatin1(f.name), QPageSize::ExactMatch),
                       QPageLayout::Portrait, QMarginsF(0, 0, 0, 0), QPageLayout::Millimeter);
}

void drawPage(QPainter& p, QPdfWriter& pdf, int dpi, const DrawingPage& pg) {
    const geom::SheetPlacement& s = pg.sheet;
    const geom::PaperFormat& f = geom::paperFormat(s.paper);
    // Modèle -> papier (mm) : (x - x0) × échelle ; papier -> page : y vers le bas, 1200 points par pouce.
    const double k = dpi / 25.4;
    const QTransform model(s.scale, 0, 0, s.scale, -s.x0 * s.scale, -s.y0 * s.scale);
    const QTransform page(k, 0, 0, -k, 0, f.height * k);
    paintDrawing(p, pg.drawing, pg.texts, model * page, 1.0 / s.scale, &pdf);
}
} // namespace

void paintDrawing(QPainter& p, const geom::Drawing& d, const std::vector<geom::DxfText>& texts, const QTransform& toDevice,
                  double toModel, QPaintDevice* metrics) {
    p.save();
    p.setTransform(toDevice);
    for (const geom::Entity2D& e : d.entities) {
        const Style st = styleOf(e.layer);
        QPen pen(Qt::black, st.width * toModel, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        if (!st.dashes.isEmpty()) {
            pen.setDashPattern(st.dashes);
            pen.setCapStyle(Qt::FlatCap);
        }
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        switch (e.kind) {
        case geom::EntityKind::Line:
            p.drawLine(QPointF(e.a.x, e.a.y), QPointF(e.b.x, e.b.y));
            break;
        case geom::EntityKind::Circle: {
            QPainterPath path;
            addArc(path, e.center, e.radius, 0, 360, true);
            p.drawPath(path);
            break;
        }
        case geom::EntityKind::Arc: {
            QPainterPath path;
            addArc(path, e.center, e.radius, e.startDeg, e.endDeg, true);
            p.drawPath(path);
            break;
        }
        case geom::EntityKind::Polyline: {
            const QPainterPath path = polylinePath(e);
            // Flèches de cote : triangles fermés, pleins.
            if (e.closed && e.layer == geom::kDimLayer) p.setBrush(Qt::black);
            p.drawPath(path);
            break;
        }
        }
    }

    // Textes : hauteur DXF = hauteur des majuscules ; police sans empattement (proche d'ISO 3098 type B).
    QFont font;
    font.setFamilies({QStringLiteral("Arial"), QStringLiteral("Liberation Sans"), QStringLiteral("DejaVu Sans"),
                      QStringLiteral("Helvetica")});
    font.setPixelSize(1000);
    const QFontMetricsF fm(font, metrics);
    const double cap = fm.capHeight() > 0 ? fm.capHeight() : fm.ascent() * 0.7;
    p.setFont(font);
    p.setPen(QPen(Qt::black));
    for (const geom::DxfText& t : texts) {
        const QString str = QString::fromStdString(t.text);
        const double w = fm.horizontalAdvance(str);
        const double sc = t.height / cap;
        p.save();
        p.translate(t.x, t.y);
        p.rotate(t.rotation);   // repère y vers le haut : sens trigonométrique, comme DXF
        p.scale(sc, -sc);       // texte à l'endroit
        const double x = t.halign == 1 ? -w / 2 : t.halign == 2 ? -w : 0;
        p.drawText(QPointF(x, 0), str);
        p.restore();
    }
    p.restore();
}

geom::IoResult writeDrawingPdf(const std::string& path, const std::vector<DrawingPage>& pages, const std::string& title) {
    if (pages.empty()) return {false, geom::trf("Impossible d'écrire le fichier : %1", {path})};
    QPdfWriter pdf(QString::fromStdString(path));
    constexpr int dpi = 1200;
    pdf.setResolution(dpi);
    pdf.setPageLayout(layoutOf(geom::paperFormat(pages.front().sheet.paper)));
    pdf.setTitle(QString::fromStdString(title));
    pdf.setCreator(QStringLiteral("VLCAD"));
    QPainter p;
    if (!p.begin(&pdf)) return {false, geom::trf("Impossible d'écrire le fichier : %1", {path})};
    p.setRenderHint(QPainter::Antialiasing);
    for (size_t i = 0; i < pages.size(); ++i) {
        if (i > 0) {
            // Format de la page suivante fixé avant newPage (chaque feuille garde le sien).
            pdf.setPageLayout(layoutOf(geom::paperFormat(pages[i].sheet.paper)));
            if (!pdf.newPage()) return {false, geom::trf("Impossible d'écrire le fichier : %1", {path})};
        }
        drawPage(p, pdf, dpi, pages[i]);
    }
    if (!p.end()) return {false, geom::trf("Impossible d'écrire le fichier : %1", {path})};
    return {true, {}};
}

geom::IoResult writeDrawingPdf(const std::string& path, const geom::Drawing& d, const std::vector<geom::DxfText>& texts,
                               const geom::SheetPlacement& s, const std::string& title) {
    return writeDrawingPdf(path, std::vector<DrawingPage>{{d, texts, s}}, title);
}

} // namespace cao::print
