#include "SketchCanvas.h"
#include "core/I18n.h"
#include "ExprSpinBox.h"
#include "geom/SketchClipboard.h"

#include <algorithm>
#include <cmath>

#include <QFontMetricsF>
#include <limits>
#include <map>
#include <optional>
#include <QStringList>
#include <QLineEdit>
#include <QMenu>
#include "geom/NumFormat.h"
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
        emit status(vt("Sélection : clic = entité, Ctrl+clic = en ajouter, double-clic ou E = modifier (longueur, angle, rayon), "
                                   "Suppr = effacer. Clic sur un trait en pointillés = le convertir."));
        break;
    case Tool::Line:
        emit status(vt("Ligne : cliquez le départ (ou saisissez x;y), puis chaque point. Maj = horizontal/vertical. Clic droit ou Échap = terminer."));
        break;
    case Tool::Rectangle:
        emit status(vt("Rectangle : cliquez un coin (ou x;y), puis le coin opposé (ou largeur;hauteur)."));
        break;
    case Tool::Circle:
        emit status(vt("Cercle : cliquez le centre (ou x;y), puis un point du cercle (ou le rayon)."));
        break;
    case Tool::Arc:
        emit status(vt("Arc : cliquez le départ, un point intermédiaire, puis l'arrivée."));
        break;
    case Tool::Fillet:
        emit status(vt("Congé R %1 mm : cliquez un coin entre deux lignes. Tapez un autre rayon dans la zone de saisie + Entrée. "
                                   "Double-clic sur un congé (outil Sélection) pour changer son rayon.").arg(m_filletRadius, 0, 'f', 2));
        break;
    case Tool::Chamfer:
        emit status(vt("Chanfrein %1 mm : cliquez un coin entre deux lignes. Tapez une autre distance + Entrée.")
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

geom::Drawing SketchCanvas::copySelection() const {
    return geom::copyEntities(m_model.drawing(), m_selection);
}

int SketchCanvas::pasteDrawing(const geom::Drawing& clip, int n) {
    if (clip.entities.empty()) return 0;
    const geom::Bounds2D b = geom::boundsOf(clip);
    const double step = geom::pasteStep(b.valid ? b.xmax - b.xmin : 0.0) * std::max(1, n);
    geom::Drawing d = m_model.drawing();
    const std::vector<int> added = geom::pasteEntities(d, clip, step, 0);
    const geom::Drawing before = m_model.drawing();
    if (!commit(std::move(d), 0, &before)) return 0;
    m_selection = added;
    m_selected = added.empty() ? -1 : added.back();
    emit changed();
    update();
    return static_cast<int>(added.size());
}

void SketchCanvas::selectAll() {
    m_selection.clear();
    for (int i = 0; i < static_cast<int>(m_model.drawing().entities.size()); ++i) m_selection.push_back(i);
    m_selected = m_selection.empty() ? -1 : m_selection.back();
    announceSelection();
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
        const geom::Drawing before = m_model.drawing();
        if (!commit(std::move(d), 0, &before)) break;
        m_selection.clear();
        m_selected = arc;
        if (arc >= 0) m_selection.push_back(arc);
        emit status(m_tool == Tool::Fillet
            ? vt("Congé R %1 mm ajouté (Ctrl+Z pour annuler). Coin suivant ?").arg(m_filletRadius, 0, 'f', 2)
            : vt("Chanfrein de %1 mm ajouté (Ctrl+Z pour annuler). Coin suivant ?").arg(m_chamferDistance, 0, 'f', 2));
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
                emit status(vt("Cette entité est déjà dans l'esquisse."));
                update();
                return;
            }
        }
        m_model.append({e});
        m_selected = static_cast<int>(m_model.drawing().entities.size()) - 1;
        m_selection = {m_selected};
        emit status(vt("Entité de référence convertie : elle fait maintenant partie de l'esquisse (Ctrl+Z pour annuler)."));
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
            emit status(vt("Contour fermé."));
        } else {
            m_pts.back() = p;
        }
        break;
    }
    case Tool::Rectangle: {
        if (m_pts.empty()) { m_pts = {p}; break; }
        const Vec2 a = m_pts[0];
        if (std::fabs(p.x - a.x) > 1e-9 && std::fabs(p.y - a.y) > 1e-9) {
            appendRectangle(a, p);
            emit changed();
        } else {
            emit status(vt("Rectangle ignoré : largeur ou hauteur nulle."));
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
            emit status(vt("Arc impossible : les trois points sont alignés."));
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
            emit status(vt("Valeur invalide : « %1 »").arg(s));
            return;
        }
        v << d;
    }
    if (v.isEmpty() || m_tool == Tool::Select) return;
    if (m_tool == Tool::Fillet || m_tool == Tool::Chamfer) {
        if (v[0] <= 0) { emit status(vt("La valeur doit être strictement positive.")); return; }
        (m_tool == Tool::Fillet ? m_filletRadius : m_chamferDistance) = v[0];
        announceTool();
        return;
    }

    if (m_pts.empty()) {
        if (v.size() < 2) {
            emit status(vt("Saisissez d'abord le point de départ : x;y"));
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
        if (v.size() < 2) { emit status(vt("Saisissez largeur;hauteur")); return; }
        handleClick({m_pts[0].x + v[0], m_pts[0].y + v[1]});
        break;
    case Tool::Circle:
        handleClick({m_pts[0].x + std::fabs(v[0]), m_pts[0].y});
        break;
    case Tool::Arc:
        if (v.size() < 2) { emit status(vt("Saisissez x;y")); return; }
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
    case SnapKind::Endpoint: kind = vt("  — extrémité"); break;
    case SnapKind::Midpoint: kind = vt("  — milieu"); break;
    case SnapKind::Center:   kind = vt("  — centre"); break;
    default: break;
    }
    emit status(vt("X %1   Y %2 mm%3").arg(m_cursor.x, 0, 'f', 3).arg(m_cursor.y, 0, 'f', 3).arg(kind));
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
    if (e->button() == Qt::RightButton) {
        // Clic droit : menu d'une cote, sinon (au relâcher, sans glisser) annulation du tracé en cours ;
        // clic droit glissé : déplacement de la vue, comme en 3D.
        m_rightPress = e->position();
        m_rightDragged = false;
        return;
    }
    if (e->button() == Qt::LeftButton) handleClick(m_cursor);
}

