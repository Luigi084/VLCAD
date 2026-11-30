#include <QtTest>
#include <cmath>

#include "geom/Profile.h"
#include "geom/ShapeProps.h"
#include "geom/Svg.h"

using namespace cao::geom;

namespace {
constexpr double kPx = 25.4 / 96.0;

Bounds2D boundsAll(const Drawing& d) {
    Bounds2D b;
    auto grow = [&](double x, double y) {
        if (!b.valid) { b.valid = true; b.xmin = b.xmax = x; b.ymin = b.ymax = y; return; }
        b.xmin = std::min(b.xmin, x); b.xmax = std::max(b.xmax, x);
        b.ymin = std::min(b.ymin, y); b.ymax = std::max(b.ymax, y);
    };
    for (const auto& e : d.entities) {
        if (e.kind == EntityKind::Polyline) for (const auto& p : e.points) grow(p.x, p.y);
        else if (e.kind == EntityKind::Circle) { grow(e.center.x - e.radius, e.center.y - e.radius); grow(e.center.x + e.radius, e.center.y + e.radius); }
    }
    return b;
}

Drawing load(const std::string& svg, SvgOptions opt = {}, SvgInfo* info = nullptr) {
    Drawing d;
    const IoResult r = readSvgString(svg, opt, d, info);
    if (!r.ok) qWarning("%s", r.message.c_str());
    return d;
}
} // namespace

class TestSvg : public QObject {
    Q_OBJECT
private slots:
    void viewBoxAndUnitsGiveMillimetres();
    void yAxisPointsUpAndCornerOrigin();
    void targetWidthScalesProportionally();
    void circleStaysExact();
    void arcsAndCurvesRespectTolerance();
    void logoWithHoleExtrudes();
    void useDefsHiddenAndTextAreHandled();
    void compactPathSyntax();
    void roundedRectAndTransforms();
    void invalidFilesAreRejected();
};

void TestSvg::viewBoxAndUnitsGiveMillimetres() {
    SvgInfo info;
    const Drawing d = load(R"SVG(<?xml version="1.0"?>
<!DOCTYPE svg PUBLIC "-//W3C//DTD SVG 1.1//EN" "http://www.w3.org/Graphics/SVG/1.1/DTD/svg11.dtd">
<svg xmlns="http://www.w3.org/2000/svg" width="100mm" height="50mm" viewBox="0 0 200 100">
  <!-- un rectangle plein cadre -->
  <rect x="0" y="0" width="200" height="100" fill="#000"/>
</svg>)SVG", {}, &info);
    QCOMPARE(int(d.entities.size()), 1);
    QCOMPARE(d.entities[0].kind, EntityKind::Polyline);
    QVERIFY(d.entities[0].closed);
    QCOMPARE(int(d.entities[0].points.size()), 4);
    QVERIFY(std::abs(info.naturalWidth - 100) < 1e-9);
    QVERIFY(std::abs(info.naturalHeight - 50) < 1e-9);
    const Bounds2D b = boundsAll(d);   // centré sur l'origine par défaut
    QVERIFY(std::abs(b.xmin + 50) < 1e-9 && std::abs(b.xmax - 50) < 1e-9);
    QVERIFY(std::abs(b.ymin + 25) < 1e-9 && std::abs(b.ymax - 25) < 1e-9);
}

void TestSvg::yAxisPointsUpAndCornerOrigin() {
    // Sans viewBox ni unité : 1 unité = 1 px = 25,4/96 mm. Triangle avec le sommet (10,5) en bas à droite.
    SvgOptions opt;
    opt.center = false;
    SvgInfo info;
    const Drawing d = load(R"SVG(<svg><path d="M0 0 L10 0 L10 5 Z"/></svg>)SVG", opt, &info);
    QCOMPARE(int(d.entities.size()), 1);
    QVERIFY(std::abs(info.naturalWidth - 10 * kPx) < 1e-9);
    const Bounds2D b = boundsAll(d);
    QVERIFY(std::abs(b.xmin) < 1e-9 && std::abs(b.ymin) < 1e-9);   // coin bas-gauche en (0,0)
    // Le point SVG (10,5) (en bas, y vers le bas) devient (xmax, 0) ; (0,0) devient (0, ymax).
    bool bottomRight = false, topLeft = false;
    for (const auto& p : d.entities[0].points) {
        if (std::abs(p.x - 10 * kPx) < 1e-9 && std::abs(p.y) < 1e-9) bottomRight = true;
        if (std::abs(p.x) < 1e-9 && std::abs(p.y - 5 * kPx) < 1e-9) topLeft = true;
    }
    QVERIFY(bottomRight);
    QVERIFY(topLeft);
}

