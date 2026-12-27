#include "DrawingEditor.h"

#include <algorithm>
#include <cmath>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDate>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QPushButton>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QSettings>
#include <QTabBar>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include "RecentDirs.h"
#include "core/I18n.h"
#include "core/TaskScheduler.h"
#include "geom/Dxf.h"
#include "print/DrawingPdf.h"

namespace cao::ui {

// Zone de dessin : tout est délégué à l'éditeur.
class SheetCanvas : public QWidget {
public:
    explicit SheetCanvas(DrawingEditor* e) : QWidget(e), m_e(e) {
        setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
        setAttribute(Qt::WA_OpaquePaintEvent);
        setMinimumSize(400, 300);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        m_e->paintCanvas(p);
    }
    void mousePressEvent(QMouseEvent* ev) override { m_e->mousePress(ev); }
    void mouseMoveEvent(QMouseEvent* ev) override { m_e->mouseMove(ev); }
    void mouseReleaseEvent(QMouseEvent* ev) override { m_e->mouseRelease(ev); }
    void mouseDoubleClickEvent(QMouseEvent* ev) override { m_e->mouseDouble(ev); }
    void wheelEvent(QWheelEvent* ev) override { m_e->wheel(ev); }
    void resizeEvent(QResizeEvent*) override {
        if (!m_e->m_userView) m_e->fit();   // la feuille suit la taille de la fenêtre tant qu'on n'a pas zoomé
    }
    void keyPressEvent(QKeyEvent* ev) override {
        m_e->keyPress(ev);
        if (!ev->isAccepted()) QWidget::keyPressEvent(ev);
    }

private:
    DrawingEditor* m_e;
};

namespace {

bool contains(const geom::Bounds2D& b, const QPointF& p, double margin = 0) {
    return b.valid && p.x() >= b.xmin - margin && p.x() <= b.xmax + margin && p.y() >= b.ymin - margin && p.y() <= b.ymax + margin;
}

QString viewLabel(geom::ProjView v) { return vt(geom::viewName(v)); }

// Désignation d'une vue dans les menus : « Vue 2 — Dessus », « Vue 4 — Coupe A-A »…
QString viewTitle(const geom::DView& v, int index) {
    QString what;
    const QString l = QString::fromStdString(v.label);
    switch (v.kind) {
    case geom::DViewKind::Section: what = vt("Coupe %1-%1").arg(l); break;
    case geom::DViewKind::Detail: what = vt("Détail %1").arg(l); break;
    case geom::DViewKind::Auxiliary: what = vt("Vue auxiliaire %1").arg(l); break;
    case geom::DViewKind::Flat: what = vt("Développé"); break;
    default: what = viewLabel(v.view); break;
    }
    return vt("Vue %1 — %2").arg(index + 1).arg(what);
}

void removeView(geom::DSheet& s, int i) { geom::removeSheetView(s, i); }

using geom::clampToSheet;
using geom::freeSpot;

} // namespace

DrawingEditor::DrawingEditor(geom::Document& doc, DrawingHost host, QWidget* parent)
    : QWidget(parent, Qt::Window), m_doc(doc), m_host(std::move(host)), m_cache(std::make_shared<geom::DrawingCache>()) {
    setWindowTitle(vt("Mise en plan"));
    resize(1280, 860);
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);
    m_bar = new QToolBar(this);
    m_bar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    m_bar->setIconSize(QSize(28, 28));
    lay->addWidget(m_bar);
    auto icon = [this](const char* n) { return m_host.icon ? m_host.icon(QLatin1String(n)) : QIcon(); };
    auto act = [&](const char* ic, const QString& text, const QString& tip, std::function<void()> f) {
        QAction* a = m_bar->addAction(icon(ic), text);
        a->setToolTip(tip);
        connect(a, &QAction::triggered, this, f);
        return a;
    };
    act("dp-feuille-ajouter", vt("Feuille"), vt("Nouvelle feuille : 3 vues des pièces sélectionnées dans l'arbre (sinon de toutes)"),
        [this] { addSheet(); });
    act("dp-feuille", vt("Cartouche"), vt("Format, échelle, cartouche et nomenclature de la feuille"), [this] { sheetProperties(); });
    act("dp-feuille-nomenclature", vt("Nomenclature"), vt("Nouvelle feuille de nomenclature : le tableau de l'ensemble seul, sur plusieurs colonnes si besoin"),
        [this] { addBomSheet(); });
    m_bar->addSeparator();
    // Outils regroupés en boutons à menu : le bouton garde le dernier outil choisi (comme SolidWorks).
    auto mkAct = [&](const char* ic, const QString& text, const QString& tip, std::function<void()> f) {
        auto* a = new QAction(icon(ic), text, this);
        a->setToolTip(tip);
        a->setStatusTip(tip);
        connect(a, &QAction::triggered, this, f);
        return a;
    };
    auto mkMode = [&](Mode m, const char* ic, const QString& text, const QString& tip) {
        QAction* a = mkAct(ic, text, tip, [this, m] { setMode(m_mode == m ? Mode::Select : m); });
        a->setCheckable(true);
        m_modeActions.push_back({m, a});
        return a;
    };
    auto group = [&](const std::vector<QAction*>& acts) {
        auto* b = new QToolButton(m_bar);
        b->setAutoRaise(true);   // même aspect que les autres boutons de la barre
        b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        b->setIconSize(QSize(28, 28));
        if (acts.size() > 1) {
            b->setPopupMode(QToolButton::MenuButtonPopup);
            // Entrées de menu non cochables (icône visible) qui déclenchent l'outil et le mettent sur le bouton.
            auto* menu = new QMenu(b);
            for (QAction* a : acts) {
                QAction* m = menu->addAction(a->icon(), a->text());
                m->setToolTip(a->toolTip());
                m->setStatusTip(a->statusTip());
                connect(m, &QAction::triggered, b, [a, b] {
                    b->setDefaultAction(a);
                    a->trigger();
                });
            }
            menu->setToolTipsVisible(true);
            b->setMenu(menu);
        }
        b->setDefaultAction(acts.front());
        m_bar->addWidget(b);
    };
    group({mkAct("dp-vue", vt("Vue"), vt("Ajouter une vue des pièces (face, dessus, gauche…)"), [this] { addStandardView(); }),
           mkMode(Mode::ViewProjected, "dp-vue-projetee", vt("Vue projetée"),
                  vt("Vue projetée alignée : cliquez une vue, puis l'endroit (au-dessus, dessous, à gauche ou à droite)")),
           mkMode(Mode::ViewAux, "dp-vue-auxiliaire", vt("Vue auxiliaire"),
                  vt("Vue perpendiculaire à une arête inclinée : cliquez ses deux extrémités dans une vue")),
           mkMode(Mode::ViewFlat, "f-developpe", vt("Développé"),
                  vt("Développé d'une pièce de tôle, perçages compris, avec ses lignes de pliage : cliquez sa place sur la feuille"))});
    group({mkMode(Mode::CutH, "dp-coupe-h", vt("Coupe H"), vt("Coupe par un trait horizontal : cliquez dans une vue à la hauteur du plan de coupe")),
           mkMode(Mode::CutV, "dp-coupe-v", vt("Coupe V"), vt("Coupe par un trait vertical : cliquez dans une vue à l'endroit du plan de coupe")),
           mkMode(Mode::CutPath, "dp-coupe-brisee", vt("Coupe brisée"),
                  vt("Coupe à plans parallèles : cliquez les points du trait (marches à angle droit), double-clic ou Entrée pour finir")),
           mkMode(Mode::CutHalf, "dp-demi-coupe", vt("Demi-coupe"), vt("Demi-coupe : cliquez le centre (axe) dans une vue")),
           mkMode(Mode::CutOblique, "dp-coupe-oblique", vt("Coupe oblique"),
                  vt("Coupe par un trait incliné : cliquez deux points du trait dans une vue"))});
    group({mkMode(Mode::Detail, "dp-detail", vt("Détail"), vt("Vue de détail agrandie : cliquez le centre puis le bord du cercle"))});
    m_bar->addSeparator();
    group({mkMode(Mode::DimH, "dp-cote-h", vt("Horizontale"), vt("Cote horizontale : deux points, puis la place de la cote")),
           mkMode(Mode::DimV, "dp-cote-v", vt("Verticale"), vt("Cote verticale : deux points, puis la place de la cote")),
           mkMode(Mode::DimAligned, "dp-cote-alignee", vt("Alignée"), vt("Cote alignée sur deux points, puis la place de la cote")),
           mkMode(Mode::DimParallel, "dp-cote-aretes", vt("Entre arêtes"),
                  vt("Distance entre deux arêtes parallèles : cliquez les deux arêtes, puis la place de la cote")),
           mkMode(Mode::DimEdgePoint, "dp-cote-arete-point", vt("Arête – point"),
                  vt("Distance d'un point à une arête droite : cliquez l'arête, le point, puis la place de la cote")),
           mkMode(Mode::DimDiameter, "dp-cote-diametre", vt("Diamètre"), vt("Cote de diamètre : un cercle, puis la place du texte")),
           mkMode(Mode::DimRadius, "dp-cote-rayon", vt("Rayon"), vt("Cote de rayon : un cercle ou un arc, puis la place du texte")),
           mkMode(Mode::DimAngle, "dp-cote-angle", vt("Angle"), vt("Cote d'angle : le sommet, un point de chaque côté, puis la place de l'arc (son côté choisit l'angle ou son supplément)")),
           mkMode(Mode::DimChamfer, "dp-chanfrein", vt("Chanfrein"), vt("Cote de chanfrein (2 × 45°) : les deux extrémités de l'arête, puis la place du texte"))});
    group({mkMode(Mode::NoteBalloon, "dp-bulle", vt("Bulle"), vt("Bulle de repère : cliquez un point de la pièce, puis la place de la bulle (numéro de la nomenclature)")),
           mkMode(Mode::NoteSurface, "dp-surface", vt("État de surface"), vt("Symbole d'état de surface (ISO 1302) : cliquez la surface, puis la place du symbole")),
           mkMode(Mode::NoteText, "dp-texte", vt("Texte"), vt("Texte libre : cliquez sa place sur la feuille")),
           mkMode(Mode::NoteGdt, "dp-gdt", vt("Tolérance géométrique"),
                  vt("Cadre de tolérance géométrique (ISO 1101) : cliquez la surface ou l'élément, puis la place du cadre")),
           mkMode(Mode::NoteDatum, "dp-reference", vt("Référence"),
                  vt("Référence spécifiée (A, B…) : cliquez la surface, puis la place de la lettre")),
           mkMode(Mode::NoteWeld, "dp-soudure", vt("Soudure"),
                  vt("Symbole de soudure (ISO 2553) : cliquez la soudure, puis le début de la ligne de référence"))});
    m_bar->addSeparator();
    act("supprimer", vt("Supprimer"), vt("Supprimer la vue ou la cote sélectionnée (Suppr)"), [this] { deleteSelection(); });
    act("dp-maj", vt("Mettre à jour"), vt("Recalculer toutes les vues depuis les pièces"), [this] {
        m_cache->clear();
        recompose();
    });
    m_bar->addSeparator();
    act("dp-pdf", vt("PDF"), vt("Exporter toutes les feuilles en PDF (une page par feuille)"), [this] { exportDrawing(true); });
    act("dp-dxf", vt("DXF"), vt("Exporter toutes les feuilles en DXF (vraie grandeur, côte à côte)"), [this] { exportDrawing(false); });
    auto* undo = new QAction(this);
    undo->setShortcut(QKeySequence::Undo);
    undo->setShortcutContext(Qt::WindowShortcut);
    connect(undo, &QAction::triggered, this, [this] { if (m_host.undo) m_host.undo(); });
    addAction(undo);
    auto* redo = new QAction(this);
    redo->setShortcuts({QKeySequence::Redo, QKeySequence(Qt::CTRL | Qt::Key_Y)});
    redo->setShortcutContext(Qt::WindowShortcut);
    connect(redo, &QAction::triggered, this, [this] { if (m_host.redo) m_host.redo(); });
    addAction(redo);

    m_tabs = new QTabBar(this);
    m_tabs->setExpanding(false);
    m_tabs->setDrawBase(false);
    lay->addWidget(m_tabs);
    connect(m_tabs, &QTabBar::currentChanged, this, [this](int i) {
        if (i < 0 || i == m_sheet) return;
        m_sheet = i;
        m_selDim = m_selView = -1;
        m_picks.clear();
                recompose();
        fit();
    });
    connect(m_tabs, &QTabBar::tabBarDoubleClicked, this, [this](int) { sheetProperties(); });
    m_canvas = new SheetCanvas(this);
    lay->addWidget(m_canvas, 1);
    m_status = new QLabel(this);
    m_status->setContentsMargins(8, 3, 8, 3);
    m_status->setWordWrap(true);
    lay->addWidget(m_status);
}

DrawingEditor::~DrawingEditor() {
    if (m_cancel) m_cancel->store(true);
}

void DrawingEditor::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    rebuildTabs();
    recompose();
    if (!m_userView) QMetaObject::invokeMethod(this, [this] { fit(); }, Qt::QueuedConnection);
}