void SketchCanvas::mouseMoveEvent(QMouseEvent* e) {
    if ((e->buttons() & Qt::RightButton) && (m_rightDragged || (e->position() - m_rightPress).manhattanLength() > 4)) {
        if (!m_rightDragged) {
            m_rightDragged = true;
            m_panLast = m_rightPress;
            setCursor(Qt::ClosedHandCursor);
        }
        m_origin += e->position() - m_panLast;
        m_panLast = e->position();
        update();
        return;
    }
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
    if (e->button() == Qt::RightButton) {
        if (m_rightDragged) {
            m_rightDragged = false;
            setCursor(Qt::CrossCursor);
            return;
        }
        const int dim = dimensionAt(e->position());
        if (dim >= 0) dimensionMenu(dim, e->globalPosition().toPoint());
        else cancelPending();
        return;
    }
    if (e->button() == Qt::MiddleButton) {
        m_panning = false;
        setCursor(Qt::CrossCursor);
    }
}

void SketchCanvas::mouseDoubleClickEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton) {
        const int dim = dimensionAt(e->position());
        if (dim >= 0) {   // double-clic sur une cote pilotante : nouvelle valeur
            editDimension(dim);
            return;
        }
    }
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
        const bool construction = geom::isConstruction(e);   // axe, repère : trait mixte, plus fin
        const Qt::PenStyle st = construction ? Qt::DashDotLine : (sel ? Qt::SolidLine : (hidden ? Qt::DashLine : style));
        QColor color = sel ? selectedColor : (hidden ? hiddenColor : base);
        if (construction && !sel) color.setAlpha(std::min(color.alpha(), 170));
        p.setPen(QPen(color, sel ? width + 1.0 : ((hidden || construction) ? 1.0 : width), st));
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
    drawConstraints(p);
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
        drawLabel(p, c, vt("L %1 mm   ∠ %2°").arg(len, 0, 'f', 2).arg(ang, 0, 'f', 1));
        break;
    }
    case Tool::Rectangle: {
        const Vec2 a = m_pts[0];
        for (const Entity2D& l : geom::rectangleLines(a, c)) p.drawLine(toScreen(l.a), toScreen(l.b));
        drawLabel(p, c, vt("%1 × %2 mm").arg(std::fabs(c.x - a.x), 0, 'f', 2).arg(std::fabs(c.y - a.y), 0, 'f', 2));
        break;
    }
    case Tool::Circle: {
        const double r = dist(m_pts[0], c);
        p.drawEllipse(toScreen(m_pts[0]), r * m_scale, r * m_scale);
        p.drawLine(toScreen(m_pts[0]), toScreen(c));
        drawLabel(p, c, vt("R %1 mm   Ø %2 mm").arg(r, 0, 'f', 2).arg(2.0 * r, 0, 'f', 2));
        break;
    }
    case Tool::Arc: {
        if (m_pts.size() == 1) {
            p.drawLine(toScreen(m_pts[0]), toScreen(c));
        } else if (const auto arc = geom::arcFromThreePoints(m_pts[0], m_pts[1], c)) {
            drawArcWorld(p, arc->center, arc->radius, arc->startDeg, arc->endDeg);
            drawLabel(p, c, vt("R %1 mm").arg(arc->radius, 0, 'f', 2));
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
            emit status(vt("2 lignes : angle %1° — double-clic ou E pour le modifier.").arg(*ang, 0, 'f', 2));
            return;
        }
    }
    if (m_selection.size() > 1) {
        emit status(vt("%1 entités sélectionnées — Suppr pour les effacer.").arg(m_selection.size()));
        return;
    }
    const Entity2D& e = ents[size_t(m_selected)];
    QString t;
    switch (e.kind) {
    case EntityKind::Line:
        t = vt("Ligne : L = %1 mm, angle %2°").arg(geom::lineLength(e), 0, 'f', 3).arg(geom::lineAngleDeg(e), 0, 'f', 2);
        break;
    case EntityKind::Circle:
        t = vt("Cercle : Ø %1 mm, centre %2 ; %3").arg(2 * e.radius, 0, 'f', 3).arg(e.center.x, 0, 'f', 3).arg(e.center.y, 0, 'f', 3);
        break;
    case EntityKind::Arc:
        t = vt("Arc : R %1 mm, ouverture %2°").arg(e.radius, 0, 'f', 3).arg(geom::arcSweepDeg(e), 0, 'f', 2);
        break;
    case EntityKind::Polyline:
        t = vt("Polyligne de %1 sommets").arg(e.points.size());
        break;
    }
    emit status(t + vt(" — double-clic ou E pour modifier ; Ctrl+clic sur une 2e ligne pour leur angle."));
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
    auto* s = new ExprSpinBox(parent);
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
    // Entité modifiée par l'utilisateur : ses cotes pilotantes prennent la nouvelle valeur, les contraintes
    // font suivre le reste (deux lignes : la seconde tourne).
    const int editedIndex = m_selection.size() == 2 ? m_selection[1] : m_selected;
    const unsigned editedId = (editedIndex >= 0 && editedIndex < int(d.entities.size())) ? d.entities[size_t(editedIndex)].id : 0;
    geom::IoResult r{true, {}};
    const QString suffix = QStringLiteral(" mm");

    // Deux lignes raccordées : angle entre elles
    if (m_selection.size() == 2) {
        const size_t i = size_t(m_selection[0]), j = size_t(m_selection[1]);
        const auto ang = geom::angleBetweenLines(d, i, j);
        if (!ang) {
            QMessageBox::information(this, vt("Modifier"),
                vt("Pour modifier un angle, sélectionnez deux lignes qui ont une extrémité commune."));
            return;
        }
        QDialog dlg(this);
        dlg.setWindowTitle(vt("Angle entre deux lignes"));
        auto* form = new QFormLayout(&dlg);
        form->addRow(new QLabel(vt("La seconde ligne sélectionnée tourne autour du sommet commun ;\n"
                                               "sa longueur est conservée et les entités raccordées suivent."), &dlg));
        auto* a = spin(&dlg, *ang, 0.001, 179.999, QStringLiteral(" °"));
        form->addRow(vt("Angle"), a);
        if (!runDialog(dlg, form)) return;
        r = geom::setAngleBetweenLines(d, i, j, a->value());
    } else if (m_selection.size() > 2) {
        QMessageBox::information(this, vt("Modifier"),
            vt("Sélectionnez une seule entité, ou deux lignes raccordées pour modifier leur angle."));
        return;
    } else {
        const size_t i = size_t(m_selected);
        const Entity2D e = d.entities[i];
        QDialog dlg(this);
        auto* form = new QFormLayout(&dlg);
        switch (e.kind) {
        case EntityKind::Line: {
            dlg.setWindowTitle(vt("Modifier la ligne"));
            auto* fixed = new QComboBox(&dlg);
            fixed->addItems({vt("Départ"), vt("Arrivée")});
            auto* x = spin(&dlg, e.a.x, -1e7, 1e7, suffix);
            auto* y = spin(&dlg, e.a.y, -1e7, 1e7, suffix);
            auto* len = spin(&dlg, geom::lineLength(e), 0.001, 1e7, suffix);
            auto* ang = spin(&dlg, geom::lineAngleDeg(e), -360, 360, QStringLiteral(" °"));
            auto* xl = new QLabel(vt("Point fixe X"), &dlg);
            auto* yl = new QLabel(vt("Point fixe Y"), &dlg);
            form->addRow(vt("Point fixe"), fixed);
            form->addRow(xl, x);
            form->addRow(yl, y);
            form->addRow(vt("Longueur"), len);
            form->addRow(vt("Angle (départ → arrivée)"), ang);
            form->addRow(new QLabel(vt("Les entités raccordées suivent le point qui bouge."), &dlg));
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
            dlg.setWindowTitle(vt("Modifier le cercle"));
            auto* x = spin(&dlg, e.center.x, -1e7, 1e7, suffix);
            auto* y = spin(&dlg, e.center.y, -1e7, 1e7, suffix);
            auto* dia = spin(&dlg, 2 * e.radius, 0.001, 1e7, suffix);
            dia->setPrefix(QStringLiteral("Ø "));
            form->addRow(vt("Centre X"), x);
            form->addRow(vt("Centre Y"), y);
            form->addRow(vt("Diamètre"), dia);
            if (!runDialog(dlg, form)) return;
            r = geom::setCircle(d, i, {x->value(), y->value()}, dia->value() / 2.0);
            break;
        }
        case EntityKind::Arc: {
            if (geom::isFillet(d, i)) {
                // Congé : seul le rayon compte, la tangence avec les deux lignes est conservée.
                dlg.setWindowTitle(vt("Modifier le congé"));
                auto* rad = spin(&dlg, e.radius, 0.001, 1e7, suffix);
                rad->setPrefix(QStringLiteral("R "));
                auto* remove = new QCheckBox(vt("Supprimer le congé (rétablir le coin vif)"), &dlg);
                form->addRow(vt("Rayon"), rad);
                form->addRow(remove);
                form->addRow(new QLabel(vt("Les deux lignes s'allongent ou raccourcissent pour rester tangentes."), &dlg));
                QObject::connect(remove, &QCheckBox::toggled, rad, [rad](bool on) { rad->setEnabled(!on); });
                if (!runDialog(dlg, form)) return;
                r = geom::setFilletRadius(d, i, remove->isChecked() ? 0.0 : rad->value());
                break;
            }
            dlg.setWindowTitle(vt("Modifier l'arc"));
            auto* keep = new QCheckBox(vt("Garder les extrémités (seul le rayon change, le bombé s'adapte)"), &dlg);
            keep->setChecked(true);
            auto* rad = spin(&dlg, e.radius, 0.001, 1e7, suffix);
            rad->setPrefix(QStringLiteral("R "));
            auto* x = spin(&dlg, e.center.x, -1e7, 1e7, suffix);
            auto* y = spin(&dlg, e.center.y, -1e7, 1e7, suffix);
            auto* a0 = spin(&dlg, e.startDeg, -360, 360, QStringLiteral(" °"));
            auto* a1 = spin(&dlg, e.endDeg, -360, 360, QStringLiteral(" °"));
            form->addRow(keep);
            form->addRow(vt("Rayon"), rad);
            form->addRow(vt("Centre X"), x);
            form->addRow(vt("Centre Y"), y);
            form->addRow(vt("Angle de début"), a0);
            form->addRow(vt("Angle de fin"), a1);
            form->addRow(new QLabel(vt("Ouverture actuelle : %1° (sens anti-horaire)").arg(geom::arcSweepDeg(e), 0, 'f', 2), &dlg));
            auto refresh = [=] { for (auto* w : {x, y, a0, a1}) w->setEnabled(!keep->isChecked()); };
            QObject::connect(keep, &QCheckBox::toggled, &dlg, refresh);
            refresh();
            if (!runDialog(dlg, form)) return;
            r = keep->isChecked() ? geom::setArcRadiusKeepEnds(d, i, rad->value())
                                  : geom::setArc(d, i, {x->value(), y->value()}, rad->value(), a0->value(), a1->value());
            break;
        }
        case EntityKind::Polyline: {
            if (QMessageBox::question(this, vt("Polyligne"),
                    vt("Une polyligne (%1 sommets) se modifie segment par segment.\n"
                                   "L'éclater en lignes et arcs indépendants ?").arg(e.points.size())) != QMessageBox::Yes)
                return;
            r = geom::explodePolyline(d, i);
            break;
        }
        }
    }
    if (!r.ok) {
        QMessageBox::warning(this, vt("Modification impossible"), QString::fromStdString(r.message));
        return;
    }
    // Angle entre deux lignes : la cote d'angle éventuelle suit aussi (elle porte sur les deux lignes).
    if (m_selection.size() == 2 && m_selection[0] >= 0 && m_selection[0] < int(d.entities.size()))
        geom::syncDimensionsOf(d, d.entities[size_t(m_selection[0])].id);
    if (!commit(std::move(d), editedId)) return;
    if (m_selected >= static_cast<int>(m_model.drawing().entities.size())) { m_selected = -1; m_selection.clear(); }
    announceSelection();
    emit changed();
    update();
}