void TestSvg::targetWidthScalesProportionally() {
    SvgOptions opt;
    opt.targetWidth = 80;
    SvgInfo info;
    const Drawing d = load(R"SVG(<svg viewBox="0 0 40 10"><rect width="40" height="10"/></svg>)SVG", opt, &info);
    QVERIFY(std::abs(info.width - 80) < 1e-9);
    QVERIFY(std::abs(info.height - 20) < 1e-9);
    const Bounds2D b = boundsAll(d);
    QVERIFY(std::abs((b.xmax - b.xmin) - 80) < 1e-9 && std::abs((b.ymax - b.ymin) - 20) < 1e-9);
}

void TestSvg::circleStaysExact() {
    // Translation + échelle uniforme : cercle exact. Échelle non uniforme : ellipse -> polyligne.
    const Drawing d = load(R"SVG(<svg width="100mm" height="100mm" viewBox="0 0 100 100">
        <g transform="translate(50 50) scale(2)"><circle cx="0" cy="0" r="10"/></g>
        <circle cx="10" cy="10" r="5" transform="scale(1 0.5)"/></svg>)SVG");
    int circles = 0, polys = 0;
    for (const auto& e : d.entities) {
        if (e.kind == EntityKind::Circle) { ++circles; QVERIFY(std::abs(e.radius - 20) < 1e-9); }
        if (e.kind == EntityKind::Polyline) { ++polys; QVERIFY(e.closed); }
    }
    QCOMPARE(circles, 1);
    QCOMPARE(polys, 1);
}

void TestSvg::arcsAndCurvesRespectTolerance() {
    // Cercle de rayon 50 mm décrit par deux arcs, tourné de 30° : tous les sommets à 50 mm ± tolérance,
    // et les cordes ne s'écartent pas du cercle de plus de la tolérance.
    SvgOptions opt;
    opt.tolerance = 0.01;
    const Drawing d = load(R"SVG(<svg width="200mm" height="200mm" viewBox="0 0 200 200">
        <path transform="rotate(30 100 100)" d="M 50 100 A 50 50 0 0 1 150 100 A 50 50 0 0 1 50 100 Z"/></svg>)SVG", opt);
    QCOMPARE(int(d.entities.size()), 1);
    const auto& e = d.entities[0];
    QVERIFY(e.closed);
    // Reconstruit en quelques arcs (bulges), pas en centaines de segments.
    QVERIFY2(e.points.size() <= 8, qPrintable(QStringLiteral("%1 sommets").arg(e.points.size())));
    double worst = 0;
    const size_t n = e.points.size();
    for (size_t i = 0; i < n; ++i) {
        const Vec2 a = e.points[i], b = e.points[(i + 1) % n];
        worst = std::max(worst, std::abs(std::hypot(a.x, a.y) - 50));
        // milieu de l'arc défini par le bulge (convention DXF : sagitte côté droit de la corde si bulge > 0)
        const double cx = (a.x + b.x) / 2, cy = (a.y + b.y) / 2, ch = std::hypot(b.x - a.x, b.y - a.y);
        const double sag = e.bulges[i] * ch / 2;
        const double mx = cx + (b.y - a.y) / ch * sag, my = cy - (b.x - a.x) / ch * sag;
        worst = std::max(worst, std::abs(std::hypot(mx, my) - 50));
    }
    QVERIFY2(worst <= 0.0105, qPrintable(QStringLiteral("écart %1 mm").arg(worst)));
}