void DrawingEditor::closeEvent(QCloseEvent* e) {
    setMode(Mode::Select);
    QWidget::closeEvent(e);
}

void DrawingEditor::showEditor() {
    if (m_doc.drawing().empty() && m_doc.count() > 0) addSheet();
    show();
    raise();
    activateWindow();
}

void DrawingEditor::documentChanged() {
    if (!isVisible()) return;
    m_live.reset();
    rebuildTabs();
    recompose();
}

void DrawingEditor::resetForNewDocument() {
    if (m_cancel) m_cancel->store(true);
    m_cache = std::make_shared<geom::DrawingCache>();
    m_sheet = 0;
    m_haveResult = false;
    m_selDim = m_selView = -1;
    m_picks.clear();
    m_live.reset();
        if (isVisible()) {
        rebuildTabs();
        recompose();
    }
}

void DrawingEditor::rebuildTabs() {
    const int n = int(m_doc.drawing().sheets.size());
    m_tabs->blockSignals(true);
    while (m_tabs->count() > n) m_tabs->removeTab(m_tabs->count() - 1);
    while (m_tabs->count() < n) m_tabs->addTab(QString());
    for (int i = 0; i < n; ++i) m_tabs->setTabText(i, vt("Feuille %1").arg(i + 1));
    m_sheet = std::clamp(m_sheet, 0, std::max(0, n - 1));
    if (n > 0) m_tabs->setCurrentIndex(m_sheet);
    m_tabs->blockSignals(false);
}

std::vector<geom::DrawPart> DrawingEditor::drawParts() const {
    // Toutes les pièces (masquées comprises : le plan ne dépend pas de l'affichage 3D), sauf les maillages vides.
    std::vector<geom::DrawPart> out;
    for (const geom::Part& p : m_doc.parts())
        if (!p.shape.IsNull()) out.push_back({p.name, p.shape, p.history});
    return out;
}

geom::ComposeOptions DrawingEditor::composeOptions() const {
    geom::ComposeOptions o;
    o.decimalComma = QLocale().decimalPoint() == QLatin1Char(',');
    o.threads = core::TaskScheduler::instance().threadCount();
    // Bulles : repère de nomenclature de chaque pièce (calculé seulement s'il y a des bulles).
    bool balloons = false;
    for (const geom::DSheet& s : model().sheets)
        for (const geom::DNote& n : s.notes) balloons = balloons || n.kind == geom::DNoteKind::Balloon;
    if (balloons && m_host.bom)
        for (const geom::BomLine& l : m_host.bom())
            for (const std::string& name : l.names) o.partItems[name] = l.item;
    return o;
}

geom::DSheet DrawingEditor::preparedSheet(int i) const {
    const geom::DrawingModel& m = model();
    geom::DSheet s = m.sheets[size_t(i)];
    geom::TitleBlock& t = s.title;
    t.lTitle = vt("Titre").toStdString();
    t.lNumber = vt("N° de plan").toStdString();
    t.lAuthor = vt("Dessiné par").toStdString();
    t.lCompany = vt("Société").toStdString();
    t.lMaterial = vt("Matériau").toStdString();
    t.lDate = vt("Date").toStdString();
    t.lScale = vt("Échelle").toStdString();
    t.lFormat = vt("Format").toStdString();
    t.lMass = vt("Masse").toStdString();
    t.lSheet = vt("Feuille").toStdString();
    t.sheet = std::to_string(i + 1) + "/" + std::to_string(m.sheets.size());
    if (t.mass.empty() && m_host.mass) {   // masse des pièces de la feuille, recalculée
        std::vector<std::string> names;
        bool all = false;
        for (const geom::DView& v : s.views)
            if (v.kind == geom::DViewKind::Standard) {
                if (v.parts.empty()) all = true;
                for (const std::string& n : v.parts)
                    if (std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
            }
        t.mass = m_host.mass(all ? std::vector<std::string>{} : names);
    }
    return s;
}

void DrawingEditor::recompose() {
    if (!isVisible()) return;
    if (m_busy) {
        m_again = true;
        return;
    }
    const geom::DrawingModel& m = model();
    if (m.sheets.empty()) {
        m_haveResult = false;
        updateStatus();
        m_canvas->update();
        return;
    }
    m_sheet = std::clamp(m_sheet, 0, int(m.sheets.size()) - 1);
    geom::DSheet sheet = preparedSheet(m_sheet);
    std::vector<geom::DrawPart> parts = drawParts();
    geom::ComposeOptions opt = composeOptions();
    if ((sheet.bom || sheet.bomSheet) && m_host.bom) {
        opt.bom = m_host.bom();
        if (m_host.bomHeaders) opt.bomHeaders = m_host.bomHeaders();
    }
    const unsigned long long rev = m_doc.revision();
    if (geom::isCached(sheet, parts, opt, *m_cache)) {
        geom::ComposedSheet r = geom::composeSheet(sheet, parts, opt, *m_cache);
        apply(std::move(r), sheet, rev, m_sheet);
        return;
    }
    // Vues à projeter : calcul en arrière-plan, la feuille précédente reste affichée.
    m_busy = true;
    m_cancel = std::make_shared<std::atomic_bool>(false);
    opt.cancel = m_cancel.get();
    updateStatus();
    m_canvas->update();
    QPointer<DrawingEditor> self(this);
    auto cache = m_cache;
    auto cancel = m_cancel;
    const int index = m_sheet;
    core::TaskScheduler::instance().submit([self, sheet, parts, opt, cache, cancel, rev, index](const core::CancelToken&) mutable {
        auto r = std::make_shared<geom::ComposedSheet>(geom::composeSheet(sheet, parts, opt, *cache));
        QMetaObject::invokeMethod(qApp, [self, r, sheet, rev, index, cancel] {
            if (!self) return;
            self->m_busy = false;
            if (!cancel->load()) self->apply(std::move(*r), sheet, rev, index);
            if (self->m_again || cancel->load()) {
                self->m_again = false;
                self->recompose();
            }
        }, Qt::QueuedConnection);
    });
}

void DrawingEditor::apply(geom::ComposedSheet r, const geom::DSheet& composed, unsigned long long rev, int sheet) {
    if (sheet != m_sheet) {
        recompose();
        return;
    }
    m_result = std::move(r);
    m_resultSheet = composed;
    m_haveResult = true;
    // Cotes qui ont suivi la pièce, direction des coupes : reportées dans le document (sans point d'annulation).
    if (!m_live && rev == m_doc.revision() && sheet < int(m_doc.drawing().sheets.size())) {
        const geom::DSheet& cur = m_doc.drawing().sheets[size_t(sheet)];
        bool diff = false;
        if (cur.dims.size() == composed.dims.size() && cur.views.size() == composed.views.size()) {
            for (size_t i = 0; i < cur.dims.size() && !diff; ++i)
                for (int k = 0; k < 3; ++k)
                    diff = diff || std::abs(cur.dims[i].a.p[k] - composed.dims[i].a.p[k]) > 1e-9 ||
                           std::abs(cur.dims[i].b.p[k] - composed.dims[i].b.p[k]) > 1e-9 ||
                           std::abs(cur.dims[i].a.rel[k] - composed.dims[i].a.rel[k]) > 1e-9 ||
                           std::abs(cur.dims[i].b.rel[k] - composed.dims[i].b.rel[k]) > 1e-9;
            for (size_t i = 0; i < cur.views.size() && !diff; ++i) diff = cur.views[i].view != composed.views[i].view;
            if (diff) {
                geom::DrawingModel m = m_doc.drawing();
                geom::DSheet& s = m.sheets[size_t(sheet)];
                for (size_t i = 0; i < s.dims.size(); ++i) {
                    s.dims[i].a = composed.dims[i].a;
                    s.dims[i].b = composed.dims[i].b;
                }
                for (size_t i = 0; i < s.views.size(); ++i) s.views[i].view = composed.views[i].view;
                m_doc.setDrawing(std::move(m));
                if (m_host.changed) m_host.changed();
            }
        }
    }
    updateStatus();
    m_canvas->update();
}

void DrawingEditor::edit(const std::function<void(geom::DrawingModel&)>& f, const QString& what) {
    geom::DrawingModel m = m_doc.drawing();
    f(m);
    m_live.reset();
    m_doc.checkpoint();
    m_doc.setDrawing(std::move(m));
    rebuildTabs();
    if (m_host.changed) m_host.changed();
    if (!what.isEmpty()) m_status->setText(what);
    recompose();
}

void DrawingEditor::updateStatus() {
    QString s;
    if (m_busy) s = vt("Calcul des vues…");
    else if (model().sheets.empty()) s = vt("Plan vide : « Feuille » crée une feuille avec 3 vues.");
    else if (m_haveResult) {
        s = vt("%1 vue(s), %2 cote(s), %3 annotation(s)").arg(m_result.views.size()).arg(m_result.dims.size()).arg(m_result.notes.size());
        if (m_result.dangling > 0)
            s += QStringLiteral(" — ") + vt("%1 cote(s) en l'air (point introuvable dans la pièce modifiée) : en rouge, à supprimer ou refaire").arg(m_result.dangling);
        if (m_result.bomOverflow > 0)
            s += QStringLiteral(" — ") + vt("%1 ligne(s) de nomenclature ne tiennent pas sur la feuille : prenez un format plus grand").arg(m_result.bomOverflow);
        if (m_result.bomTooTall)
            s += QStringLiteral(" — ") + vt("nomenclature plus haute que le cadre : mettez-la sur une feuille de nomenclature (bouton « Nomenclature »)");
        for (size_t i = 0; i < m_result.views.size(); ++i)
            if (!m_result.views[i].ok && !m_result.views[i].message.empty())
                s += QStringLiteral(" — ") + vt("vue %1 : %2").arg(i + 1).arg(QString::fromStdString(m_result.views[i].message));
    }
    QString hint;
    switch (m_mode) {
    case Mode::Select: hint = vt("Clic : sélectionner ; glisser : déplacer une vue ou une cote ; double-clic : propriétés ; molette : zoom ; F : ajuster."); break;
    case Mode::DimH:
    case Mode::DimV:
    case Mode::DimAligned:
        hint = m_picks.size() < 2 ? vt("Cliquez le point %1 (sommet ou centre, dans une même vue).").arg(m_picks.size() + 1)
                                  : vt("Cliquez la place de la ligne de cote.");
        break;
    case Mode::DimEdgePoint:
        hint = m_picks.empty() ? vt("Cliquez l'arête droite.") : m_picks.size() < 2 ? vt("Cliquez le point (dans la même vue).")
                                                                                   : vt("Cliquez la place de la ligne de cote.");
        break;
    case Mode::DimParallel:
        hint = m_picks.size() < 2 ? vt("Cliquez l'arête droite %1 (parallèle à la première, dans la même vue).").arg(m_picks.size() + 1)
                                  : vt("Cliquez la place de la ligne de cote.");
        break;
    case Mode::CutOblique: hint = vt("Cliquez le point %1 du trait de coupe dans une vue (accroché aux points proches).").arg(m_picks.size() + 1); break;
    case Mode::DimDiameter:
    case Mode::DimRadius:
        hint = m_picks.empty() ? vt("Cliquez un cercle ou un arc (ou son centre).") : vt("Cliquez la place du texte.");
        break;
    case Mode::CutH:
    case Mode::CutV: hint = vt("Cliquez dans une vue, là où passe le plan de coupe (accroché aux points proches)."); break;
    case Mode::Detail: hint = m_haveDetailCenter ? vt("Cliquez le bord du cercle du détail.") : vt("Cliquez le centre du détail dans une vue."); break;
    case Mode::DimAngle:
        hint = m_picks.empty() ? vt("Cliquez le sommet de l'angle.") : m_picks.size() < 3 ? vt("Cliquez un point du côté %1.").arg(m_picks.size())
                                                                                           : vt("Cliquez la place de l'arc de cote.");
        break;
    case Mode::DimChamfer:
        hint = m_picks.size() < 2 ? vt("Cliquez l'extrémité %1 de l'arête du chanfrein.").arg(m_picks.size() + 1) : vt("Cliquez la place du texte.");
        break;
    case Mode::NoteBalloon:
    case Mode::NoteGdt:
    case Mode::NoteDatum:
    case Mode::NoteWeld:
    case Mode::NoteSurface: hint = m_picks.empty() ? vt("Cliquez un point de la pièce (sommet ou centre).") : vt("Cliquez la place du symbole."); break;
    case Mode::NoteText: hint = vt("Cliquez la place du texte."); break;
    case Mode::ViewProjected: hint = m_haveDetailCenter ? vt("Cliquez la place de la vue projetée.") : vt("Cliquez la vue d'origine."); break;
    case Mode::ViewAux: hint = vt("Cliquez l'extrémité %1 de l'arête inclinée.").arg(m_picks.size() + 1); break;
    case Mode::ViewFlat: hint = vt("Cliquez la place du développé."); break;
    case Mode::CutPath:
        hint = vt("Cliquez les points du trait de coupe (marches à angle droit) ; double-clic ou Entrée pour finir, Échap pour annuler.");
        break;
    case Mode::CutHalf: hint = vt("Cliquez le centre de la demi-coupe dans une vue."); break;
    }
    m_status->setText(s.isEmpty() ? hint : s + QStringLiteral("\n") + hint);
}

void DrawingEditor::setMode(Mode m) {
    m_mode = m;
    m_picks.clear();
    m_haveDetailCenter = false;
    m_cutPath.clear();
    m_cutView = -1;
    for (auto& [mode, a] : m_modeActions) a->setChecked(mode == m && m != Mode::Select);
    m_canvas->setCursor(m == Mode::Select ? Qt::ArrowCursor : Qt::CrossCursor);
    updateStatus();
    m_canvas->update();
}

// ---- Feuilles et vues --------------------------------------------------------------------------------------------

void DrawingEditor::addSheet() {
    const std::vector<geom::DrawPart> parts = drawParts();
    if (parts.empty()) {
        QMessageBox::information(this, vt("Mise en plan"), vt("Ouvrez ou créez d'abord une pièce."));
        return;
    }
    std::vector<std::string> names = m_host.selectedParts ? m_host.selectedParts() : std::vector<std::string>{};
    geom::TitleBlock tb = m_host.titleDefaults ? m_host.titleDefaults() : geom::TitleBlock{};
    if (names.size() == 1) tb.title = names.front();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    geom::DSheet sh = geom::defaultSheet(parts, names, tb, names.size() != 1 && parts.size() > 1);
    QApplication::restoreOverrideCursor();
    edit([&](geom::DrawingModel& m) { m.sheets.push_back(sh); }, vt("Feuille ajoutée : 3 vues."));
    m_sheet = int(m_doc.drawing().sheets.size()) - 1;
    rebuildTabs();
        fit();
    recompose();
}

// Bêta 0.16 : feuille qui ne porte que la nomenclature de l'ensemble (cartouche repris de la feuille courante).
void DrawingEditor::addBomSheet() {
    if (!m_host.bom || m_host.bom().empty()) {
        QMessageBox::information(this, vt("Mise en plan"), vt("Pas de nomenclature : ouvrez ou créez d'abord des pièces."));
        return;
    }
    geom::DSheet sh;
    sh.bomSheet = true;
    const auto& sheets = model().sheets;
    if (!sheets.empty() && m_sheet >= 0 && m_sheet < int(sheets.size())) {
        sh.title = sheets[size_t(m_sheet)].title;
        sh.paper = sheets[size_t(m_sheet)].paper;
    } else if (m_host.titleDefaults) {
        sh.title = m_host.titleDefaults();
    }
    sh.title.title = sh.title.title.empty() ? vt("Nomenclature").toStdString() : sh.title.title + " — " + vt("Nomenclature").toStdString();
    edit([&](geom::DrawingModel& m) {
        for (geom::DSheet& s : m.sheets) s.bom = false;   // le tableau passe sur sa feuille
        m.sheets.push_back(sh);
    }, vt("Feuille de nomenclature ajoutée."));
    m_sheet = int(m_doc.drawing().sheets.size()) - 1;
    rebuildTabs();
    fit();
    recompose();
}

void DrawingEditor::deleteSelection() {
    if (m_selNote >= 0) {
        const int n = m_selNote;
        m_selNote = -1;
        edit([&](geom::DrawingModel& m) {
            auto& notes = m.sheets[size_t(m_sheet)].notes;
            if (n < int(notes.size())) notes.erase(notes.begin() + n);
        }, vt("Annotation supprimée (Ctrl+Z pour annuler)."));
    } else if (m_selDim >= 0) {
        const int d = m_selDim;
        m_selDim = -1;
        edit([&](geom::DrawingModel& m) {
            auto& dims = m.sheets[size_t(m_sheet)].dims;
            if (d < int(dims.size())) dims.erase(dims.begin() + d);
        }, vt("Cote supprimée (Ctrl+Z pour annuler)."));
    } else if (m_selView >= 0) {
        const int v = m_selView;
        m_selView = -1;
        edit([&](geom::DrawingModel& m) {
            if (v < int(m.sheets[size_t(m_sheet)].views.size())) removeView(m.sheets[size_t(m_sheet)], v);
        }, vt("Vue supprimée avec ses coupes, détails et cotes (Ctrl+Z pour annuler)."));
    } else if (!model().sheets.empty()) {
        deleteSheet();
    }
}

void DrawingEditor::deleteSheet() {
    if (model().sheets.empty()) return;
    if (QMessageBox::question(this, vt("Mise en plan"), vt("Supprimer la feuille %1 et tout ce qu'elle contient ?").arg(m_sheet + 1)) != QMessageBox::Yes)
        return;
    const int s = m_sheet;
    edit([&](geom::DrawingModel& m) { m.sheets.erase(m.sheets.begin() + s); }, vt("Feuille supprimée (Ctrl+Z pour annuler)."));
}

void DrawingEditor::sheetProperties() {
    if (model().sheets.empty()) return;
    const geom::DSheet cur = model().sheets[size_t(m_sheet)];
    QDialog dlg(this);
    dlg.setWindowTitle(vt("Feuille %1").arg(m_sheet + 1));
    auto* form = new QFormLayout(&dlg);
    auto* paper = new QComboBox(&dlg);
    for (int i = 0; i < geom::paperCount(); ++i) {
        const geom::PaperFormat& f = geom::paperFormat(i);
        paper->addItem(QStringLiteral("%1 (%2 × %3 mm)").arg(QLatin1String(f.name)).arg(f.width).arg(f.height));
    }
    paper->setCurrentIndex(cur.paper);
    auto* scale = new QComboBox(&dlg);
    for (double v : geom::standardScales()) scale->addItem(QString::fromStdString(geom::scaleText(v)), v);
    for (int i = 0; i < scale->count(); ++i)
        if (std::abs(scale->itemData(i).toDouble() - cur.scale) < 1e-9) scale->setCurrentIndex(i);
    auto line = [&](const std::string& v) { return new QLineEdit(QString::fromStdString(v), &dlg); };
    auto* title = line(cur.title.title);
    auto* number = line(cur.title.drawingNumber);
    auto* author = line(cur.title.author);
    auto* company = line(cur.title.company);
    auto* material = line(cur.title.material);
    auto* mass = line(cur.title.mass);
    mass->setPlaceholderText(vt("calculée (pièces de la feuille)"));
    auto* date = line(cur.title.date);
    auto* bom = new QCheckBox(vt("Nomenclature au-dessus du cartouche"), &dlg);
    bom->setChecked(cur.bom);
    auto* bomSheet = new QCheckBox(vt("Feuille de nomenclature (tableau seul, en haut à droite, sur plusieurs colonnes)"), &dlg);
    bomSheet->setChecked(cur.bomSheet);
    bom->setEnabled(!cur.bomSheet);
    connect(bomSheet, &QCheckBox::toggled, bom, [bom](bool on) { bom->setEnabled(!on); });
    form->addRow(vt("Format"), paper);
    form->addRow(vt("Échelle"), scale);
    form->addRow(vt("Titre"), title);
    form->addRow(vt("N° de plan"), number);
    form->addRow(vt("Dessiné par"), author);
    form->addRow(vt("Société"), company);
    form->addRow(vt("Matériau"), material);
    form->addRow(vt("Masse"), mass);
    form->addRow(vt("Date"), date);
    form->addRow(QString(), bom);
    form->addRow(QString(), bomSheet);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    QPushButton* del = buttons->addButton(vt("Supprimer la feuille"), QDialogButtonBox::DestructiveRole);
    bool deleteIt = false;
    connect(del, &QPushButton::clicked, &dlg, [&] { deleteIt = true; dlg.reject(); });
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);
    if (dlg.exec() != QDialog::Accepted) {
        if (deleteIt) deleteSheet();
        return;
    }
    const double oldScale = cur.scale, newScale = scale->currentData().toDouble();
    edit([&](geom::DrawingModel& m) {
        geom::DSheet& s = m.sheets[size_t(m_sheet)];
        s.paper = paper->currentIndex();
        s.scale = newScale;
        s.title.title = title->text().trimmed().toStdString();
        s.title.drawingNumber = number->text().trimmed().toStdString();
        s.title.author = author->text().trimmed().toStdString();
        s.title.company = company->text().trimmed().toStdString();
        s.title.material = material->text().trimmed().toStdString();
        s.title.mass = mass->text().trimmed().toStdString();
        s.title.date = date->text().trimmed().toStdString();
        s.bom = bom->isChecked();
        s.bomSheet = bomSheet->isChecked();
        if (s.bomSheet) s.bom = false;
        // Changement d'échelle : les vues gardent leur centre, cotes rapprochées ou écartées d'autant.
        if (std::abs(newScale - oldScale) > 1e-12)
            for (geom::DDim& d : s.dims) {
                d.px *= newScale / oldScale;
                d.py *= newScale / oldScale;
            }
    }, vt("Feuille modifiée."));
    QSettings st;
    st.setValue(QStringLiteral("drawing/author"), author->text().trimmed());
    st.setValue(QStringLiteral("drawing/company"), company->text().trimmed());
        fit();
}