// ---------- contraintes ----------

namespace {

QString qs(const std::string& s) { return QString::fromStdString(s); }
constexpr double kDegToRad = 3.14159265358979323846 / 180.0;

double hypot2(const Vec2& a) { return std::hypot(a.x, a.y); }

} // namespace

void SketchCanvas::reportSolve(const QString& what, const geom::SolveResult& r) {
    QString msg = what;
    if (!r.message.empty()) msg += QStringLiteral(" — ") + qs(r.message);
    if (r.redundant > 0) msg += vt(" (%1 contrainte(s) redondante(s), compatibles)").arg(r.redundant);
    emit status(msg);
}

bool SketchCanvas::commit(geom::Drawing d, unsigned editedId, const geom::Drawing* before) {
    geom::ensureIds(d);
    if (!d.constraints.empty()) {
        if (before) geom::syncChangedDimensions(*before, d);
        if (editedId) geom::syncDimensionsOf(d, editedId);
        std::vector<geom::SketchConstraint> extra;
        if (editedId) extra.push_back({geom::ConstraintType::Fixed, editedId, 0, -1, -1, 0});
        // L'entité modifiée reste telle que l'utilisateur l'a voulue ; si ses propres contraintes s'y opposent
        // (ex. angle changé sur une ligne verticale), la modification est refusée plutôt que déformée.
        const geom::SolveResult r = geom::solveSketch(d, extra);
        if (!r.ok) {
            QString msg = qs(r.message);
            if (!r.conflicting.empty()) {
                QStringList names;
                for (size_t k : r.conflicting)
                    if (k < d.constraints.size()) names << qs(geom::constraintName(d.constraints[k].type));
                msg += vt("\nContraintes en cause : %1.").arg(names.join(QStringLiteral(", ")));
            }
            QMessageBox::warning(this, vt("Modification refusée"),
                                 vt("Cette modification est incompatible avec les contraintes de l'esquisse.\n\n%1\n\n"
                                                "Supprimez ou modifiez la contrainte en cause (Esquisse > Contraintes), puis recommencez.")
                                     .arg(msg));
            return false;
        }
        m_model.apply(std::move(d));
        reportSolve(vt("Esquisse mise à jour"), r);
        return true;
    }
    m_model.apply(std::move(d));
    return true;
}

