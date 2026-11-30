#include "SketchCanvas.h"

#include <algorithm>
#include <cmath>

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPolygonF>
#include <QRegularExpression>
#include <QWheelEvent>

#include "geom/SketchEdit.h"

namespace cao::ui {

using geom::Entity2D;
using geom::EntityKind;
using geom::SnapKind;
using geom::Vec2;

namespace {
constexpr double kPi = 3.14159265358979323846;

double dist(const Vec2& a, const Vec2& b) { return std::hypot(a.x - b.x, a.y - b.y); }

Entity2D makeLine(const Vec2& a, const Vec2& b) {
    Entity2D e;
    e.kind = EntityKind::Line;
    e.layer = "CONTOUR";
    e.a = a;
    e.b = b;
    return e;
}

Entity2D makeCircle(const Vec2& c, double r) {
    Entity2D e;
    e.kind = EntityKind::Circle;
    e.layer = "CONTOUR";
    e.center = c;
    e.radius = r;
    return e;
}

Vec2 bulgeMid(const Vec2& p, const Vec2& q, double bulge) {
    const double d = dist(p, q);
    if (d < 1e-12) return p;
    const double s = bulge * d / 2.0;
    return {(p.x + q.x) / 2.0 + (q.y - p.y) / d * s, (p.y + q.y) / 2.0 - (q.x - p.x) / d * s};
}
} // namespace

SketchCanvas::SketchCanvas(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(300, 300);
    setCursor(Qt::CrossCursor);
}

// ---------- conversions et vue ----------

QPointF SketchCanvas::toScreen(const Vec2& v) const {
    return QPointF(m_origin.x() + v.x * m_scale, m_origin.y() - v.y * m_scale);
}

Vec2 SketchCanvas::toWorld(const QPointF& p) const {
    return {(p.x() - m_origin.x()) / m_scale, (m_origin.y() - p.y()) / m_scale};
}

void SketchCanvas::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    if (!m_viewInitialised) {
        m_origin = QPointF(width() / 2.0, height() / 2.0);
        m_viewInitialised = true;
    }
}

void SketchCanvas::fitView() {
    geom::Bounds2D b = geom::boundsOf(m_model.drawing());
    const geom::Bounds2D rb = geom::boundsOf(m_refModel.drawing());
    if (rb.valid) {
        if (!b.valid) {
            b = rb;
        } else {
            b.xmin = std::min(b.xmin, rb.xmin); b.ymin = std::min(b.ymin, rb.ymin);
            b.xmax = std::max(b.xmax, rb.xmax); b.ymax = std::max(b.ymax, rb.ymax);
        }
    }
    if (!b.valid) {
        m_scale = 4.0;
        m_origin = QPointF(width() / 2.0, height() / 2.0);
    } else {
        const double w = std::max(b.xmax - b.xmin, 1.0), h = std::max(b.ymax - b.ymin, 1.0);
        m_scale = std::clamp(std::min(width() * 0.8 / w, height() * 0.8 / h), 0.001, 100000.0);
        const double cx = (b.xmin + b.xmax) / 2.0, cy = (b.ymin + b.ymax) / 2.0;
        m_origin = QPointF(width() / 2.0 - cx * m_scale, height() / 2.0 + cy * m_scale);
    }
    update();
}

// ---------- commandes ----------

void SketchCanvas::newSketch() {
    m_model.setDrawing(geom::Drawing{});
    m_pts.clear();
    m_chainSegments = 0;
    m_selected = -1;
    m_selection.clear();
    fitView();
    announceTool();
    emit changed();
}

void SketchCanvas::loadSketch(const geom::Drawing& d) {
    m_model.setDrawing(d);
    m_pts.clear();
    m_chainSegments = 0;
    m_selected = -1;
    m_selection.clear();
    fitView();
    emit changed();
}

void SketchCanvas::appendDrawing(const geom::Drawing& d) {
    m_model.append(d.entities);
    m_selected = -1;
    m_selection.clear();
    fitView();
    emit changed();
}

void SketchCanvas::setReference(const geom::Drawing& d) {
    m_refModel.setDrawing(d);
    fitView();
    update();
}

void SketchCanvas::setTool(Tool tool) {
    m_tool = tool;
    m_pts.clear();
    m_chainSegments = 0;
    m_selected = -1;
    m_selection.clear();
    announceTool();
    update();
}