void DrawingEditor::addStandardView() {
    if (model().sheets.empty()) {
        addSheet();
        return;
    }
    QDialog dlg(this);
    dlg.setWindowTitle(vt("Ajouter une vue"));
    auto* form = new QFormLayout(&dlg);
    auto* dir = new QComboBox(&dlg);
    for (geom::ProjView v : {geom::ProjView::Front, geom::ProjView::Top, geom::ProjView::Left, geom::ProjView::Right,
                             geom::ProjView::Bottom, geom::ProjView::Back})
        dir->addItem(viewLabel(v), int(v));
    form->addRow(vt("Direction"), dir);
    const std::vector<std::string> sel = m_host.selectedParts ? m_host.selectedParts() : std::vector<std::string>{};
    auto* which = new QComboBox(&dlg);
    which->addItem(vt("Toutes les pièces"));
    if (!sel.empty()) which->addItem(vt("Pièces sélectionnées (%1)").arg(sel.size()));
    which->setCurrentIndex(sel.empty() ? 0 : 1);
    form->addRow(vt("Pièces"), which);
    auto* autoDims = new QCheckBox(vt("Cotation automatique (encombrement, perçages)"), &dlg);
    form->addRow(QString(), autoDims);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);
    if (dlg.exec() != QDialog::Accepted) return;
    geom::DView v;
    v.view = geom::ProjView(dir->currentData().toInt());
    if (which->currentIndex() == 1) v.parts = sel;
    v.autoDims = autoDims->isChecked();
    // Au centre de la zone visible de la feuille ; à déplacer ensuite.
    const QPointF c = toPaper(QPointF(m_canvas->width() / 2.0, m_canvas->height() / 2.0));
    v.x = c.x();
    v.y = c.y();
    clampToSheet(model().sheets[size_t(m_sheet)], v.x, v.y);
    edit([&](geom::DrawingModel& m) { m.sheets[size_t(m_sheet)].views.push_back(v); }, vt("Vue ajoutée : glissez-la à sa place."));
    m_selView = int(model().sheets[size_t(m_sheet)].views.size()) - 1;
    m_selDim = -1;
}