void SketchCanvas::appendRectangle(const Vec2& a, const Vec2& b) {
    // Rectangle : lignes horizontales et verticales contraintes d'emblée (comme dans SolidWorks), une seule
    // étape d'annulation.
    geom::Drawing d = m_model.drawing();
    const size_t first = d.entities.size();
    for (const Entity2D& l : geom::rectangleLines(a, b)) d.entities.push_back(l);
    geom::ensureIds(d);
    using geom::ConstraintType;
    d.constraints.push_back({ConstraintType::Horizontal, d.entities[first].id, 0, -1, -1, 0});
    d.constraints.push_back({ConstraintType::Vertical, d.entities[first + 1].id, 0, -1, -1, 0});
    d.constraints.push_back({ConstraintType::Horizontal, d.entities[first + 2].id, 0, -1, -1, 0});
    d.constraints.push_back({ConstraintType::Vertical, d.entities[first + 3].id, 0, -1, -1, 0});
    m_model.apply(std::move(d));
}

void SketchCanvas::applyConstraint(geom::ConstraintType type) {
    std::vector<size_t> sel;
    for (int i : m_selection)
        if (i >= 0) sel.push_back(size_t(i));
    const QString name = qs(geom::constraintName(type));
    if (sel.empty()) {
        emit status(vt("%1 : sélectionnez d'abord les entités (outil Sélection, Ctrl+clic pour en ajouter).").arg(name));
        return;
    }
    geom::Drawing d = m_model.drawing();
    geom::SolveResult r;
    const geom::IoResult res = geom::addConstraint(d, type, sel, std::numeric_limits<double>::quiet_NaN(), &r);
    if (!res.ok) {
        QMessageBox::information(this, vt("Contrainte %1").arg(name.toLower()), qs(res.message));
        return;
    }
    m_model.apply(std::move(d));
    reportSolve(vt("Contrainte « %1 » ajoutée").arg(name), r);
    emit changed();
    update();
}