void SketchCanvas::announceTool() {
    switch (m_tool) {
    case Tool::Select:
        emit status(QStringLiteral("Sélection : clic = entité, Ctrl+clic = en ajouter, double-clic ou E = modifier (longueur, angle, rayon), "
                                   "Suppr = effacer. Clic sur un trait en pointillés = le convertir."));
        break;
    case Tool::Line:
        emit status(QStringLiteral("Ligne : cliquez le départ (ou saisissez x;y), puis chaque point. Maj = horizontal/vertical. Clic droit ou Échap = terminer."));
        break;
    case Tool::Rectangle:
        emit status(QStringLiteral("Rectangle : cliquez un coin (ou x;y), puis le coin opposé (ou largeur;hauteur)."));
        break;
    case Tool::Circle:
        emit status(QStringLiteral("Cercle : cliquez le centre (ou x;y), puis un point du cercle (ou le rayon)."));
        break;
    case Tool::Arc:
        emit status(QStringLiteral("Arc : cliquez le départ, un point intermédiaire, puis l'arrivée."));
        break;
    case Tool::Fillet:
        emit status(QStringLiteral("Congé R %1 mm : cliquez un coin entre deux lignes. Tapez un autre rayon dans la zone de saisie + Entrée. "
                                   "Double-clic sur un congé (outil Sélection) pour changer son rayon.").arg(m_filletRadius, 0, 'f', 2));
        break;
    case Tool::Chamfer:
        emit status(QStringLiteral("Chanfrein %1 mm : cliquez un coin entre deux lignes. Tapez une autre distance + Entrée.")
                        .arg(m_chamferDistance, 0, 'f', 2));
        break;
    }
}

void SketchCanvas::undo() {
    if (!m_model.undo()) return;
    m_pts.clear();
    m_chainSegments = 0;
    m_selected = -1;
    m_selection.clear();
    emit changed();
    update();
}

void SketchCanvas::redo() {
    if (!m_model.redo()) return;
    m_pts.clear();
    m_chainSegments = 0;
    m_selected = -1;
    m_selection.clear();
    emit changed();
    update();
}

void SketchCanvas::cancelPending() {
    m_pts.clear();
    m_chainSegments = 0;
    announceTool();
    update();
}

void SketchCanvas::deleteSelected() {
    if (m_selection.empty()) return;
    geom::Drawing d = m_model.drawing();
    std::vector<int> idx = m_selection;
    std::sort(idx.rbegin(), idx.rend());
    for (int i : idx)
        if (i >= 0 && i < static_cast<int>(d.entities.size())) d.entities.erase(d.entities.begin() + i);
    m_model.apply(std::move(d));   // une seule étape d'annulation
    m_selected = -1;
    m_selection.clear();
    emit changed();
    update();
}

bool SketchCanvas::isSelected(int index) const {
    return std::find(m_selection.begin(), m_selection.end(), index) != m_selection.end();
}

void SketchCanvas::handleClick(const Vec2& p) {
    switch (m_tool) {
    case Tool::Fillet:
    case Tool::Chamfer: {
        geom::Drawing d = m_model.drawing();
        int arc = -1;
        const geom::IoResult r = m_tool == Tool::Fillet
            ? geom::filletAtCorner(d, m_raw, 12.0 / m_scale, m_filletRadius, &arc)
            : geom::chamferAtCorner(d, m_raw, 12.0 / m_scale, m_chamferDistance);
        if (!r.ok) {
            emit status(QString::fromStdString(r.message));
            break;
        }
        m_model.apply(std::move(d));
        m_selection.clear();
        m_selected = arc;
        if (arc >= 0) m_selection.push_back(arc);
        emit status(m_tool == Tool::Fillet
            ? QStringLiteral("Congé R %1 mm ajouté (Ctrl+Z pour annuler). Coin suivant ?").arg(m_filletRadius, 0, 'f', 2)
            : QStringLiteral("Chanfrein de %1 mm ajouté (Ctrl+Z pour annuler). Coin suivant ?").arg(m_chamferDistance, 0, 'f', 2));
        emit changed();
        break;
    }
    case Tool::Select: {
        const double tol = 8.0 / m_scale;
        const bool add = m_clickMods & (Qt::ControlModifier | Qt::ShiftModifier);
        const int hit = m_model.hitTest(m_raw, tol);
        if (hit >= 0) {
            if (!add) m_selection.clear();
            if (add && isSelected(hit)) {
                m_selection.erase(std::find(m_selection.begin(), m_selection.end(), hit));
                m_selected = m_selection.empty() ? -1 : m_selection.back();
            } else {
                if (!isSelected(hit)) m_selection.push_back(hit);
                m_selected = hit;
            }
            announceSelection();
            break;
        }
        if (!add) { m_selection.clear(); m_selected = -1; }
        // « Convertir les entités » : un clic sur un trait de référence (pointillés) le recopie dans l'esquisse.
        const int ref = m_refModel.hitTest(m_raw, tol);
        if (ref < 0) break;
        const geom::Entity2D& e = m_refModel.drawing().entities[static_cast<size_t>(ref)];
        const auto& mine = m_model.drawing().entities;
        for (size_t i = 0; i < mine.size(); ++i) {
            if (geom::sameGeometry(mine[i], e)) {   // déjà converti : on le sélectionne simplement
                m_selected = static_cast<int>(i);
                m_selection = {m_selected};
                emit status(QStringLiteral("Cette entité est déjà dans l'esquisse."));
                update();
                return;
            }
        }
        m_model.append({e});
        m_selected = static_cast<int>(m_model.drawing().entities.size()) - 1;
        m_selection = {m_selected};
        emit status(QStringLiteral("Entité de référence convertie : elle fait maintenant partie de l'esquisse (Ctrl+Z pour annuler)."));
        emit changed();
        break;
    }
    case Tool::Line: {
        if (m_pts.empty()) {
            m_pts = {p};
            m_chainStart = p;
            m_chainSegments = 0;
            break;
        }
        const Vec2 a = m_pts.back();
        if (dist(a, p) < 1e-9) break;
        m_model.append({makeLine(a, p)});
        ++m_chainSegments;
        emit changed();
        if (m_chainSegments >= 2 && dist(p, m_chainStart) < 1e-6) {
            m_pts.clear();
            m_chainSegments = 0;
            emit status(QStringLiteral("Contour fermé."));
        } else {
            m_pts.back() = p;
        }
        break;
    }
    case Tool::Rectangle: {
        if (m_pts.empty()) { m_pts = {p}; break; }
        const Vec2 a = m_pts[0];
        if (std::fabs(p.x - a.x) > 1e-9 && std::fabs(p.y - a.y) > 1e-9) {
            m_model.append(geom::rectangleLines(a, p));
            emit changed();
        } else {
            emit status(QStringLiteral("Rectangle ignoré : largeur ou hauteur nulle."));
        }
        m_pts.clear();
        break;
    }
    case Tool::Circle: {
        if (m_pts.empty()) { m_pts = {p}; break; }
        const double r = dist(m_pts[0], p);
        if (r > 1e-9) {
            m_model.append({makeCircle(m_pts[0], r)});
            emit changed();
        }
        m_pts.clear();
        break;
    }
    case Tool::Arc: {
        m_pts.push_back(p);
        if (m_pts.size() < 3) break;
        if (auto arc = geom::arcFromThreePoints(m_pts[0], m_pts[1], m_pts[2])) {
            m_model.append({*arc});
            emit changed();
        } else {
            emit status(QStringLiteral("Arc impossible : les trois points sont alignés."));
        }
        m_pts.clear();
        break;
    }
    }
    update();
}