void DrawingEditor::viewProperties(int i) {
    if (model().sheets.empty() || i < 0 || i >= int(model().sheets[size_t(m_sheet)].views.size())) return;
    const geom::DView cur = model().sheets[size_t(m_sheet)].views[size_t(i)];
    QDialog dlg(this);
    dlg.setWindowTitle(vt("Vue %1").arg(i + 1));
    auto* form = new QFormLayout(&dlg);
    QComboBox* dir = nullptr;
    QCheckBox *autoDims = nullptr, *flip = nullptr;
    QLineEdit* label = nullptr;
    QDoubleSpinBox *magnify = nullptr, *radius = nullptr, *cut = nullptr, *angle = nullptr;
    if (cur.kind == geom::DViewKind::Standard) {
        dir = new QComboBox(&dlg);
        for (geom::ProjView v : {geom::ProjView::Front, geom::ProjView::Top, geom::ProjView::Left, geom::ProjView::Right,
                                 geom::ProjView::Bottom, geom::ProjView::Back}) {
            dir->addItem(viewLabel(v), int(v));
            if (v == cur.view) dir->setCurrentIndex(dir->count() - 1);
        }
        form->addRow(vt("Direction"), dir);
        if (!cur.parts.empty()) {
            QStringList names;
            for (const std::string& n : cur.parts) names << QString::fromStdString(n);
            auto* l = new QLabel(names.join(QStringLiteral(", ")), &dlg);
            l->setWordWrap(true);
            form->addRow(vt("Pièces"), l);
        }
        autoDims = new QCheckBox(vt("Cotation automatique (encombrement, perçages)"), &dlg);
        autoDims->setChecked(cur.autoDims);
        form->addRow(QString(), autoDims);
    } else {
        label = new QLineEdit(QString::fromStdString(cur.label), &dlg);
        label->setMaxLength(3);
        form->addRow(vt("Repère"), label);
    }
    const bool oblique = cur.kind == geom::DViewKind::Section && std::abs(cur.angle) > 1e-9 && cur.path.size() < 2;
    if (oblique) {   // bêta 0.15 : coupe oblique
        angle = new QDoubleSpinBox(&dlg);
        angle->setRange(-90, 90);
        angle->setDecimals(2);
        angle->setSuffix(QStringLiteral("°"));
        angle->setValue(cur.angle);
        form->addRow(vt("Angle du trait de coupe"), angle);
        flip = new QCheckBox(vt("Regarder de l'autre côté"), &dlg);
        flip->setChecked(cur.flip);
        form->addRow(QString(), flip);
    } else if (cur.kind == geom::DViewKind::Section) {
        cut = new QDoubleSpinBox(&dlg);
        cut->setRange(-1e6, 1e6);
        cut->setDecimals(3);
        cut->setSuffix(QStringLiteral(" mm"));
        cut->setValue(cur.cut);
        form->addRow(cur.horizontal ? vt("Hauteur du trait de coupe") : vt("Position du trait de coupe"), cut);
        flip = new QCheckBox(vt("Regarder de l'autre côté"), &dlg);
        flip->setChecked(cur.flip);
        form->addRow(QString(), flip);
    } else if (cur.kind == geom::DViewKind::Auxiliary) {
        flip = new QCheckBox(vt("Regarder de l'autre côté"), &dlg);
        flip->setChecked(cur.flip);
        form->addRow(QString(), flip);
    } else if (cur.kind == geom::DViewKind::Detail) {
        magnify = new QDoubleSpinBox(&dlg);
        magnify->setRange(1.1, 50);
        magnify->setDecimals(1);
        magnify->setValue(cur.magnify);
        form->addRow(vt("Agrandissement"), magnify);
        radius = new QDoubleSpinBox(&dlg);
        radius->setRange(0.1, 1e5);
        radius->setDecimals(2);
        radius->setSuffix(QStringLiteral(" mm"));
        radius->setValue(cur.radius);
        form->addRow(vt("Rayon du cercle"), radius);
    }
    auto* hidden = new QCheckBox(vt("Arêtes cachées en pointillés"), &dlg);
    hidden->setChecked(cur.hiddenLines);
    if (cur.kind != geom::DViewKind::Detail) form->addRow(QString(), hidden);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);
    if (dlg.exec() != QDialog::Accepted) return;
    edit([&](geom::DrawingModel& m) {
        geom::DView& v = m.sheets[size_t(m_sheet)].views[size_t(i)];
        if (dir) v.view = geom::ProjView(dir->currentData().toInt());
        if (autoDims) v.autoDims = autoDims->isChecked();
        if (label && !label->text().trimmed().isEmpty()) v.label = label->text().trimmed().toUpper().toStdString();
        if (cut) v.cut = cut->value();
        if (angle && std::abs(angle->value()) > 1e-9) v.angle = angle->value();
        if (flip) v.flip = flip->isChecked();
        if (magnify) v.magnify = magnify->value();
        if (radius) v.radius = radius->value();
        v.hiddenLines = hidden->isChecked();
    }, vt("Vue modifiée."));
}

void DrawingEditor::editDimText(int i) {
    if (model().sheets.empty() || i < 0 || i >= int(model().sheets[size_t(m_sheet)].dims.size())) return;
    const geom::DDim cur = model().sheets[size_t(m_sheet)].dims[size_t(i)];
    QDialog dlg(this);
    dlg.setWindowTitle(vt("Cote"));
    auto* form = new QFormLayout(&dlg);
    auto* text = new QLineEdit(QString::fromStdString(cur.text), &dlg);
    text->setPlaceholderText(vt("vide : la valeur seule"));
    text->setToolTip(vt("Texte affiché : « <> » est remplacé par la valeur mesurée (ex. « <> H7 », « 4 × <> »). Vide : la valeur seule."));
    form->addRow(vt("Texte"), text);
    const bool tolOk = cur.kind != geom::DDimKind::Chamfer;
    auto* kind = new QComboBox(&dlg);
    kind->addItems({vt("Aucune"), vt("Symétrique (±)"), vt("Écarts supérieur / inférieur"), vt("Ajustement (H7, g6…)"), vt("Cotes limites")});
    kind->setCurrentIndex(cur.tol.kind);
    auto spin = [&](double v) {
        auto* sp = new QDoubleSpinBox(&dlg);
        sp->setRange(-1000, 1000);
        sp->setDecimals(3);
        sp->setSingleStep(0.01);
        sp->setValue(v);
        return sp;
    };
    auto* upper = spin(cur.tol.upper);
    auto* lower = spin(cur.tol.lower);
    auto* fit = new QLineEdit(QString::fromStdString(cur.tol.fit), &dlg);
    fit->setPlaceholderText(QStringLiteral("H7"));
    if (tolOk) {
        form->addRow(vt("Tolérance"), kind);
        form->addRow(vt("Écart supérieur"), upper);
        form->addRow(vt("Écart inférieur"), lower);
        form->addRow(vt("Ajustement"), fit);
        auto states = [=] {
            const int k = kind->currentIndex();
            upper->setEnabled(k == 1 || k == 2 || k == 4);
            lower->setEnabled(k == 2 || k == 4);
            fit->setEnabled(k == 3);
        };
        connect(kind, &QComboBox::currentIndexChanged, &dlg, states);
        states();
    }
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);
    if (dlg.exec() != QDialog::Accepted) return;
    edit([&](geom::DrawingModel& m) {
        geom::DDim& d = m.sheets[size_t(m_sheet)].dims[size_t(i)];
        d.text = text->text().trimmed().toStdString();
        if (tolOk) {
            d.tol.kind = kind->currentIndex();
            d.tol.upper = d.tol.kind == 1 ? std::abs(upper->value()) : upper->value();
            d.tol.lower = lower->value();
            d.tol.fit = fit->text().trimmed().toStdString();
        }
    }, vt("Cote modifiée."));
}

bool DrawingEditor::noteDialog(geom::DNote& n) {
    QDialog dlg(this);
    QString title;
    switch (n.kind) {
    case geom::DNoteKind::Balloon: title = vt("Bulle"); break;
    case geom::DNoteKind::Surface: title = vt("État de surface"); break;
    case geom::DNoteKind::Gdt: title = vt("Tolérance géométrique"); break;
    case geom::DNoteKind::Datum: title = vt("Référence"); break;
    case geom::DNoteKind::Weld: title = vt("Soudure"); break;
    default: title = vt("Texte"); break;
    }
    dlg.setWindowTitle(title);
    auto* form = new QFormLayout(&dlg);
    QPlainTextEdit* text = nullptr;
    QLineEdit* line = nullptr;
    QComboBox* symbol = nullptr;
    QComboBox* modifier = nullptr;
    QCheckBox *removal = nullptr, *diameter = nullptr, *other = nullptr, *around = nullptr, *field = nullptr;
    std::vector<QLineEdit*> datums;
    QLineEdit* extra = nullptr;
    if (n.kind == geom::DNoteKind::Text || n.kind == geom::DNoteKind::Balloon || n.kind == geom::DNoteKind::Surface) {
        text = new QPlainTextEdit(QString::fromStdString(n.text), &dlg);
        text->setTabChangesFocus(true);
        text->setMinimumHeight(n.kind == geom::DNoteKind::Text ? 90 : 34);
        if (n.kind == geom::DNoteKind::Balloon) text->setPlaceholderText(vt("vide : repère de la nomenclature"));
        if (n.kind == geom::DNoteKind::Surface) text->setPlaceholderText(QStringLiteral("Ra 1,6"));
        form->addRow(n.kind == geom::DNoteKind::Surface ? vt("Exigence") : n.kind == geom::DNoteKind::Balloon ? vt("Numéro") : vt("Texte"), text);
        if (n.kind == geom::DNoteKind::Surface) {
            removal = new QCheckBox(vt("Enlèvement de matière exigé"), &dlg);
            removal->setChecked(n.removal);
            form->addRow(QString(), removal);
        }
    } else if (n.kind == geom::DNoteKind::Gdt) {
        symbol = new QComboBox(&dlg);
        for (const geom::GdtSymbol& g : geom::gdtSymbols()) {
            symbol->addItem(vt(g.name), QString::fromLatin1(g.key));
            if (n.symbol == g.key) symbol->setCurrentIndex(symbol->count() - 1);
        }
        form->addRow(vt("Caractéristique"), symbol);
        line = new QLineEdit(QString::fromStdString(n.text), &dlg);
        line->setPlaceholderText(QStringLiteral("0,05"));
        form->addRow(vt("Tolérance"), line);
        diameter = new QCheckBox(vt("Zone cylindrique (Ø)"), &dlg);
        diameter->setChecked(n.diameter);
        form->addRow(QString(), diameter);
        modifier = new QComboBox(&dlg);
        modifier->addItems({vt("Aucun"), vt("Maximum de matière (M)"), vt("Minimum de matière (L)")});
        modifier->setCurrentIndex(n.modifier == 'M' ? 1 : n.modifier == 'L' ? 2 : 0);
        form->addRow(vt("Modificateur"), modifier);
        const QStringList parts = QString::fromStdString(n.datums).split(QLatin1Char('|'));
        for (int k = 0; k < 3; ++k) {
            auto* d = new QLineEdit(k < parts.size() ? parts[k] : QString(), &dlg);
            d->setMaxLength(5);
            d->setPlaceholderText(k == 0 ? QStringLiteral("A") : k == 1 ? QStringLiteral("B") : QStringLiteral("C"));
            form->addRow(vt("Référence %1").arg(k + 1), d);
            datums.push_back(d);
        }
        auto sync = [&] {   // tolérances de forme : pas de référence
            const int i = symbol->currentIndex();
            const bool withDatums = i >= 0 && geom::gdtSymbols()[size_t(i)].datums;
            for (QLineEdit* d : datums) d->setEnabled(withDatums);
        };
        connect(symbol, &QComboBox::currentIndexChanged, &dlg, sync);
        sync();
    } else if (n.kind == geom::DNoteKind::Datum) {
        line = new QLineEdit(QString::fromStdString(n.text), &dlg);
        line->setMaxLength(2);
        form->addRow(vt("Lettre"), line);
    } else if (n.kind == geom::DNoteKind::Weld) {
        symbol = new QComboBox(&dlg);
        for (const geom::WeldSymbol& w : geom::weldSymbols()) {
            symbol->addItem(vt(w.name), QString::fromLatin1(w.key));
            if (n.symbol == w.key) symbol->setCurrentIndex(symbol->count() - 1);
        }
        form->addRow(vt("Symbole"), symbol);
        line = new QLineEdit(QString::fromStdString(n.text), &dlg);
        line->setPlaceholderText(QStringLiteral("a5"));
        form->addRow(vt("Cote (à gauche)"), line);
        extra = new QLineEdit(QString::fromStdString(n.extra), &dlg);
        extra->setPlaceholderText(QStringLiteral("100"));
        form->addRow(vt("Longueur (à droite)"), extra);
        other = new QCheckBox(vt("Autre côté (symbole au-dessus de la ligne)"), &dlg);
        other->setChecked(n.otherSide);
        form->addRow(QString(), other);
        around = new QCheckBox(vt("Tout autour"), &dlg);
        around->setChecked(n.allAround);
        form->addRow(QString(), around);
        field = new QCheckBox(vt("Sur chantier"), &dlg);
        field->setChecked(n.fieldWeld);
        form->addRow(QString(), field);
    }
    auto* height = new QDoubleSpinBox(&dlg);
    height->setRange(1.8, 20);
    height->setDecimals(1);
    height->setSuffix(QStringLiteral(" mm"));
    height->setValue(n.height);
    form->addRow(vt("Hauteur du texte"), height);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);
    if (dlg.exec() != QDialog::Accepted) return false;
    if (text) n.text = text->toPlainText().trimmed().toStdString();
    if (line) n.text = (n.kind == geom::DNoteKind::Datum ? line->text().trimmed().toUpper() : line->text().trimmed()).toStdString();
    if (removal) n.removal = removal->isChecked();
    if (symbol) n.symbol = symbol->currentData().toString().toStdString();
    if (diameter) n.diameter = diameter->isChecked();
    if (modifier) n.modifier = modifier->currentIndex() == 1 ? 'M' : modifier->currentIndex() == 2 ? 'L' : 0;
    if (!datums.empty()) {
        QStringList ds;
        for (QLineEdit* d : datums)
            if (d->isEnabled() && !d->text().trimmed().isEmpty()) ds << d->text().trimmed().toUpper();
        n.datums = ds.join(QLatin1Char('|')).toStdString();
    }
    if (extra) n.extra = extra->text().trimmed().toStdString();
    if (other) n.otherSide = other->isChecked();
    if (around) n.allAround = around->isChecked();
    if (field) n.fieldWeld = field->isChecked();
    n.height = height->value();
    return true;
}

void DrawingEditor::editNote(int i) {
    if (model().sheets.empty() || i < 0 || i >= int(model().sheets[size_t(m_sheet)].notes.size())) return;
    geom::DNote cur = model().sheets[size_t(m_sheet)].notes[size_t(i)];
    if (!noteDialog(cur)) return;
    edit([&](geom::DrawingModel& m) { m.sheets[size_t(m_sheet)].notes[size_t(i)] = cur; }, vt("Annotation modifiée."));
}