void SketchCanvas::dimensionSelection() {
    using geom::ConstraintType;
    std::vector<size_t> sel;
    for (int i : m_selection)
        if (i >= 0) sel.push_back(size_t(i));
    const auto& ents = m_model.drawing().entities;
    if (sel.empty() || sel.size() > 2) {
        emit status(vt("Coter : sélectionnez une ligne (longueur), un cercle (Ø), un arc (R), deux lignes (angle "
                                   "ou distance) ou deux entités (distance)."));
        return;
    }
    const Entity2D& a = ents[sel[0]];
    ConstraintType type = ConstraintType::Length;
    if (sel.size() == 1) {
        if (a.kind == EntityKind::Line) type = ConstraintType::Length;
        else if (a.kind == EntityKind::Circle) type = ConstraintType::Diameter;
        else if (a.kind == EntityKind::Arc) type = ConstraintType::Radius;
        else {
            emit status(vt("Coter : éclatez d'abord la polyligne."));
            return;
        }
    } else {
        const Entity2D& b = ents[sel[1]];
        if (a.kind == EntityKind::Line && b.kind == EntityKind::Line) {
            const Vec2 d1{a.b.x - a.a.x, a.b.y - a.a.y}, d2{b.b.x - b.a.x, b.b.y - b.a.y};
            const double sinA = std::abs(d1.x * d2.y - d1.y * d2.x) / std::max(1e-300, hypot2(d1) * hypot2(d2));
            type = sinA < 1e-6 ? ConstraintType::PointLineDistance : ConstraintType::Angle;
        } else if (a.kind == EntityKind::Line || b.kind == EntityKind::Line) {
            type = ConstraintType::PointLineDistance;
        } else {
            type = ConstraintType::Distance;
        }
    }
    // Valeur actuelle proposée.
    geom::Drawing probe = m_model.drawing();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    if (!geom::addConstraint(probe, type, sel, nan).ok) {
        // Type refusé (ex. polyligne) : message détaillé par la tentative réelle.
        geom::Drawing d2 = m_model.drawing();
        QMessageBox::information(this, vt("Coter"), qs(geom::addConstraint(d2, type, sel, nan).message));
        return;
    }
    // Cote posée avec sa valeur actuelle, puis saisie en place de la valeur voulue (Entrée), comme SolidWorks.
    m_model.apply(std::move(probe));
    const geom::Drawing& now = m_model.drawing();
    const unsigned id0 = ents[sel[0]].id, id1 = sel.size() > 1 ? ents[sel[1]].id : 0;
    int ci = -1;
    for (size_t k = 0; k < now.constraints.size(); ++k) {
        const auto& c = now.constraints[k];
        if (c.type == type && (c.e1 == id0 || c.e1 == id1) && (sel.size() == 1 || c.e2 == id0 || c.e2 == id1)) ci = int(k);
    }
    emit changed();
    update();
    if (ci >= 0) editDimension(ci);
}

void SketchCanvas::removeSelectionConstraints() {
    geom::Drawing d = m_model.drawing();
    if (d.constraints.empty()) {
        emit status(vt("L'esquisse n'a aucune contrainte."));
        return;
    }
    size_t removed = 0;
    if (m_selection.empty()) {
        if (QMessageBox::question(this, vt("Contraintes"),
                vt("Aucune entité sélectionnée : supprimer les %1 contraintes de l'esquisse ?").arg(d.constraints.size()))
            != QMessageBox::Yes)
            return;
        removed = d.constraints.size();
        d.constraints.clear();
    } else {
        std::vector<size_t> sel;
        for (int i : m_selection)
            if (i >= 0) sel.push_back(size_t(i));
        removed = geom::removeConstraintsOf(d, sel);
    }
    if (removed == 0) {
        emit status(vt("Les entités sélectionnées n'ont pas de contrainte."));
        return;
    }
    m_model.apply(std::move(d));
    const geom::SolveResult r = [&] { geom::Drawing probe = m_model.drawing(); return geom::solveSketch(probe); }();
    reportSolve(vt("%1 contrainte(s) supprimée(s) (Ctrl+Z pour annuler)").arg(removed), r);
    emit changed();
    update();
}

int SketchCanvas::dimensionAt(const QPointF& pos) const {
    for (const auto& [r, idx] : m_dimRects)
        if (r.adjusted(-3, -3, 3, 3).contains(pos)) return idx;
    return -1;
}