void SketchCanvas::enterValues(const QString& text) {
    QString t = text.trimmed();
    t.replace(',', '.');
    const QStringList parts = t.split(QRegularExpression(QStringLiteral("[;\\s]+")), Qt::SkipEmptyParts);
    QList<double> v;
    for (const QString& s : parts) {
        bool ok = false;
        const double d = s.toDouble(&ok);
        if (!ok) {
            emit status(QStringLiteral("Valeur invalide : « %1 »").arg(s));
            return;
        }
        v << d;
    }
    if (v.isEmpty() || m_tool == Tool::Select) return;
    if (m_tool == Tool::Fillet || m_tool == Tool::Chamfer) {
        if (v[0] <= 0) { emit status(QStringLiteral("La valeur doit être strictement positive.")); return; }
        (m_tool == Tool::Fillet ? m_filletRadius : m_chamferDistance) = v[0];
        announceTool();
        return;
    }

    if (m_pts.empty()) {
        if (v.size() < 2) {
            emit status(QStringLiteral("Saisissez d'abord le point de départ : x;y"));
            return;
        }
        handleClick({v[0], v[1]});
        return;
    }

    switch (m_tool) {
    case Tool::Line: {
        const Vec2 a = m_pts.back();
        double ang;
        if (v.size() >= 2) {
            ang = v[1] * kPi / 180.0;
        } else {
            const double dx = m_cursor.x - a.x, dy = m_cursor.y - a.y;
            ang = std::hypot(dx, dy) < 1e-9 ? 0.0 : std::atan2(dy, dx);
        }
        handleClick({a.x + v[0] * std::cos(ang), a.y + v[0] * std::sin(ang)});
        break;
    }
    case Tool::Rectangle:
        if (v.size() < 2) { emit status(QStringLiteral("Saisissez largeur;hauteur")); return; }
        handleClick({m_pts[0].x + v[0], m_pts[0].y + v[1]});
        break;
    case Tool::Circle:
        handleClick({m_pts[0].x + std::fabs(v[0]), m_pts[0].y});
        break;
    case Tool::Arc:
        if (v.size() < 2) { emit status(QStringLiteral("Saisissez x;y")); return; }
        handleClick({v[0], v[1]});
        break;
    case Tool::Select:
    case Tool::Fillet:
    case Tool::Chamfer:
        break;
    }
}

// ---------- curseur et accrochages ----------

void SketchCanvas::updateCursor(const QPointF& pos, Qt::KeyboardModifiers mods) {
    m_raw = toWorld(pos);
    Vec2 c = m_raw;
    m_snapKind = SnapKind::None;
    const double tol = 10.0 / m_scale;
    const auto s1 = m_model.snap(m_raw, tol);
    const auto s2 = m_refModel.snap(m_raw, tol);
    const geom::SnapResult* best = nullptr;
    if (s1) best = &*s1;
    if (s2 && (!best || dist(s2->point, m_raw) < dist(best->point, m_raw))) best = &*s2;
    if (best) {
        c = best->point;
        m_snapKind = best->kind;
    } else if (m_gridSnap) {
        c = {std::round(m_raw.x / m_gridStep) * m_gridStep, std::round(m_raw.y / m_gridStep) * m_gridStep};
        m_snapKind = SnapKind::Grid;
    }
    if ((mods & Qt::ShiftModifier) && m_tool == Tool::Line && !m_pts.empty()) {
        const Vec2 a = m_pts.back();
        if (std::fabs(c.x - a.x) >= std::fabs(c.y - a.y)) c.y = a.y; else c.x = a.x;
        m_snapKind = SnapKind::None;
    }
    m_cursor = c;

    QString kind;
    switch (m_snapKind) {
    case SnapKind::Endpoint: kind = QStringLiteral("  — extrémité"); break;
    case SnapKind::Midpoint: kind = QStringLiteral("  — milieu"); break;
    case SnapKind::Center:   kind = QStringLiteral("  — centre"); break;
    default: break;
    }
    emit status(QStringLiteral("X %1   Y %2 mm%3").arg(m_cursor.x, 0, 'f', 3).arg(m_cursor.y, 0, 'f', 3).arg(kind));
}