void DrawingEditor::finishCutPath(bool flip) {
    if (m_cutPath.size() < 2 || m_cutView < 0 || m_cutView >= int(m_result.views.size())) {
        setMode(Mode::Select);
        return;
    }
    const geom::DViewBox& box = m_result.views[size_t(m_cutView)];
    geom::DView c;
    c.kind = geom::DViewKind::Section;
    c.parent = m_cutView;
    c.horizontal = m_cutMainH;
    for (const QPointF& q : m_cutPath) c.path.push_back({(q.x() - box.origin.x) / box.k, (q.y() - box.origin.y) / box.k});
    c.cut = m_cutMainH ? c.path.front().y : c.path.front().x;
    c.label = geom::nextViewLabel(model());
    c.flip = flip;
    const geom::Bounds2D& r = box.rect;
    // Vue posée du côté où regardent les flèches.
    const double sx = r.xmax - r.xmin, sy = r.ymax - r.ymin;
    c.x = c.horizontal ? (r.xmin + r.xmax) / 2 : flip ? r.xmin - sx / 2 - 25 : r.xmax + sx / 2 + 25;
    c.y = c.horizontal ? (flip ? r.ymax + sy / 2 + 30 : r.ymin - sy / 2 - 30) : (r.ymin + r.ymax) / 2;
    freeSpot(model().sheets[size_t(m_sheet)], m_result.views, r.xmax - r.xmin, r.ymax - r.ymin + 10, c.x, c.y);
    m_cutPath.clear();
    edit([&](geom::DrawingModel& m) { m.sheets[size_t(m_sheet)].views.push_back(c); },
         vt("Coupe %1-%1 ajoutée : glissez-la à sa place, double-clic pour la retourner.").arg(QString::fromStdString(c.label)));
    m_selView = int(model().sheets[size_t(m_sheet)].views.size()) - 1;
    setMode(Mode::Select);
}

void DrawingEditor::keyPress(QKeyEvent* ev) {
    ev->accept();
    if (ev->key() == Qt::Key_Escape) {
        if (m_mode != Mode::Select || !m_picks.empty() || m_haveDetailCenter) setMode(Mode::Select);
        else {
            m_selDim = m_selView = m_selNote = -1;
            m_canvas->update();
        }
    } else if ((ev->key() == Qt::Key_Return || ev->key() == Qt::Key_Enter) && m_mode == Mode::CutPath) {
        finishCutPath();
    } else if (ev->key() == Qt::Key_Delete || ev->key() == Qt::Key_Backspace) {
        deleteSelection();
    } else if (ev->key() == Qt::Key_F && ev->modifiers() == Qt::NoModifier) {
        fit();
    } else {
        ev->ignore();
    }
}

void DrawingEditor::exportDrawing(bool pdf) {
    const geom::DrawingModel m = model();
    if (m.sheets.empty()) return;
    QString base = QString::fromStdString(m.sheets.front().title.drawingNumber.empty() ? m.sheets.front().title.title
                                                                                       : m.sheets.front().title.drawingNumber);
    if (base.isEmpty()) base = vt("plan");
    QString path = QFileDialog::getSaveFileName(this, pdf ? vt("Enregistrer le plan PDF") : vt("Enregistrer le plan DXF"),
                                                inLastDir(DirKind::Save, base), pdf ? vt("PDF (*.pdf)") : vt("DXF (*.dxf)"));
    if (path.isEmpty()) return;
    const QString ext = pdf ? QStringLiteral(".pdf") : QStringLiteral(".dxf");
    if (!path.endsWith(ext, Qt::CaseInsensitive)) path += ext;
    rememberDir(DirKind::Save, path);
    std::vector<geom::DSheet> sheets;
    for (int i = 0; i < int(m.sheets.size()); ++i) sheets.push_back(preparedSheet(i));
    std::vector<geom::DrawPart> parts = drawParts();
    geom::ComposeOptions opt = composeOptions();
    if (m_host.bom) opt.bom = m_host.bom();
    if (m_host.bomHeaders) opt.bomHeaders = m_host.bomHeaders();
    if (m_busy) m_cancel->store(true);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    geom::IoResult r{true, {}};
    std::vector<print::DrawingPage> pages;
    int dangling = 0;
    for (geom::DSheet& s : sheets) {
        geom::ComposeOptions o = opt;
        if (!s.bom && !s.bomSheet) o.bom.clear();
        geom::ComposedSheet c = geom::composeSheet(s, parts, o, *m_cache);
        if (!c.status.ok) { r = c.status; break; }
        dangling += c.dangling;
        print::DrawingPage pg;
        pg.drawing = std::move(c.drawing);
        pg.texts = std::move(c.texts);
        pg.sheet.paper = s.paper;
        pg.sheet.scale = 1;   // plan composé en mm papier
        pages.push_back(std::move(pg));
    }
    if (r.ok) {
        if (pdf) {
            r = print::writeDrawingPdf(path.toStdString(), pages, m.sheets.front().title.title.empty() ? "VLCAD" : m.sheets.front().title.title);
        } else {
            // DXF : chaque feuille en vraie grandeur (÷ échelle), côte à côte, espacées d'un dixième de feuille.
            geom::Drawing all;
            std::vector<geom::DxfText> texts;
            double right = 0;
            for (size_t k = 0; k < pages.size(); ++k) {
                print::DrawingPage pg = pages[k];
                geom::scaleDrawing(pg.drawing, pg.texts, 1.0 / sheets[k].scale);
                const geom::Bounds2D b = geom::drawingBounds(pg.drawing, pg.texts);
                const double dx = k == 0 || !b.valid ? 0 : right + 0.1 * (b.xmax - b.xmin) - b.xmin;
                geom::translate(pg.drawing, dx, 0);
                for (geom::DxfText& t : pg.texts) t.x += dx;
                if (b.valid) right = b.xmax + dx;
                all.entities.insert(all.entities.end(), pg.drawing.entities.begin(), pg.drawing.entities.end());
                texts.insert(texts.end(), pg.texts.begin(), pg.texts.end());
            }
            r = geom::writeDxf(path.toStdString(), all, texts);
        }
    }
    QApplication::restoreOverrideCursor();
    if (!r.ok) {
        QMessageBox::warning(this, vt("Mise en plan"), QString::fromStdString(r.message));
        return;
    }
    QString msg = vt("Plan enregistré : %1 (%2 feuille(s)).").arg(QDir::toNativeSeparators(path)).arg(pages.size());
    if (dangling > 0) msg += QLatin1Char(' ') + vt("%1 cote(s) en l'air non dessinée(s).").arg(dangling);
    m_status->setText(msg);
    recompose();
}

// ---- Dessin et souris --------------------------------------------------------------------------------------------

QPointF DrawingEditor::toScreen(double x, double y) const {
    const double h = model().sheets.empty() ? 297 : geom::paperFormat(model().sheets[size_t(m_sheet)].paper).height;
    return {m_pan.x() + x * m_zoom, m_pan.y() + (h - y) * m_zoom};
}

QPointF DrawingEditor::toPaper(const QPointF& s) const {
    const double h = model().sheets.empty() ? 297 : geom::paperFormat(model().sheets[size_t(m_sheet)].paper).height;
    return {(s.x() - m_pan.x()) / m_zoom, h - (s.y() - m_pan.y()) / m_zoom};
}

void DrawingEditor::fit() {
    if (model().sheets.empty() || m_canvas->width() < 50) return;
    const geom::PaperFormat& f = geom::paperFormat(model().sheets[size_t(m_sheet)].paper);
    m_zoom = std::min((m_canvas->width() - 40.0) / f.width, (m_canvas->height() - 40.0) / f.height);
    m_pan = {(m_canvas->width() - f.width * m_zoom) / 2, (m_canvas->height() - f.height * m_zoom) / 2};
    m_userView = false;
    m_canvas->update();
}

QPointF DrawingEditor::dimLabelPos(int i) const {
    const geom::DSheet& s = m_resultSheet;
    if (i < 0 || i >= int(s.dims.size())) return {};
    const geom::DDim& d = s.dims[size_t(i)];
    double cx = 0, cy = 0;
    if (d.view >= 0 && d.view < int(s.views.size())) {
        cx = s.views[size_t(d.view)].x;
        cy = s.views[size_t(d.view)].y;
    }
    return {cx + d.px, cy + d.py};
}

int DrawingEditor::snapAt(const QPointF& screen, int view, bool circles, bool edges) const {
    if (!m_haveResult) return -1;
    int best = -1;
    double bestD = 12;   // pixels
    for (int i = 0; i < int(m_result.snaps.size()); ++i) {
        const geom::DSnap& sn = m_result.snaps[size_t(i)];
        if (view >= 0 && sn.view != view) continue;
        if (circles && sn.anchor.kind != 1) continue;
        if (edges && sn.anchor.kind != 2) continue;
        const QPointF p = toScreen(sn.at.x, sn.at.y);
        double d = std::hypot(p.x() - screen.x(), p.y() - screen.y());
        if (edges) {   // bêta 0.15 : clic n'importe où sur l'arête
            const QPointF a = toScreen(sn.e0.x, sn.e0.y), b = toScreen(sn.e1.x, sn.e1.y);
            const double ex = b.x() - a.x(), ey = b.y() - a.y(), l2 = ex * ex + ey * ey;
            if (l2 < 4) continue;   // arête vue en bout
            const double t = std::clamp(((screen.x() - a.x()) * ex + (screen.y() - a.y()) * ey) / l2, 0.0, 1.0);
            d = std::hypot(a.x() + t * ex - screen.x(), a.y() + t * ey - screen.y());
        }
        if (circles && sn.view >= 0 && sn.view < int(m_result.views.size())) {
            // Clic sur le cercle lui-même.
            const double r = sn.anchor.radius * m_result.views[size_t(sn.view)].k *
                             (m_resultSheet.views[size_t(sn.view)].kind == geom::DViewKind::Detail ? m_resultSheet.views[size_t(sn.view)].magnify : 1.0) *
                             m_zoom;
            d = std::min(d, std::abs(d - r));
        }
        if (d < bestD) {
            bestD = d;
            best = i;
        }
    }
    return best;
}

int DrawingEditor::viewAt(const QPointF& paper) const {
    if (!m_haveResult) return -1;
    int best = -1;
    double area = 1e300;
    for (int i = 0; i < int(m_result.views.size()); ++i) {
        const geom::Bounds2D& b = m_result.views[size_t(i)].rect;
        if (!contains(b, paper, 3)) continue;
        const double a = (b.xmax - b.xmin) * (b.ymax - b.ymin);
        if (a < area) { area = a; best = i; }
    }
    return best;
}

int DrawingEditor::dimAt(const QPointF& paper) const {
    if (!m_haveResult) return -1;
    int best = -1;
    double area = 1e300;
    for (int i = 0; i < int(m_result.dims.size()); ++i) {
        const geom::DDimBox& d = m_result.dims[size_t(i)];
        geom::Bounds2D b = d.rect;
        if (d.dangling) {
            const QPointF c = dimLabelPos(i);
            b = {true, c.x() - 3, c.y() - 3, c.x() + 40, c.y() + 5};
        }
        if (!contains(b, paper, 1.0)) continue;
        const double a = (b.xmax - b.xmin) * (b.ymax - b.ymin);
        if (a < area) { area = a; best = i; }
    }
    return best;
}

int DrawingEditor::noteAt(const QPointF& paper) const {
    if (!m_haveResult) return -1;
    int best = -1;
    double area = 1e300;
    for (int i = 0; i < int(m_result.notes.size()); ++i) {
        const geom::Bounds2D& b = m_result.notes[size_t(i)].rect;
        if (!contains(b, paper, 1.0)) continue;
        const double a = (b.xmax - b.xmin) * (b.ymax - b.ymin);
        if (a < area) { area = a; best = i; }
    }
    return best;
}