void SketchCanvas::editDimension(int ci) {
    const geom::Drawing& d = m_model.drawing();
    if (ci < 0 || ci >= int(d.constraints.size())) return;
    // Étiquette de la cote à l'écran (dessinée au dernier affichage).
    repaint();
    QRectF at;
    for (const auto& [r, idx] : m_dimRects)
        if (idx == ci) at = r;
    if (at.isNull()) at = QRectF(width() / 2.0 - 40, height() / 2.0 - 12, 80, 24);
    if (!m_inlineEdit) {
        m_inlineEdit = new QLineEdit(this);
        m_inlineEdit->setAlignment(Qt::AlignCenter);
        m_inlineEdit->installEventFilter(this);
        connect(m_inlineEdit, &QLineEdit::returnPressed, this, [this] {
            const int idx = m_inlineIndex;
            QString t = m_inlineEdit->text().trimmed();
            t.replace(QLatin1Char(','), QLatin1Char('.'));
            t.remove(QRegularExpression(QStringLiteral("[^0-9.+\\-eE]")));   // « Ø », « R », « mm », « ° » tolérés
            bool ok = false;
            const double v = t.toDouble(&ok);
            m_inlineEdit->hide();
            m_inlineIndex = -1;
            setFocus();
            geom::Drawing dd = m_model.drawing();
            if (!ok || idx < 0 || idx >= int(dd.constraints.size()) || !(v > 0)) {
                emit status(vt("Valeur de cote invalide : « %1 ».").arg(m_inlineEdit->text()));
                return;
            }
            dd.constraints[size_t(idx)].value = v;
            if (commit(std::move(dd))) {
                emit changed();
                update();
            }
        });
    }
    const geom::SketchConstraint& c = d.constraints[size_t(ci)];
    m_inlineIndex = ci;
    m_inlineEdit->setText(qs(geom::fixedNumber(c.value, c.type == geom::ConstraintType::Angle ? 3 : 4)));
    const double w = std::max(90.0, at.width() + 30);
    m_inlineEdit->setGeometry(QRectF(at.center().x() - w / 2, at.center().y() - 13, w, 26).toRect());
    m_inlineEdit->setToolTip(vt("%1 : tapez la valeur puis Entrée (Échap : annuler).").arg(qs(geom::constraintName(c.type))));
    m_inlineEdit->show();
    m_inlineEdit->raise();
    m_inlineEdit->setFocus();
    m_inlineEdit->selectAll();
    emit status(vt("%1 : tapez la nouvelle valeur puis Entrée (Échap pour annuler).").arg(qs(geom::constraintName(c.type))));
}

bool SketchCanvas::eventFilter(QObject* obj, QEvent* ev) {
    if (obj == m_inlineEdit) {
        if (ev->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(ev)->key() == Qt::Key_Escape) {
            m_inlineEdit->hide();
            m_inlineIndex = -1;
            setFocus();
            return true;
        }
        if (ev->type() == QEvent::FocusOut) {   // clic ailleurs : abandon
            m_inlineEdit->hide();
            m_inlineIndex = -1;
        }
    }
    return QWidget::eventFilter(obj, ev);
}

void SketchCanvas::dimensionMenu(int ci, const QPoint& globalPos) {
    QMenu menu(this);
    menu.addAction(vt("Modifier la valeur"), this, [this, ci] { editDimension(ci); });
    menu.addAction(vt("Supprimer la cote"), this, [this, ci] {
        geom::Drawing d = m_model.drawing();
        if (ci < 0 || ci >= int(d.constraints.size())) return;
        d.constraints.erase(d.constraints.begin() + ci);
        m_model.apply(std::move(d));
        emit status(vt("Cote supprimée (Ctrl+Z pour annuler)."));
        emit changed();
        update();
    });
    menu.exec(globalPos);
}