// ---------- événements ----------

void SketchCanvas::mousePressEvent(QMouseEvent* e) {
    setFocus();
    if (e->button() == Qt::MiddleButton) {
        m_panning = true;
        m_panLast = e->position();
        setCursor(Qt::ClosedHandCursor);
        return;
    }
    updateCursor(e->position(), e->modifiers());
    m_clickMods = e->modifiers();
    if (e->button() == Qt::LeftButton) handleClick(m_cursor);
    else if (e->button() == Qt::RightButton) cancelPending();
}

void SketchCanvas::mouseMoveEvent(QMouseEvent* e) {
    if (m_panning) {
        m_origin += e->position() - m_panLast;
        m_panLast = e->position();
        update();
        return;
    }
    updateCursor(e->position(), e->modifiers());
    update();
}

void SketchCanvas::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() == Qt::MiddleButton) {
        m_panning = false;
        setCursor(Qt::CrossCursor);
    }
}

void SketchCanvas::mouseDoubleClickEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton && m_tool == Tool::Select && !m_selection.empty()) {
        editSelection();
        return;
    }
    mousePressEvent(e);
}

void SketchCanvas::wheelEvent(QWheelEvent* e) {
    const double f = std::pow(1.15, e->angleDelta().y() / 120.0);
    const QPointF pos = e->position();
    const Vec2 w = toWorld(pos);
    m_scale = std::clamp(m_scale * f, 0.001, 100000.0);
    m_origin = QPointF(pos.x() - w.x * m_scale, pos.y() + w.y * m_scale);
    updateCursor(pos, e->modifiers());
    update();
}

void SketchCanvas::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Escape) {
        cancelPending();
    } else if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) {
        deleteSelected();
    } else if (e->key() == Qt::Key_E && m_tool == Tool::Select && !m_selection.empty()) {
        editSelection();
    } else {
        QWidget::keyPressEvent(e);
    }
}

// ---------- dessin ----------

void SketchCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), palette().color(QPalette::Base));
    drawGrid(p);
    drawEntities(p);
    drawPreview(p);
    drawCursor(p);
}

void SketchCanvas::drawGrid(QPainter& p) {
    const QColor text = palette().color(QPalette::Text);
    // espacement "rond" (1, 2, 5 x 10^k) d'au moins 12 pixels
    double base = 0.001, spacing = 1.0;
    bool found = false;
    while (!found && base < 1e9) {
        for (double s : {1.0, 2.0, 5.0}) {
            if (base * s * m_scale >= 12.0) { spacing = base * s; found = true; break; }
        }
        base *= 10.0;
    }
    const Vec2 tl = toWorld(QPointF(0, 0)), br = toWorld(QPointF(width(), height()));
    const long long i0x = static_cast<long long>(std::ceil(tl.x / spacing)), i1x = static_cast<long long>(std::floor(br.x / spacing));
    const long long i0y = static_cast<long long>(std::ceil(br.y / spacing)), i1y = static_cast<long long>(std::floor(tl.y / spacing));

    QColor minor = text; minor.setAlpha(22);
    QColor major = text; major.setAlpha(48);
    for (long long i = i0x; i <= i1x; ++i) {
        p.setPen(QPen(i % 5 == 0 ? major : minor, 1));
        const double sx = toScreen({i * spacing, 0}).x();
        p.drawLine(QPointF(sx, 0), QPointF(sx, height()));
    }
    for (long long i = i0y; i <= i1y; ++i) {
        p.setPen(QPen(i % 5 == 0 ? major : minor, 1));
        const double sy = toScreen({0, i * spacing}).y();
        p.drawLine(QPointF(0, sy), QPointF(width(), sy));
    }
    // axes
    const QPointF o = toScreen({0, 0});
    p.setPen(QPen(QColor(220, 80, 80, 150), 1.5));
    p.drawLine(QPointF(0, o.y()), QPointF(width(), o.y()));
    p.setPen(QPen(QColor(80, 200, 100, 150), 1.5));
    p.drawLine(QPointF(o.x(), 0), QPointF(o.x(), height()));
}

void SketchCanvas::drawArcWorld(QPainter& p, const Vec2& c, double r, double startDeg, double endDeg) {
    const QPointF tl = toScreen({c.x - r, c.y + r});
    const double side = 2.0 * r * m_scale;
    double sweep = geom::normalizeDeg(endDeg - startDeg);
    if (sweep <= 1e-9) sweep = 360.0;
    p.drawArc(QRectF(tl.x(), tl.y(), side, side), static_cast<int>(std::lround(startDeg * 16.0)),
              static_cast<int>(std::lround(sweep * 16.0)));
}