void DrawingEditor::paintCanvas(QPainter& p) {
    p.fillRect(m_canvas->rect(), QColor(120, 124, 130));
    if (model().sheets.empty()) {
        p.setPen(Qt::white);
        p.drawText(m_canvas->rect(), Qt::AlignCenter, vt("Plan vide : cliquez « Feuille » pour créer une feuille avec 3 vues."));
        return;
    }
    p.setRenderHint(QPainter::Antialiasing);
    const geom::PaperFormat& f = geom::paperFormat(model().sheets[size_t(m_sheet)].paper);
    const QRectF paper(toScreen(0, f.height), toScreen(f.width, 0));
    p.fillRect(paper.translated(4, 4), QColor(0, 0, 0, 60));
    p.fillRect(paper, Qt::white);
    if (m_haveResult && m_resultSheet.paper == model().sheets[size_t(m_sheet)].paper) {
        const QTransform T(m_zoom, 0, 0, -m_zoom, m_pan.x(), m_pan.y() + f.height * m_zoom);
        print::paintDrawing(p, m_result.drawing, m_result.texts, T, 1.0, m_canvas);
        // Vues impossibles et cotes en l'air, en rouge.
        p.setPen(QColor(200, 30, 30));
        QFont small = p.font();
        p.setFont(small);
        for (size_t i = 0; i < m_result.views.size() && i < m_resultSheet.views.size(); ++i) {
            if (m_result.views[i].ok) continue;
            const geom::DView& v = m_resultSheet.views[i];
            const QPointF c = toScreen(v.x, v.y);
            const QString msg = vt("Vue %1 impossible : %2").arg(i + 1).arg(QString::fromStdString(m_result.views[i].message));
            p.drawText(QRectF(c.x() - 150, c.y() - 30, 300, 60), Qt::AlignCenter | Qt::TextWordWrap, msg);
        }
        for (int i = 0; i < int(m_result.dims.size()); ++i) {
            if (!m_result.dims[size_t(i)].dangling) continue;
            const QPointF c = toScreen(dimLabelPos(i).x(), dimLabelPos(i).y());
            p.drawText(c, vt("⚠ cote en l'air"));
        }
    }
    // Sélection, survol.
    auto rectOf = [&](const geom::Bounds2D& b, double margin) {
        return QRectF(toScreen(b.xmin - margin, b.ymax + margin), toScreen(b.xmax + margin, b.ymin - margin));
    };
    if (m_haveResult) {
        const QColor blue(11, 111, 214);
        if (m_mode == Mode::Select && m_hoverView >= 0 && m_hoverView < int(m_result.views.size()) && m_hoverView != m_selView) {
            p.setPen(QPen(QColor(11, 111, 214, 120), 1, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            p.drawRect(rectOf(m_result.views[size_t(m_hoverView)].rect, 3));
        }
        if (m_selView >= 0 && m_selView < int(m_result.views.size())) {
            p.setPen(QPen(blue, 1.5, Qt::DashLine));
            p.setBrush(QColor(11, 111, 214, 18));
            p.drawRect(rectOf(m_result.views[size_t(m_selView)].rect, 3));
        }
        if (m_selDim >= 0 && m_selDim < int(m_result.dims.size())) {
            const geom::DDimBox& d = m_result.dims[size_t(m_selDim)];
            geom::Bounds2D b = d.rect;
            if (d.dangling) {
                const QPointF c = dimLabelPos(m_selDim);
                b = {true, c.x() - 3, c.y() - 3, c.x() + 40, c.y() + 5};
            }
            p.setPen(QPen(blue, 1.5));
            p.setBrush(QColor(11, 111, 214, 25));
            p.drawRect(rectOf(b, 1));
        }
        if (m_selNote >= 0 && m_selNote < int(m_result.notes.size())) {
            p.setPen(QPen(blue, 1.5));
            p.setBrush(QColor(11, 111, 214, 25));
            p.drawRect(rectOf(m_result.notes[size_t(m_selNote)].rect, 1));
        }
        for (const geom::DDimBox& nb : m_result.notes)
            if (nb.dangling) {   // repère introuvable : cadre rouge
                p.setPen(QPen(QColor(200, 30, 30), 1.5, Qt::DashLine));
                p.setBrush(Qt::NoBrush);
                p.drawRect(rectOf(nb.rect, 1.5));
            }
        if (!m_cutPath.empty()) {   // coupe brisée en cours
            p.setPen(QPen(QColor(224, 112, 0), 2, Qt::DashDotLine));
            for (size_t k = 0; k + 1 < m_cutPath.size(); ++k)
                p.drawLine(toScreen(m_cutPath[k].x(), m_cutPath[k].y()), toScreen(m_cutPath[k + 1].x(), m_cutPath[k + 1].y()));
            for (const QPointF& q : m_cutPath) p.drawEllipse(toScreen(q.x(), q.y()), 3, 3);
        }
        // Points accrochables : tous discrets en mode cote, celui survolé en orange, ceux choisis en bleu.
        const bool dimMode = m_mode != Mode::Select && m_mode != Mode::NoteText && m_mode != Mode::ViewProjected && m_mode != Mode::ViewFlat;
        if (dimMode && m_mode != Mode::Detail) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(11, 111, 214, 90));
            for (const geom::DSnap& sn : m_result.snaps) {
                if (!m_picks.empty() && sn.view != m_picks.front().view) continue;
                if ((m_mode == Mode::DimDiameter || m_mode == Mode::DimRadius) && sn.anchor.kind != 1) continue;
                if ((m_mode == Mode::DimParallel || (m_mode == Mode::DimEdgePoint && m_picks.empty())) && sn.anchor.kind != 2) continue;
                const QPointF q = toScreen(sn.at.x, sn.at.y);
                if (sn.anchor.kind == 2) p.drawRect(QRectF(q.x() - 2, q.y() - 2, 4, 4));   // milieu d'arête : carré
                else p.drawEllipse(q, 2.2, 2.2);
            }
        }
        if (m_hoverSnap >= 0 && m_hoverSnap < int(m_result.snaps.size())) {
            const geom::DSnap& sn = m_result.snaps[size_t(m_hoverSnap)];
            p.setPen(QPen(QColor(224, 112, 0), 2));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(toScreen(sn.at.x, sn.at.y), 6, 6);
            if (m_mode == Mode::DimParallel || (m_mode == Mode::DimEdgePoint && m_picks.empty()))
                p.drawLine(toScreen(sn.e0.x, sn.e0.y), toScreen(sn.e1.x, sn.e1.y));
        }
        p.setPen(QPen(blue, 2));
        for (const geom::DSnap& sn : m_picks) {
            p.drawEllipse(toScreen(sn.at.x, sn.at.y), 5, 5);
            if ((m_mode == Mode::DimParallel || m_mode == Mode::DimEdgePoint) && sn.anchor.kind == 2 && &sn == &m_picks.front())
                p.drawLine(toScreen(sn.e0.x, sn.e0.y), toScreen(sn.e1.x, sn.e1.y));
            else if (m_mode == Mode::DimParallel)
                p.drawLine(toScreen(sn.e0.x, sn.e0.y), toScreen(sn.e1.x, sn.e1.y));
        }
        if (m_haveDetailCenter) p.drawEllipse(toScreen(m_detailCenter.x(), m_detailCenter.y()), 4, 4);
    }
    if (m_busy) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 200));
        const QRectF box(10, 10, 220, 28);
        p.drawRoundedRect(box, 4, 4);
        p.setPen(Qt::black);
        p.drawText(box, Qt::AlignCenter, vt("Calcul des vues…"));
    }
}