void SketchCanvas::drawConstraints(QPainter& p) {
    using geom::ConstraintType;
    m_dimRects.clear();
    const geom::Drawing& d = m_model.drawing();
    if (d.constraints.empty()) return;
    QFont f = font();
    f.setPointSizeF(std::max(7.0, f.pointSizeF() - 1));
    p.setFont(f);
    const QFontMetricsF fm(f);
    const QColor relBg(46, 125, 50), relFg(Qt::white);
    const QColor dimColor = palette().color(QPalette::Highlight);
    std::map<unsigned, int> stack;   // nombre de symboles déjà posés par entité

    std::vector<QRectF> placed;   // symboles et cotes déjà posés : les suivants sont décalés pour rester lisibles
    auto box = [&](const QPointF& center, const QString& text, const QColor& bg, const QColor& fg, const QColor& border) {
        const double w = std::max(14.0, fm.horizontalAdvance(text) + 8), h = fm.height() + 2;
        QRectF r(center.x() - w / 2, center.y() - h / 2, w, h);
        for (int tries = 0; tries < 8; ++tries) {
            const bool overlap = std::any_of(placed.begin(), placed.end(), [&](const QRectF& o) { return o.intersects(r); });
            if (!overlap) break;
            r.translate(w + 3, 0);
        }
        placed.push_back(r);
        p.setPen(QPen(border, 1));
        p.setBrush(bg);
        p.drawRoundedRect(r, 3, 3);
        p.setPen(fg);
        p.drawText(r, Qt::AlignCenter, text);
        return r;
    };
    // Position d'un symbole près d'une entité (écran), décalée pour les symboles suivants.
    auto anchor = [&](const Entity2D& e) -> QPointF {
        const int k = stack[e.id]++;
        if (e.kind == EntityKind::Line) {
            const QPointF a = toScreen(e.a), b = toScreen(e.b);
            QPointF dir = b - a;
            const double len = std::hypot(dir.x(), dir.y());
            dir = len > 1e-9 ? dir / len : QPointF(1, 0);
            const QPointF n(-dir.y(), dir.x());
            return (a + b) / 2 + n * 13 + dir * (k * 22.0);
        }
        const double ang = (e.kind == EntityKind::Arc ? geom::normalizeDeg(e.startDeg + 0.5 * geom::arcSweepDeg(e)) : 45.0) * kDegToRad;
        const Vec2 on{e.center.x + e.radius * std::cos(ang), e.center.y + e.radius * std::sin(ang)};
        const QPointF s = toScreen(on), c = toScreen(e.center);
        QPointF out = s - c;
        const double len = std::hypot(out.x(), out.y());
        out = len > 1e-9 ? out / len : QPointF(1, 0);
        return s + out * (14 + k * 20.0);
    };
    auto pt = [&](unsigned id, int which) -> std::optional<Vec2> {
        const Entity2D* e = geom::entityById(d, id);
        return e ? geom::entityPoint(*e, which) : std::nullopt;
    };

    std::vector<QPointF> symDrawn;   // repères de symétrie déjà dessinés
    for (size_t ci = 0; ci < d.constraints.size(); ++ci) {
        const geom::SketchConstraint& c = d.constraints[ci];
        const Entity2D* e1 = geom::entityById(d, c.e1);
        const Entity2D* e2 = c.e2 ? geom::entityById(d, c.e2) : nullptr;
        if (!e1) continue;
        const QString sym = qs(geom::constraintSymbol(c));
        if (geom::isDimension(c.type)) {
            // Cote pilotante : texte encadré, trait de rappel discret.
            QPointF at;
            QPen lead(dimColor, 1, Qt::DashLine);
            switch (c.type) {
            case ConstraintType::Length: {
                const QPointF a = toScreen(e1->a), b = toScreen(e1->b);
                QPointF dir = b - a;
                const double len = std::hypot(dir.x(), dir.y());
                dir = len > 1e-9 ? dir / len : QPointF(1, 0);
                at = (a + b) / 2 - QPointF(-dir.y(), dir.x()) * 16;
                break;
            }
            case ConstraintType::Radius:
            case ConstraintType::Diameter: {
                const double ang = (e1->kind == EntityKind::Arc ? geom::normalizeDeg(e1->startDeg + 0.5 * geom::arcSweepDeg(*e1)) : 30.0) * kDegToRad;
                const Vec2 on{e1->center.x + e1->radius * std::cos(ang), e1->center.y + e1->radius * std::sin(ang)};
                const QPointF s = toScreen(on), cc = toScreen(e1->center);
                p.setPen(lead);
                p.drawLine(cc, s);
                QPointF out = s - cc;
                const double len = std::hypot(out.x(), out.y());
                at = s + (len > 1e-9 ? out / len : QPointF(1, 0)) * 18;
                break;
            }
            case ConstraintType::Angle: {
                if (!e2) continue;
                // Sommet : extrémité commune, sinon intersection des droites.
                Vec2 v = e1->a;
                double best = 1e300;
                for (const Vec2& p1 : {e1->a, e1->b})
                    for (const Vec2& p2 : {e2->a, e2->b}) {
                        const double dd = std::hypot(p1.x - p2.x, p1.y - p2.y);
                        if (dd < best) { best = dd; v = p1; }
                    }
                const Vec2 m1{(e1->a.x + e1->b.x) / 2, (e1->a.y + e1->b.y) / 2}, m2{(e2->a.x + e2->b.x) / 2, (e2->a.y + e2->b.y) / 2};
                const QPointF vs = toScreen(v), ms = (toScreen(m1) + toScreen(m2)) / 2;
                QPointF dir = ms - vs;
                const double len = std::hypot(dir.x(), dir.y());
                at = vs + (len > 1e-9 ? dir / len : QPointF(1, -1)) * 34;
                break;
            }
            case ConstraintType::Distance: {
                const auto p1 = pt(c.e1, c.p1), p2 = pt(c.e2, c.p2);
                if (!p1 || !p2) continue;
                p.setPen(lead);
                p.drawLine(toScreen(*p1), toScreen(*p2));
                at = (toScreen(*p1) + toScreen(*p2)) / 2 + QPointF(0, -12);
                break;
            }
            case ConstraintType::PointLineDistance: {
                const auto q = pt(c.e2, c.p2);
                if (!q || e1->kind != EntityKind::Line) continue;
                const Vec2 dl{e1->b.x - e1->a.x, e1->b.y - e1->a.y};
                const double l2 = dl.x * dl.x + dl.y * dl.y;
                const double t = l2 > 0 ? ((q->x - e1->a.x) * dl.x + (q->y - e1->a.y) * dl.y) / l2 : 0;
                const Vec2 foot{e1->a.x + t * dl.x, e1->a.y + t * dl.y};
                p.setPen(lead);
                p.drawLine(toScreen(*q), toScreen(foot));
                at = (toScreen(*q) + toScreen(foot)) / 2 + QPointF(10, 0);
                break;
            }
            default: break;
            }
            QColor bg = palette().color(QPalette::Base);
            bg.setAlpha(230);
            m_dimRects.push_back({box(at, sym, bg, dimColor, dimColor), int(ci)});
            continue;
        }
        if (!m_showConstraints) continue;
        if (c.type == ConstraintType::Coincident) {
            if (const auto q = pt(c.e1, c.p1)) {
                p.setPen(Qt::NoPen);
                p.setBrush(relBg);
                p.drawEllipse(toScreen(*q), 4, 4);
            }
            continue;
        }
        if (c.type == ConstraintType::Fixed && c.p1 >= 0) {
            if (const auto q = pt(c.e1, c.p1)) box(toScreen(*q) + QPointF(12, -12), sym, relBg, relFg, relBg);
            continue;
        }
        if (c.type == ConstraintType::Midpoint || c.type == ConstraintType::PointOnEntity) {
            if (e2)
                if (const auto q = pt(c.e2, c.p2)) box(toScreen(*q) + QPointF(12, -12), sym, relBg, relFg, relBg);
            continue;
        }
        if (c.type == ConstraintType::Concentric) {
            box(toScreen(e1->center) + QPointF(0, -14), sym, relBg, relFg, relBg);
            continue;
        }
        if (c.type == ConstraintType::Symmetric) {   // un repère à chacun des deux points (un seul par point)
            for (const auto& q : {pt(c.e1, c.p1), pt(c.e2, c.p2)}) {
                if (!q) continue;
                const QPointF at = toScreen(*q);
                const bool seen = std::any_of(symDrawn.begin(), symDrawn.end(), [&](const QPointF& o) {
                    return std::abs(o.x() - at.x()) + std::abs(o.y() - at.y()) < 3.0;
                });
                if (seen) continue;
                symDrawn.push_back(at);
                box(at + QPointF(12, -12), sym, relBg, relFg, relBg);
            }
            continue;
        }
        box(anchor(*e1), sym, relBg, relFg, relBg);
        if (e2) box(anchor(*e2), sym, relBg, relFg, relBg);
    }
}