void SketchCanvas::drawList(QPainter& p, const std::vector<Entity2D>& list, const QColor& base, double width,
                            Qt::PenStyle style, bool selectable) {
    const QColor selectedColor = palette().color(QPalette::Highlight);
    QColor hiddenColor = base;
    hiddenColor.setAlpha(std::min(base.alpha(), 120));
    for (size_t i = 0; i < list.size(); ++i) {
        const Entity2D& e = list[i];
        const bool sel = selectable && isSelected(static_cast<int>(i));
        const bool hidden = e.layer == "CACHE";   // arêtes cachées d'une projection : pointillés
        const Qt::PenStyle st = sel ? Qt::SolidLine : (hidden ? Qt::DashLine : style);
        p.setPen(QPen(sel ? selectedColor : (hidden ? hiddenColor : base), sel ? width + 1.0 : (hidden ? 1.0 : width), st));
        p.setBrush(Qt::NoBrush);
        switch (e.kind) {
        case EntityKind::Line:
            p.drawLine(toScreen(e.a), toScreen(e.b));
            break;
        case EntityKind::Circle:
            p.drawEllipse(toScreen(e.center), e.radius * m_scale, e.radius * m_scale);
            break;
        case EntityKind::Arc:
            drawArcWorld(p, e.center, e.radius, e.startDeg, e.endDeg);
            break;
        case EntityKind::Polyline: {
            const size_t n = e.points.size();
            if (n < 2) break;
            const size_t segs = e.closed ? n : n - 1;
            for (size_t k = 0; k < segs; ++k) {
                const Vec2& a = e.points[k];
                const Vec2& b = e.points[(k + 1) % n];
                const double bulge = k < e.bulges.size() ? e.bulges[k] : 0.0;
                if (std::fabs(bulge) > 1e-12) {
                    if (auto arc = geom::arcFromThreePoints(a, bulgeMid(a, b, bulge), b)) {
                        drawArcWorld(p, arc->center, arc->radius, arc->startDeg, arc->endDeg);
                        continue;
                    }
                }
                p.drawLine(toScreen(a), toScreen(b));
            }
            break;
        }
        }
    }
}

void SketchCanvas::drawEntities(QPainter& p) {
    QColor ref = palette().color(QPalette::Text);
    ref.setAlpha(110);
    drawList(p, m_refModel.drawing().entities, ref, 1.2, Qt::DashLine, false);
    drawList(p, m_model.drawing().entities, palette().color(QPalette::Text), 1.6, Qt::SolidLine, true);
    drawDimensions(p);
    if (m_tool == Tool::Fillet || m_tool == Tool::Chamfer) {
        // coin visé : extrémité de ligne la plus proche du curseur
        double best = 12.0 / m_scale;
        const Vec2* corner = nullptr;
        for (const auto& e : m_model.drawing().entities) {
            if (e.kind != EntityKind::Line) continue;
            for (const Vec2* q : {&e.a, &e.b}) {
                const double dd = dist(*q, m_raw);
                if (dd <= best) { best = dd; corner = q; }
            }
        }
        if (corner) {
            p.setPen(QPen(palette().color(QPalette::Highlight), 2.0));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(toScreen(*corner), 7, 7);
        }
    }
}

void SketchCanvas::drawLabel(QPainter& p, const Vec2& at, const QString& text) {
    const QPointF s = toScreen(at);
    p.setPen(palette().color(QPalette::Highlight));
    p.drawText(QPointF(s.x() + 14, s.y() - 14), text);
}

void SketchCanvas::drawPreview(QPainter& p) {
    if (m_pts.empty()) return;
    QPen pen(palette().color(QPalette::Highlight), 1.4, Qt::DashLine);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    const Vec2 c = m_cursor;
    switch (m_tool) {
    case Tool::Line: {
        const Vec2 a = m_pts.back();
        p.drawLine(toScreen(a), toScreen(c));
        const double len = dist(a, c);
        const double ang = std::atan2(c.y - a.y, c.x - a.x) * 180.0 / kPi;
        drawLabel(p, c, QStringLiteral("L %1 mm   ∠ %2°").arg(len, 0, 'f', 2).arg(ang, 0, 'f', 1));
        break;
    }
    case Tool::Rectangle: {
        const Vec2 a = m_pts[0];
        for (const Entity2D& l : geom::rectangleLines(a, c)) p.drawLine(toScreen(l.a), toScreen(l.b));
        drawLabel(p, c, QStringLiteral("%1 × %2 mm").arg(std::fabs(c.x - a.x), 0, 'f', 2).arg(std::fabs(c.y - a.y), 0, 'f', 2));
        break;
    }
    case Tool::Circle: {
        const double r = dist(m_pts[0], c);
        p.drawEllipse(toScreen(m_pts[0]), r * m_scale, r * m_scale);
        p.drawLine(toScreen(m_pts[0]), toScreen(c));
        drawLabel(p, c, QStringLiteral("R %1 mm   Ø %2 mm").arg(r, 0, 'f', 2).arg(2.0 * r, 0, 'f', 2));
        break;
    }
    case Tool::Arc: {
        if (m_pts.size() == 1) {
            p.drawLine(toScreen(m_pts[0]), toScreen(c));
        } else if (const auto arc = geom::arcFromThreePoints(m_pts[0], m_pts[1], c)) {
            drawArcWorld(p, arc->center, arc->radius, arc->startDeg, arc->endDeg);
            drawLabel(p, c, QStringLiteral("R %1 mm").arg(arc->radius, 0, 'f', 2));
        } else {
            p.drawLine(toScreen(m_pts[0]), toScreen(c));
        }
        break;
    }
    case Tool::Select:
    case Tool::Fillet:
    case Tool::Chamfer:
        break;
    }
}