void DrawingEditor::mousePress(QMouseEvent* e) {
    m_canvas->setFocus();
    const QPointF pos = e->position();
    const QPointF paper = toPaper(pos);
    if (e->button() == Qt::MiddleButton) {
        m_drag = Drag::Pan;
        m_dragScreen = pos;
        return;
    }
    if (e->button() == Qt::RightButton) {
        if (m_mode == Mode::CutPath && m_cutPath.size() >= 2) finishCutPath();
        else if (m_mode != Mode::Select) setMode(Mode::Select);
        else contextMenu(pos.toPoint());
        return;
    }
    if (e->button() != Qt::LeftButton || model().sheets.empty()) return;
    const geom::DSheet& sheet = model().sheets[size_t(m_sheet)];
    switch (m_mode) {
    case Mode::Select: {
        m_selNote = noteAt(paper);
        m_selDim = m_selNote >= 0 ? -1 : dimAt(paper);
        m_selView = m_selNote >= 0 || m_selDim >= 0 ? -1 : viewAt(paper);
        m_dragStart = paper;
        m_dragScreen = pos;
        m_dragMoved = false;
        m_drag = m_selNote >= 0 ? Drag::Note : m_selDim >= 0 ? Drag::Dim : m_selView >= 0 ? Drag::View : Drag::Pan;
        if (m_drag == Drag::Pan && m_haveResult && m_result.bom.valid && paper.x() >= m_result.bom.xmin && paper.x() <= m_result.bom.xmax &&
            paper.y() >= m_result.bom.ymin && paper.y() <= m_result.bom.ymax) {
            m_drag = Drag::Bom;   // nomenclature : déplacée par son coin bas droit
            m_bomStart = QPointF(m_result.bom.xmax, m_result.bom.ymin);
        }
        m_canvas->update();
        return;
    }
    case Mode::DimH:
    case Mode::DimV:
    case Mode::DimAligned:
    case Mode::DimParallel:
    case Mode::DimEdgePoint:
    case Mode::DimDiameter:
    case Mode::DimRadius:
    case Mode::DimAngle:
    case Mode::DimChamfer:
    case Mode::NoteBalloon:
    case Mode::NoteGdt:
    case Mode::NoteDatum:
    case Mode::NoteWeld:
    case Mode::NoteSurface: {
        const bool circle = m_mode == Mode::DimDiameter || m_mode == Mode::DimRadius;
        const bool note = m_mode == Mode::NoteBalloon || m_mode == Mode::NoteSurface || m_mode == Mode::NoteGdt ||
                          m_mode == Mode::NoteDatum || m_mode == Mode::NoteWeld;
        const size_t need = circle || note ? 1 : m_mode == Mode::DimAngle ? 3 : 2;
        if (m_picks.size() < need) {
            const bool edges = m_mode == Mode::DimParallel || (m_mode == Mode::DimEdgePoint && m_picks.empty());
            const int s = snapAt(pos, m_picks.empty() ? -1 : m_picks.front().view, circle, edges);
            if (s < 0) return;
            const geom::DSnap& sn = m_result.snaps[size_t(s)];
            for (const geom::DSnap& q : m_picks)
                if (sn.anchor.kind == q.anchor.kind && std::hypot(sn.at.x - q.at.x, sn.at.y - q.at.y) < 1e-6) return;   // même point
            if (m_mode == Mode::DimEdgePoint && m_picks.size() == 1) {   // le point ne doit pas être sur la droite de l'arête
                const geom::DSnap& q = m_picks.front();
                const double ax = q.e1.x - q.e0.x, ay = q.e1.y - q.e0.y, la = std::hypot(ax, ay);
                if (la < 1e-9 || std::abs((sn.at.x - q.at.x) * -ay + (sn.at.y - q.at.y) * ax) / la < 1e-6) {
                    m_status->setText(vt("Ce point est sur la droite de l'arête : la distance est nulle."));
                    return;
                }
            }
            if (edges && !m_picks.empty()) {   // la deuxième arête doit être parallèle à la première
                const geom::DSnap& q = m_picks.front();
                const double ax = q.e1.x - q.e0.x, ay = q.e1.y - q.e0.y, bx = sn.e1.x - sn.e0.x, by = sn.e1.y - sn.e0.y;
                const double la = std::hypot(ax, ay), lb = std::hypot(bx, by);
                if (la < 1e-9 || lb < 1e-9 || std::abs(ax * by - ay * bx) / (la * lb) > std::sin(0.5 * 3.14159265358979 / 180)) {
                    m_status->setText(vt("Ces deux arêtes ne sont pas parallèles dans cette vue."));
                    return;
                }
                const double dist = std::abs((sn.at.x - q.at.x) * -ay + (sn.at.y - q.at.y) * ax) / la;
                if (dist < 1e-6) {
                    m_status->setText(vt("Ces deux arêtes sont sur la même droite dans cette vue."));
                    return;
                }
            }
            m_picks.push_back(sn);
            updateStatus();
            m_canvas->update();
            return;
        }
        const int view = m_picks.front().view;
        const geom::DView& v = m_resultSheet.views[size_t(view)];   // centre effectif (rappel de projection compris)
        if (note) {
            geom::DNote n;
            n.kind = m_mode == Mode::NoteBalloon ? geom::DNoteKind::Balloon
                     : m_mode == Mode::NoteGdt   ? geom::DNoteKind::Gdt
                     : m_mode == Mode::NoteDatum ? geom::DNoteKind::Datum
                     : m_mode == Mode::NoteWeld  ? geom::DNoteKind::Weld
                                                 : geom::DNoteKind::Surface;
            n.view = view;
            n.anchor = m_picks.front().anchor;
            n.leader = true;
            n.px = paper.x() - v.x;
            n.py = paper.y() - v.y;
            if (n.kind == geom::DNoteKind::Surface) {
                bool ok = false;
                const QString req = QInputDialog::getText(this, vt("État de surface"), vt("Exigence (ex. « Ra 1,6 », « Rz 6,3 ») :"),
                                                          QLineEdit::Normal, QStringLiteral("Ra 3,2"), &ok);
                if (!ok) return;
                n.text = req.trimmed().toStdString();
            }
            if (n.kind == geom::DNoteKind::Datum) {   // première lettre libre de la feuille (A, B, C…)
                std::string used;
                for (const geom::DNote& o : model().sheets[size_t(m_sheet)].notes)
                    if (o.kind == geom::DNoteKind::Datum && o.text.size() == 1) used += o.text;
                char c = 'A';
                while (c < 'Z' && used.find(c) != std::string::npos) ++c;
                n.text = std::string(1, c);
            }
            if (n.kind == geom::DNoteKind::Gdt) {
                n.symbol = m_lastGdt.symbol.empty() ? "position" : m_lastGdt.symbol;
                n.text = m_lastGdt.text.empty() ? "0,1" : m_lastGdt.text;
                n.diameter = m_lastGdt.symbol.empty() ? true : m_lastGdt.diameter;
                n.datums = m_lastGdt.datums.empty() ? "A" : m_lastGdt.datums;
                if (!noteDialog(n)) return;
                m_lastGdt = n;
            }
            if (n.kind == geom::DNoteKind::Weld) {
                n.symbol = m_lastWeld.symbol.empty() ? "fillet" : m_lastWeld.symbol;
                n.text = m_lastWeld.symbol.empty() ? "a5" : m_lastWeld.text;
                n.extra = m_lastWeld.extra;
                if (!noteDialog(n)) return;
                m_lastWeld = n;
            }
            m_picks.clear();
            edit([&](geom::DrawingModel& m) { m.sheets[size_t(m_sheet)].notes.push_back(n); }, QString());
            updateStatus();
            return;
        }
        geom::DDim d;
        switch (m_mode) {
        case Mode::DimH: d.kind = geom::DDimKind::Horizontal; break;
        case Mode::DimV: d.kind = geom::DDimKind::Vertical; break;
        case Mode::DimAligned: d.kind = geom::DDimKind::Aligned; break;
        case Mode::DimParallel: d.kind = geom::DDimKind::Parallel; break;
        case Mode::DimEdgePoint: d.kind = geom::DDimKind::EdgePoint; break;
        case Mode::DimDiameter: d.kind = geom::DDimKind::Diameter; break;
        case Mode::DimRadius: d.kind = geom::DDimKind::Radius; break;
        case Mode::DimAngle: d.kind = geom::DDimKind::Angle; break;
        default: d.kind = geom::DDimKind::Chamfer; break;
        }
        d.view = view;
        d.a = m_picks[0].anchor;
        if (!circle) d.b = m_picks[1].anchor;
        if (m_mode == Mode::DimAngle) d.c = m_picks[2].anchor;
        d.px = paper.x() - v.x;
        d.py = paper.y() - v.y;
        m_picks.clear();
        edit([&](geom::DrawingModel& m) { m.sheets[size_t(m_sheet)].dims.push_back(d); }, QString());
        updateStatus();
        return;
    }
    case Mode::NoteText: {
        bool ok = false;
        const QString t = QInputDialog::getMultiLineText(this, vt("Texte"), vt("Texte de la note :"), QString(), &ok);
        if (!ok || t.trimmed().isEmpty()) return;
        geom::DNote n;
        n.kind = geom::DNoteKind::Text;
        n.text = t.trimmed().toStdString();
        n.px = paper.x();
        n.py = paper.y();
        edit([&](geom::DrawingModel& m) { m.sheets[size_t(m_sheet)].notes.push_back(n); }, vt("Texte ajouté : double-clic pour le modifier."));
        m_selNote = int(model().sheets[size_t(m_sheet)].notes.size()) - 1;
        setMode(Mode::Select);
        return;
    }
    case Mode::ViewProjected: {
        if (!m_haveDetailCenter) {
            const int vi = viewAt(paper);
            if (vi < 0 || sheet.views[size_t(vi)].kind != geom::DViewKind::Standard || !m_result.views[size_t(vi)].ok) return;
            m_detailView = vi;
            m_haveDetailCenter = true;
            m_detailCenter = paper;
            updateStatus();
            return;
        }
        const geom::DView& par = m_resultSheet.views[size_t(m_detailView)];
        const double dx = paper.x() - par.x, dy = paper.y() - par.y;
        geom::DView v;
        v.view = geom::projectedDirection(par.view, dx, dy);
        v.parts = sheet.views[size_t(m_detailView)].parts;
        v.align = m_detailView;
        v.alignX = std::abs(dy) > std::abs(dx);
        v.x = paper.x();
        v.y = paper.y();
        edit([&](geom::DrawingModel& m) { m.sheets[size_t(m_sheet)].views.push_back(v); },
             vt("Vue projetée ajoutée (%1), alignée sur la vue %2.").arg(vt(geom::viewName(v.view))).arg(m_detailView + 1));
        m_selView = int(model().sheets[size_t(m_sheet)].views.size()) - 1;
        setMode(Mode::Select);
        return;
    }
    case Mode::ViewAux: {
        const int s = snapAt(pos, m_picks.empty() ? -1 : m_picks.front().view);
        if (s < 0) return;
        const geom::DSnap& sn = m_result.snaps[size_t(s)];
        const int vi = sn.view;
        if (sheet.views[size_t(vi)].kind == geom::DViewKind::Detail || sheet.views[size_t(vi)].kind == geom::DViewKind::Flat) return;
        if (!m_picks.empty() && std::hypot(sn.at.x - m_picks.front().at.x, sn.at.y - m_picks.front().at.y) < 1e-6) return;
        m_picks.push_back(sn);
        if (m_picks.size() < 2) {
            updateStatus();
            m_canvas->update();
            return;
        }
        const geom::DViewBox& box = m_result.views[size_t(vi)];
        geom::DView a;
        a.kind = geom::DViewKind::Auxiliary;
        a.parent = vi;
        a.auxA = {(m_picks[0].at.x - box.origin.x) / box.k, (m_picks[0].at.y - box.origin.y) / box.k};
        a.auxB = {(m_picks[1].at.x - box.origin.x) / box.k, (m_picks[1].at.y - box.origin.y) / box.k};
        // Observateur du côté extérieur de l'arête (à l'opposé du centre de la vue mère).
        const double ex = m_picks[1].at.x - m_picks[0].at.x, ey = m_picks[1].at.y - m_picks[0].at.y;
        const double mx = (m_picks[0].at.x + m_picks[1].at.x) / 2, my = (m_picks[0].at.y + m_picks[1].at.y) / 2;
        const double cx = (box.rect.xmin + box.rect.xmax) / 2, cy = (box.rect.ymin + box.rect.ymax) / 2;
        a.flip = (mx - cx) * -ey + (my - cy) * ex < 0;
        a.label = geom::nextViewLabel(model());
        const double l = std::hypot(ex, ey);
        const double side = a.flip ? -1 : 1;
        const double w = box.rect.xmax - box.rect.xmin, h = box.rect.ymax - box.rect.ymin;
        a.x = mx + (-ey / l) * side * (std::max(w, h) / 2 + 40);
        a.y = my + (ex / l) * side * (std::max(w, h) / 2 + 40);
        freeSpot(sheet, m_result.views, std::max(w, h), std::max(w, h) + 10, a.x, a.y);
        m_picks.clear();
        edit([&](geom::DrawingModel& m) { m.sheets[size_t(m_sheet)].views.push_back(a); },
             vt("Vue auxiliaire %1 ajoutée : glissez-la à sa place.").arg(QString::fromStdString(a.label)));
        m_selView = int(model().sheets[size_t(m_sheet)].views.size()) - 1;
        setMode(Mode::Select);
        return;
    }
    case Mode::CutOblique: {   // bêta 0.15 : deux points du trait incliné, dans une même vue
        int vi = m_picks.empty() ? viewAt(paper) : m_picks.front().view;
        if (vi < 0 || sheet.views[size_t(vi)].kind == geom::DViewKind::Detail || sheet.views[size_t(vi)].kind == geom::DViewKind::Flat ||
            !m_result.views[size_t(vi)].ok)
            return;
        geom::DSnap sn;
        const int s = snapAt(pos, vi);
        if (s >= 0) sn = m_result.snaps[size_t(s)];
        else {
            sn.at = {paper.x(), paper.y()};
            sn.view = vi;
        }
        if (!m_picks.empty() && std::hypot(sn.at.x - m_picks.front().at.x, sn.at.y - m_picks.front().at.y) < 0.5) return;
        m_picks.push_back(sn);
        if (m_picks.size() < 2) {
            updateStatus();
            m_canvas->update();
            return;
        }
        const geom::DViewBox& box = m_result.views[size_t(vi)];
        const geom::Vec2 a{(m_picks[0].at.x - box.origin.x) / box.k, (m_picks[0].at.y - box.origin.y) / box.k};
        const geom::Vec2 b{(m_picks[1].at.x - box.origin.x) / box.k, (m_picks[1].at.y - box.origin.y) / box.k};
        m_picks.clear();
        double ang = std::atan2(b.y - a.y, b.x - a.x) * 180 / 3.14159265358979;
        ang = std::remainder(ang, 180.0);   // trait sans sens : -90..90
        geom::DView c;
        c.kind = geom::DViewKind::Section;
        c.parent = vi;
        if (std::abs(ang) < 0.01) {          // en fait horizontal
            c.horizontal = true;
            c.cut = a.y;
        } else if (std::abs(std::abs(ang) - 90) < 0.01) {   // en fait vertical
            c.horizontal = false;
            c.cut = a.x;
        } else {
            c.angle = ang;
            c.center = a;
        }
        c.label = geom::nextViewLabel(model());
        // Place : du côté où l'on regarde (normale au trait, vers le bas pour un trait presque horizontal).
        const geom::Bounds2D& r = box.rect;
        const double t = ang * 3.14159265358979 / 180;
        const double lx = std::sin(t), ly = -std::cos(t);
        const double w = r.xmax - r.xmin, h = r.ymax - r.ymin;
        c.x = (r.xmin + r.xmax) / 2 + lx * (std::max(w, h) + 30);
        c.y = (r.ymin + r.ymax) / 2 + ly * (std::max(w, h) + 30);
        freeSpot(sheet, m_result.views, std::max(w, h), std::max(w, h) + 10, c.x, c.y);
        edit([&](geom::DrawingModel& m) { m.sheets[size_t(m_sheet)].views.push_back(c); },
             vt("Coupe %1-%1 ajoutée : glissez-la à sa place, double-clic pour la retourner.").arg(QString::fromStdString(c.label)));
        m_selView = int(model().sheets[size_t(m_sheet)].views.size()) - 1;
        setMode(Mode::Select);
        return;
    }
    case Mode::CutPath: {
        int vi = m_cutView;
        if (vi < 0) {
            vi = viewAt(paper);
            if (vi < 0 || sheet.views[size_t(vi)].kind == geom::DViewKind::Detail || sheet.views[size_t(vi)].kind == geom::DViewKind::Flat ||
                !m_result.views[size_t(vi)].ok)
                return;
        }
        QPointF q = paper;
        const int s = snapAt(pos, vi);
        if (s >= 0) q = QPointF(m_result.snaps[size_t(s)].at.x, m_result.snaps[size_t(s)].at.y);
        if (m_cutPath.empty()) {
            m_cutView = vi;
            m_cutPath.push_back(q);
        } else {
            if (m_cutPath.size() == 1) m_cutMainH = std::abs(q.x() - m_cutPath[0].x()) >= std::abs(q.y() - m_cutPath[0].y());
            // Segments alternés : sens principal, puis marche perpendiculaire, etc.
            const bool mainSeg = (m_cutPath.size() - 1) % 2 == 0;
            const QPointF prev = m_cutPath.back();
            const bool horiz = mainSeg == m_cutMainH;
            if (horiz) q.setY(prev.y());
            else q.setX(prev.x());
            if (std::hypot(q.x() - prev.x(), q.y() - prev.y()) < 0.5) return;
            m_cutPath.push_back(q);
        }
        updateStatus();
        m_canvas->update();
        return;
    }
    case Mode::ViewFlat: {
        // Pièce de tôle : celle sélectionnée dans l'arbre, la seule du document, sinon au choix.
        QStringList sheets;
        for (int i = 0; i < m_doc.count(); ++i)
            for (const geom::Feature& f : m_doc.part(i).history)
                if (f.kind == geom::FeatureKind::SheetMetal) {
                    sheets << QString::fromStdString(m_doc.part(i).name);
                    break;
                }
        if (sheets.isEmpty()) {
            QMessageBox::information(this, vt("Développé"), vt("Aucune pièce de tôle dans le document (Esquisse > Tôle)."));
            setMode(Mode::Select);
            return;
        }
        QString name = sheets.size() == 1 ? sheets.front() : QString();
        if (name.isEmpty() && m_host.selectedParts)
            for (const std::string& n : m_host.selectedParts())
                if (sheets.contains(QString::fromStdString(n))) {
                    name = QString::fromStdString(n);
                    break;
                }
        if (name.isEmpty()) {
            bool ok = false;
            name = QInputDialog::getItem(this, vt("Développé"), vt("Pièce de tôle :"), sheets, 0, false, &ok);
            if (!ok) return;
        }
        geom::DView v;
        v.kind = geom::DViewKind::Flat;
        v.parts = {name.toStdString()};
        v.x = paper.x();
        v.y = paper.y();
        edit([&](geom::DrawingModel& m) { m.sheets[size_t(m_sheet)].views.push_back(v); }, vt("Développé de « %1 » ajouté.").arg(name));
        m_selView = int(model().sheets[size_t(m_sheet)].views.size()) - 1;
        setMode(Mode::Select);
        return;
    }
    case Mode::CutHalf: {
        const int vi = viewAt(paper);
        if (vi < 0 || sheet.views[size_t(vi)].kind == geom::DViewKind::Detail || sheet.views[size_t(vi)].kind == geom::DViewKind::Flat ||
            !m_result.views[size_t(vi)].ok)
            return;
        const geom::DViewBox& box = m_result.views[size_t(vi)];
        QPointF c = paper;
        const int s = snapAt(pos, vi);
        if (s >= 0) c = QPointF(m_result.snaps[size_t(s)].at.x, m_result.snaps[size_t(s)].at.y);
        // Trait en L : du bord gauche au centre, puis vers le bas ; le quart compris entre les deux branches est enlevé.
        m_cutView = vi;
        m_cutMainH = true;
        m_cutPath = {QPointF(box.rect.xmin - 5, c.y()), c, QPointF(c.x(), box.rect.ymin - 5)};
        finishCutPath(true);   // observateur du côté de la branche verticale : quart avant gauche enlevé
        return;
    }
    case Mode::CutH:
    case Mode::CutV: {
        const int vi = viewAt(paper);
        if (vi < 0 || sheet.views[size_t(vi)].kind == geom::DViewKind::Detail || sheet.views[size_t(vi)].kind == geom::DViewKind::Flat ||
            !m_result.views[size_t(vi)].ok)
            return;
        const geom::DViewBox& box = m_result.views[size_t(vi)];
        QPointF at = paper;
        const int s = snapAt(pos, vi);
        if (s >= 0) at = QPointF(m_result.snaps[size_t(s)].at.x, m_result.snaps[size_t(s)].at.y);
        geom::DView c;
        c.kind = geom::DViewKind::Section;
        c.parent = vi;
        c.horizontal = m_mode == Mode::CutH;
        c.cut = c.horizontal ? (at.y() - box.origin.y) / box.k : (at.x() - box.origin.x) / box.k;
        c.label = geom::nextViewLabel(model());
        // Coupe horizontale : sous la vue mère ; verticale : à sa droite (à déplacer ensuite).
        const geom::Bounds2D& r = box.rect;
        c.x = c.horizontal ? (r.xmin + r.xmax) / 2 : r.xmax + (r.xmax - r.xmin) / 2 + 25;
        c.y = c.horizontal ? r.ymin - (r.ymax - r.ymin) / 2 - 30 : (r.ymin + r.ymax) / 2;
        freeSpot(sheet, m_result.views, r.xmax - r.xmin, r.ymax - r.ymin + 10, c.x, c.y);
        edit([&](geom::DrawingModel& m) { m.sheets[size_t(m_sheet)].views.push_back(c); },
             vt("Coupe %1-%1 ajoutée : glissez-la à sa place, double-clic pour la retourner.").arg(QString::fromStdString(c.label)));
        m_selView = int(model().sheets[size_t(m_sheet)].views.size()) - 1;
        setMode(Mode::Select);
        return;
    }
    case Mode::Detail: {
        if (!m_haveDetailCenter) {
            const int vi = viewAt(paper);
            if (vi < 0 || sheet.views[size_t(vi)].kind == geom::DViewKind::Detail || !m_result.views[size_t(vi)].ok) return;
            const int s = snapAt(pos, vi);
            m_detailCenter = s >= 0 ? QPointF(m_result.snaps[size_t(s)].at.x, m_result.snaps[size_t(s)].at.y) : paper;
            m_detailView = vi;
            m_haveDetailCenter = true;
            updateStatus();
            m_canvas->update();
            return;
        }
        const geom::DViewBox& box = m_result.views[size_t(m_detailView)];
        const double rPaper = std::hypot(paper.x() - m_detailCenter.x(), paper.y() - m_detailCenter.y());
        if (rPaper < 1) return;
        geom::DView d;
        d.kind = geom::DViewKind::Detail;
        d.parent = m_detailView;
        d.center = {(m_detailCenter.x() - box.origin.x) / box.k, (m_detailCenter.y() - box.origin.y) / box.k};
        d.radius = rPaper / box.k;
        d.magnify = 2;
        d.label = geom::nextViewLabel(model());
        d.x = box.rect.xmax + rPaper * d.magnify + 25;
        d.y = (box.rect.ymin + box.rect.ymax) / 2;
        freeSpot(sheet, m_result.views, 2 * rPaper * d.magnify, 2 * rPaper * d.magnify + 10, d.x, d.y);
        edit([&](geom::DrawingModel& m) { m.sheets[size_t(m_sheet)].views.push_back(d); },
             vt("Détail %1 ajouté (2:1) : double-clic pour changer l'agrandissement.").arg(QString::fromStdString(d.label)));
        m_selView = int(model().sheets[size_t(m_sheet)].views.size()) - 1;
        setMode(Mode::Select);
        return;
    }
    }
}