void SketchCanvas::mirrorSelection() {
    const auto& ents = m_model.drawing().entities;
    // Axe : la seule ligne de construction de la sélection, sinon la dernière entité sélectionnée.
    int axis = -1;
    for (int i : m_selection)
        if (i >= 0 && size_t(i) < ents.size() && geom::isConstruction(ents[size_t(i)]) && ents[size_t(i)].kind == EntityKind::Line)
            axis = axis == -1 ? i : -2;
    if (axis < 0 && !m_selection.empty()) axis = m_selection.back();
    if (m_selection.size() < 2 || axis < 0 || ents[size_t(axis)].kind != EntityKind::Line) {
        emit status(vt("Symétrie : sélectionnez les entités à copier, puis la ligne d'axe en dernier (Ctrl+clic)."));
        return;
    }
    std::vector<size_t> sel;
    for (int i : m_selection)
        if (i >= 0 && i != axis) sel.push_back(size_t(i));
    geom::Drawing d = m_model.drawing();
    geom::MirrorReport rep;
    const geom::IoResult r = geom::mirrorEntities(d, sel, size_t(axis), &rep);
    if (!r.ok) {
        QMessageBox::information(this, vt("Symétrie"), qs(r.message));
        return;
    }
    m_model.apply(std::move(d));
    m_selection.assign(rep.added.begin(), rep.added.end());
    m_selected = rep.added.empty() ? -1 : rep.added.back();
    QString msg = vt("Symétrie : %1 entité(s) copiée(s), %2 liée(s) à l'original (modifier l'original déplace la copie).")
                      .arg(rep.added.size()).arg(rep.linked);
    if (rep.axisConverted) msg += vt(" L'axe devient une ligne de construction.");
    if (rep.onAxis > 0) msg += vt(" %1 entité(s) sur l'axe non copiée(s).").arg(rep.onAxis);
    emit status(msg);
    emit changed();
    update();
}

void SketchCanvas::toggleConstructionSelection() {
    geom::Drawing d = m_model.drawing();
    std::vector<int> idx;
    for (int i : m_selection)
        if (i >= 0 && size_t(i) < d.entities.size() && d.entities[size_t(i)].kind != EntityKind::Polyline &&
            d.entities[size_t(i)].layer != "CACHE")
            idx.push_back(i);
    if (idx.empty()) {
        emit status(vt("Construction : sélectionnez des lignes, cercles ou arcs (axe, repère) à exclure du profil."));
        return;
    }
    // Tout devient construction, sauf si tout l'était déjà (alors retour en géométrie normale).
    bool allConstruction = true;
    for (int i : idx) allConstruction = allConstruction && geom::isConstruction(d.entities[size_t(i)]);
    for (int i : idx) d.entities[size_t(i)].layer = allConstruction ? "0" : geom::kAxisLayer;
    m_model.apply(std::move(d));
    emit status(allConstruction ? vt("%1 entité(s) redevenue(s) géométrie normale (profil).").arg(idx.size())
                                : vt("%1 entité(s) en géométrie de construction : trait mixte, hors profil, utilisable comme axe.").arg(idx.size()));
    emit changed();
    update();
}

void SketchCanvas::explodeSelectedPolylines() {
    geom::Drawing d = m_model.drawing();
    std::vector<int> idx;
    for (size_t i = 0; i < d.entities.size(); ++i)
        if (d.entities[i].kind == EntityKind::Polyline && (m_selection.empty() || isSelected(int(i)))) idx.push_back(int(i));
    if (idx.empty()) {
        emit status(vt("Aucune polyligne à éclater."));
        return;
    }
    std::sort(idx.rbegin(), idx.rend());
    for (int i : idx) geom::explodePolyline(d, size_t(i));
    m_model.apply(std::move(d));
    m_selected = -1;
    m_selection.clear();
    emit status(vt("%1 polyligne(s) éclatée(s) en lignes et arcs (Ctrl+Z pour annuler).").arg(idx.size()));
    emit changed();
    update();
}

} // namespace cao::ui