void SketchCanvas::drawCursor(QPainter& p) {
    const QColor accent = palette().color(QPalette::Highlight);
    p.setPen(QPen(accent, 1.6));
    p.setBrush(Qt::NoBrush);
    const QPointF s = toScreen(m_cursor);
    switch (m_snapKind) {
    case SnapKind::Endpoint:
        p.drawRect(QRectF(s.x() - 5, s.y() - 5, 10, 10));
        break;
    case SnapKind::Center:
        p.drawEllipse(s, 6, 6);
        break;
    case SnapKind::Midpoint:
        p.drawPolygon(QPolygonF({QPointF(s.x(), s.y() - 6), QPointF(s.x() + 6, s.y()), QPointF(s.x(), s.y() + 6), QPointF(s.x() - 6, s.y())}));
        break;
    case SnapKind::Grid:
        p.drawLine(QPointF(s.x() - 4, s.y()), QPointF(s.x() + 4, s.y()));
        p.drawLine(QPointF(s.x(), s.y() - 4), QPointF(s.x(), s.y() + 4));
        break;
    case SnapKind::None:
        break;
    }
}

// ---------- sélection : informations, cotes, modification ----------

void SketchCanvas::announceSelection() {
    const auto& ents = m_model.drawing().entities;
    if (m_selection.empty()) { announceTool(); return; }
    if (m_selection.size() == 2) {
        const auto ang = geom::angleBetweenLines(m_model.drawing(), size_t(m_selection[0]), size_t(m_selection[1]));
        if (ang) {
            emit status(QStringLiteral("2 lignes : angle %1° — double-clic ou E pour le modifier.").arg(*ang, 0, 'f', 2));
            return;
        }
    }
    if (m_selection.size() > 1) {
        emit status(QStringLiteral("%1 entités sélectionnées — Suppr pour les effacer.").arg(m_selection.size()));
        return;
    }
    const Entity2D& e = ents[size_t(m_selected)];
    QString t;
    switch (e.kind) {
    case EntityKind::Line:
        t = QStringLiteral("Ligne : L = %1 mm, angle %2°").arg(geom::lineLength(e), 0, 'f', 3).arg(geom::lineAngleDeg(e), 0, 'f', 2);
        break;
    case EntityKind::Circle:
        t = QStringLiteral("Cercle : Ø %1 mm, centre %2 ; %3").arg(2 * e.radius, 0, 'f', 3).arg(e.center.x, 0, 'f', 3).arg(e.center.y, 0, 'f', 3);
        break;
    case EntityKind::Arc:
        t = QStringLiteral("Arc : R %1 mm, ouverture %2°").arg(e.radius, 0, 'f', 3).arg(geom::arcSweepDeg(e), 0, 'f', 2);
        break;
    case EntityKind::Polyline:
        t = QStringLiteral("Polyligne de %1 sommets").arg(e.points.size());
        break;
    }
    emit status(t + QStringLiteral(" — double-clic ou E pour modifier ; Ctrl+clic sur une 2e ligne pour leur angle."));
}

void SketchCanvas::drawDimensions(QPainter& p) {
    const auto& d = m_model.drawing();
    if (d.entities.empty()) return;
    // Cotes de toutes les entités si la case est cochée, sinon seulement celles de la sélection.
    if (!m_showDims && m_selection.empty()) return;
    const double off = 12.0 / m_scale;
    const auto labels = geom::sketchDimensions(d, off);
    const QColor color(255, 196, 40);
    QFont f = font();
    f.setPointSizeF(f.pointSizeF() * 0.9);
    p.setFont(f);
    const QFontMetricsF fm(f);
    for (const auto& l : labels) {
        bool show = m_showDims || isSelected(l.entity);
        if (l.kind == geom::SketchDimLabel::Kind::Angle && !m_showDims) {
            // angle : affiché si les deux lignes du sommet sont sélectionnées
            show = m_selection.size() == 2 && isSelected(l.entity);
            if (show) {
                const auto ang = geom::angleBetweenLines(d, size_t(m_selection[0]), size_t(m_selection[1]));
                show = ang.has_value();
            }
        }
        if (!show) continue;
        if (l.kind == geom::SketchDimLabel::Kind::Angle) {
            p.setPen(QPen(color, 1.0));
            drawArcWorld(p, l.vertex, l.arcRadius, l.fromDeg, l.toDeg);
        }
        const QString text = QString::fromStdString(l.text);
        const QPointF c = toScreen(l.anchor);
        QRectF box = fm.boundingRect(text);
        box.moveCenter(c);
        box.adjust(-2, -1, 2, 1);
        QColor bg = palette().color(QPalette::Base);
        bg.setAlpha(190);
        p.fillRect(box, bg);
        p.setPen(color);
        p.drawText(box, Qt::AlignCenter, text);
    }
}