void TestSvg::logoWithHoleExtrudes() {
    // Carré de 100 mm percé d'un carré de 50 mm (deux sous-chemins) + lettre « O » (ellipse évidée).
    const Drawing d = load(R"SVG(<svg width="300mm" height="100mm" viewBox="0 0 300 100">
        <path d="M0 0 H100 V100 H0 Z M25 25 H75 V75 H25 Z"/>
        <path fill-rule="evenodd" d="M200 50 a 40 40 0 1 0 80 0 a 40 40 0 1 0 -80 0 z m 20 0 a 20 20 0 1 0 40 0 a 20 20 0 1 0 -40 0 z"/>
    </svg>)SVG");
    ProfileResult prof;
    QVERIFY(buildProfile(d, prof).ok);
    QCOMPARE(int(prof.faces.size()), 2);
    QCOMPARE(prof.closedLoops, 4);
    TopoDS_Shape solid;
    QVERIFY(extrude(prof, 5, solid).ok);
    const ShapeProps p = computeProps(solid);
    const double expected = (100.0 * 100 - 50 * 50) * 5 + (3.14159265358979 * (40 * 40 - 20 * 20)) * 5;
    QVERIFY2(std::abs(p.volume - expected) / expected < 2e-4,
             qPrintable(QStringLiteral("volume %1, attendu %2").arg(p.volume).arg(expected)));
}

void TestSvg::useDefsHiddenAndTextAreHandled() {
    SvgInfo info;
    const Drawing d = load(R"SVG(<svg xmlns:xlink="http://www.w3.org/1999/xlink" width="100mm" height="20mm" viewBox="0 0 100 20">
        <defs><path id="sq" d="M0 0 H10 V10 H0 Z"/></defs>
        <use href="#sq" x="20"/>
        <use xlink:href="#sq" x="40" y="5"/>
        <g style="fill:red; display : none"><rect width="5" height="5"/></g>
        <rect width="5" height="5" visibility="hidden"/>
        <text x="0" y="15">VLCAD</text>
        <image href="logo.png" width="10" height="10"/>
    </svg>)SVG", {}, &info);
    QCOMPARE(int(d.entities.size()), 2);
    QCOMPARE(info.skippedText, 1);
    QCOMPARE(info.skippedImages, 1);
    const Bounds2D b = boundsAll(d);   // de x=20 à x=50, de y=0 à y=15 (SVG) -> 30 x 15 mm
    QVERIFY(std::abs((b.xmax - b.xmin) - 30) < 1e-9);
    QVERIFY(std::abs((b.ymax - b.ymin) - 15) < 1e-9);
}

void TestSvg::compactPathSyntax() {
    // Nombres collés (« 5.5.5e1 », « 10-20 »), m relatif après z, drapeaux d'arc collés (« 1010 »).
    SvgInfo info;
    const Drawing d = load(R"SVG(<svg viewBox="-50 -50 100 100" width="100mm" height="100mm">
        <path d="M10-20l5.5.5e1-3,4zm1,1h2v2z"/>
        <path d="M-40 0a5 5 0 1010 0"/>
    </svg>)SVG", {}, &info);
    int closed = 0, open = 0;
    for (const auto& e : d.entities) (e.closed ? closed : open)++;
    QCOMPARE(closed, 2);
    QCOMPARE(open, 1);
    QCOMPARE(info.shapes, 2);
}

void TestSvg::roundedRectAndTransforms() {
    // rect arrondi (rx seul -> ry = rx) dans un groupe avec matrix() : 4 lignes + 4 arcs, largeur conservée.
    SvgInfo info;
    const Drawing d = load(R"SVG(<svg width="100mm" height="100mm" viewBox="0 0 100 100">
        <g transform="matrix(1 0 0 1 10 10)"><rect x="0" y="0" width="60" height="30" rx="5"/></g></svg>)SVG", {}, &info);
    QCOMPARE(int(d.entities.size()), 1);
    QVERIFY(std::abs(info.naturalWidth - 60) < 1e-6);
    QVERIFY(std::abs(info.naturalHeight - 30) < 1e-6);
    ProfileResult prof;
    QVERIFY(buildProfile(d, prof).ok);
    QCOMPARE(int(prof.faces.size()), 1);
}

void TestSvg::invalidFilesAreRejected() {
    Drawing d;
    IoResult r = readSvgString("<html><body>pas un svg</body></html>", {}, d);
    QVERIFY(!r.ok);
    QVERIFY(QString::fromStdString(r.message).contains(QStringLiteral("SVG")));
    r = readSvgString(R"SVG(<svg><text>Logo</text></svg>)SVG", {}, d);
    QVERIFY(!r.ok);
    QVERIFY(QString::fromStdString(r.message).contains(QStringLiteral("tracés")));
    r = readSvgString("", {}, d);
    QVERIFY(!r.ok);
}

QTEST_GUILESS_MAIN(TestSvg)
#include "test_svg.moc"