void DrawingEditor::mouseMove(QMouseEvent* e) {
    const QPointF pos = e->position();
    const QPointF paper = toPaper(pos);
    if (m_drag == Drag::Pan) {
        m_pan += pos - m_dragScreen;
        m_dragScreen = pos;
        m_userView = true;
        m_canvas->update();
        return;
    }
    if (m_drag == Drag::View || m_drag == Drag::Dim || m_drag == Drag::Note || m_drag == Drag::Bom) {
        if (!m_dragMoved && std::hypot(pos.x() - m_dragScreen.x(), pos.y() - m_dragScreen.y()) < 4) return;
        m_dragMoved = true;
        const QPointF d = paper - m_dragStart;
        geom::DrawingModel m = m_doc.drawing();
        geom::DSheet& s = m.sheets[size_t(m_sheet)];
        if (m_drag == Drag::View && m_selView < int(s.views.size())) {
            s.views[size_t(m_selView)].x += d.x();
            s.views[size_t(m_selView)].y += d.y();
        } else if (m_drag == Drag::Dim && m_selDim < int(s.dims.size())) {
            s.dims[size_t(m_selDim)].px += d.x();
            s.dims[size_t(m_selDim)].py += d.y();
        } else if (m_drag == Drag::Note && m_selNote < int(s.notes.size())) {
            s.notes[size_t(m_selNote)].px += d.x();
            s.notes[size_t(m_selNote)].py += d.y();
        } else if (m_drag == Drag::Bom) {
            s.bomMoved = true;
            s.bomX = m_bomStart.x() + (paper - m_dragStart).x();
            s.bomY = m_bomStart.y() + (paper - m_dragStart).y();
        }
        m_live = std::move(m);
        recompose();
        return;
    }
    // Survol.
    int snap = -1, view = -1;
    if (m_mode == Mode::Select || m_mode == Mode::ViewProjected) view = dimAt(paper) >= 0 || noteAt(paper) >= 0 ? -1 : viewAt(paper);
    else if (m_mode != Mode::NoteText && (m_mode != Mode::Detail || m_haveDetailCenter == false))
        snap = snapAt(pos, m_picks.empty() ? (m_cutView >= 0 ? m_cutView : -1) : m_picks.front().view,
                      m_mode == Mode::DimDiameter || m_mode == Mode::DimRadius,
                      m_mode == Mode::DimParallel || (m_mode == Mode::DimEdgePoint && m_picks.empty()));
    const size_t need = m_mode == Mode::DimDiameter || m_mode == Mode::DimRadius || m_mode == Mode::NoteBalloon || m_mode == Mode::NoteSurface ||
                                m_mode == Mode::NoteGdt || m_mode == Mode::NoteDatum || m_mode == Mode::NoteWeld
                            ? 1u
                        : m_mode == Mode::DimAngle ? 3u : 2u;
    if (m_picks.size() >= need) snap = -1;
    if (snap != m_hoverSnap || view != m_hoverView) {
        m_hoverSnap = snap;
        m_hoverView = view;
        m_canvas->update();
    }
}

void DrawingEditor::mouseRelease(QMouseEvent*) {
    const Drag d = m_drag;
    m_drag = Drag::None;
    if ((d == Drag::View || d == Drag::Dim || d == Drag::Note || d == Drag::Bom) && m_dragMoved && m_live) {
        geom::DrawingModel m = *m_live;
        m_live.reset();
        m_doc.checkpoint();
        m_doc.setDrawing(std::move(m));
        if (m_host.changed) m_host.changed();
        recompose();
    }
    m_dragMoved = false;
}

void DrawingEditor::mouseDouble(QMouseEvent* e) {
    if (m_mode == Mode::CutPath && e->button() == Qt::LeftButton) {
        finishCutPath();
        return;
    }
    if (m_mode != Mode::Select || e->button() != Qt::LeftButton) return;
    const QPointF paper = toPaper(e->position());
    const int n = noteAt(paper);
    if (n >= 0) {
        editNote(n);
        return;
    }
    const int d = dimAt(paper);
    if (d >= 0) {
        editDimText(d);
        return;
    }
    const int v = viewAt(paper);
    if (v >= 0) viewProperties(v);
    else sheetProperties();
}

void DrawingEditor::wheel(QWheelEvent* e) {
    const QPointF pos = e->position();
    const QPointF before = toPaper(pos);
    const double f = std::pow(1.0015, e->angleDelta().y());
    m_zoom = std::clamp(m_zoom * f, 0.2, 80.0);
    const QPointF after = toScreen(before.x(), before.y());
    m_pan += pos - after;
    m_userView = true;
    m_canvas->update();
}

void DrawingEditor::contextMenu(const QPoint& at) {
    if (model().sheets.empty()) return;
    const QPointF paper = toPaper(at);
    QMenu menu(this);
    const int n = noteAt(paper);
    const int d = n >= 0 ? -1 : dimAt(paper);
    const int v = n >= 0 || d >= 0 ? -1 : viewAt(paper);
    m_selNote = n;
    m_selDim = d;
    m_selView = v;
    m_canvas->update();
    if (n >= 0) {
        menu.addAction(vt("Modifier…"), this, [this, n] { editNote(n); });
        menu.addAction(vt("Supprimer l'annotation"), this, [this] { deleteSelection(); });
    } else if (d >= 0) {
        menu.addAction(vt("Texte et tolérance…"), this, [this, d] { editDimText(d); });
        menu.addAction(vt("Supprimer la cote"), this, [this] { deleteSelection(); });
    } else if (v >= 0) {
        menu.addAction(vt("Propriétés de la vue…"), this, [this, v] { viewProperties(v); });
        const geom::DView& view = model().sheets[size_t(m_sheet)].views[size_t(v)];
        // Rappel de projection : aligner sur une vue précédente, ou rompre l'alignement.
        if (view.align >= 0) {
            menu.addAction(vt("Rompre l'alignement"), this, [this, v] {
                edit([&](geom::DrawingModel& m) {
                    geom::DView& w = m.sheets[size_t(m_sheet)].views[size_t(v)];
                    w.x = m_resultSheet.views[size_t(v)].x;   // garde sa place actuelle
                    w.y = m_resultSheet.views[size_t(v)].y;
                    w.align = -1;
                }, QString());
            });
        } else if (v > 0) {
            QMenu* al = menu.addMenu(vt("Aligner sur"));
            for (int k = 0; k < v; ++k) {
                const QString t = viewTitle(model().sheets[size_t(m_sheet)].views[size_t(k)], k);
                al->addAction(vt("%1, même colonne").arg(t), this, [this, v, k] {
                    edit([&](geom::DrawingModel& m) {
                        geom::DView& w = m.sheets[size_t(m_sheet)].views[size_t(v)];
                        w.align = k;
                        w.alignX = true;
                    }, QString());
                });
                al->addAction(vt("%1, même rangée").arg(t), this, [this, v, k] {
                    edit([&](geom::DrawingModel& m) {
                        geom::DView& w = m.sheets[size_t(m_sheet)].views[size_t(v)];
                        w.align = k;
                        w.alignX = false;
                    }, QString());
                });
            }
        }
        if (view.kind == geom::DViewKind::Standard) {
            QAction* a = menu.addAction(vt("Cotation automatique"));
            a->setCheckable(true);
            a->setChecked(view.autoDims);
            connect(a, &QAction::toggled, this, [this, v](bool on) {
                edit([&](geom::DrawingModel& m) { m.sheets[size_t(m_sheet)].views[size_t(v)].autoDims = on; }, QString());
            });
        }
        if (view.kind == geom::DViewKind::Section)
            menu.addAction(vt("Retourner la coupe"), this, [this, v] {
                edit([&](geom::DrawingModel& m) {
                    auto& w = m.sheets[size_t(m_sheet)].views[size_t(v)];
                    w.flip = !w.flip;
                }, QString());
            });
        menu.addAction(vt("Supprimer la vue"), this, [this] { deleteSelection(); });
    } else {
        menu.addAction(vt("Propriétés de la feuille…"), this, [this] { sheetProperties(); });
        menu.addAction(vt("Ajouter une vue…"), this, [this] { addStandardView(); });
        menu.addAction(vt("Ajuster à la fenêtre"), this, [this] { fit(); });
        if (model().sheets[size_t(m_sheet)].bomMoved)
            menu.addAction(vt("Remettre la nomenclature sur le cartouche"), this, [this] {
                edit([&](geom::DrawingModel& m) { m.sheets[size_t(m_sheet)].bomMoved = false; }, QString());
            });
        menu.addSeparator();
        menu.addAction(vt("Supprimer la feuille"), this, [this] { deleteSheet(); });
    }
    menu.exec(m_canvas->mapToGlobal(at));
}

} // namespace cao::ui