namespace {

QDoubleSpinBox* spin(QWidget* parent, double v, double lo, double hi, const QString& suffix, int dec = 3) {
    auto* s = new QDoubleSpinBox(parent);
    s->setRange(lo, hi);
    s->setDecimals(dec);
    s->setSuffix(suffix);
    s->setValue(v);
    s->setKeyboardTracking(false);
    return s;
}

bool runDialog(QDialog& dlg, QFormLayout* form) {
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(bb);
    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    return dlg.exec() == QDialog::Accepted;
}

} // namespace

void SketchCanvas::editSelection() {
    if (m_selection.empty()) return;
    geom::Drawing d = m_model.drawing();
    geom::IoResult r{true, {}};
    const QString suffix = QStringLiteral(" mm");

    // Deux lignes raccordées : angle entre elles
    if (m_selection.size() == 2) {
        const size_t i = size_t(m_selection[0]), j = size_t(m_selection[1]);
        const auto ang = geom::angleBetweenLines(d, i, j);
        if (!ang) {
            QMessageBox::information(this, QStringLiteral("Modifier"),
                QStringLiteral("Pour modifier un angle, sélectionnez deux lignes qui ont une extrémité commune."));
            return;
        }
        QDialog dlg(this);
        dlg.setWindowTitle(QStringLiteral("Angle entre deux lignes"));
        auto* form = new QFormLayout(&dlg);
        form->addRow(new QLabel(QStringLiteral("La seconde ligne sélectionnée tourne autour du sommet commun ;\n"
                                               "sa longueur est conservée et les entités raccordées suivent."), &dlg));
        auto* a = spin(&dlg, *ang, 0.001, 179.999, QStringLiteral(" °"));
        form->addRow(QStringLiteral("Angle"), a);
        if (!runDialog(dlg, form)) return;
        r = geom::setAngleBetweenLines(d, i, j, a->value());
    } else if (m_selection.size() > 2) {
        QMessageBox::information(this, QStringLiteral("Modifier"),
            QStringLiteral("Sélectionnez une seule entité, ou deux lignes raccordées pour modifier leur angle."));
        return;
    } else {
        const size_t i = size_t(m_selected);
        const Entity2D e = d.entities[i];
        QDialog dlg(this);
        auto* form = new QFormLayout(&dlg);
        switch (e.kind) {
        case EntityKind::Line: {
            dlg.setWindowTitle(QStringLiteral("Modifier la ligne"));
            auto* fixed = new QComboBox(&dlg);
            fixed->addItems({QStringLiteral("Départ"), QStringLiteral("Arrivée")});
            auto* x = spin(&dlg, e.a.x, -1e7, 1e7, suffix);
            auto* y = spin(&dlg, e.a.y, -1e7, 1e7, suffix);
            auto* len = spin(&dlg, geom::lineLength(e), 0.001, 1e7, suffix);
            auto* ang = spin(&dlg, geom::lineAngleDeg(e), -360, 360, QStringLiteral(" °"));
            auto* xl = new QLabel(QStringLiteral("Point fixe X"), &dlg);
            auto* yl = new QLabel(QStringLiteral("Point fixe Y"), &dlg);
            form->addRow(QStringLiteral("Point fixe"), fixed);
            form->addRow(xl, x);
            form->addRow(yl, y);
            form->addRow(QStringLiteral("Longueur"), len);
            form->addRow(QStringLiteral("Angle (départ → arrivée)"), ang);
            form->addRow(new QLabel(QStringLiteral("Les entités raccordées suivent le point qui bouge."), &dlg));
            QObject::connect(fixed, &QComboBox::currentIndexChanged, &dlg, [=](int idx) {
                const Vec2 p = idx == 0 ? e.a : e.b;
                x->setValue(p.x);
                y->setValue(p.y);
            });
            if (!runDialog(dlg, form)) return;
            const bool start = fixed->currentIndex() == 0;
            const geom::FixedEnd fe = start ? geom::FixedEnd::Start : geom::FixedEnd::End;
            const Vec2 np{x->value(), y->value()};
            r = start ? geom::setLinePoints(d, i, np, d.entities[i].b) : geom::setLinePoints(d, i, d.entities[i].a, np);
            if (r.ok) r = geom::setLineLength(d, i, len->value(), fe);
            if (r.ok) r = geom::setLineAngle(d, i, ang->value(), fe);
            break;
        }
        case EntityKind::Circle: {
            dlg.setWindowTitle(QStringLiteral("Modifier le cercle"));
            auto* x = spin(&dlg, e.center.x, -1e7, 1e7, suffix);
            auto* y = spin(&dlg, e.center.y, -1e7, 1e7, suffix);
            auto* dia = spin(&dlg, 2 * e.radius, 0.001, 1e7, suffix);
            dia->setPrefix(QStringLiteral("Ø "));
            form->addRow(QStringLiteral("Centre X"), x);
            form->addRow(QStringLiteral("Centre Y"), y);
            form->addRow(QStringLiteral("Diamètre"), dia);
            if (!runDialog(dlg, form)) return;
            r = geom::setCircle(d, i, {x->value(), y->value()}, dia->value() / 2.0);
            break;
        }
        case EntityKind::Arc: {
            if (geom::isFillet(d, i)) {
                // Congé : seul le rayon compte, la tangence avec les deux lignes est conservée.
                dlg.setWindowTitle(QStringLiteral("Modifier le congé"));
                auto* rad = spin(&dlg, e.radius, 0.001, 1e7, suffix);
                rad->setPrefix(QStringLiteral("R "));
                auto* remove = new QCheckBox(QStringLiteral("Supprimer le congé (rétablir le coin vif)"), &dlg);
                form->addRow(QStringLiteral("Rayon"), rad);
                form->addRow(remove);
                form->addRow(new QLabel(QStringLiteral("Les deux lignes s'allongent ou raccourcissent pour rester tangentes."), &dlg));
                QObject::connect(remove, &QCheckBox::toggled, rad, [rad](bool on) { rad->setEnabled(!on); });
                if (!runDialog(dlg, form)) return;
                r = geom::setFilletRadius(d, i, remove->isChecked() ? 0.0 : rad->value());
                break;
            }
            dlg.setWindowTitle(QStringLiteral("Modifier l'arc"));
            auto* keep = new QCheckBox(QStringLiteral("Garder les extrémités (seul le rayon change, le bombé s'adapte)"), &dlg);
            keep->setChecked(true);
            auto* rad = spin(&dlg, e.radius, 0.001, 1e7, suffix);
            rad->setPrefix(QStringLiteral("R "));
            auto* x = spin(&dlg, e.center.x, -1e7, 1e7, suffix);
            auto* y = spin(&dlg, e.center.y, -1e7, 1e7, suffix);
            auto* a0 = spin(&dlg, e.startDeg, -360, 360, QStringLiteral(" °"));
            auto* a1 = spin(&dlg, e.endDeg, -360, 360, QStringLiteral(" °"));
            form->addRow(keep);
            form->addRow(QStringLiteral("Rayon"), rad);
            form->addRow(QStringLiteral("Centre X"), x);
            form->addRow(QStringLiteral("Centre Y"), y);
            form->addRow(QStringLiteral("Angle de début"), a0);
            form->addRow(QStringLiteral("Angle de fin"), a1);
            form->addRow(new QLabel(QStringLiteral("Ouverture actuelle : %1° (sens anti-horaire)").arg(geom::arcSweepDeg(e), 0, 'f', 2), &dlg));
            auto refresh = [=] { for (auto* w : {x, y, a0, a1}) w->setEnabled(!keep->isChecked()); };
            QObject::connect(keep, &QCheckBox::toggled, &dlg, refresh);
            refresh();
            if (!runDialog(dlg, form)) return;
            r = keep->isChecked() ? geom::setArcRadiusKeepEnds(d, i, rad->value())
                                  : geom::setArc(d, i, {x->value(), y->value()}, rad->value(), a0->value(), a1->value());
            break;
        }
        case EntityKind::Polyline: {
            if (QMessageBox::question(this, QStringLiteral("Polyligne"),
                    QStringLiteral("Une polyligne (%1 sommets) se modifie segment par segment.\n"
                                   "L'éclater en lignes et arcs indépendants ?").arg(e.points.size())) != QMessageBox::Yes)
                return;
            r = geom::explodePolyline(d, i);
            break;
        }
        }
    }
    if (!r.ok) {
        QMessageBox::warning(this, QStringLiteral("Modification impossible"), QString::fromStdString(r.message));
        return;
    }
    m_model.apply(std::move(d));
    if (m_selected >= static_cast<int>(m_model.drawing().entities.size())) { m_selected = -1; m_selection.clear(); }
    announceSelection();
    emit changed();
    update();
}

void SketchCanvas::explodeSelectedPolylines() {
    geom::Drawing d = m_model.drawing();
    std::vector<int> idx;
    for (size_t i = 0; i < d.entities.size(); ++i)
        if (d.entities[i].kind == EntityKind::Polyline && (m_selection.empty() || isSelected(int(i)))) idx.push_back(int(i));
    if (idx.empty()) {
        emit status(QStringLiteral("Aucune polyligne à éclater."));
        return;
    }
    std::sort(idx.rbegin(), idx.rend());
    for (int i : idx) geom::explodePolyline(d, size_t(i));
    m_model.apply(std::move(d));
    m_selected = -1;
    m_selection.clear();
    emit status(QStringLiteral("%1 polyligne(s) éclatée(s) en lignes et arcs (Ctrl+Z pour annuler).").arg(idx.size()));
    emit changed();
    update();
}

} // namespace cao::ui
