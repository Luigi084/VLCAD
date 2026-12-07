#include "ExprSpinBox.h"
#include "MainWindow.h"
#include <algorithm>
#include <memory>
#include <cmath>
#include "OcctViewport.h"
#include "SketchCanvas.h"
#include "core/TaskScheduler.h"
#include "core/Version.h"
#include "geom/Dxf.h"
#include "geom/FaceOutline.h"
#include "geom/MeshIO.h"
#include "geom/Boolean.h"
#include "geom/Hole.h"
#include "geom/DirectEdit.h"
#include "geom/Measure.h"
#include "geom/Profile.h"
#include "geom/Projection.h"
#include "geom/DisplayMesh.h"
#include "geom/Parallel.h"
#include "geom/QuoteMetrics.h"
#include "geom/SketchEdit.h"
#include "geom/Svg.h"
#include "project/Project.h"
#include "ui/AiPanel.h"

#include <QJsonArray>
#include <QJsonObject>
#include "ui/Updater.h"
#include "ui/Ribbon.h"
#include "ui/RecentDirs.h"
#include "geom/SketchSolver.h"
#include "geom/PartColors.h"
#include "geom/Contact.h"
#include "geom/EdgeFeatures.h"
#include "geom/Feature.h"
#include "core/UpdateInfo.h"
#include <QDesktopServices>
#include "QuoteDialogs.h"
#include "geom/ShapeProps.h"
#include "geom/Section.h"
#include "geom/Materials.h"
#include "geom/SketchClipboard.h"

#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <BRepBndLib.hxx>
#include <BRep_Tool.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <TopLoc_Location.hxx>
#include <gp_Pln.hxx>
#include <Standard_Failure.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <Bnd_Box.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <Standard_Version.hxx>
#include <TopoDS.hxx>

#include <QActionGroup>
#include <QApplication>
#include <QWidgetAction>
#include <QPushButton>
#include <QHeaderView>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QRadioButton>
#include <QStandardPaths>
#include <QUrl>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QCloseEvent>
#include <QFile>
#include <QSettings>
#include <QTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QPalette>
#include <QElapsedTimer>
#include <QPlainTextEdit>
#include <QColorDialog>
#include <QClipboard>
#include <QGuiApplication>
#include <QSignalBlocker>
#include <QCursor>
#include <QPainter>
#include <QPointer>
#include <QShortcut>
#include <QThreadPool>
#include <QProgressBar>
#include <QProgressDialog>
#include <QSlider>
#include <QVariantAnimation>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QStatusBar>
#include <QStyle>
#include <QToolBar>
#include <QToolButton>
#include <QScreen>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QVBoxLayout>

namespace cao::ui {

namespace {
QString num(double v, int decimals = 3) {
    QString t = QString::number(v, 'f', decimals);
    // « -0.000 » : un nombre arrondi à zéro s'affiche sans signe.
    if (t.startsWith(QLatin1Char('-')) && t.mid(1).remove(QLatin1Char('0')).remove(QLatin1Char('.')).isEmpty()) t.remove(0, 1);
    return t;
}
}

namespace {
// Nombre sans zéros inutiles : 25 ; 2.5 ; -0.125.
QString shortNum(double v) {
    QString t = num(v);
    while (t.contains(QLatin1Char('.')) && (t.endsWith(QLatin1Char('0')) || t.endsWith(QLatin1Char('.')))) t.chop(1);
    return t;
}
QString axisName(const gp_Dir& d, bool withSign);   // défini plus bas
} // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("VLCAD " VLCAD_VERSION_LABEL));
    resize(1400, 850);
    m_tariffs = quote::Tariffs::loadOrDefaults(quote::Tariffs::defaultPath());
    buildLayout();
    m_updater = new Updater(this, [this] {
        if (!maybeSave()) return false;
        m_quitting = true;   // déjà demandé : pas de seconde question à la fermeture
        return true;
    });
    buildMenus();
    buildSketchToolbar();
    buildRibbon();
    setSketching(false);
    registerCommands();
    applyTheme(true);
    m_info = new QLabel(QStringLiteral("Threads : %1  |  OpenCASCADE %2")
                            .arg(core::TaskScheduler::instance().threadCount())
                            .arg(QString::fromLatin1(OCC_VERSION_STRING_EXT)), this);
    m_busy = new QProgressBar(this);
    m_busy->setRange(0, 0);            // mode « activité » (durée inconnue)
    m_busy->setMaximumWidth(160);
    m_busy->setMaximumHeight(14);
    m_busy->setTextVisible(false);
    m_busy->hide();
    statusBar()->addPermanentWidget(m_busy);
    statusBar()->addPermanentWidget(m_info);
    log(QStringLiteral("VLCAD %1 — tapez « aide » pour la liste des commandes.").arg(QStringLiteral(VLCAD_VERSION_LABEL)));
    log(QStringLiteral("Souris (3D) : molette = zoom ; molette enfoncée, ou Alt (Option sur Mac) + clic gauche glissé = rotation ; "
                       "clic droit glissé, ou Ctrl / Maj + molette enfoncée = translation ; clic droit = menu."));

    // Projet : compteur de modifications de l'esquisse, titre « nom.vlcad* » tenu à jour.
    connect(m_canvas, &SketchCanvas::changed, this, [this] { ++m_sketchRev; });
    markSaved();
    auto* titleTimer = new QTimer(this);
    connect(titleTimer, &QTimer::timeout, this, [this] { updateTitle(); });
    titleTimer->start(400);

    // Mises à jour : vérification à chaque lancement, une fois la fenêtre affichée (après l'écran d'accueil) ;
    // une fenêtre s'ouvre seulement si une nouvelle version est publiée.
    auto* startupCheck = new QTimer(this);
    startupCheck->setInterval(500);
    connect(startupCheck, &QTimer::timeout, this, [this, startupCheck] {
        if (!isVisible()) return;
        startupCheck->stop();
        startupCheck->deleteLater();
        m_updater->checkAtStartup();
    });
    QTimer::singleShot(1000, startupCheck, qOverload<>(&QTimer::start));
}

void MainWindow::buildLayout() {
    m_viewport = new OcctViewport(this);
    m_canvas = new SketchCanvas(this);
    m_stack = new QStackedWidget(this);
    m_stack->addWidget(m_viewport);
    m_stack->addWidget(m_canvas);
    setCentralWidget(m_stack);
    connect(m_canvas, &SketchCanvas::status, this, [this](const QString& t) { if (m_sketching) statusBar()->showMessage(t); });
    connect(m_viewport, &OcctViewport::errorOccurred, this,
            [this](const QString& m) { showError(QStringLiteral("Affichage 3D"), m); });

    auto* treeDock = new QDockWidget(QStringLiteral("Pièces"), this);
    m_tree = new QTreeWidget(treeDock);
    m_tree->setHeaderHidden(true);
    m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);   // Ctrl / Maj + clic : plusieurs pièces
    m_tree->setEditTriggers(QAbstractItemView::EditKeyPressed | QAbstractItemView::SelectedClicked);
    m_tree->setToolTip(QStringLiteral("Case à cocher : afficher / masquer. F2 ou clic sur la pièce sélectionnée : renommer."));
    treeDock->setWidget(m_tree);
    addDockWidget(Qt::LeftDockWidgetArea, treeDock);

    auto* propDock = new QDockWidget(QStringLiteral("Propriétés"), this);
    m_props = new QTreeWidget(propDock);
    m_props->setColumnCount(2);
    m_props->setHeaderLabels({QStringLiteral("Propriété"), QStringLiteral("Valeur")});
    m_props->setRootIsDecorated(false);
    propDock->setWidget(m_props);
    addDockWidget(Qt::RightDockWidgetArea, propDock);

    auto* cmdDock = new QDockWidget(QStringLiteral("Commandes"), this);
    auto* box = new QWidget(cmdDock);
    auto* lay = new QVBoxLayout(box);
    lay->setContentsMargins(4, 4, 4, 4);
    m_log = new QPlainTextEdit(box);
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(1000);
    m_input = new QLineEdit(box);
    m_input->setPlaceholderText(QStringLiteral("Commande…"));
    lay->addWidget(m_log);
    lay->addWidget(m_input);
    cmdDock->setWidget(box);
    addDockWidget(Qt::BottomDockWidgetArea, cmdDock);

    connect(m_input, &QLineEdit::returnPressed, this, &MainWindow::runCommand);

    // Assistant IA : à droite, en onglet avec les propriétés ; masqué jusqu'au premier usage.
    m_aiDock = new QDockWidget(QStringLiteral("Assistant IA"), this);
    m_aiDock->setObjectName(QStringLiteral("assistantDock"));
    m_aiPanel = new AiPanel(m_doc, m_aiDock);
    {
        // IA personnalisée : nom du projet (jamais le chemin), sélection, capture de la vue, mode actif.
        AiHost host;
        host.documentName = [this] { return m_projectPath.isEmpty() ? QStringLiteral("sans titre") : QFileInfo(m_projectPath).fileName(); };
        host.documentModified = [this] { return isModified(); };
        host.activeMode = [this] { return m_sketching ? QStringLiteral("sketch") : QStringLiteral("part_design"); };
        host.capture = [this](int width) {
            if (m_sketching) return QImage();
            const QSize v = m_viewport->viewPixelSize();
            if (v.width() <= 0 || v.height() <= 0) return QImage();
            const int w = std::min(width, 1024);
            const int h = std::max(1, int(std::lround(double(w) * v.height() / v.width())));
            return m_viewport->renderImage(w, std::min(h, 1024));
        };
        host.selection = [this] {
            QJsonArray sel;
            const TopoDS_Face face = m_viewport->selectedFace();
            for (int i : selectedParts()) {
                const geom::Part& p = m_doc.part(i);
                sel.append(QJsonObject{{"ref", QStringLiteral("P%1").arg(i + 1)}, {"kind", "part"}, {"part", i + 1},
                                       {"label", QString::fromStdString(p.name)}});
                if (face.IsNull()) continue;
                TopTools_IndexedMapOfShape faces;
                TopExp::MapShapes(p.shape, TopAbs_FACE, faces);
                const int f = faces.FindIndex(face);
                if (f <= 0) continue;
                QString kind = QStringLiteral("face"), label = QStringLiteral("Face F%1").arg(f);
                try {
                    BRepAdaptor_Surface sa(face);
                    switch (sa.GetType()) {
                    case GeomAbs_Plane: kind = QStringLiteral("face/plane"); label += QStringLiteral(" plane"); break;
                    case GeomAbs_Cylinder:
                        kind = QStringLiteral("face/cylinder");
                        label += QStringLiteral(" cylindrique Ø%1").arg(QLocale().toString(2 * sa.Cylinder().Radius(), 'g', 6));
                        break;
                    case GeomAbs_Cone: kind = QStringLiteral("face/cone"); label += QStringLiteral(" conique"); break;
                    case GeomAbs_Sphere: kind = QStringLiteral("face/sphere"); label += QStringLiteral(" sphérique"); break;
                    case GeomAbs_Torus: kind = QStringLiteral("face/torus"); label += QStringLiteral(" torique"); break;
                    default: kind = QStringLiteral("face/freeform"); break;
                    }
                } catch (...) {
                }
                sel.append(QJsonObject{{"ref", QStringLiteral("P%1.F%2").arg(i + 1).arg(f)}, {"kind", kind}, {"part", i + 1}, {"face", f},
                                       {"label", label + QStringLiteral(" de « %1 »").arg(QString::fromStdString(p.name))}});
            }
            return sel;
        };
        m_aiPanel->setHost(std::move(host));
    }
    m_aiDock->setWidget(m_aiPanel);
    addDockWidget(Qt::RightDockWidgetArea, m_aiDock);
    tabifyDockWidget(propDock, m_aiDock);
    m_aiDock->hide();
    connect(m_aiPanel, &AiPanel::documentChanged, this, [this] {
        // Construction de l'assistant : sortir de l'esquisse, montrer le résultat.
        if (m_sketching) setSketching(false);
        bool wasEmpty = true;   // aucune pièce affichée avant : cadrer sur la première construction
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) wasEmpty = wasEmpty && m_tree->topLevelItem(i)->data(0, Qt::UserRole).toInt() < 0;
        syncFromDocument();
        if (wasEmpty) QTimer::singleShot(80, this, [this] { m_viewport->fitAll(); });   // après la mise en page du panneau
        updateActionStates();
    });

    // Arbre -> vue 3D + propriétés
    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* cur) {
        if (m_treeSync) return;
        const int idx = cur ? cur->data(0, Qt::UserRole).toInt() : -1;
        if (m_tree->selectedItems().size() > 1) syncViewportSelection();
        else m_viewport->select(idx);
        const auto pm = m_viewport->pickMode();
        if ((pm != OcctViewport::PickMode::Measure || m_viewport->measureSelection().empty())
            && (pm != OcctViewport::PickMode::Points || m_viewport->pointPicks().empty()))
            showProps(idx);
    });
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, [this] {
        if (!m_treeSync && m_tree->selectedItems().size() > 1) syncViewportSelection();
        updateActionStates();
    });
    // Case à cocher = visibilité ; texte modifié = renommage.
    connect(m_tree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem* item, int) {
        if (m_treeSync || !item) return;
        if (item->data(0, Qt::UserRole + 2).toInt() == 11) {   // plan de référence : visibilité, nom
            const int k = item->data(0, Qt::UserRole + 1).toInt();
            if (k < 0 || k >= int(m_doc.refPlanes().size())) return;
            const bool visible = item->checkState(0) == Qt::Checked;
            const std::string name = item->text(0).trimmed().toStdString();
            const bool rename = !name.empty() && name != m_doc.refPlanes()[size_t(k)].name;
            if (visible == m_doc.refPlanes()[size_t(k)].visible && !rename) return;
            m_doc.checkpoint();
            if (visible != m_doc.refPlanes()[size_t(k)].visible) m_doc.setRefPlaneVisible(k, visible);
            if (rename) m_doc.renameRefPlane(k, name);
            m_viewport->setRefPlanes(m_doc.refPlanes());
            m_treeSync = true;
            item->setForeground(0, m_tree->palette().color(visible ? QPalette::Active : QPalette::Disabled, QPalette::Text));
            if (!rename && name.empty()) item->setText(0, QString::fromStdString(m_doc.refPlanes()[size_t(k)].name));
            m_treeSync = false;
            return;
        }
        if (const int role = item->data(0, Qt::UserRole + 2).toInt(); role == 12 || role == 13) {   // axe, point
            const int k = item->data(0, Qt::UserRole + 1).toInt();
            const int n = role == 12 ? int(m_doc.refAxes().size()) : int(m_doc.refPoints().size());
            if (k < 0 || k >= n) return;
            const bool visible = item->checkState(0) == Qt::Checked;
            const std::string name = item->text(0).trimmed().toStdString();
            const std::string oldName = role == 12 ? m_doc.refAxes()[size_t(k)].name : m_doc.refPoints()[size_t(k)].name;
            const bool oldVisible = role == 12 ? m_doc.refAxes()[size_t(k)].visible : m_doc.refPoints()[size_t(k)].visible;
            const bool rename = !name.empty() && name != oldName;
            if (visible == oldVisible && !rename) return;
            m_doc.checkpoint();
            if (role == 12) {
                auto& a = m_doc.refAxesMut()[size_t(k)];
                a.visible = visible;
                if (rename) a.name = name;
            } else {
                auto& p = m_doc.refPointsMut()[size_t(k)];
                p.visible = visible;
                if (rename) p.name = name;
            }
            m_viewport->setRefAxesPoints(m_doc.refAxes(), m_doc.refPoints());
            m_treeSync = true;
            item->setForeground(0, m_tree->palette().color(visible ? QPalette::Active : QPalette::Disabled, QPalette::Text));
            if (name.empty()) item->setText(0, QString::fromStdString(oldName));
            m_treeSync = false;
            return;
        }
        if (item->parent()) return;   // fonctions : ni case à cocher ni renommage
        const int idx = item->data(0, Qt::UserRole).toInt();
        if (idx < 0 || idx >= m_doc.count()) return;
        const bool visible = item->checkState(0) == Qt::Checked;
        if (visible != m_doc.part(idx).visible) {
            m_doc.setVisible(idx, visible);
            m_viewport->setShapeVisible(idx, visible);
            m_treeSync = true;   // la couleur grisée signale une pièce masquée
            item->setForeground(0, m_tree->palette().color(visible ? QPalette::Active : QPalette::Disabled, QPalette::Text));
            m_treeSync = false;
        }
        const std::string name = item->text(0).trimmed().toStdString();
        if (!name.empty() && name != m_doc.part(idx).name) {
            m_doc.checkpoint();
            m_doc.rename(idx, name);
            showProps(idx);
        }
    });
    // Fonctions : double-clic = modifier ; clic droit = menu.
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (item && item->data(0, Qt::UserRole + 2).toInt() == 11) {
            startSketchOnRefPlane(item->data(0, Qt::UserRole + 1).toInt());
            return;
        }
        if (!item || !item->parent()) return;
        const int part = item->data(0, Qt::UserRole).toInt(), feat = item->data(0, Qt::UserRole + 1).toInt();
        if (item->data(0, Qt::UserRole + 2).toInt() == 2) editFeatureSketch(part, feat);
        else editFeature(part, feat);
    });
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& pos) { showTreeMenu(pos); });
    connect(m_viewport, &OcctViewport::measureSelectionChanged, this, [this] { onMeasureChanged(); });
    connect(m_viewport, &OcctViewport::pointPicksChanged, this, [this] { onPointsChanged(); });
    // Vue 3D -> arbre
    connect(m_viewport, &OcctViewport::faceClicked, this, [this](const QPoint& g) { showMiniBar(g); });
    connect(m_viewport, &OcctViewport::ctrlEdgesChanged, this, [this](int n) {
        updateActionStates();
        if (n == 0) hideMiniBar();
        else statusBar()->showMessage(QStringLiteral("%1 arête(s) sélectionnée(s) au Ctrl+clic : congé ou chanfrein dans la barre d'outils. "
                                                     "Clic simple ou Échap pour abandonner.").arg(n), 8000);
    });
    connect(m_viewport, &OcctViewport::shapePicked, this, [this](int idx) {
        hideMiniBar();
        const bool add = QApplication::keyboardModifiers() & (Qt::ControlModifier | Qt::ShiftModifier);
        if (idx >= 0 && idx < m_tree->topLevelItemCount()) {
            if (add) {   // Ctrl / Maj + clic dans la vue : ajoute ou retire la pièce de la sélection
                QTreeWidgetItem* it = m_tree->topLevelItem(idx);
                m_tree->setCurrentItem(it, 0, it->isSelected() ? QItemSelectionModel::Deselect : QItemSelectionModel::Select);
                syncViewportSelection();
            } else {
                m_tree->setCurrentItem(m_tree->topLevelItem(idx));
            }
        } else if (!add) {
            m_tree->setCurrentItem(nullptr);
            m_tree->clearSelection();
        }
    });
    connect(m_viewport, &OcctViewport::contextMenuRequested, this, [this](const QPoint& p) { showViewportMenu(p); });
    connect(m_viewport, &OcctViewport::dragMoveAxisGrabbed, this, &MainWindow::dragMoveGrabbed);
    connect(m_viewport, &OcctViewport::dragMoveFinished, this, [this](int part, const gp_Dir& d, double t) {
        ++m_moveSession;
        if (part < 0 || part >= m_doc.count()) return;
        applyPartMove(part, gp_Vec(d) * t, QStringLiteral("« %1 » déplacée de %2 mm selon %3.")
                                                .arg(QString::fromStdString(m_doc.part(part).name), num(std::abs(t)),
                                                     axisName(t < 0 ? d.Reversed() : d, true)));
    });
    connect(m_viewport, &OcctViewport::dragMovePartClicked, this, [this](int part) { startDragMove(part); });
    connect(m_viewport, &OcctViewport::dragMoveStopped, this, [this] {
        // Recalcul de la pièce : le mode reprend aussitôt ; sinon (esquisse, congé, vue éclatée…) le panneau se ferme.
        QTimer::singleShot(0, this, [this] {
            if (m_movePanel && !m_viewport->isDragMoving()) m_movePanel->close();
        });
    });
    connect(m_viewport, &OcctViewport::dragMoveEnded, this, [this] {
        ++m_moveSession;
        if (m_movePanel) m_movePanel->close();
        statusBar()->showMessage(QStringLiteral("Déplacement à la souris terminé."), 4000);
    });
    connect(m_viewport, &OcctViewport::sketchSupportPicked, this, [this](int plane, int part, const TopoDS_Face& face) {
        statusBar()->clearMessage();
        if (plane >= 100) {
            startSketchOnRefPlane(plane - 100);
            return;
        }
        if (plane >= 0) {
            startSketch(plane == 0 ? geom::SketchPlane::XY : plane == 1 ? geom::SketchPlane::XZ : geom::SketchPlane::YZ);
            return;
        }
        m_ctxFace = face;
        m_ctxFacePart = part;
        startSketchOnFace(false);
        m_ctxFace.Nullify();
        m_ctxFacePart = -1;
    });
    connect(m_viewport, &OcctViewport::sketchSupportPickCancelled, this, [this] {
        statusBar()->showMessage(QStringLiteral("Nouvelle esquisse annulée."), 4000);
    });
    // Plans de référence : désignation dans la vue.
    connect(m_viewport, &OcctViewport::refPickProgress, this, [this](int done, int total) {
        if (done < total) statusBar()->showMessage(QStringLiteral("Géométrie de référence : %1 / %2 élément(s) désigné(s). Échap : abandon.").arg(done).arg(total));
    });
    connect(m_viewport, &OcctViewport::refPickRejected, this, [this](const QString& why) {
        statusBar()->showMessage(QStringLiteral("Géométrie de référence : %1 Échap : abandon.").arg(why));
    });
    connect(m_viewport, &OcctViewport::refPickCancelled, this, [this] {
        statusBar()->showMessage(QStringLiteral("Construction de référence abandonnée."), 4000);
    });
    connect(m_viewport, &OcctViewport::refPickFinished, this, [this](const std::vector<OcctViewport::RefPick>& picks) {
        statusBar()->clearMessage();
        finishRefPlane(m_refMethod, picks);
    });
}

void MainWindow::buildMenus() {
    auto add = [this](QMenu* menu, const QString& text, const QKeySequence& key, auto fn) {
        QAction* a = menu->addAction(text);
        if (!key.isEmpty()) a->setShortcut(key);
        connect(a, &QAction::triggered, this, fn);
        return a;
    };
    // Icône du ruban attachée à l'action (aussi visible dans les menus) ; l'action est retrouvée par ce nom.
    auto ic = [this](const char* icon, QAction* a) { return setActionIcon(a, QLatin1String(icon)); };
    QMenu* file = menuBar()->addMenu(QStringLiteral("&Fichier"));
    ic("nouveau", add(file, QStringLiteral("&Nouveau projet"), QKeySequence::New, [this] { newProject(); }));
    ic("ouvrir", add(file, QStringLiteral("&Ouvrir…"), QKeySequence::Open, [this] { openFiles(); }));
    m_recentMenu = file->addMenu(QStringLiteral("Fichiers &récents"));
    connect(m_recentMenu, &QMenu::aboutToShow, this, [this] { rebuildRecentMenu(); });
    ic("enregistrer", add(file, QStringLiteral("&Enregistrer"), QKeySequence::Save, [this] { saveProject(); }));
    ic("enregistrer-sous", add(file, QStringLiteral("Enregistrer &sous…"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S), [this] { saveProjectAs(); }));
    file->addSeparator();
    ic("export-step", add(file, QStringLiteral("Exporter en &STEP…"), {}, [this] { exportAs(false); }));
    ic("export-stl", add(file, QStringLiteral("Exporter en S&TL…"), {}, [this] { exportAs(true); }));
    m_modelOnly << ic("export-image", add(file, QStringLiteral("Exporter l'&image de la vue (PNG, JPEG)…"), {}, [this] { exportImage(); }));
    file->addSeparator();
    add(file, QStringLiteral("Importer un profil &DXF et l'extruder…"), {}, [this] { importDxfExtrude(); });
    ic("contour-face-dxf", add(file, QStringLiteral("Exporter le contour de la &face sélectionnée (DXF)…"), {}, [this] { exportFaceDxf(); }));
    m_modelOnly << ic("plan-2d", add(file, QStringLiteral("Exporter les pièces en plan &2D (DXF, projection)…"), {}, [this] { projectTo2D(false); }));
    file->addSeparator();
    add(file, QStringLiteral("&Quitter"), QKeySequence::Quit, [this] { close(); });

    QMenu* create = menuBar()->addMenu(QStringLiteral("&Créer"));
    ic("boite", add(create, QStringLiteral("&Boîte…"), {}, [this] { createBox(); }));
    ic("cylindre", add(create, QStringLiteral("&Cylindre…"), {}, [this] { createCylinder(); }));
    create->addSeparator();
    {
        // Plans de référence (SolidWorks : Géométrie de référence > Plan).
        QMenu* planes = create->addMenu(QStringLiteral("&Plan de référence"));
        planes->setIcon(ribbonIcon(QStringLiteral("plan-ref")));
        m_modelOnly << ic("plan-decale", add(planes, QStringLiteral("Plan &décalé d'un plan ou d'une face…"), {}, [this] { startRefPlane(RefPlaneMethod::Offset); }));
        m_modelOnly << ic("plan-3points", add(planes, QStringLiteral("Plan par &3 points"), {}, [this] { startRefPlane(RefPlaneMethod::ThreePoints); }));
        m_modelOnly << ic("plan-milieu", add(planes, QStringLiteral("Plan &milieu de deux plans ou faces"), {}, [this] { startRefPlane(RefPlaneMethod::Mid); }));
        m_modelOnly << ic("plan-perpendiculaire", add(planes, QStringLiteral("Plan &perpendiculaire à une arête…"), {}, [this] { startRefPlane(RefPlaneMethod::NormalToEdge); }));
        m_modelOnly << ic("plan-incline", add(planes, QStringLiteral("Plan &incliné (autour d'un axe X, Y, Z)…"), {}, [this] { angledPlaneDialog(); }));
        m_modelOnly << ic("plan-incline-arete", add(planes, QStringLiteral("Plan incliné autour d'une &arête de pièce…"), {}, [this] { startRefPlane(RefPlaneMethod::Angled); }));
        add(planes, QStringLiteral("Plan perpendiculaire à un a&xe, par un point"), {}, [this] { startRefPlane(RefPlaneMethod::NormalToAxis); });
        // Axes et points de référence.
        QMenu* axes = create->addMenu(QStringLiteral("A&xe de référence"));
        axes->setIcon(ribbonIcon(QStringLiteral("axe-ref")));
        add(axes, QStringLiteral("Axe d'une arête, d'un &cylindre ou d'un cône"), {}, [this] { startRefPlane(RefPlaneMethod::AxisOfElement); });
        add(axes, QStringLiteral("Axe par &2 points"), {}, [this] { startRefPlane(RefPlaneMethod::AxisTwoPoints); });
        add(axes, QStringLiteral("Axe à l'&intersection de 2 plans"), {}, [this] { startRefPlane(RefPlaneMethod::AxisTwoPlanes); });
        QAction* axisAction = setActionIcon(new QAction(QStringLiteral("Axe de référence"), this), QStringLiteral("axe-ref"));
        axisAction->setMenu(axes);
        axisAction->setToolTip(QStringLiteral("Nouvel axe de référence : d'une arête ou d'un cylindre, par 2 points, intersection de 2 plans"));
        connect(axisAction, &QAction::triggered, this, [this] { startRefPlane(RefPlaneMethod::AxisOfElement); });
        m_modelOnly << axisAction;
        QMenu* pts = create->addMenu(QStringLiteral("P&oint de référence"));
        pts->setIcon(ribbonIcon(QStringLiteral("point-ref")));
        add(pts, QStringLiteral("Point sur un &sommet ou au point cliqué"), {}, [this] { startRefPlane(RefPlaneMethod::PointAt); });
        add(pts, QStringLiteral("&Centre d'un cercle, d'un arc ou milieu d'une arête"), {}, [this] { startRefPlane(RefPlaneMethod::PointCenterEdge); });
        add(pts, QStringLiteral("Centre d'une &face"), {}, [this] { startRefPlane(RefPlaneMethod::PointCenterFace); });
        add(pts, QStringLiteral("Point par &coordonnées…"), {}, [this] { pointCoordinatesDialog(); });
        QAction* pointAction = setActionIcon(new QAction(QStringLiteral("Point de référence"), this), QStringLiteral("point-ref"));
        pointAction->setMenu(pts);
        pointAction->setToolTip(QStringLiteral("Nouveau point de référence : sommet, centre d'un cercle, centre d'une face, coordonnées"));
        connect(pointAction, &QAction::triggered, this, [this] { startRefPlane(RefPlaneMethod::PointAt); });
        m_modelOnly << pointAction;
        QAction* refAction = setActionIcon(new QAction(QStringLiteral("Plan de référence"), this), QStringLiteral("plan-ref"));
        refAction->setMenu(planes);
        refAction->setToolTip(QStringLiteral("Nouveau plan de référence : décalé, par 3 points, milieu, perpendiculaire à une arête, incliné"));
        connect(refAction, &QAction::triggered, this, [this] { startRefPlane(RefPlaneMethod::Offset); });
        m_modelOnly << refAction;
    }

    QMenu* edit = menuBar()->addMenu(QStringLiteral("&Édition"));
    ic("annuler", add(edit, QStringLiteral("&Annuler"), QKeySequence::Undo, [this] { undoAction(); }));
    ic("retablir", add(edit, QStringLiteral("&Rétablir"), QKeySequence::Redo, [this] { redoAction(); }));
    edit->addSeparator();
    // Presse-papiers (CATIA / SolidWorks) : pièces en 3D, entités en esquisse. Les champs de texte (ligne de commande,
    // journal) gardent leur propre Ctrl+C / Ctrl+V.
    ic("copier", add(edit, QStringLiteral("&Copier"), QKeySequence::Copy, [this] { copyAction(); }))
        ->setToolTip(QStringLiteral("Copier les pièces sélectionnées (ou les entités de l'esquisse) — Ctrl+C"));
    ic("coller", add(edit, QStringLiteral("C&oller"), QKeySequence::Paste, [this] { pasteAction(); }))
        ->setToolTip(QStringLiteral("Coller : la copie arrive décalée à côté de l'original — Ctrl+V"));
    ic("tout-selectionner", add(edit, QStringLiteral("&Tout sélectionner"), QKeySequence::SelectAll, [this] { selectAllAction(); }))
        ->setToolTip(QStringLiteral("Sélectionner toutes les pièces (ou toutes les entités de l'esquisse) — Ctrl+A"));
    edit->addSeparator();
    m_modelOnly << ic("supprimer", add(edit, QStringLiteral("&Supprimer les pièces sélectionnées"), QKeySequence::Delete, [this] { deletePart(); }));

    QMenu* sk = menuBar()->addMenu(QStringLiteral("E&squisse"));
    ic("esquisse-plan", add(sk, QStringLiteral("Nouvelle esquisse — plan &Dessus / Dessous"), {}, [this] { startSketch(geom::SketchPlane::XY); }));
    ic("esquisse-nouvelle", add(sk, QStringLiteral("&Nouvelle esquisse… (cliquer un plan ou une face)"), {}, [this] {
        if (m_featEdit.part >= 0) cancelFeatureEdit();
        if (m_sketching) setSketching(false);
        if (m_hasSketch && !confirmReplaceSketch()) return;
        m_hasSketch = false;
        chooseSketchSupport();
    }));
    add(sk, QStringLiteral("Nouvelle esquisse — plan &Face / Arrière"), {}, [this] { startSketch(geom::SketchPlane::XZ); });
    add(sk, QStringLiteral("Nouvelle esquisse — plan &Gauche / Droite"), {}, [this] { startSketch(geom::SketchPlane::YZ); });
    ic("esquisse-face", add(sk, QStringLiteral("Nouvelle esquisse sur la &face sélectionnée"), {}, [this] { startSketchOnFace(false); }));
    ic("esquisse-contour", add(sk, QStringLiteral("Esquisse à partir du &contour de la face sélectionnée"), {}, [this] { startSketchOnFace(true); }));
    m_modelOnly << ic("projection", add(sk, QStringLiteral("Esquisse depuis les pièces 3D (&projection)…"), {}, [this] { projectTo2D(true); }));
    m_resumeSketchAction = add(sk, QStringLiteral("&Reprendre la dernière esquisse"), {}, [this] { resumeSketch(); });
    sk->addSeparator();
    m_sketchOnly << ic("import-dxf", add(sk, QStringLiteral("&Importer un DXF dans l'esquisse…"), {}, [this] { importDxfIntoSketch(); }));
    ic("import-svg", add(sk, QStringLiteral("Importer un &SVG (logo, découpe…)…"), {}, [this] { importSvgIntoSketch(); }));
    m_sketchOnly << ic("export-dxf", add(sk, QStringLiteral("E&xporter l'esquisse en DXF…"), {}, [this] { exportSketchDxf(); }));
    sk->addSeparator();
    m_sketchOnly << ic("extruder", add(sk, QStringLiteral("&Terminer et extruder…"), QKeySequence(Qt::CTRL | Qt::Key_Return), [this] { finishSketch(); }));
    m_sketchOnly << ic("revolution", add(sk, QStringLiteral("&Révolution autour de la ligne sélectionnée…"), {}, [this] { revolveSketch(); }));
    m_sketchOnly << ic("eclater-polylignes", add(sk, QStringLiteral("É&clater les polylignes en lignes et arcs"), {}, [this] { m_canvas->explodeSelectedPolylines(); }));
    m_sketchOnly << ic("quitter-esquisse", add(sk, QStringLiteral("&Quitter l'esquisse"), {}, [this] {
        if (m_featEdit.part >= 0) cancelFeatureEdit();
        else setSketching(false);
    }));

    QMenu* sel = menuBar()->addMenu(QStringLiteral("&Sélection"));
    auto* pickGroup = new QActionGroup(this);
    auto pick = [this, sel, pickGroup](const QString& text, OcctViewport::PickMode mode, const QKeySequence& key) {
        QAction* a = sel->addAction(text);
        a->setCheckable(true);
        if (!key.isEmpty()) a->setShortcut(key);
        pickGroup->addAction(a);
        connect(a, &QAction::toggled, this, [this, mode](bool on) {
            if (!on) return;
            if (mode != OcctViewport::PickMode::Part && m_explodeAction && m_explodeAction->isChecked())
                setExploded(false, false);   // mesures et faces travaillent sur les positions réelles
            hideMiniBar();
            m_viewport->setPickMode(mode);
            if (mode == OcctViewport::PickMode::Measure)
                statusBar()->showMessage(QStringLiteral("Mesure : cliquez un sommet, une arête ou une face, puis éventuellement un second élément. "
                                                        "Clic dans le vide = recommencer."));
            else if (mode == OcctViewport::PickMode::Points)
                statusBar()->showMessage(QStringLiteral("Distance entre 2 points : cliquez le point A puis le point B "
                                                        "(accroche aux sommets proches). Clic dans le vide = recommencer."));
            else if (mode == OcctViewport::PickMode::Face)
                statusBar()->showMessage(QStringLiteral("Sélection de faces : cliquez une face de pièce."), 6000);
            else
                statusBar()->clearMessage();
        });
        m_modelOnly << a;
        return a;
    };
    m_pickPart = pick(QStringLiteral("&Pièces entières"), OcctViewport::PickMode::Part, {});
    m_pickFace = pick(QStringLiteral("Sélectionner des &faces"), OcctViewport::PickMode::Face, {});
    m_pickMeasure = pick(QStringLiteral("&Mesure (sommets, arêtes, faces)"), OcctViewport::PickMode::Measure, QKeySequence(Qt::Key_M));
    m_pickPoints = pick(QStringLiteral("Distance entre 2 &points"), OcctViewport::PickMode::Points, QKeySequence(Qt::SHIFT | Qt::Key_M));
    m_pickPart->setChecked(true);
    setActionIcon(m_pickPart, QStringLiteral("sel-pieces"));
    setActionIcon(m_pickFace, QStringLiteral("sel-faces"));
    setActionIcon(m_pickMeasure, QStringLiteral("mesurer"));
    setActionIcon(m_pickPoints, QStringLiteral("mesurer-points"));
    QMenu* tools = menuBar()->addMenu(QStringLiteral("&Outils"));
    ic("assistant-ia", add(tools, QStringLiteral("&Assistant IA…"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I), [this] { showAssistant(); }));
    add(tools, QStringLiteral("&Réglages de l'assistant IA…"), {}, [this] { m_aiPanel->openSettings(); });
    tools->addSeparator();
    m_modelOnly << ic("mesurer", add(tools, QStringLiteral("&Mesurer"), {}, [this] { m_pickMeasure->setChecked(true); }));
    m_modelOnly << ic("cote-garder", add(tools, QStringLiteral("&Conserver la cote affichée"), QKeySequence(Qt::CTRL | Qt::Key_K), [this] {
        if (m_viewport->keepAnnotation())
            statusBar()->showMessage(QStringLiteral("Cote conservée (%1 au total).").arg(m_viewport->annotationCount()), 5000);
        else
            statusBar()->showMessage(QStringLiteral("Aucune cote à conserver : mesurez d'abord un élément."), 5000);
    }));
    m_modelOnly << ic("cotes-effacer", add(tools, QStringLiteral("&Effacer les cotes"), {}, [this] { m_viewport->clearAnnotations(); }));
    tools->addSeparator();
    QMenu* direct = tools->addMenu(QStringLiteral("É&dition directe (pièces importées)"));
    m_modelOnly << ic("trou-diametre", add(direct, QStringLiteral("Modifier le &diamètre du trou…"), QKeySequence(Qt::CTRL | Qt::Key_D), [this] { resizeHoleDialog(); }));
    m_modelOnly << ic("trou-deplacer", add(direct, QStringLiteral("Dé&placer le trou…"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M), [this] { moveHoleDialog(); }));
    m_modelOnly << ic("longueur", add(direct, QStringLiteral("Changer une &longueur (étirer / raccourcir)…"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_L), [this] { stretchDialog(); }));
    m_modelOnly << ic("arrondi-rayon", add(direct, QStringLiteral("Changer le &rayon d'un arrondi…"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R), [this] { blendRadiusDialog(); }));
    direct->addSeparator();
    ic("aide", add(direct, QStringLiteral("Comment faire ?"), {}, [this] {
        QMessageBox::information(this, QStringLiteral("Édition directe"),
            QStringLiteral("Pour modifier une pièce importée (STEP) :\n\n"
                           "1. Menu Sélection > Sélectionner des faces.\n"
                           "2. Clic droit sur la face à modifier : le menu propose ce qui s'applique à cette face.\n\n"
                           "• Face plane, ou face cylindrique d'un axe (côté cliqué) : changer une longueur. "
                           "La pièce est coupée en deux par un plan parallèle à la face, "
                           "le côté de la face est déplacé et l'écart est comblé (ou une tranche est retirée). "
                           "Trous et découpes suivent sans être déformés.\n"
                           "• Paroi d'un trou : diamètre (alésage) ou position.\n"
                           "• Arrondi (congé, angle arrondi d'une découpe) : rayon.\n\n"
                           "Chaque modification s'annule avec Ctrl+Z."));
    }));
    m_modelOnly << ic("eclater-piece", add(tools, QStringLiteral("É&clater la pièce en corps séparés"), {}, [this] { explodePart(); }));
    m_modelOnly << ic("f-conge", add(tools, QStringLiteral("Congé sur arêtes…"), {}, [this] { edgeFeatureOnSelection(false); }));
    m_modelOnly << ic("f-chanfrein", add(tools, QStringLiteral("Chanfrein sur arêtes…"), {}, [this] { edgeFeatureOnSelection(true); }));
    tools->addSeparator();
    m_modelOnly << ic("materiau", add(tools, QStringLiteral("&Matériau de la pièce…"), {}, [this] { materialDialog(currentPart()); }));
    m_modelOnly << ic("masse", add(tools, QStringLiteral("Masse des pièces…"), {}, [this] { massDialog(); }));
    m_modelOnly << ic("deplacer", add(tools, QStringLiteral("&Déplacer une pièce à la souris"), QKeySequence(Qt::Key_G), [this] {
        startDragMove(currentPart());
    }));

    QMenu* quoteMenu = menuBar()->addMenu(QStringLiteral("&Devis"));
    m_modelOnly << ic("devis", add(quoteMenu, QStringLiteral("&Nouveau devis…"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_D), [this] { openQuote(); }));
    ic("tarifs", add(quoteMenu, QStringLiteral("&Tarifs et matériaux…"), {}, [this] { editTariffs(); }));
    ic("dossier", add(quoteMenu, QStringLiteral("&Dossier des devis enregistrés"), {}, [this] {
        const QString dir = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("devis"));
        QDir().mkpath(dir);
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    }));

    // Mode : passer de la 3D à l'esquisse et inversement, sans perdre l'esquisse (boutons du ruban).
    auto* modeGroup = new QActionGroup(this);
    m_mode3D = setActionIcon(new QAction(QStringLiteral("3D"), this), QStringLiteral("mode-3d"));
    m_modeSketch = setActionIcon(new QAction(QStringLiteral("Esquisse"), this), QStringLiteral("mode-esquisse"));
    for (QAction* a : {m_mode3D, m_modeSketch}) { a->setCheckable(true); modeGroup->addAction(a); }
    m_mode3D->setChecked(true);
    m_mode3D->setToolTip(QStringLiteral("Vue 3D (F3). L'esquisse en cours reste affichée en bleu à sa place."));
    m_modeSketch->setToolTip(QStringLiteral("Revenir à l'esquisse en cours, ou en commencer une sur le plan Dessus (F3)."));
    connect(m_mode3D, &QAction::triggered, this, [this] { if (m_sketching) toggleSketch3D(); });
    connect(m_modeSketch, &QAction::triggered, this, [this] { if (!m_sketching) toggleSketch3D(); });
    m_explodeAction = setActionIcon(new QAction(QStringLiteral("Vue éclatée"), this), QStringLiteral("vue-eclatee"));
    addAction(m_explodeAction);
    m_explodeAction->setCheckable(true);
    m_explodeAction->setShortcut(QKeySequence(Qt::Key_F4));
    m_explodeAction->setToolTip(QStringLiteral("Écarter les pièces en gardant leur alignement, puis les remettre en place (F4). "
                                               "Affichage seulement : les pièces ne sont pas déplacées dans le document."));
    connect(m_explodeAction, &QAction::toggled, this, [this](bool on) {
        if (on && m_viewport->pickMode() != OcctViewport::PickMode::Part) m_pickPart->setChecked(true);
        setExploded(on);
    });
    m_modelOnly << m_explodeAction;
    m_explodeSlider = new QSlider(Qt::Horizontal);
    m_explodeSlider->setRange(0, 100);
    m_explodeSlider->setValue(35);
    m_explodeSlider->setFixedWidth(110);
    m_explodeSlider->setToolTip(QStringLiteral("Écartement de la vue éclatée"));
    connect(m_explodeSlider, &QSlider::valueChanged, this, [this] {
        if (m_explodeAction->isChecked()) setExploded(true, false);   // réglage en direct
    });

    QMenu* view = menuBar()->addMenu(QStringLiteral("&Vue"));
    add(view, QStringLiteral("Basculer 3D / esquisse"), QKeySequence(Qt::Key_F3), [this] { toggleSketch3D(); });
    view->addSeparator();
    ic("ajuster", add(view, QStringLiteral("&Ajuster à l'écran"), QKeySequence(Qt::Key_F), [this] { if (m_sketching) m_canvas->fitView(); else m_viewport->fitAll(); }));
    ic("vue-iso", add(view, QStringLiteral("&Isométrique"), {}, [this] { m_viewport->setStdView(OcctViewport::StdView::Iso); }));
    ic("vue-face", add(view, QStringLiteral("&Face"), {}, [this] { m_viewport->setStdView(OcctViewport::StdView::Front); }));
    ic("vue-dessus", add(view, QStringLiteral("&Dessus"), {}, [this] { m_viewport->setStdView(OcctViewport::StdView::Top); }));
    ic("vue-droite", add(view, QStringLiteral("D&roite"), {}, [this] { m_viewport->setStdView(OcctViewport::StdView::Right); }));
    view->addSeparator();
    {
        // Plans de référence et origine (demande de Vincent), état mémorisé.
        QAction* planes = ic("plans", add(view, QStringLiteral("&Plans et origine"), {}, [] {}));
        planes->setCheckable(true);
        planes->setToolTip(QStringLiteral("Affiche les plans Face / Arrière, Dessus / Dessous, Gauche / Droite et l'origine (axes en pointillés)."));
        planes->setChecked(QSettings().value(QStringLiteral("view/planes"), true).toBool());
        connect(planes, &QAction::toggled, this, [this](bool on) {
            m_viewport->setShowPlanes(on);
            QSettings().setValue(QStringLiteral("view/planes"), on);
        });
        QTimer::singleShot(0, this, [this, planes] { m_viewport->setShowPlanes(planes->isChecked()); });
    }
    view->addSeparator();
    {
        // Affichage façon SolidWorks (réunion du 03/12) : styles, perspective, fond, orientation, coupe.
        QMenu* styles = view->addMenu(QStringLiteral("&Style d'affichage"));
        auto* group = new QActionGroup(this);
        using DS = OcctViewport::DisplayStyle;
        const struct { const char* text; DS style; const char* key; } defs[] = {
            {"Ombré avec arêtes", DS::ShadedEdges, "shaded-edges"},
            {"Ombré", DS::Shaded, "shaded"},
            {"Lignes cachées supprimées", DS::HiddenRemoved, "hidden-removed"},
            {"Lignes cachées apparentes", DS::HiddenVisible, "hidden-visible"},
            {"Filaire (toutes les arêtes)", DS::Wireframe, "wireframe"},
        };
        const QString saved = QSettings().value(QStringLiteral("view/style"), QStringLiteral("shaded-edges")).toString();
        for (const auto& d : defs) {
            QAction* a = styles->addAction(QString::fromUtf8(d.text));
            a->setCheckable(true);
            group->addAction(a);
            const DS style = d.style;
            const QString key = QString::fromLatin1(d.key);
            connect(a, &QAction::triggered, this, [this, style, key] {
                m_viewport->setDisplayStyle(style);
                QSettings().setValue(QStringLiteral("view/style"), key);
            });
            if (key == saved) {
                a->setChecked(true);
                QTimer::singleShot(0, this, [this, style] { m_viewport->setDisplayStyle(style); });
            }
        }
        QAction* styleAction = setActionIcon(new QAction(QStringLiteral("Style d'affichage"), this), QStringLiteral("style-affichage"));
        styleAction->setMenu(styles);
        styleAction->setToolTip(QStringLiteral("Ombré avec ou sans arêtes, lignes cachées, filaire"));

        QAction* persp = ic("perspective", add(view, QStringLiteral("&Perspective"), {}, [] {}));
        persp->setCheckable(true);
        persp->setToolTip(QStringLiteral("Perspective (cochée) ou projection parallèle, comme une vue isométrique (décochée)"));
        persp->setChecked(QSettings().value(QStringLiteral("view/perspective"), false).toBool());
        connect(persp, &QAction::toggled, this, [this](bool on) {
            m_viewport->setPerspective(on);
            QSettings().setValue(QStringLiteral("view/perspective"), on);
        });
        QTimer::singleShot(0, this, [this, persp] {
            m_viewport->setPerspective(persp->isChecked());
            QSettings st;
            m_viewport->setBackground(st.value(QStringLiteral("view/bgTop"), 0xA2ADBF).toInt(),
                                      st.value(QStringLiteral("view/bgBottom"), 0x595961).toInt(),
                                      st.value(QStringLiteral("view/bgGradient"), true).toBool());
        });
        ic("fond", add(view, QStringLiteral("&Fond de la vue…"), {}, [this] { backgroundDialog(); }))
            ->setToolTip(QStringLiteral("Couleur du fond : dégradé haut / bas ou uni"));
        QAction* orient = ic("orientation", add(view, QStringLiteral("&Orientation…"), QKeySequence(Qt::Key_Space), [this] { showOrientationMenu(); }));
        orient->setToolTip(QStringLiteral("Choisir l'orientation de la vue (Espace)"));
        m_modelOnly << orient;
        m_miniBarAction = add(view, QStringLiteral("&Barre d'outils au clic sur une face"), {}, [] {});
        m_miniBarAction->setCheckable(true);
        m_miniBarAction->setChecked(QSettings().value(QStringLiteral("view/miniBar"), true).toBool());
        m_miniBarAction->setToolTip(QStringLiteral("Au clic sur une face ou une arête : icônes des fonctions possibles à côté du curseur"));
        connect(m_miniBarAction, &QAction::toggled, this, [this](bool on) {
            QSettings().setValue(QStringLiteral("view/miniBar"), on);
            if (!on) hideMiniBar();
        });
        QAction* hover = add(view, QStringLiteral("Mesure au &survol (mode Mesure)"), {}, [] {});
        hover->setCheckable(true);
        hover->setChecked(QSettings().value(QStringLiteral("view/hoverMeasure"), true).toBool());
        hover->setToolTip(QStringLiteral("En mode Mesure : longueur, diamètre, aire, courbure de l'élément survolé"));
        m_viewport->setHoverMeasure(hover->isChecked());
        QTimer::singleShot(0, this, [this] { updateActionStates(); });   // état initial (document vide)
        connect(hover, &QAction::toggled, this, [this](bool on) {
            QSettings().setValue(QStringLiteral("view/hoverMeasure"), on);
            m_viewport->setHoverMeasure(on);
        });
        view->addSeparator();
        QAction* cut = ic("coupe", add(view, QStringLiteral("Vue en &coupe…"), {}, [this] { sectionDialog(); }));
        cut->setToolTip(QStringLiteral("Couper les pièces par un plan déplaçable (Face, Dessus, Droite ou une face plane)"));
        m_modelOnly << cut;
        QAction* sprops = ic("section-props", add(view, QStringLiteral("Propriétés de la &section…"), {}, [this] { sectionPropsDialog(); }));
        sprops->setToolTip(QStringLiteral("Aire de la coupe (mm²), centre de gravité et moments quadratiques, par pièce et au total"));
        m_modelOnly << sprops;
    }

    QMenu* help = menuBar()->addMenu(QStringLiteral("&Aide"));
    help->addAction(QStringLiteral("Rechercher des &mises à jour…"), this, [this] { m_updater->check(false); });
    QAction* autoCheck = help->addAction(QStringLiteral("Vérifier les mises à jour au &démarrage"));
    autoCheck->setCheckable(true);
    autoCheck->setChecked(Updater::autoCheckEnabled());
    connect(autoCheck, &QAction::toggled, this, [](bool on) { Updater::setAutoCheckEnabled(on); });
    help->addSeparator();
    help->addAction(QStringLiteral("Site de VLCAD (téléchargements)"), this, [] {
        QDesktopServices::openUrl(QUrl(QString::fromLatin1(core::kWebsite)));
    });
    help->addAction(QStringLiteral("&À propos de VLCAD"), this, [this] {
        QMessageBox::about(this, QStringLiteral("À propos de VLCAD"),
            QStringLiteral("<b>VLCAD %1</b><br>CAO / DAO mécanique.<br><br>Un logiciel de Luigi Laplace et Vincent Belloy.<br>© 2026 Luigi Laplace<br>"
                           "<a href=\"%2\">%2</a><br><a href=\"https://github.com/%3\">github.com/%3</a><br><br>"
                           "Utilise Qt %4 (LGPL) et OpenCASCADE (LGPL 2.1 avec exception).")
                .arg(QStringLiteral(VLCAD_VERSION_LABEL), QString::fromLatin1(core::kWebsite),
                     QString::fromLatin1(core::kRepository), QString::fromLatin1(qVersion())));
    });
}

void MainWindow::registerCommands() {
    m_commands.add(QStringLiteral("aide"), QStringLiteral("Liste les commandes"),
        [this](const QStringList&) {
            QStringList lines;
            for (const QString& n : m_commands.names())
                lines << QStringLiteral("  %1 : %2").arg(n, m_commands.help(n));
            return core::CommandResult{true, lines.join('\n')};
        });
    m_commands.add(QStringLiteral("theme"), QStringLiteral("theme sombre|clair"),
        [this](const QStringList& a) {
            if (a.isEmpty() || (a[0] != "sombre" && a[0] != "clair"))
                return core::CommandResult{false, QStringLiteral("Usage : theme sombre|clair")};
            applyTheme(a[0] == "sombre");
            return core::CommandResult{true, QStringLiteral("Thème appliqué.")};
        });
    m_commands.add(QStringLiteral("threads"), QStringLiteral("threads [n] : affiche ou fixe le nombre de threads de calcul"),
        [](const QStringList& a) {
            auto& s = core::TaskScheduler::instance();
            if (!a.isEmpty()) {
                bool ok = false;
                const int n = a[0].toInt(&ok);
                if (!ok || n < 1)
                    return core::CommandResult{false, QStringLiteral("Nombre invalide.")};
                s.setThreadCount(n);
            }
            return core::CommandResult{true, QStringLiteral("Threads de calcul : %1").arg(s.threadCount())};
        });
    m_commands.add(QStringLiteral("vue"), QStringLiteral("vue iso|face|dessus|droite|ajuster"),
        [this](const QStringList& a) {
            const QString v = a.value(0);
            using V = OcctViewport::StdView;
            if (v == "iso") m_viewport->setStdView(V::Iso);
            else if (v == "face") m_viewport->setStdView(V::Front);
            else if (v == "dessus") m_viewport->setStdView(V::Top);
            else if (v == "droite") m_viewport->setStdView(V::Right);
            else if (v == "ajuster") m_viewport->fitAll();
            else return core::CommandResult{false, QStringLiteral("Usage : vue iso|face|dessus|droite|ajuster")};
            return core::CommandResult{true, QString()};
        });
    m_commands.add(QStringLiteral("ouvrir"), QStringLiteral("ouvrir <chemin> : ouvre un STEP ou un STL"),
        [this](const QStringList& a) {
            if (a.isEmpty()) return core::CommandResult{false, QStringLiteral("Usage : ouvrir <chemin>")};
            loadFile(a.join(QLatin1Char(' ')));
            return core::CommandResult{true, QString()};
        });
    m_commands.add(QStringLiteral("boite"), QStringLiteral("boite L l h : crée une boîte"),
        [this](const QStringList& a) {
            bool ok1 = false, ok2 = false, ok3 = false;
            const double x = a.value(0).toDouble(&ok1), y = a.value(1).toDouble(&ok2), z = a.value(2).toDouble(&ok3);
            if (!ok1 || !ok2 || !ok3 || x <= 0 || y <= 0 || z <= 0)
                return core::CommandResult{false, QStringLiteral("Usage : boite longueur largeur hauteur")};
            addPart(QStringLiteral("Boîte %1").arg(m_doc.count() + 1), BRepPrimAPI_MakeBox(x, y, z).Shape());
            return core::CommandResult{true, QString()};
        });
    m_commands.add(QStringLiteral("mesure"), QStringLiteral("Active la mesure (sommets, arêtes, faces)"),
        [this](const QStringList&) {
            m_pickMeasure->setChecked(true);
            return core::CommandResult{true, QString()};
        });
    m_commands.add(QStringLiteral("diametre"), QStringLiteral("diametre <d> : change le diamètre du trou sélectionné"),
        [this](const QStringList& a) {
            bool ok = false;
            const double d = a.value(0).toDouble(&ok);
            if (!ok || d <= 0) return core::CommandResult{false, QStringLiteral("Usage : diametre <nouveau diamètre en mm>")};
            resizeHoleDialog(d);
            return core::CommandResult{true, QString()};
        });
    m_commands.add(QStringLiteral("eclater"), QStringLiteral("Éclate la pièce sélectionnée en corps séparés"),
        [this](const QStringList&) { explodePart(); return core::CommandResult{true, QString()}; });
    m_commands.add(QStringLiteral("annuler"), QStringLiteral("Annule la dernière modification"),
        [this](const QStringList&) { undoAction(); return core::CommandResult{true, QString()}; });
    m_commands.add(QStringLiteral("retablir"), QStringLiteral("Rétablit la modification annulée"),
        [this](const QStringList&) { redoAction(); return core::CommandResult{true, QString()}; });
    m_commands.add(QStringLiteral("devis"), QStringLiteral("Ouvre un devis pour les pièces visibles"),
        [this](const QStringList&) { openQuote(); return core::CommandResult{true, QString()}; });
    m_commands.add(QStringLiteral("tarifs"), QStringLiteral("Ouvre les tarifs et matériaux"),
        [this](const QStringList&) { editTariffs(); return core::CommandResult{true, QString()}; });
    m_commands.add(QStringLiteral("plan2d"), QStringLiteral("Projette les pièces en 2D (esquisse ou DXF)"),
        [this](const QStringList&) { projectTo2D(true); return core::CommandResult{true, QString()}; });
    m_commands.add(QStringLiteral("version"), QStringLiteral("Affiche la version de VLCAD"),
        [](const QStringList&) {
            return core::CommandResult{true, QStringLiteral("VLCAD %1 (%2), OpenCASCADE %3, Qt %4")
                .arg(QStringLiteral(VLCAD_VERSION_LABEL), QStringLiteral(VLCAD_VERSION_STRING),
                     QStringLiteral(OCC_VERSION_STRING_EXT), QString::fromLatin1(qVersion()))};
        });
    m_commands.add(QStringLiteral("quitter"), QStringLiteral("Ferme l'application"),
        [this](const QStringList&) {
            QTimer::singleShot(0, this, [this] { close(); });
            return core::CommandResult{true, QString()};
        });
    m_commands.add(QStringLiteral("enregistrer"), QStringLiteral("Enregistre le projet (.vlcad)"),
        [this](const QStringList&) { saveProject(); return core::CommandResult{true, QString()}; });
    m_commands.add(QStringLiteral("nouveau"), QStringLiteral("Nouveau projet vide"),
        [this](const QStringList&) { newProject(); return core::CommandResult{true, QString()}; });
}

void MainWindow::runCommand() {
    const QString line = m_input->text();
    m_input->clear();
    log(QStringLiteral("> ") + line);
    const auto r = m_commands.execute(line);
    if (!r.message.isEmpty())
        log((r.ok ? QString() : QStringLiteral("Erreur : ")) + r.message);
}

void MainWindow::log(const QString& text) { m_log->appendPlainText(text); }

void MainWindow::showError(const QString& title, const QString& text) {
    log(QStringLiteral("Erreur : ") + text);
    QMessageBox::warning(this, title, text);
}

// ---------- Édition directe ----------

void MainWindow::applyPartEdit(int part, const TopoDS_Shape& result, const QString& message, const QString& featureName) {
    // Pièce avec historique : la modification directe y entre comme forme figée (non rejouable).
    std::vector<geom::Feature> h = m_doc.part(part).history;
    m_doc.checkpoint();
    m_doc.replace(part, result);
    if (!h.empty()) {
        geom::Feature f;
        f.kind = geom::FeatureKind::Frozen;
        f.name = featureName.toStdString();
        f.shape = result;
        h.push_back(std::move(f));
        m_doc.setHistory(part, std::move(h));
    }
    m_viewport->replaceShape(part, result);
    m_viewport->clearMeasureSelection();
    rebuildTree(part);
    statusBar()->showMessage(message + QStringLiteral(" (Ctrl+Z pour annuler)"), 8000);
    log(message);
}

namespace {
QDoubleSpinBox* mmSpin(QWidget* parent, double value, double lo = -100000, double hi = 100000) {
    auto* s = new ExprSpinBox(parent);
    s->setRange(lo, hi);
    s->setDecimals(3);
    s->setSuffix(QStringLiteral(" mm"));
    s->setValue(value);
    return s;
}

bool runDialog(QDialog& dlg, QFormLayout* form) {
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(bb);
    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    return dlg.exec() == QDialog::Accepted;
}

// Opérations proposées par le dialogue d'extrusion ; cutIndex : rang de l'enlèvement (-1 : aucun).
struct ExtrudeOps {
    QStringList items;
    std::vector<bool> enabled;
    int current = 0;
    int cutIndex = -1;
};

// Dialogue d'extrusion (création ou modification) : opération, puis conditions de fin des deux directions, comme
// SolidWorks (borgne, à travers tout, plan milieu, jusqu'à un plan ou une face plane, 2e direction). Remplit les
// champs d'extrusion de f ; op reçoit le rang de l'opération choisie.
bool askExtrudeFeature(QWidget* parent, const QString& title, const ExtrudeOps& ops,
                       const std::vector<UpToChoice>& choices, geom::Feature& f, int& op) {
    QDialog dlg(parent);
    dlg.setWindowTitle(title);
    auto* form = new QFormLayout(&dlg);
    auto* hint = new QLabel(QStringLiteral("Sens normal : vers l'extérieur du plan ou de la face (ajout), vers l'intérieur de la matière "
                                           "(enlèvement).\nDistances des faces : comptées le long de la normale de l'esquisse."), &dlg);
    hint->setStyleSheet(QStringLiteral("color: gray;"));
    form->addRow(hint);
    auto* opBox = new QComboBox(&dlg);
    opBox->addItems(ops.items);
    if (auto* model = qobject_cast<QStandardItemModel*>(opBox->model()))
        for (int i = 0; i < int(ops.enabled.size()) && i < opBox->count(); ++i) model->item(i)->setEnabled(ops.enabled[size_t(i)]);
    opBox->setCurrentIndex(ops.current);
    form->addRow(QStringLiteral("Opération"), opBox);

    struct SideUi {
        QGroupBox* box = nullptr;
        QFormLayout* lay = nullptr;
        QComboBox* end = nullptr;
        QDoubleSpinBox* dist = nullptr;
        QComboBox* plane = nullptr;
        QDoubleSpinBox* offset = nullptr;
        std::vector<geom::Frame3> frames;   // une par entrée de « plane »
        std::vector<QString> labels;        // nom enregistré pour chaque entrée
        std::vector<TopoDS_Shape> faces;    // face courbe de l'entrée (vide : plan)
    };
    auto makeSide = [&](const QString& name, const geom::ExtrudeSide& cur, bool first) {
        auto ui = std::make_shared<SideUi>();
        ui->box = new QGroupBox(name, &dlg);
        ui->lay = new QFormLayout(ui->box);
        ui->end = new QComboBox(ui->box);
        ui->end->addItem(QStringLiteral("Borgne (distance)"), int(geom::ExtrudeEnd::Blind));
        ui->end->addItem(QStringLiteral("À travers tout (enlèvement)"), int(geom::ExtrudeEnd::ThroughAll));
        if (first) ui->end->addItem(QStringLiteral("Plan milieu (moitié de chaque côté)"), int(geom::ExtrudeEnd::MidPlane));
        ui->end->addItem(QStringLiteral("Jusqu'à un plan ou une face"), int(geom::ExtrudeEnd::UpToPlane));
        // « Jusqu'à une face » se choisit dans la même liste que les plans.
        ui->end->setCurrentIndex(std::max(0, ui->end->findData(int(cur.end == geom::ExtrudeEnd::UpToFace ? geom::ExtrudeEnd::UpToPlane : cur.end))));
        ui->lay->addRow(QStringLiteral("Condition de fin"), ui->end);
        ui->dist = mmSpin(ui->box, cur.distance, 0.001, 100000);
        ui->lay->addRow(QStringLiteral("Distance"), ui->dist);
        ui->plane = new QComboBox(ui->box);
        if (cur.end == geom::ExtrudeEnd::UpToFace) {   // face actuelle en tête (copie enregistrée dans la fonction)
            const QString curLabel = QString::fromStdString(cur.upToLabel.empty() ? std::string("face") : cur.upToLabel);
            ui->plane->addItem(QStringLiteral("%1 (actuelle)").arg(curLabel));
            ui->frames.push_back(geom::Frame3{});
            ui->labels.push_back(curLabel);
            ui->faces.push_back(cur.upToFace);
        }
        if (cur.end == geom::ExtrudeEnd::UpToPlane) {   // plan actuel en tête (il peut ne plus exister)
            const QString curLabel = QString::fromStdString(cur.upToLabel.empty() ? std::string("plan") : cur.upToLabel);
            ui->plane->addItem(QStringLiteral("%1 (actuel)").arg(curLabel));
            ui->frames.push_back(cur.upTo);
            ui->labels.push_back(curLabel);
            ui->faces.push_back(TopoDS_Shape());
        }
        for (const UpToChoice& c : choices) {
            ui->plane->addItem(c.display);
            ui->frames.push_back(c.frame);
            ui->labels.push_back(c.label);
            ui->faces.push_back(c.face);
        }
        ui->plane->setMaximumWidth(380);
        ui->lay->addRow(QStringLiteral("Jusqu'à"), ui->plane);
        ui->offset = mmSpin(ui->box, cur.upToOffset, 0, 100000);
        ui->offset->setToolTip(QStringLiteral("L'extrusion s'arrête à cette distance avant le plan visé (sans effet pour une face courbe)."));
        ui->lay->addRow(QStringLiteral("Décalage avant le plan"), ui->offset);
        form->addRow(ui->box);
        return ui;
    };
    const std::shared_ptr<SideUi> s1 = makeSide(QStringLiteral("Direction 1"), geom::side1Of(f), true);
    auto* rev = new QCheckBox(QStringLiteral("Sens inverse"), s1->box);
    rev->setChecked(f.reverse);
    s1->lay->addRow(QString(), rev);
    auto* two = new QCheckBox(QStringLiteral("Direction 2 (de l'autre côté du plan d'esquisse)"), &dlg);
    two->setChecked(f.twoSided);
    form->addRow(two);
    const std::shared_ptr<SideUi> s2 = makeSide(QStringLiteral("Direction 2"), f.side2, false);

    auto refresh = [&, s1, s2] {
        const bool cut = ops.cutIndex >= 0 && opBox->currentIndex() == ops.cutIndex;
        for (const auto& ui : {s1, s2}) {
            if (auto* model = qobject_cast<QStandardItemModel*>(ui->end->model())) {
                const int k = ui->end->findData(int(geom::ExtrudeEnd::ThroughAll));
                model->item(k)->setEnabled(cut);
                if (!cut && ui->end->currentIndex() == k) ui->end->setCurrentIndex(0);
            }
            const auto e = static_cast<geom::ExtrudeEnd>(ui->end->currentData().toInt());
            ui->lay->setRowVisible(ui->dist, e == geom::ExtrudeEnd::Blind || e == geom::ExtrudeEnd::MidPlane);
            ui->lay->setRowVisible(ui->plane, e == geom::ExtrudeEnd::UpToPlane);
            const int pk = ui->plane->currentIndex();
            const bool curved = pk >= 0 && pk < int(ui->faces.size()) && !ui->faces[size_t(pk)].IsNull();
            ui->lay->setRowVisible(ui->offset, e == geom::ExtrudeEnd::UpToPlane && !curved);   // face courbe : sans décalage
        }
        const bool mid = static_cast<geom::ExtrudeEnd>(s1->end->currentData().toInt()) == geom::ExtrudeEnd::MidPlane;
        two->setEnabled(!mid);
        rev->setEnabled(!mid);
        s2->box->setVisible(two->isChecked() && !mid);
        dlg.adjustSize();
    };
    QObject::connect(opBox, &QComboBox::currentIndexChanged, &dlg, refresh);
    QObject::connect(s1->end, &QComboBox::currentIndexChanged, &dlg, refresh);
    QObject::connect(s2->end, &QComboBox::currentIndexChanged, &dlg, refresh);
    QObject::connect(two, &QCheckBox::toggled, &dlg, refresh);
    QObject::connect(s1->plane, &QComboBox::currentIndexChanged, &dlg, refresh);
    QObject::connect(s2->plane, &QComboBox::currentIndexChanged, &dlg, refresh);
    refresh();
    if (!runDialog(dlg, form)) return false;

    op = opBox->currentIndex();
    auto read = [](const SideUi& ui) {
        geom::ExtrudeSide sd;
        sd.end = static_cast<geom::ExtrudeEnd>(ui.end->currentData().toInt());
        sd.distance = ui.dist->value();
        sd.upToOffset = ui.offset->value();
        const int k = ui.plane->currentIndex();
        if (sd.end == geom::ExtrudeEnd::UpToPlane && k >= 0 && k < int(ui.frames.size())) {
            sd.upTo = ui.frames[size_t(k)];
            sd.upToLabel = ui.labels[size_t(k)].toStdString();
            if (!ui.faces[size_t(k)].IsNull()) {   // face courbe : jusqu'à la face (prolongée), sans décalage
                sd.end = geom::ExtrudeEnd::UpToFace;
                sd.upToFace = ui.faces[size_t(k)];
                sd.upToOffset = 0;
            }
        }
        return sd;
    };
    geom::setSide1(f, read(*s1));
    f.reverse = rev->isChecked() && f.end != geom::ExtrudeEnd::MidPlane;
    f.twoSided = two->isChecked() && f.end != geom::ExtrudeEnd::MidPlane;
    f.side2 = read(*s2);
    return true;
}

QString axisName(const gp_Dir& d, bool withSign = false) {
    auto isAlong = [&](const gp_Dir& a) { return d.IsParallel(a, 1e-9); };
    auto sign = [&](double c) { return withSign ? (c < 0 ? QStringLiteral("−") : QStringLiteral("+")) : QString(); };
    if (isAlong(gp::DX())) return sign(d.X()) + QStringLiteral("X");
    if (isAlong(gp::DY())) return sign(d.Y()) + QStringLiteral("Y");
    if (isAlong(gp::DZ())) return sign(d.Z()) + QStringLiteral("Z");
    return QStringLiteral("(%1 ; %2 ; %3)").arg(d.X(), 0, 'f', 3).arg(d.Y(), 0, 'f', 3).arg(d.Z(), 0, 'f', 3);
}
} // namespace

void MainWindow::stretchDialog() {
    const QString title = QStringLiteral("Changer une longueur");
    TopoDS_Face face;
    int part = -1;
    if (!selectedFace(face, part)) {
        QMessageBox::information(this, title, QStringLiteral("Sélectionnez d'abord la face qui doit avancer ou reculer (face plane,\n"
                                                             "ou face cylindrique d'un axe) : menu Sélection > Sélectionner des faces,\n"
                                                             "puis clic sur la face. Plus simple : clic droit sur la face > Modifier la face."));
        return;
    }
    // Point cliqué (clic droit) : pour un axe, indique l'extrémité qui s'allonge.
    const OcctViewport::ContextPick cp = m_viewport->contextPick();
    const bool fromMenu = !m_ctxFace.IsNull() && cp.hasPoint && cp.face.IsSame(face);
    const gp_Pnt pickPoint = cp.point;
    geom::StretchInfo info;
    geom::IoResult r = geom::analyseStretch(m_doc.part(part).shape, face, info, fromMenu ? &pickPoint : nullptr);
    if (!r.ok) { showError(title, QString::fromStdString(r.message)); return; }
    const gp_Dir firstDir = info.direction;

    QDialog dlg(this);
    dlg.setWindowTitle(title);
    auto* form = new QFormLayout(&dlg);
    form->addRow(QStringLiteral("Pièce"), new QLabel(QString::fromStdString(m_doc.part(part).name), &dlg));
    auto* dirLabel = new QLabel(&dlg);
    form->addRow(QStringLiteral("Direction"), dirLabel);
    QCheckBox* other = nullptr;
    if (info.alongAxis) {
        other = new QCheckBox(QStringLiteral("Allonger de l'autre côté"), &dlg);
        other->setToolTip(QStringLiteral("Par défaut, c'est l'extrémité la plus proche du point cliqué qui avance."));
        form->addRow(other);
    }
    form->addRow(QStringLiteral("Longueur actuelle"), new QLabel(QStringLiteral("%1 mm").arg(num(info.length())), &dlg));
    auto* len = mmSpin(&dlg, info.length(), 0.001, 1e6);
    form->addRow(QStringLiteral("Nouvelle longueur"), len);
    auto* delta = new QLabel(&dlg);
    auto upd = [delta, len, &info] {
        const double d = len->value() - info.length();
        delta->setText(std::abs(d) < 1e-4 ? QStringLiteral("aucune")
                       : d > 0 ? QStringLiteral("allonger de %1 mm").arg(num(d)) : QStringLiteral("raccourcir de %1 mm").arg(num(-d)));
    };
    upd();
    connect(len, &QDoubleSpinBox::valueChanged, &dlg, upd);
    form->addRow(QStringLiteral("Variation"), delta);
    auto* autoPlane = new QCheckBox(QStringLiteral("Plan de coupe automatique (évite trous et découpes)"), &dlg);
    autoPlane->setChecked(true);
    form->addRow(autoPlane);
    auto* plane = mmSpin(&dlg, 0.5 * (info.minAlong + info.maxAlong), info.minAlong, info.maxAlong);
    plane->setEnabled(false);
    connect(autoPlane, &QCheckBox::toggled, plane, [plane](bool on) { plane->setEnabled(!on); });
    form->addRow(QStringLiteral("Plan de coupe à"), plane);
    // Le plan de coupe est saisi en coordonnée du document (X, Y ou Z) quand la direction est un axe ; en interne,
    // la position est comptée le long de la direction (signe inversé pour -X, -Y, -Z).
    auto sgn = [&info] {
        const gp_Dir& d = info.direction;
        const double c = std::abs(d.X()) > 0.999999 ? d.X() : std::abs(d.Y()) > 0.999999 ? d.Y() : std::abs(d.Z()) > 0.999999 ? d.Z() : 1.0;
        return c < 0 ? -1.0 : 1.0;
    };
    auto updDir = [&] {
        dirLabel->setText(info.alongAxis
                              ? QStringLiteral("%1 (axe du cylindre, extrémité %2)").arg(axisName(info.direction, true),
                                                                                         other && other->isChecked() ? QStringLiteral("opposée au clic") : QStringLiteral("côté clic"))
                              : QStringLiteral("%1 (normale de la face choisie)").arg(axisName(info.direction)));
        const double a = sgn() * info.minAlong, b = sgn() * info.maxAlong;
        plane->setRange(std::min(a, b), std::max(a, b));
        plane->setValue(0.5 * (a + b));
        plane->setToolTip(QStringLiteral("Position du plan de coupe (coordonnée %1, entre %2 et %3 mm).\n"
                                         "Tout ce qui est au-delà (côté qui s'allonge) se déplace.")
                              .arg(axisName(info.direction), num(std::min(a, b)), num(std::max(a, b))));
    };
    updDir();
    if (other)
        connect(other, &QCheckBox::toggled, &dlg, [&](bool on) {
            const gp_Dir d = on ? firstDir.Reversed() : firstDir;
            geom::analyseStretch(m_doc.part(part).shape, face, info, nullptr, &d);
            updDir();
        });
    len->selectAll();
    if (!runDialog(dlg, form)) return;

    const double d = len->value() - info.length();
    const gp_Dir dir = info.direction;
    TopoDS_Shape result;
    double used = 0;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    r = geom::stretchPart(m_doc.part(part).shape, face, d, autoPlane->isChecked() ? std::nan("") : sgn() * plane->value(), result, &used,
                          nullptr, info.alongAxis ? &dir : nullptr);
    QApplication::restoreOverrideCursor();
    if (!r.ok) { showError(title, QString::fromStdString(r.message)); return; }
    applyPartEdit(part, result, QStringLiteral("« %1 » : longueur %2 → %3 mm selon %4 (coupe à %5 = %6 mm).")
                                    .arg(QString::fromStdString(m_doc.part(part).name), num(info.length()), num(len->value()),
                                         axisName(info.direction, info.alongAxis), axisName(info.direction), num(sgn() * used)),
                  QStringLiteral("Longueur %1 → %2 mm").arg(num(info.length(), 1), num(len->value(), 1)));
}

void MainWindow::moveHoleDialog() {
    const QString title = QStringLiteral("Déplacer le trou");
    TopoDS_Face face;
    int part = -1;
    if (!selectedFace(face, part)) {
        QMessageBox::information(this, title, QStringLiteral("Cliquez d'abord la paroi du trou :\n"
                                                             "menu Sélection > Sélectionner des faces, puis clic sur le trou."));
        return;
    }
    geom::HoleInfo h;
    geom::IoResult r = geom::analyseHole(m_doc.part(part).shape, face, h);
    if (!r.ok) { showError(title, QString::fromStdString(r.message)); return; }
    const gp_Pnt c = h.axis.Location();
    const gp_Dir ax = h.axis.Direction();

    QDialog dlg(this);
    dlg.setWindowTitle(title);
    auto* form = new QFormLayout(&dlg);
    form->addRow(QStringLiteral("Pièce"), new QLabel(QString::fromStdString(m_doc.part(part).name), &dlg));
    form->addRow(QStringLiteral("Trou"), new QLabel(QStringLiteral("Ø %1 mm, %2, axe %3").arg(num(h.diameter))
        .arg(h.through() ? QStringLiteral("débouchant") : QStringLiteral("borgne %1 mm").arg(num(h.depth)), axisName(ax)), &dlg));
    form->addRow(new QLabel(QStringLiteral("Position du centre (mm). La coordonnée le long de l'axe du trou ne change rien."), &dlg));
    auto* x = mmSpin(&dlg, c.X());
    auto* y = mmSpin(&dlg, c.Y());
    auto* z = mmSpin(&dlg, c.Z());
    // Coordonnée alignée sur l'axe du trou : sans effet, grisée.
    x->setEnabled(!ax.IsParallel(gp::DX(), 1e-9));
    y->setEnabled(!ax.IsParallel(gp::DY(), 1e-9));
    z->setEnabled(!ax.IsParallel(gp::DZ(), 1e-9));
    form->addRow(QStringLiteral("X"), x);
    form->addRow(QStringLiteral("Y"), y);
    form->addRow(QStringLiteral("Z"), z);
    if (!h.through()) form->addRow(new QLabel(QStringLiteral("Trou borgne : la profondeur est conservée, le fond devient plat."), &dlg));
    if (!runDialog(dlg, form)) return;

    const gp_Vec delta(x->value() - c.X(), y->value() - c.Y(), z->value() - c.Z());
    TopoDS_Shape result;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    r = geom::moveHole(m_doc.part(part).shape, face, delta, result);
    QApplication::restoreOverrideCursor();
    if (!r.ok) { showError(title, QString::fromStdString(r.message)); return; }
    applyPartEdit(part, result, QStringLiteral("Trou Ø %1 de « %2 » déplacé en (%3 ; %4 ; %5).")
                                    .arg(num(h.diameter), QString::fromStdString(m_doc.part(part).name),
                                         num(x->value()), num(y->value()), num(z->value())),
                  QStringLiteral("Trou Ø %1 déplacé").arg(num(h.diameter, 1)));
}

void MainWindow::blendRadiusDialog() {
    const QString title = QStringLiteral("Rayon de l'arrondi");
    TopoDS_Face face;
    int part = -1;
    if (!selectedFace(face, part)) {
        QMessageBox::information(this, title, QStringLiteral("Cliquez d'abord la face arrondie :\n"
                                                             "menu Sélection > Sélectionner des faces, puis clic sur l'arrondi."));
        return;
    }
    geom::BlendInfo b;
    geom::IoResult r = geom::analyseBlend(m_doc.part(part).shape, face, b);
    if (!r.ok) { showError(title, QString::fromStdString(r.message)); return; }
    QDialog dlg(this);
    dlg.setWindowTitle(title);
    auto* form = new QFormLayout(&dlg);
    form->addRow(QStringLiteral("Pièce"), new QLabel(QString::fromStdString(m_doc.part(part).name), &dlg));
    form->addRow(QStringLiteral("Arrondi"), new QLabel(QStringLiteral("%1, longueur %2 mm")
        .arg(b.concave ? QStringLiteral("creux (angle rentrant)") : QStringLiteral("bombé (angle sortant)"), num(b.length)), &dlg));
    form->addRow(QStringLiteral("Rayon actuel"), new QLabel(QStringLiteral("R %1 mm").arg(num(b.radius)), &dlg));
    auto* rad = mmSpin(&dlg, b.radius, 0.001, 1e5);
    rad->setPrefix(QStringLiteral("R "));
    rad->selectAll();
    form->addRow(QStringLiteral("Nouveau rayon"), rad);
    if (!runDialog(dlg, form)) return;
    TopoDS_Shape result;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    r = geom::changeBlendRadius(m_doc.part(part).shape, face, rad->value(), result);
    QApplication::restoreOverrideCursor();
    if (!r.ok) { showError(title, QString::fromStdString(r.message)); return; }
    applyPartEdit(part, result, QStringLiteral("Arrondi de « %1 » : R %2 → R %3 mm.")
                                    .arg(QString::fromStdString(m_doc.part(part).name), num(b.radius), num(rad->value())),
                  QStringLiteral("Arrondi R %1").arg(num(rad->value(), 1)));
}

void MainWindow::showViewportMenu(const QPoint& globalPos) {
    if (m_sketching) return;
    QMenu menu(this);
    // Titres de rubrique : QMenu::addSection n'affiche pas de texte avec le style Fusion.
    auto header = [this, &menu](const QString& text) {
        if (!menu.actions().isEmpty()) menu.addSeparator();
        auto* label = new QLabel(text);
        label->setStyleSheet(QStringLiteral("QLabel { font-weight: bold; padding: 5px 12px 3px 12px; color: %1; }")
                                 .arg(m_dark ? QStringLiteral("#8fb8e8") : QStringLiteral("#1f5f9e")));
        auto* a = new QWidgetAction(&menu);
        a->setDefaultWidget(label);
        menu.addAction(a);
    };
    const OcctViewport::ContextPick cp = m_viewport->contextPick();
    const int part = (cp.part >= 0 && cp.part < m_doc.count()) ? cp.part : -1;

    auto viewItems = [this](QMenu* m) {
        m->addAction(ribbonIcon(QStringLiteral("ajuster")), QStringLiteral("Ajuster à l'écran"), this, [this] { m_viewport->fitAll(); });
        QMenu* views = m->addMenu(ribbonIcon(QStringLiteral("vue-iso")), QStringLiteral("Vue"));
        views->addAction(ribbonIcon(QStringLiteral("vue-iso")), QStringLiteral("Isométrique"), this, [this] { m_viewport->setStdView(OcctViewport::StdView::Iso); });
        views->addAction(ribbonIcon(QStringLiteral("vue-face")), QStringLiteral("Face"), this, [this] { m_viewport->setStdView(OcctViewport::StdView::Front); });
        views->addAction(ribbonIcon(QStringLiteral("vue-dessus")), QStringLiteral("Dessus"), this, [this] { m_viewport->setStdView(OcctViewport::StdView::Top); });
        views->addAction(ribbonIcon(QStringLiteral("vue-droite")), QStringLiteral("Droite"), this, [this] { m_viewport->setStdView(OcctViewport::StdView::Right); });
    };
    auto showAll = [this] {
        for (int i = 0; i < m_doc.count(); ++i) setPartVisible(i, true);
    };
    bool anyHidden = false;
    for (int i = 0; i < m_doc.count(); ++i) anyHidden = anyHidden || !m_doc.part(i).visible;

    if (part < 0) {
        // Clic dans le vide.
        viewItems(&menu);
        if (anyHidden) menu.addAction(QStringLiteral("Afficher toutes les pièces"), this, showAll);
        menu.addAction(iconAction(QStringLiteral("style-affichage")));
        menu.addAction(iconAction(QStringLiteral("coupe")));
        menu.addSeparator();
        menu.addAction(m_pickPart);
        menu.addAction(m_pickFace);
        menu.addAction(m_pickMeasure);
        menu.exec(globalPos);
        return;
    }

    const TopoDS_Face face = cp.face;
    const TopoDS_Shape& shape = m_doc.part(part).shape;
    // Action portant sur la face cliquée (même en sélection de pièces).
    auto onFace = [this, face, part](void (MainWindow::*fn)()) {
        return [this, face, part, fn] {
            m_ctxFace = face;
            m_ctxFacePart = part;
            (this->*fn)();
            m_ctxFace.Nullify();
            m_ctxFacePart = -1;
        };
    };

    // ---- Arête sous le curseur (à moins de ~8 pixels) : fonctions de l'arête en tête du menu.
    if (!cp.edge.IsNull()) {
        TopLoc_Location eloc;
        double f0 = 0, f1 = 0;
        const bool exact = !BRep_Tool::Curve(cp.edge, eloc, f0, f1).IsNull();
        if (exact) {
            const geom::MeasureResult em = geom::measureOne(cp.edge);
            QString et = QString::fromStdString(em.title);
            if (const geom::MeasureItem* d = em.find(geom::MeasureKind::Diameter)) et += QStringLiteral(" — %1").arg(QString::fromStdString(geom::formatValue(*d)));
            else if (const geom::MeasureItem* l = em.find(geom::MeasureKind::Length)) et += QStringLiteral(" — %1").arg(QString::fromStdString(geom::formatValue(*l)));
            header(QStringLiteral("Arête : %1").arg(et));
            const TopoDS_Edge edge = cp.edge;
            menu.addAction(ribbonIcon(QStringLiteral("f-conge")), QStringLiteral("Congé sur cette arête…"), this,
                           [this, part, edge] { edgeFeatureDialog(part, false, nullptr, &edge); });
            menu.addAction(ribbonIcon(QStringLiteral("f-chanfrein")), QStringLiteral("Chanfrein sur cette arête…"), this,
                           [this, part, edge] { edgeFeatureDialog(part, true, nullptr, &edge); });
            menu.addAction(ribbonIcon(QStringLiteral("mesurer")), QStringLiteral("Mesurer cette arête"), this,
                           [this, em, edge, part] { showMeasure(em, edge, part); });
            const gp_Pnt at = cp.point;
            menu.addAction(ribbonIcon(QStringLiteral("plan-perpendiculaire")), QStringLiteral("Plan perpendiculaire à cette arête…"), this,
                           [this, edge, part, at] {
                               OcctViewport::RefPick p;
                               p.kind = OcctViewport::RefKind::Edge;
                               p.edge = edge;
                               p.point = at;
                               p.part = part;
                               finishRefPlane(RefPlaneMethod::NormalToEdge, {p});
                           });
            menu.addSeparator();
        }
    }

    if (!face.IsNull()) {
        // ---- Face
        bool isMesh = false, isPlane = false;
        gp_Dir normal;
        try {
            TopLoc_Location loc;
            isMesh = BRep_Tool::Surface(face, loc).IsNull();
            if (!isMesh) {
                BRepAdaptor_Surface surf(face, false);
                if (surf.GetType() == GeomAbs_Plane) {
                    isPlane = true;
                    normal = surf.Plane().Axis().Direction();
                    if (face.Orientation() == TopAbs_REVERSED) normal.Reverse();
                }
            }
        } catch (const Standard_Failure&) {}
        const geom::MeasureResult fm = geom::measureOne(face, cp.hasPoint ? std::optional<gp_Pnt>(cp.point) : std::nullopt);
        QString title = QString::fromStdString(fm.title);
        if (const geom::MeasureItem* a = fm.find(geom::MeasureKind::Area))
            title += QStringLiteral(" — %1").arg(QString::fromStdString(geom::formatValue(*a)));
        header(QStringLiteral("Face : %1").arg(title));

        menu.addAction(ribbonIcon(QStringLiteral("mesurer")), QStringLiteral("Mesurer cette face"), this,
                       [this, fm, face, part] {
                           showMeasure(fm, face, part);
                       });
        menu.addAction(QStringLiteral("Mesurer entre deux éléments (mode Mesure)"), this, [this] {
            m_pickMeasure->setChecked(true);
            statusBar()->showMessage(QStringLiteral("Mesure : cliquez un premier élément, puis un deuxième avec Ctrl."), 8000);
        });
        if (isPlane) {
            menu.addAction(ribbonIcon(QStringLiteral("vue-face")), QStringLiteral("Regarder cette face (vue normale)"), this,
                           [this, normal] { m_viewport->lookAlong(normal); });
            if (!isMesh) {
                menu.addAction(ribbonIcon(QStringLiteral("coupe")), QStringLiteral("Vue en coupe selon cette face"), this,
                               [this, face] { sectionDialog(&face); });
                menu.addAction(ribbonIcon(QStringLiteral("plan-decale")), QStringLiteral("Plan de référence décalé de cette face…"), this,
                               [this, face, part] {
                                   OcctViewport::RefPick p;
                                   p.kind = OcctViewport::RefKind::Plane;
                                   p.part = part;
                                   if (geom::planeOfFace(face, p.plane)) finishRefPlane(RefPlaneMethod::Offset, {p});
                               });
            }
        }

        if (!isMesh && isPlane) {
            // Demande de Vincent : l'esquisse sur la face directement au premier niveau du menu.
            menu.addAction(ribbonIcon(QStringLiteral("esquisse-face")), QStringLiteral("Nouvelle esquisse sur cette face"), this,
                           [this, face, part] {
                               m_ctxFace = face; m_ctxFacePart = part;
                               startSketchOnFace(false);
                               m_ctxFace.Nullify(); m_ctxFacePart = -1;
                           });
        }
        if (!isMesh) {
            QMenu* sk = menu.addMenu(ribbonIcon(QStringLiteral("esquisse-contour")), QStringLiteral("Autres esquisses"));
            sk->setEnabled(isPlane);
            if (!isPlane) sk->setTitle(QStringLiteral("Esquisse (face plane seulement)"));
            sk->addAction(ribbonIcon(QStringLiteral("esquisse-face")), QStringLiteral("Nouvelle esquisse sur cette face"), this,
                          [this, face, part] {
                              m_ctxFace = face; m_ctxFacePart = part;
                              startSketchOnFace(false);
                              m_ctxFace.Nullify(); m_ctxFacePart = -1;
                          });
            sk->addAction(ribbonIcon(QStringLiteral("esquisse-contour")), QStringLiteral("Esquisse à partir du contour de la face"), this,
                          [this, face, part] {
                              m_ctxFace = face; m_ctxFacePart = part;
                              startSketchOnFace(true);
                              m_ctxFace.Nullify(); m_ctxFacePart = -1;
                          });
            sk->addAction(ribbonIcon(QStringLiteral("contour-face-dxf")), QStringLiteral("Exporter le contour de la face (DXF)…"),
                          this, onFace(&MainWindow::exportFaceDxf));

            // ---- Édition directe
            QMenu* de = menu.addMenu(ribbonIcon(QStringLiteral("longueur")), QStringLiteral("Modifier la face"));
            geom::StretchInfo si;
            geom::HoleInfo hi;
            geom::BlendInfo bi;
            try {
                if (geom::analyseStretch(shape, face, si, cp.hasPoint ? &cp.point : nullptr).ok)
                    de->addAction(ribbonIcon(QStringLiteral("longueur")),
                                  si.alongAxis ? QStringLiteral("Longueur de l'axe (%1 mm, côté %2)…").arg(num(si.length()), axisName(si.direction, true))
                                               : QStringLiteral("Changer la longueur (%1 mm selon %2)…").arg(num(si.length()), axisName(si.direction)),
                                  this, onFace(&MainWindow::stretchDialog));
                if (geom::analyseHole(shape, face, hi).ok) {
                    de->addAction(ribbonIcon(QStringLiteral("trou-diametre")), QStringLiteral("Diamètre du trou (Ø %1)…").arg(num(hi.diameter)),
                                  this, [this, face, part] {
                                      m_ctxFace = face; m_ctxFacePart = part;
                                      resizeHoleDialog();
                                      m_ctxFace.Nullify(); m_ctxFacePart = -1;
                                  });
                    de->addAction(ribbonIcon(QStringLiteral("trou-deplacer")), QStringLiteral("Déplacer le trou…"),
                                  this, onFace(&MainWindow::moveHoleDialog));
                }
                const geom::IoResult br = geom::analyseBlend(shape, face, bi);
                if (br.ok)
                    de->addAction(ribbonIcon(QStringLiteral("arrondi-rayon")), QStringLiteral("Rayon de l'arrondi (R %1)…").arg(num(bi.radius)),
                                  this, onFace(&MainWindow::blendRadiusDialog));
                else if (br.message.find("pli") != std::string::npos)
                    de->addAction(QStringLiteral("Pli de tôlerie : rayon non modifiable pour l'instant"))->setEnabled(false);
            } catch (const Standard_Failure&) {}
            if (de->actions().isEmpty()) {
                de->addAction(QStringLiteral("Aucune modification directe pour ce type de face"))->setEnabled(false);
            }
        } else {
            menu.addAction(QStringLiteral("Maillage (STL / OBJ / 3MF) : esquisse et édition directe indisponibles"))->setEnabled(false);
        }
    }

    // ---- Pièce
    auto selectInTree = [this](int idx) {
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
            if (m_tree->topLevelItem(i)->data(0, Qt::UserRole).toInt() == idx) m_tree->setCurrentItem(m_tree->topLevelItem(i));
    };
    const QString partName = QString::fromStdString(m_doc.part(part).name);
    header(QStringLiteral("Pièce : %1").arg(partName));
    menu.addAction(ribbonIcon(QStringLiteral("sel-pieces")), QStringLiteral("Propriétés, volume et masse"), this, [this, part, selectInTree] {
        selectInTree(part);
        showProps(part);
    });
    // Déplacement (assemblage) : selon X, Y, Z ou la normale de la face cliquée, arrêt possible au contact.
    {
        bool planar = false;
        gp_Dir n;
        if (!face.IsNull()) {
            try {
                TopLoc_Location loc;
                if (!BRep_Tool::Surface(face, loc).IsNull()) {
                    BRepAdaptor_Surface surf(face, false);
                    if (surf.GetType() == GeomAbs_Plane) {
                        planar = true;
                        n = surf.Plane().Axis().Direction();
                        if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
                    }
                }
            } catch (const Standard_Failure&) {}
        }
        if (!face.IsNull() && !geom::isMeshFace(face)) {
            menu.addAction(ribbonIcon(QStringLiteral("f-conge")), QStringLiteral("Congé (arêtes de cette face pré-choisies)…"), this,
                           [this, part, face] { edgeFeatureDialog(part, false, &face); });
            menu.addAction(ribbonIcon(QStringLiteral("f-chanfrein")), QStringLiteral("Chanfrein (arêtes de cette face pré-choisies)…"), this,
                           [this, part, face] { edgeFeatureDialog(part, true, &face); });
        }
        menu.addAction(QStringLiteral("Couleur…"), this, [this, part] { colorDialog(part); });
        menu.addAction(ribbonIcon(QStringLiteral("materiau")), QStringLiteral("Matériau…"), this, [this, part] { materialDialog(part); });
        menu.addAction(ribbonIcon(QStringLiteral("deplacer")), QStringLiteral("Déplacer à la souris (flèches, accroches)"), this,
                       [this, part] { startDragMove(part); });
        menu.addAction(ribbonIcon(QStringLiteral("deplacer-distance")), QStringLiteral("Déplacer d'une distance… (axe, jusqu'au contact)"), this,
                       [this, part, planar, n] { movePartDialog(part, planar ? &n : nullptr); });
    }
    menu.addAction(QStringLiteral("Masquer"), this, [this, part] { setPartVisible(part, false); });
    menu.addAction(QStringLiteral("Isoler (masquer les autres)"), this, [this, part] {
        for (int i = 0; i < m_doc.count(); ++i) setPartVisible(i, i == part);
    });
    if (anyHidden) menu.addAction(QStringLiteral("Afficher toutes les pièces"), this, showAll);
    QAction* split = menu.addAction(ribbonIcon(QStringLiteral("eclater-piece")), QStringLiteral("Éclater en corps séparés"), this,
                                    [this, part, selectInTree] {
                                        selectInTree(part);
                                        explodePart();
                                    });
    int solids = 0;
    for (TopExp_Explorer ex(shape, TopAbs_SOLID); ex.More() && solids < 2; ex.Next()) ++solids;
    split->setEnabled(solids > 1);
    menu.addAction(ribbonIcon(QStringLiteral("supprimer")), QStringLiteral("Supprimer la pièce"), this, [this, part, selectInTree] {
        selectInTree(part);
        deletePart();
    });
    menu.addSeparator();
    viewItems(&menu);
    menu.exec(globalPos);
}


// ---------- Historique de construction ----------

QString MainWindow::nextFeatureName(int part, geom::FeatureKind kind, geom::FeatureOp op) const {
    QString base;
    switch (kind) {
    case geom::FeatureKind::Extrude: base = op == geom::FeatureOp::Cut ? QStringLiteral("Enlèvement") : QStringLiteral("Extrusion"); break;
    case geom::FeatureKind::Revolve: base = op == geom::FeatureOp::Cut ? QStringLiteral("Enlèvement tourné") : QStringLiteral("Révolution"); break;
    case geom::FeatureKind::Move: base = QStringLiteral("Déplacement"); break;
    case geom::FeatureKind::Fillet: base = QStringLiteral("Congé"); break;
    case geom::FeatureKind::Chamfer: base = QStringLiteral("Chanfrein"); break;
    default: base = QStringLiteral("Fonction"); break;
    }
    int n = 1;
    if (part >= 0 && part < m_doc.count())
        for (const geom::Feature& f : m_doc.part(part).history)
            if (QString::fromStdString(f.name).startsWith(base + QLatin1Char(' '))) ++n;
    return QStringLiteral("%1 %2").arg(base).arg(n);
}

bool MainWindow::applyHistory(int part, std::vector<geom::Feature> h, const QString& message) {
    if (part < 0 || part >= m_doc.count()) return false;
    TopoDS_Shape shape;
    size_t failed = 0;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const geom::IoResult r = geom::rebuildPart(h, shape, &failed);
    QApplication::restoreOverrideCursor();
    if (!r.ok) {
        showError(QStringLiteral("Recalcul de la pièce impossible"),
                  QStringLiteral("%1\n\nLa pièce n'a pas été modifiée.").arg(QString::fromStdString(r.message)));
        return false;
    }
    m_doc.checkpoint();
    m_doc.replace(part, shape);
    m_doc.setHistory(part, std::move(h));
    m_viewport->replaceShape(part, shape);
    m_viewport->clearMeasureSelection();
    rebuildTree(part);
    statusBar()->showMessage(message + QStringLiteral(" (Ctrl+Z pour annuler)"), 8000);
    log(message);
    return true;
}

bool MainWindow::dropFrozenAfter(int part, int feature, std::vector<geom::Feature>& h) {
    QStringList names;
    for (size_t k = size_t(feature) + 1; k < h.size(); ++k)
        if (h[k].kind == geom::FeatureKind::Frozen) names << QString::fromStdString(h[k].name);
    if (names.isEmpty()) return true;
    const auto answer = QMessageBox::question(this, QStringLiteral("Modifications directes"),
        QStringLiteral("Les modifications directes faites après « %1 » ne peuvent pas être recalculées :\n  • %2\n\n"
                       "Elles seront supprimées (les autres fonctions sont recalculées). Continuer ?")
            .arg(QString::fromStdString(h[size_t(feature)].name), names.join(QStringLiteral("\n  • "))));
    if (answer != QMessageBox::Yes) return false;
    h.erase(std::remove_if(h.begin() + feature + 1, h.end(), [](const geom::Feature& f) { return f.kind == geom::FeatureKind::Frozen; }), h.end());
    (void)part;
    return true;
}

void MainWindow::editFeature(int part, int feature) {
    if (part < 0 || part >= m_doc.count()) return;
    std::vector<geom::Feature> h = m_doc.part(part).history;
    if (feature < 0 || feature >= int(h.size())) return;
    geom::Feature& f = h[size_t(feature)];
    const QString title = QString::fromStdString(f.name);
    switch (f.kind) {
    case geom::FeatureKind::Base:
    case geom::FeatureKind::Frozen:
        QMessageBox::information(this, title, QStringLiteral("Forme figée (pièce importée ou modification directe) : elle n'a pas de "
                                                             "paramètres. Modifiez plutôt la pièce par l'édition directe (clic droit sur une face)."));
        return;
    case geom::FeatureKind::Extrude: {
        ExtrudeOps ops;
        if (feature == 0) {
            ops.items = {QStringLiteral("Nouvelle pièce (première fonction)")};
            ops.enabled = {true};
        } else {
            ops.items = {QStringLiteral("Ajouter de la matière"), QStringLiteral("Enlever de la matière")};
            ops.enabled = {true, true};
            ops.current = f.op == geom::FeatureOp::Cut ? 1 : 0;
            ops.cutIndex = 1;
        }
        // Faces planes proposées : celles de la pièce actuelle (le plan choisi est ensuite enregistré tel quel).
        int opIndex = ops.current;
        const std::vector<UpToChoice> choices = extrudePlaneChoices(part, f.frame);
        // En cas d'échec du recalcul, le dialogue revient avec les valeurs saisies.
        for (;;) {
            if (!askExtrudeFeature(this, title, ops, choices, f, opIndex)) return;
            ops.current = opIndex;
            geom::Feature probe = f;
            if (feature > 0) probe.op = opIndex == 1 ? geom::FeatureOp::Cut : geom::FeatureOp::Add;
            std::vector<geom::Feature> test = h;
            test[size_t(feature)] = probe;
            TopoDS_Shape shape;
            QApplication::setOverrideCursor(Qt::WaitCursor);
            const geom::IoResult rr = geom::rebuildPart(test, shape);
            QApplication::restoreOverrideCursor();
            if (rr.ok) break;
            showError(title, QString::fromStdString(rr.message));
        }
        if (feature > 0) {
            const geom::FeatureOp newOp = opIndex == 1 ? geom::FeatureOp::Cut : geom::FeatureOp::Add;
            // Nom automatique qui suit l'opération (« Extrusion 2 » <-> « Enlèvement 2 »).
            QString n = QString::fromStdString(f.name);
            if (newOp != f.op) {
                if (newOp == geom::FeatureOp::Cut && n.startsWith(QStringLiteral("Extrusion "))) n.replace(0, 9, QStringLiteral("Enlèvement"));
                else if (newOp == geom::FeatureOp::Add && n.startsWith(QStringLiteral("Enlèvement "))) n.replace(0, 10, QStringLiteral("Extrusion"));
                f.name = n.toStdString();
            }
            f.op = newOp;
        }
        if (f.op != geom::FeatureOp::Cut) {   // « à travers tout » réservé aux enlèvements
            if (f.end == geom::ExtrudeEnd::ThroughAll) f.end = geom::ExtrudeEnd::Blind;
            if (f.side2.end == geom::ExtrudeEnd::ThroughAll) f.side2.end = geom::ExtrudeEnd::Blind;
        }
        break;
    }
    case geom::FeatureKind::Revolve: {
        QDialog dlg(this);
        dlg.setWindowTitle(title);
        auto* form = new QFormLayout(&dlg);
        auto* angle = new ExprSpinBox(&dlg);
        angle->setRange(0.1, 360.0);
        angle->setDecimals(2);
        angle->setValue(f.angle);
        angle->setSuffix(QStringLiteral(" °"));
        form->addRow(QStringLiteral("Angle"), angle);
        if (!runDialog(dlg, form)) return;
        f.angle = angle->value();
        break;
    }
    case geom::FeatureKind::Box: {
        QList<double> v;
        if (!askValues(title, {"Longueur (X)", "Largeur (Y)", "Hauteur (Z)"}, {f.sx, f.sy, f.sz}, v)) return;
        f.sx = v[0]; f.sy = v[1]; f.sz = v[2];
        break;
    }
    case geom::FeatureKind::Cylinder: {
        QList<double> v;
        if (!askValues(title, {"Rayon", "Hauteur"}, {f.radius, f.height}, v)) return;
        f.radius = v[0]; f.height = v[1];
        break;
    }
    case geom::FeatureKind::Move: {
        QList<double> v;
        if (!askValues(title, {"Déplacement X", "Déplacement Y", "Déplacement Z"}, {f.mx, f.my, f.mz}, v, true)) return;
        f.mx = v[0]; f.my = v[1]; f.mz = v[2];
        break;
    }
    case geom::FeatureKind::Fillet: {
        QList<double> v;
        if (!askValues(title, {"Rayon du congé"}, {f.radius}, v)) return;
        f.radius = v[0];
        break;
    }
    case geom::FeatureKind::Chamfer: {
        QList<double> v;
        if (!askValues(title, {"Distance du chanfrein"}, {f.distance}, v)) return;
        f.distance = v[0];
        break;
    }
    }
    if (!dropFrozenAfter(part, feature, h)) return;
    applyHistory(part, std::move(h), QStringLiteral("« %1 » modifiée, pièce recalculée.").arg(title));
}

void MainWindow::editFeatureSketch(int part, int feature) {
    if (part < 0 || part >= m_doc.count()) return;
    const auto& h = m_doc.part(part).history;
    if (feature < 0 || feature >= int(h.size())) return;
    const geom::Feature& f = h[size_t(feature)];
    if (f.kind != geom::FeatureKind::Extrude && f.kind != geom::FeatureKind::Revolve) return;
    if (m_featEdit.part < 0 && !confirmReplaceSketch()) return;
    m_featEdit = {part, feature};
    m_sketchFrame = f.frame;
    m_sketchLabel = QString::fromStdString(f.sketchLabel);
    m_sketchTarget = part;
    m_sketchOnFace = false;
    m_sketchPlaced = true;
    m_canvas->newSketch();
    m_canvas->setReference(geom::Drawing{});
    m_canvas->loadSketch(f.sketch);
    m_hasSketch = true;
    setSketching(true);
    const QString msg = QStringLiteral("Modification de l'esquisse de « %1 » (%2) : « Extruder » ou « Terminer » recalcule la pièce, "
                                       "« Quitter » annule.")
                            .arg(QString::fromStdString(f.name), QString::fromStdString(m_doc.part(part).name));
    statusBar()->showMessage(msg);
    log(msg);
}

void MainWindow::applyFeatureSketchEdit() {
    const FeatureEdit fe = m_featEdit;
    if (fe.part < 0 || fe.part >= m_doc.count()) { cancelFeatureEdit(); return; }
    std::vector<geom::Feature> h = m_doc.part(fe.part).history;
    if (fe.feature < 0 || fe.feature >= int(h.size())) { cancelFeatureEdit(); return; }
    geom::Feature& f = h[size_t(fe.feature)];
    f.sketch = m_canvas->drawing();
    geom::ensureIds(f.sketch);
    // Révolution : une ligne sélectionnée devient le nouvel axe.
    if (f.kind == geom::FeatureKind::Revolve) {
        const auto& sel = m_canvas->selection();
        if (sel.size() == 1 && sel[0] >= 0 && sel[0] < int(f.sketch.entities.size()) &&
            f.sketch.entities[size_t(sel[0])].kind == geom::EntityKind::Line)
            f.axisId = f.sketch.entities[size_t(sel[0])].id;
    }
    const QString name = QString::fromStdString(f.name);
    if (!dropFrozenAfter(fe.part, fe.feature, h)) return;
    if (!applyHistory(fe.part, std::move(h), QStringLiteral("Esquisse de « %1 » modifiée, pièce recalculée.").arg(name))) return;   // on reste dans l'esquisse
    m_featEdit = {};
    m_canvas->newSketch();
    m_hasSketch = false;
    setSketching(false);
    m_viewport->setSketchOverlay(TopoDS_Shape());
}

void MainWindow::cancelFeatureEdit() {
    m_featEdit = {};
    m_canvas->newSketch();
    m_hasSketch = false;
    setSketching(false);
    m_viewport->setSketchOverlay(TopoDS_Shape());
    statusBar()->showMessage(QStringLiteral("Modification de l'esquisse annulée : la pièce n'a pas changé."), 6000);
}

void MainWindow::deleteFeature(int part, int feature) {
    if (part < 0 || part >= m_doc.count()) return;
    std::vector<geom::Feature> h = m_doc.part(part).history;
    if (feature < 0 || feature >= int(h.size())) return;
    if (feature == 0) {
        QMessageBox::information(this, QStringLiteral("Supprimer la fonction"),
            QStringLiteral("La première fonction crée la pièce : pour l'enlever, supprimez la pièce."));
        return;
    }
    const QString name = QString::fromStdString(h[size_t(feature)].name);
    if (QMessageBox::question(this, QStringLiteral("Supprimer la fonction"),
            QStringLiteral("Supprimer « %1 » et recalculer la pièce ?").arg(name)) != QMessageBox::Yes)
        return;
    if (!dropFrozenAfter(part, feature, h)) return;
    h.erase(h.begin() + feature);
    applyHistory(part, std::move(h), QStringLiteral("« %1 » supprimée, pièce recalculée.").arg(name));
}

void MainWindow::showTreeMenu(const QPoint& pos) {
    QTreeWidgetItem* item = m_tree->itemAt(pos);
    if (!item) return;
    if (item->data(0, Qt::UserRole + 2).toInt() == 11) {
        m_tree->setCurrentItem(item);
        refPlaneMenu(item->data(0, Qt::UserRole + 1).toInt(), m_tree->viewport()->mapToGlobal(pos));
        return;
    }
    if (const int role = item->data(0, Qt::UserRole + 2).toInt(); role == 12 || role == 13) {
        m_tree->setCurrentItem(item);
        refAxisPointMenu(role, item->data(0, Qt::UserRole + 1).toInt(), m_tree->viewport()->mapToGlobal(pos));
        return;
    }
    if (item->data(0, Qt::UserRole + 2).toInt() == 10) {
        QMenu menu(this);
        menu.addAction(ribbonIcon(QStringLiteral("plan-ref")), QStringLiteral("Nouveau plan de référence…"), this, [this] { startRefPlane(RefPlaneMethod::Offset); });
        menu.exec(m_tree->viewport()->mapToGlobal(pos));
        return;
    }
    const int part = item->data(0, Qt::UserRole).toInt();
    if (part < 0 || part >= m_doc.count()) return;
    QMenu menu(this);
    if (!item->parent()) {
        m_tree->setCurrentItem(item);
        menu.addAction(QStringLiteral("Couleur…"), this, [this, part] { colorDialog(part); });
        menu.addAction(ribbonIcon(QStringLiteral("materiau")), QStringLiteral("Matériau…"), this, [this, part] { materialDialog(part); });
        menu.addAction(ribbonIcon(QStringLiteral("deplacer")), QStringLiteral("Déplacer à la souris"), this, [this, part] { startDragMove(part); });
        menu.addAction(ribbonIcon(QStringLiteral("deplacer-distance")), QStringLiteral("Déplacer d'une distance…"), this, [this, part] { movePartDialog(part); });
        menu.addAction(QStringLiteral("Renommer"), this, [this, item] { m_tree->editItem(item, 0); });
        menu.addAction(QStringLiteral("Isoler (masquer les autres)"), this, [this, part] {
            for (int i = 0; i < m_doc.count(); ++i) setPartVisible(i, i == part);
        });
        menu.addAction(QStringLiteral("Afficher toutes les pièces"), this, [this] {
            for (int i = 0; i < m_doc.count(); ++i) setPartVisible(i, true);
        });
        menu.addAction(ribbonIcon(QStringLiteral("supprimer")), QStringLiteral("Supprimer la pièce"), this, [this] { deletePart(); });
    } else {
        const int feat = item->data(0, Qt::UserRole + 1).toInt();
        const auto& h = m_doc.part(part).history;
        if (feat < 0 || feat >= int(h.size())) return;
        const geom::Feature& f = h[size_t(feat)];
        QAction* edit = menu.addAction(QStringLiteral("Modifier « %1 »…").arg(QString::fromStdString(f.name)), this,
                                       [this, part, feat] { editFeature(part, feat); });
        edit->setEnabled(f.kind != geom::FeatureKind::Base && f.kind != geom::FeatureKind::Frozen);
        if (f.kind == geom::FeatureKind::Extrude || f.kind == geom::FeatureKind::Revolve)
            menu.addAction(ribbonIcon(QStringLiteral("mode-esquisse")), QStringLiteral("Modifier l'esquisse"), this,
                           [this, part, feat] { editFeatureSketch(part, feat); });
        menu.addSeparator();
        QAction* del = menu.addAction(ribbonIcon(QStringLiteral("supprimer")), QStringLiteral("Supprimer la fonction"), this,
                                      [this, part, feat] { deleteFeature(part, feat); });
        del->setEnabled(feat > 0);
    }
    menu.exec(m_tree->viewport()->mapToGlobal(pos));
}

void MainWindow::movePartDialog(int part, const gp_Dir* faceNormal) {
    if (part < 0 || part >= m_doc.count()) return;
    const QString partName = QString::fromStdString(m_doc.part(part).name);
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Déplacer « %1 »").arg(partName));
    auto* form = new QFormLayout(&dlg);
    auto* axis = new QComboBox(&dlg);
    axis->addItem(QStringLiteral("X"));
    axis->addItem(QStringLiteral("Y"));
    axis->addItem(QStringLiteral("Z"));
    gp_Dir normal = faceNormal ? *faceNormal : gp::DZ();
    if (faceNormal) {
        axis->addItem(QStringLiteral("Perpendiculaire à la face cliquée (%1)").arg(axisName(normal, true)));
        axis->setCurrentIndex(3);
    } else {
        axis->setCurrentIndex(2);
    }
    form->addRow(QStringLiteral("Axe"), axis);
    auto* sense = new QComboBox(&dlg);
    sense->addItem(QStringLiteral("Sens positif (+)"));
    sense->addItem(QStringLiteral("Sens négatif (−)"));
    if (faceNormal) sense->setItemText(0, QStringLiteral("Sens positif (+, vers l'extérieur de la face)"));
    form->addRow(QStringLiteral("Sens"), sense);
    auto* dist = mmSpin(&dlg, 10.0, 0.0, 1e6);
    form->addRow(QStringLiteral("Distance"), dist);
    auto* gap = mmSpin(&dlg, 0.0, 0.0, 1000);
    gap->setToolTip(QStringLiteral("Jeu laissé avec l'obstacle quand on va au contact."));
    form->addRow(QStringLiteral("Jeu au contact"), gap);
    auto* contactBtn = new QPushButton(QStringLiteral("Aller au contact"), &dlg);
    contactBtn->setToolTip(QStringLiteral("Calcule la course jusqu'à la première pièce visible rencontrée dans cette direction."));
    auto* contactInfo = new QLabel(QStringLiteral("Contact : calculé sur les pièces visibles (maillage fin, exact sur faces planes)."), &dlg);
    contactInfo->setWordWrap(true);
    form->addRow(contactBtn);
    form->addRow(contactInfo);
    auto direction = [axis, sense, normal]() {
        gp_Dir d = axis->currentIndex() == 0 ? gp::DX() : axis->currentIndex() == 1 ? gp::DY() : axis->currentIndex() == 2 ? gp::DZ() : normal;
        if (sense->currentIndex() == 1) d.Reverse();
        return d;
    };
    connect(contactBtn, &QPushButton::clicked, &dlg, [this, part, direction, dist, gap, contactInfo] {
        std::vector<TopoDS_Shape> obstacles;
        std::vector<int> index;
        for (int i = 0; i < m_doc.count(); ++i)
            if (i != part && m_doc.part(i).visible) { obstacles.push_back(m_doc.part(i).shape); index.push_back(i); }
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const geom::ContactResult c = geom::contactAlong(m_doc.part(part).shape, obstacles, direction());
        QApplication::restoreOverrideCursor();
        if (!c.hit) {
            contactInfo->setText(QStringLiteral("Aucune pièce visible dans cette direction : rien ne bloque."));
            return;
        }
        const double travel = std::max(0.0, c.distance - gap->value());
        dist->setValue(travel);
        contactInfo->setText(QStringLiteral("Contact avec « %1 » après %2 mm%3.")
                                 .arg(QString::fromStdString(m_doc.part(index[size_t(c.obstacle)]).name), num(c.distance),
                                      gap->value() > 0 ? QStringLiteral(" (distance réglée à %1 mm avec le jeu)").arg(num(travel)) : QString()));
    });
    if (!runDialog(dlg, form)) return;
    const gp_Dir d = direction();
    const double L = dist->value();
    if (L <= 0) return;
    geom::Feature mv;
    mv.kind = geom::FeatureKind::Move;
    mv.mx = d.X() * L;
    mv.my = d.Y() * L;
    mv.mz = d.Z() * L;
    for (double* c : {&mv.mx, &mv.my, &mv.mz})
        if (std::abs(*c) < 1e-12) *c = 0;
    applyPartMove(part, gp_Vec(mv.mx, mv.my, mv.mz), QStringLiteral("« %1 » déplacée de %2 mm selon %3.").arg(partName, num(L), axisName(d, true)));
}

// Déplacement d'une pièce : fonction « Déplacement » dans l'historique (fusionnée avec la précédente si c'en est
// une), ou simple translation de la forme pour une pièce sans historique (STEP, STL…).
void MainWindow::applyPartMove(int part, const gp_Vec& v, const QString& message) {
    if (part < 0 || part >= m_doc.count() || v.Magnitude() < 1e-9) return;
    double c[3] = {v.X(), v.Y(), v.Z()};
    for (double& x : c)
        if (std::abs(x) < 1e-12) x = 0;
    std::vector<geom::Feature> h = m_doc.part(part).history;
    if (h.empty()) {
        const TopoDS_Shape moved = geom::translated(m_doc.part(part).shape, c[0], c[1], c[2]);
        m_doc.checkpoint();
        m_doc.replace(part, moved);
        m_viewport->replaceShape(part, moved);
        m_viewport->clearMeasureSelection();
        rebuildTree(part);
        statusBar()->showMessage(message + QStringLiteral(" (Ctrl+Z pour annuler)"), 8000);
        log(message);
        return;
    }
    if (h.back().kind == geom::FeatureKind::Move) {
        geom::Feature& last = h.back();
        last.mx += c[0];
        last.my += c[1];
        last.mz += c[2];
        for (double* x : {&last.mx, &last.my, &last.mz})
            if (std::abs(*x) < 1e-9) *x = 0;
        if (last.mx == 0 && last.my == 0 && last.mz == 0) h.pop_back();   // retour au point de départ
    } else {
        geom::Feature mv;
        mv.kind = geom::FeatureKind::Move;
        mv.mx = c[0];
        mv.my = c[1];
        mv.mz = c[2];
        mv.name = nextFeatureName(part, geom::FeatureKind::Move, geom::FeatureOp::Add).toStdString();
        h.push_back(mv);
    }
    applyHistory(part, std::move(h), message);
}

// ---------- Déplacement à la souris ----------

void MainWindow::startDragMove(int part) {
    if (part < 0 || part >= m_doc.count()) {
        statusBar()->showMessage(QStringLiteral("Déplacer à la souris : cliquez d'abord une pièce."), 6000);
        return;
    }
    if (m_sketching) return;
    if (m_explodeAction && m_explodeAction->isChecked()) setExploded(false, false);
    m_viewport->beginDragMove(part);
    m_viewport->setDragMoveSnap([this](double raw, double px, bool free, QString* label) { return dragMoveSnap(raw, px, free, label); });
    m_moveSnapper = {};
    ++m_moveSession;
    const QString msg = QStringLiteral("Déplacer « %1 » : glissez une flèche (rouge X, verte Y, bleue Z). La pièce s'accroche au contact, "
                                       "aux faces et aux axes des autres pièces ; Maj = libre. Clic sur une autre pièce pour la déplacer ; "
                                       "Échap ou clic droit pour terminer.")
                            .arg(QString::fromStdString(m_doc.part(part).name));
    statusBar()->showMessage(msg);
    log(msg);
    showMovePanel(part);
}

// Petit panneau à côté de la vue pendant le déplacement à la souris : déplacement saisi au clavier (ΔX, ΔY, ΔZ,
// calculs acceptés), appliqué à la pièce en cours sans quitter le mode ; flèches et accroches restent utilisables.
void MainWindow::showMovePanel(int part) {
    if (part < 0 || part >= m_doc.count()) return;
    const QString name = QString::fromStdString(m_doc.part(part).name);
    if (m_movePanel) {
        m_movePanel->setWindowTitle(QStringLiteral("Déplacer « %1 »").arg(name));
        return;
    }
    auto* dlg = new QDialog(this, Qt::Tool);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(QStringLiteral("Déplacer « %1 »").arg(name));
    auto* form = new QFormLayout(dlg);
    form->addRow(new QLabel(QStringLiteral("Déplacement par valeur (calcul accepté, ex. « 200 - 50 »).\n"
                                           "Les flèches de la vue restent disponibles."), dlg));
    QDoubleSpinBox* d[3];
    const char* axes[3] = {"ΔX", "ΔY", "ΔZ"};
    for (int k = 0; k < 3; ++k) {
        d[k] = mmSpin(dlg, 0.0);
        form->addRow(QString::fromUtf8(axes[k]), d[k]);
    }
    auto* box = new QDialogButtonBox(dlg);
    QPushButton* apply = box->addButton(QStringLiteral("Appliquer"), QDialogButtonBox::AcceptRole);
    QPushButton* close = box->addButton(QStringLiteral("Terminer"), QDialogButtonBox::RejectRole);
    QPushButton* contact = box->addButton(QStringLiteral("Distance / contact…"), QDialogButtonBox::ActionRole);
    contact->setToolTip(QStringLiteral("Déplacer d'une distance selon un axe, ou jusqu'au contact d'une autre pièce."));
    apply->setDefault(true);
    form->addRow(box);
    connect(apply, &QPushButton::clicked, dlg, [this, d] {
        const int p = m_viewport->dragMovePart();
        if (p < 0 || p >= m_doc.count()) return;
        const gp_Vec v(d[0]->value(), d[1]->value(), d[2]->value());
        if (v.Magnitude() < 1e-9) {
            statusBar()->showMessage(QStringLiteral("Déplacement nul : saisissez ΔX, ΔY ou ΔZ."), 5000);
            return;
        }
        QStringList parts;
        const char* n[3] = {"X", "Y", "Z"};
        for (int k = 0; k < 3; ++k)
            if (std::abs(d[k]->value()) > 1e-12) parts << QStringLiteral("%1 %2%3 mm").arg(QLatin1String(n[k]), d[k]->value() > 0 ? QStringLiteral("+") : QString(), num(d[k]->value()));
        applyPartMove(p, v, QStringLiteral("« %1 » déplacée de %2.").arg(QString::fromStdString(m_doc.part(p).name), parts.join(QStringLiteral(", "))));
        for (auto* s : d) s->setValue(0);
        d[0]->setFocus();
        d[0]->selectAll();
    });
    connect(close, &QPushButton::clicked, dlg, [this, dlg] {
        dlg->close();
        if (m_viewport->isDragMoving()) {
            m_viewport->endDragMove();
            emit m_viewport->dragMoveEnded();
        }
    });
    connect(contact, &QPushButton::clicked, dlg, [this] {
        const int p = m_viewport->dragMovePart();
        if (p >= 0) movePartDialog(p);
    });
    m_movePanel = dlg;
    dlg->show();
    dlg->move(mapToGlobal(QPoint(width() - dlg->sizeHint().width() - 260, 170)));
}

// ---------- Congés et chanfreins sur arêtes ----------

// Menu ou ruban : les arêtes choisies au Ctrl+clic si il y en a, sinon la pièce courante.
void MainWindow::edgeFeatureOnSelection(bool chamfer) {
    const int p = m_viewport->ctrlEdgePart();
    if (p >= 0 && !m_viewport->ctrlEdges().empty()) edgeFeatureDialog(p, chamfer, nullptr, nullptr, m_viewport->ctrlEdges());
    else edgeFeatureDialog(currentPart(), chamfer);
}

void MainWindow::edgeFeatureDialog(int part, bool chamfer, const TopoDS_Face* initialFace, const TopoDS_Edge* initialEdge,
                                   const std::vector<TopoDS_Edge>& initialEdges) {
    const QString what = chamfer ? QStringLiteral("Chanfrein") : QStringLiteral("Congé");
    if (part < 0 || part >= m_doc.count()) {
        QMessageBox::information(this, what, QStringLiteral("Sélectionnez d'abord la pièce dans l'arbre (ou clic droit sur une de ses faces > %1).")
                                                 .arg(what.toLower()));
        return;
    }
    if (m_sketching) return;
    if (m_edgeDlg) m_edgeDlg->close();
    if (m_explodeAction && m_explodeAction->isChecked()) setExploded(false, false);
    const QString partName = QString::fromStdString(m_doc.part(part).name);

    auto* dlg = new QDialog(this, Qt::Tool);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(QStringLiteral("%1 — « %2 »").arg(what, partName));
    auto* form = new QFormLayout(dlg);
    auto* help = new QLabel(QStringLiteral("Dans la vue : clic sur une arête pour l'ajouter ou la retirer, clic sur une face pour\n"
                                           "toutes ses arêtes. Échap ou Annuler pour abandonner."), dlg);
    form->addRow(help);
    // Dernière valeur appliquée (congé et chanfrein séparément), pour n'avoir qu'à valider la fois suivante.
    const QString lastKey = chamfer ? QStringLiteral("features/lastChamfer") : QStringLiteral("features/lastFillet");
    const double last = QSettings().value(lastKey, chamfer ? 1.0 : 2.0).toDouble();
    auto* value = mmSpin(dlg, last > 0 ? last : (chamfer ? 1.0 : 2.0), 0.001, 1e5);
    form->addRow(chamfer ? QStringLiteral("Distance") : QStringLiteral("Rayon"), value);
    auto* count = new QLabel(dlg);
    form->addRow(QStringLiteral("Arêtes choisies"), count);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dlg);
    form->addRow(box);
    auto setCount = [count, box](int n) {
        count->setText(n == 0 ? QStringLiteral("aucune — cliquez des arêtes dans la vue") : QString::number(n));
        box->button(QDialogButtonBox::Ok)->setEnabled(n > 0);
    };
    std::vector<TopoDS_Edge> initial;
    if (initialFace && !initialFace->IsNull()) initial = geom::faceEdges(*initialFace);
    if (initialEdge && !initialEdge->IsNull()) initial.push_back(*initialEdge);
    for (const TopoDS_Edge& e : initialEdges) {
        const bool dup = std::any_of(initial.begin(), initial.end(), [&e](const TopoDS_Edge& x) { return x.IsSame(e); });
        if (!e.IsNull() && !dup) initial.push_back(e);
    }
    setCount(int(initial.size()));

    connect(m_viewport, &OcctViewport::edgePickChanged, dlg, setCount);
    connect(m_viewport, &OcctViewport::edgePickCancelled, dlg, &QDialog::close);
    connect(box, &QDialogButtonBox::rejected, dlg, &QDialog::close);
    connect(dlg, &QDialog::finished, this, [this] { m_viewport->endEdgePick(); });
    connect(dlg, &QObject::destroyed, this, [this] { m_viewport->endEdgePick(); });
    connect(box, &QDialogButtonBox::accepted, dlg, [this, dlg, part, chamfer, value, what, partName, lastKey] {
        if (part >= m_doc.count()) { dlg->close(); return; }
        const std::vector<TopoDS_Edge> edges = m_viewport->pickedEdges();
        const double v = value->value();
        const TopoDS_Shape shape = m_doc.part(part).shape;
        TopoDS_Shape result;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const geom::IoResult r = chamfer ? geom::chamferEdges(shape, edges, v, result) : geom::filletEdges(shape, edges, v, result);
        QApplication::restoreOverrideCursor();
        if (!r.ok) { showError(what, QString::fromStdString(r.message)); return; }   // le dialogue reste ouvert : corriger
        QSettings().setValue(lastKey, v);
        const QString msg = QStringLiteral("« %1 » : %2 %3 %4 mm sur %5 arête(s).")
                                .arg(partName, what.toLower(), chamfer ? QString() : QStringLiteral("R"), num(v)).arg(edges.size());
        std::vector<geom::Feature> h = m_doc.part(part).history;
        m_viewport->endEdgePick();
        if (h.empty()) {
            // Pièce importée sans historique : la forme est modifiée directement (Ctrl+Z pour annuler).
            applyPartEdit(part, result, msg, what);
        } else {
            geom::Feature f;
            f.kind = chamfer ? geom::FeatureKind::Chamfer : geom::FeatureKind::Fillet;
            f.op = geom::FeatureOp::Add;
            if (chamfer) f.distance = v;
            else f.radius = v;
            for (const TopoDS_Edge& e : edges) f.edges.push_back(geom::edgeRef(e, shape));
            f.name = nextFeatureName(part, f.kind, f.op).toStdString();
            h.push_back(f);
            applyHistory(part, std::move(h), msg);
        }
        dlg->close();
    });
    m_edgeDlg = dlg;
    m_viewport->beginEdgePick(part, initial);
    dlg->show();
    // À côté de la vue, sans la cacher.
    dlg->move(mapToGlobal(QPoint(width() - dlg->sizeHint().width() - 260, 170)));
    value->setFocus();
    value->selectAll();
    const QString msg = QStringLiteral("%1 sur « %2 » : cliquez les arêtes (ou une face) dans la vue, puis OK.").arg(what, partName);
    statusBar()->showMessage(msg);
    log(msg);
}

// ---------- Couleurs des pièces ----------

std::vector<int> MainWindow::identicalParts(int part) const {
    std::vector<int> out;
    if (part < 0 || part >= m_doc.count()) return out;
    std::vector<TopoDS_Shape> shapes;
    for (int i = 0; i < m_doc.count(); ++i) shapes.push_back(m_doc.part(i).shape);
    const std::vector<int> g = geom::identicalGroups(geom::shapeSignatures(shapes));
    for (int i = 0; i < m_doc.count(); ++i)
        if (i != part && g[size_t(i)] == g[size_t(part)]) out.push_back(i);
    return out;
}

void MainWindow::setPartColors(const std::vector<int>& parts, int rgb, const QString& message) {
    if (parts.empty()) return;
    m_doc.checkpoint();
    for (int i : parts) {
        m_doc.setColor(i, rgb);
        m_viewport->setShapeColor(i, rgb);
    }
    rebuildTree(currentPart() >= 0 ? currentPart() : parts.front());
    statusBar()->showMessage(message + QStringLiteral(" (Ctrl+Z pour annuler)"), 6000);
    log(message);
}

void MainWindow::colorDialog(int part) {
    if (part < 0 || part >= m_doc.count()) return;
    const QString name = QString::fromStdString(m_doc.part(part).name);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const std::vector<int> same = identicalParts(part);
    QApplication::restoreOverrideCursor();
    const int cur = m_doc.part(part).color;

    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Couleur de « %1 »").arg(name));
    auto* lay = new QVBoxLayout(&dlg);
    auto* picker = new QColorDialog(cur >= 0 ? QColor(QRgb(cur)) : QColor(QRgb(geom::paletteColor(0))), &dlg);
    picker->setOptions(QColorDialog::NoButtons | QColorDialog::DontUseNativeDialog);
    picker->setWindowFlags(Qt::Widget);
    lay->addWidget(picker);
    QCheckBox* all = nullptr;
    if (!same.empty()) {
        all = new QCheckBox(same.size() == 1 ? QStringLiteral("Appliquer aussi à l'objet identique (1 autre pièce)")
                                             : QStringLiteral("Appliquer aussi aux objets identiques (%1 autres pièces)").arg(same.size()),
                            &dlg);
        all->setChecked(true);
        all->setToolTip(QStringLiteral("Mêmes pièces placées ailleurs : instances d'un STEP, copies, STL identiques."));
        lay->addWidget(all);
    }
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    auto* reset = box->addButton(QStringLiteral("Couleur par défaut"), QDialogButtonBox::ResetRole);
    lay->addWidget(box);
    // Entrée = OK : les boutons internes du sélecteur (« Prendre une couleur à l'écran »…) ne doivent pas
    // être boutons par défaut, sinon Entrée lance la capture d'écran au lieu de valider.
    for (QPushButton* b : picker->findChildren<QPushButton*>()) {
        b->setAutoDefault(false);
        b->setDefault(false);
    }
    reset->setAutoDefault(false);
    box->button(QDialogButtonBox::Ok)->setDefault(true);
    box->button(QDialogButtonBox::Ok)->setFocus();
    // Le sélecteur intégré est lui-même un QDialog qui absorbe Entrée : raccourci explicite.
    for (const QKeySequence& k : {QKeySequence(Qt::Key_Return), QKeySequence(Qt::Key_Enter)})
        connect(new QShortcut(k, &dlg), &QShortcut::activated, &dlg, &QDialog::accept);
    bool toDefault = false;
    connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    connect(reset, &QPushButton::clicked, &dlg, [&] { toDefault = true; dlg.accept(); });
    const int res = dlg.exec();
    activateWindow();   // rend le clavier (Ctrl+Z…) à la fenêtre principale
    if (res != QDialog::Accepted) return;

    std::vector<int> targets{part};
    if (all && all->isChecked()) targets.insert(targets.end(), same.begin(), same.end());
    const int rgb = toDefault ? geom::kNoColor : int(picker->currentColor().rgb() & 0xFFFFFF);
    const QString what = targets.size() > 1 ? QStringLiteral("« %1 » et %2 pièce(s) identique(s)").arg(name).arg(targets.size() - 1)
                                            : QStringLiteral("« %1 »").arg(name);
    setPartColors(targets, rgb, toDefault ? QStringLiteral("%1 : couleur par défaut.").arg(what)
                                          : QStringLiteral("%1 : couleur %2.").arg(what, picker->currentColor().name()));
}

void MainWindow::dragMoveGrabbed(int part, const gp_Dir& dir) {
    m_moveDir = dir;
    const int session = ++m_moveSession;
    std::vector<TopoDS_Shape> obstacles;
    m_moveObstacles.clear();
    for (int i = 0; i < m_doc.count(); ++i)
        if (i != part && m_doc.part(i).visible) {
            obstacles.push_back(m_doc.part(i).shape);
            m_moveObstacles.push_back(i);
        }
    const TopoDS_Shape moving = m_doc.part(part).shape;
    m_moveSnapper.prepare(moving, obstacles, dir);   // faces, axes, centres : immédiat
    if (obstacles.empty()) return;
    // Contact (maillage fin) en arrière-plan : l'accroche au contact s'active dès qu'il est connu.
    QPointer<MainWindow> self(this);
    QThreadPool::globalInstance()->start([self, session, moving, obstacles, dir] {
        double plus = -1, minus = -1;
        int po = -1, mo = -1;
        try {
            geom::MoveSnapper::computeContacts(moving, obstacles, dir, plus, po, minus, mo);
        } catch (...) {
            return;
        }
        QMetaObject::invokeMethod(qApp, [self, session, plus, po, minus, mo] {
            if (self && self->m_moveSession == session) self->m_moveSnapper.setContacts(plus, po, minus, mo);
        }, Qt::QueuedConnection);
    });
}

double MainWindow::dragMoveSnap(double raw, double mmPerPixel, bool free, QString* label) {
    double t = raw;
    QString what;
    if (free) {
        what = QStringLiteral("libre");
    } else {
        const geom::MoveSnapResult r = m_moveSnapper.snap(raw, 10.0 * mmPerPixel, geom::niceStep(3.0 * mmPerPixel));
        t = r.t;
        if (r.kind != geom::MoveSnapKind::None) {
            what = QString::fromUtf8(geom::snapKindLabel(r.kind));
            if (r.obstacle >= 0 && r.obstacle < int(m_moveObstacles.size()))
                what += QStringLiteral(" avec « %1 »").arg(QString::fromStdString(m_doc.part(m_moveObstacles[size_t(r.obstacle)]).name));
        }
        if (!m_moveSnapper.hasContacts() && !m_moveObstacles.empty())
            what += what.isEmpty() ? QStringLiteral("calcul du contact…") : QStringLiteral(" — calcul du contact…");
    }
    if (label) {
        const QString ax = axisName(m_moveDir, false);
        *label = QStringLiteral("%1 %2%3 mm%4").arg(ax, t < 0 ? QStringLiteral("−") : QStringLiteral("+"), num(std::abs(t)),
                                                    what.isEmpty() ? QString() : QStringLiteral("   ·   ") + what);
    }
    return t;
}

// ---------- Projet natif (.vlcad) ----------

bool MainWindow::isModified() const {
    return m_doc.revision() != m_savedDocRev || m_sketchRev != m_savedSketchRev;
}

void MainWindow::markSaved() {
    m_savedDocRev = m_doc.revision();
    m_savedSketchRev = m_sketchRev;
    updateTitle();
}

void MainWindow::updateTitle() {
    const QString name = m_projectPath.isEmpty() ? QStringLiteral("Sans titre") : QFileInfo(m_projectPath).fileName();
    const QString t = QStringLiteral("%1%2 — VLCAD %3").arg(name, isModified() ? QStringLiteral("*") : QString(),
                                                            QStringLiteral(VLCAD_VERSION_LABEL));
    if (t != m_shownTitle) {
        m_shownTitle = t;
        setWindowTitle(t);
    }
}

bool MainWindow::maybeSave() {
    if (!isModified()) return true;
    // Rien à perdre : document vide et esquisse vide.
    if (m_doc.empty() && m_canvas->drawing().entities.empty()) return true;
    const auto answer = QMessageBox::question(this, QStringLiteral("Enregistrer le projet ?"),
        QStringLiteral("Le projet « %1 » a été modifié. Enregistrer les modifications ?")
            .arg(m_projectPath.isEmpty() ? QStringLiteral("Sans titre") : QFileInfo(m_projectPath).fileName()),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (answer == QMessageBox::Cancel) return false;
    if (answer == QMessageBox::Discard) return true;
    return saveProject();
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (m_quitting || maybeSave()) {
        m_aiPanel->shutdown();   // IA personnalisée : tour en cours annulé, connexion fermée proprement
        event->accept();
    } else {
        event->ignore();
    }
}

void MainWindow::newProject() {
    if (!maybeSave()) return;
    m_featEdit = {};
    m_viewport->endDragMove();
    if (m_sectionDlg) m_sectionDlg->close();   // la coupe porte sur les anciennes pièces
    setExploded(false, false);
    m_doc.clear();
    syncFromDocument();
    m_canvas->newSketch();
    m_canvas->setReference(geom::Drawing{});
    m_hasSketch = false;
    m_sketchTarget = -1;
    m_sketchCounter = 0;
    setSketching(false);
    m_viewport->clearAnnotations();
    m_projectPath.clear();
    markSaved();
    statusBar()->showMessage(QStringLiteral("Nouveau projet."), 4000);
}

void MainWindow::openProjectFile(const QString& path) {
    if (!maybeSave()) return;
    m_viewport->endDragMove();
    if (m_sectionDlg) m_sectionDlg->close();
    beginBusy(QStringLiteral("Ouverture du projet %1…").arg(QFileInfo(path).fileName()));
    core::TaskScheduler::instance().submit([this, path](const core::CancelToken&) {
        auto data = std::make_shared<project::ProjectData>();
        const project::ProjectResult r = project::loadProject(path, *data);
        if (r.ok) {
            std::vector<TopoDS_Shape> shapes;
            for (const auto& p : data->parts) shapes.push_back(p.shape);
            geom::prepareDisplayMesh(shapes);   // déjà maillé à l'enregistrement : rapide
        }
        QMetaObject::invokeMethod(this, [this, path, data, r] {
            endBusy();
            if (!r.ok) {
                statusBar()->clearMessage();
                showError(QStringLiteral("Ouverture du projet impossible"), r.message);
                return;
            }
            setExploded(false, false);
            m_viewport->clearAnnotations();
            m_doc.setParts(data->parts);
            m_doc.setRefPlanes(data->refPlanes);
            m_doc.setRefAxes(data->refAxes);
            m_doc.setRefPoints(data->refPoints);
            syncFromDocument();
            m_viewport->fitAll();
            const project::SketchState& sk = data->sketch;
            m_canvas->loadSketch(sk.drawing);
            m_canvas->setReference(sk.reference);
            m_hasSketch = sk.exists;
            m_sketchFrame = sk.frame;
            m_sketchLabel = QString::fromStdString(sk.label);
            m_sketchPlaced = sk.placed;
            m_sketchOnFace = sk.onFace;
            m_sketchTarget = sk.target;
            setSketching(false);
            m_featEdit = {};
            m_projectPath = path;
            markSaved();
            addRecent(path);
            if (data->historyDropped > 0)
                QMessageBox::warning(this, QStringLiteral("Historique de construction"),
                    QStringLiteral("L'historique de %1 pièce(s) n'a pas pu être lu (fichier d'une version plus récente ?) : "
                                   "ces pièces sont ouvertes telles quelles, sans arbre de fonctions.").arg(data->historyDropped));
            const QString msg = QStringLiteral("Projet « %1 » ouvert : %2 pièce(s)%3.")
                .arg(QFileInfo(path).fileName()).arg(data->parts.size())
                .arg(sk.exists && !sk.drawing.entities.empty() ? QStringLiteral(", esquisse (F3 pour la reprendre)") : QString());
            statusBar()->showMessage(msg, 8000);
            log(msg);
        }, Qt::QueuedConnection);
    });
}

bool MainWindow::writeProject(const QString& path) {
    project::ProjectData data;
    data.parts = m_doc.parts();
    data.refPlanes = m_doc.refPlanes();
    data.refAxes = m_doc.refAxes();
    data.refPoints = m_doc.refPoints();
    project::SketchState& sk = data.sketch;
    sk.exists = m_hasSketch;
    if (m_hasSketch) {
        sk.drawing = m_canvas->drawing();
        sk.reference = m_canvas->referenceDrawing();
        sk.frame = m_sketchFrame;
        sk.label = m_sketchLabel.toStdString();
        sk.placed = m_sketchPlaced;
        sk.onFace = m_sketchOnFace;
        sk.target = m_sketchTarget;
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const project::ProjectResult r = project::saveProject(path, data, QStringLiteral("VLCAD " VLCAD_VERSION_LABEL));
    QApplication::restoreOverrideCursor();
    if (!r.ok) {
        showError(QStringLiteral("Enregistrement impossible"), r.message);
        return false;
    }
    m_projectPath = path;
    markSaved();
    addRecent(path);
    const QString msg = QStringLiteral("Projet enregistré : %1").arg(QDir::toNativeSeparators(path));
    statusBar()->showMessage(msg, 6000);
    log(msg);
    return true;
}

bool MainWindow::saveProject() {
    if (m_projectPath.isEmpty()) return saveProjectAs();
    return writeProject(m_projectPath);
}

bool MainWindow::saveProjectAs() {
    QString start = m_projectPath;
    if (start.isEmpty()) {
        const QString first = m_doc.empty() ? QStringLiteral("projet") : QString::fromStdString(m_doc.part(0).name);
        start = inLastDir(DirKind::Save, first + QStringLiteral(".vlcad"));
    }
    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Enregistrer le projet"), start,
                                                QStringLiteral("Projet VLCAD (*.vlcad)"));
    if (path.isEmpty()) return false;
    rememberDir(DirKind::Save, path);
    if (!path.endsWith(QStringLiteral(".vlcad"), Qt::CaseInsensitive)) path += QStringLiteral(".vlcad");
    return writeProject(path);
}

void MainWindow::addRecent(const QString& path) {
    QSettings st(QStringLiteral("VLCAD"), QStringLiteral("VLCAD"));
    QStringList l = st.value(QStringLiteral("recentFiles")).toStringList();
    const QString abs = QFileInfo(path).absoluteFilePath();
    l.removeAll(abs);
    l.prepend(abs);
    while (l.size() > 10) l.removeLast();
    st.setValue(QStringLiteral("recentFiles"), l);
}

void MainWindow::rebuildRecentMenu() {
    m_recentMenu->clear();
    QSettings st(QStringLiteral("VLCAD"), QStringLiteral("VLCAD"));
    const QStringList l = st.value(QStringLiteral("recentFiles")).toStringList();
    int n = 0;
    for (const QString& f : l) {
        if (!QFileInfo::exists(f)) continue;
        QAction* a = m_recentMenu->addAction(QStringLiteral("&%1  %2").arg(++n % 10).arg(QFileInfo(f).fileName()));
        a->setToolTip(QDir::toNativeSeparators(f));
        a->setStatusTip(QDir::toNativeSeparators(f));
        connect(a, &QAction::triggered, this, [this, f] { loadFile(f); });
    }
    if (n == 0) m_recentMenu->addAction(QStringLiteral("(aucun)"))->setEnabled(false);
    else {
        m_recentMenu->addSeparator();
        connect(m_recentMenu->addAction(QStringLiteral("Effacer la liste")), &QAction::triggered, this, [] {
            QSettings(QStringLiteral("VLCAD"), QStringLiteral("VLCAD")).remove(QStringLiteral("recentFiles"));
        });
    }
}

// ---------- Fichiers ----------

void MainWindow::openFiles() {
    const QStringList paths = QFileDialog::getOpenFileNames(
        this, QStringLiteral("Ouvrir"), lastDir(DirKind::Open),
        QStringLiteral("Projets et modèles 3D (*.vlcad *.step *.stp *.stl *.obj *.3mf);;Projets VLCAD (*.vlcad);;"
                       "Modèles 3D (*.step *.stp *.stl *.obj *.3mf);;STEP (*.step *.stp);;"
                       "Maillages STL, OBJ, 3MF (*.stl *.obj *.3mf);;Tous les fichiers (*)"));
    if (!paths.isEmpty()) rememberDir(DirKind::Open, paths.first());
    for (const QString& p : paths) loadFile(p);
}

void MainWindow::openPaths(const QStringList& paths) {
    for (const QString& p : paths) {
        const QFileInfo fi(p);
        if (fi.isFile()) loadFile(fi.absoluteFilePath());
        else statusBar()->showMessage(QStringLiteral("Fichier introuvable : %1").arg(p), 8000);
    }
}

void MainWindow::loadFile(const QString& path) {
    if (QFileInfo(path).suffix().compare(QLatin1String(project::kExtension), Qt::CaseInsensitive) == 0) {
        openProjectFile(path);
        return;
    }
    addRecent(path);
    const QString name = QFileInfo(path).completeBaseName();
    beginBusy(QStringLiteral("Chargement de %1…").arg(name));
    const std::string p = path.toStdString();
    core::TaskScheduler::instance().submit([this, p, name](const core::CancelToken&) {
        std::vector<geom::NamedShape> parts;
        const geom::IoResult r = geom::readFileParts(p, parts);   // STEP : une entrée par pièce / corps
        if (r.ok) {
            // Maillage d'affichage calculé ici, en parallèle (une pièce par cœur), avec la précision que la vue 3D
            // utilisera : l'affichage le réutilise au lieu de mailler chaque pièce sur le thread de l'interface.
            std::vector<TopoDS_Shape> shapes;
            for (const auto& ns : parts) shapes.push_back(ns.shape);
            geom::prepareDisplayMesh(shapes);
        }
        QMetaObject::invokeMethod(this, [this, name, parts, r] { onLoaded(name, parts, r); },
                                  Qt::QueuedConnection);
    });
}

void MainWindow::onLoaded(const QString& fileName, const std::vector<geom::NamedShape>& parts, const geom::IoResult& r) {
    endBusy();
    if (!r.ok) {
        statusBar()->clearMessage();
        showError(QStringLiteral("Ouverture impossible"), QString::fromStdString(r.message));
        return;
    }
    m_doc.checkpoint();   // Ctrl+Z retire le fichier ouvert
    const int first = m_doc.count();
    bool anyColored = false;
    for (int i = 0; i < first; ++i) anyColored = anyColored || m_doc.part(i).color >= 0;
    for (const auto& ns : parts) {
        QString n = QString::fromStdString(ns.name);
        // pièce sans nom dans le fichier : on prend le nom du fichier
        if (n.isEmpty()) n = fileName;
        else if (n.startsWith(QStringLiteral("Pièce"))) n.replace(0, 5, fileName);
        m_doc.add(n.toStdString(), ns.shape);
        m_viewport->addShape(ns.shape);
    }
    // Plusieurs objets (STEP, OBJ, 3MF…), ou ajout dans un assemblage déjà coloré : une couleur par objet,
    // la même pour les objets identiques (une pièce identique déjà présente donne sa couleur).
    if (parts.size() > 1 || (anyColored && !parts.empty())) {
        std::vector<TopoDS_Shape> shapes;
        std::vector<int> colors;
        std::vector<bool> fresh;
        for (int i = 0; i < m_doc.count(); ++i) {
            shapes.push_back(m_doc.part(i).shape);
            colors.push_back(m_doc.part(i).color);
            fresh.push_back(i >= first);
        }
        // La plus grosse des nouvelles pièces (châssis, bâti, carter…) reste en gris neutre quand elle domine
        // nettement (volume d'encombrement au moins 8 fois celui de chacune des autres, soit 2 fois dans chaque
        // direction) : elle remplit la vue et une teinte vive y écraserait les autres.
        int big = -1;
        double bigDiag = 0, second = 0;
        for (int i = first; i < m_doc.count(); ++i) {
            Bnd_Box b;
            BRepBndLib::Add(shapes[size_t(i)], b);
            double d = 0;
            if (!b.IsVoid()) {
                const gp_XYZ e = b.CornerMax().XYZ() - b.CornerMin().XYZ();
                d = std::max(e.X(), 1e-3) * std::max(e.Y(), 1e-3) * std::max(e.Z(), 1e-3);
            }
            if (d > bigDiag) { second = bigDiag; bigDiag = d; big = i; }
            else if (d > second) second = d;
        }
        if (parts.size() > 1 && big >= 0 && bigDiag >= 8.0 * second && colors[size_t(big)] < 0) colors[size_t(big)] = 0xB4BAC2;
        geom::autoColor(geom::shapeSignatures(shapes), colors, &fresh);
        for (int i = first; i < m_doc.count(); ++i)
            if (colors[size_t(i)] >= 0) {
                m_doc.setColor(i, colors[size_t(i)]);
                m_viewport->setShapeColor(i, colors[size_t(i)]);
            }
    }
    rebuildTree(m_doc.count() - 1);
    m_viewport->fitAll();
    const QString msg = parts.size() > 1
        ? QStringLiteral("« %1 » chargé : %2 pièces.").arg(fileName).arg(parts.size())
        : QStringLiteral("« %1 » chargé.").arg(fileName);
    statusBar()->showMessage(msg, 6000);
    log(msg);
}

void MainWindow::addPart(const QString& name, const TopoDS_Shape& shape, bool undoable) {
    if (undoable) m_doc.checkpoint();
    const int idx = m_viewport->addShape(shape);
    if (idx < 0) return;
    m_doc.add(name.toStdString(), shape);
    rebuildTree(idx);
    m_viewport->fitAll();
}

int MainWindow::currentPart() const {
    QTreeWidgetItem* it = m_tree->currentItem();
    if (!it) return -1;
    const int idx = it->data(0, Qt::UserRole).toInt();
    return (idx >= 0 && idx < m_doc.count()) ? idx : -1;
}

void MainWindow::rebuildTree(int current) {
    m_treeSync = true;
    m_tree->clear();
    QTreeWidgetItem* cur = nullptr;
    // Plans de référence en tête (comme SolidWorks). Rôles : UserRole = -1 (pas une pièce), UserRole + 1 = rang du
    // plan, UserRole + 2 = 10 pour le groupe, 11 pour un plan.
    const auto& planes = m_doc.refPlanes();
    if (!planes.empty()) {
        auto* group = new QTreeWidgetItem(m_tree, {QStringLiteral("Plans de référence")});
        group->setData(0, Qt::UserRole, -1);
        group->setData(0, Qt::UserRole + 1, -1);
        group->setData(0, Qt::UserRole + 2, 10);
        group->setIcon(0, ribbonIcon(QStringLiteral("plans")));
        group->setFlags(group->flags() & ~Qt::ItemIsEditable);
        for (size_t k = 0; k < planes.size(); ++k) {
            const geom::RefPlane& rp = planes[k];
            auto* pi = new QTreeWidgetItem(group, {QString::fromStdString(rp.name)});
            pi->setData(0, Qt::UserRole, -1);
            pi->setData(0, Qt::UserRole + 1, int(k));
            pi->setData(0, Qt::UserRole + 2, 11);
            pi->setIcon(0, ribbonIcon(QStringLiteral("plan-ref")));
            pi->setFlags(pi->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsEditable);
            pi->setCheckState(0, rp.visible ? Qt::Checked : Qt::Unchecked);
            if (!rp.visible) pi->setForeground(0, m_tree->palette().color(QPalette::Disabled, QPalette::Text));
            pi->setToolTip(0, QStringLiteral("%1\nDouble-clic : esquisse sur ce plan. Clic droit : autres actions.")
                                  .arg(QString::fromStdString(rp.definition.empty() ? rp.name : rp.definition)));
        }
        group->setExpanded(true);
    }
    // Axes et points (rôles 12 et 13) dans le même groupe.
    const auto& axes = m_doc.refAxes();
    const auto& points = m_doc.refPoints();
    if (!axes.empty() || !points.empty()) {
        QTreeWidgetItem* group = nullptr;
        for (int i = 0; i < m_tree->topLevelItemCount() && !group; ++i)
            if (m_tree->topLevelItem(i)->data(0, Qt::UserRole + 2).toInt() == 10) group = m_tree->topLevelItem(i);
        if (!group) {
            group = new QTreeWidgetItem(m_tree, {QStringLiteral("Géométrie de référence")});
            group->setData(0, Qt::UserRole, -1);
            group->setData(0, Qt::UserRole + 1, -1);
            group->setData(0, Qt::UserRole + 2, 10);
            group->setIcon(0, ribbonIcon(QStringLiteral("plans")));
            group->setFlags(group->flags() & ~Qt::ItemIsEditable);
        }
        group->setText(0, QStringLiteral("Géométrie de référence"));
        auto addItem = [&](const std::string& name, const std::string& def, bool visible, int role, int k, const char* icon) {
            auto* it = new QTreeWidgetItem(group, {QString::fromStdString(name)});
            it->setData(0, Qt::UserRole, -1);
            it->setData(0, Qt::UserRole + 1, k);
            it->setData(0, Qt::UserRole + 2, role);
            it->setIcon(0, ribbonIcon(QString::fromLatin1(icon)));
            it->setFlags(it->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsEditable);
            it->setCheckState(0, visible ? Qt::Checked : Qt::Unchecked);
            if (!visible) it->setForeground(0, m_tree->palette().color(QPalette::Disabled, QPalette::Text));
            it->setToolTip(0, QString::fromStdString(def.empty() ? name : def));
        };
        for (size_t k = 0; k < axes.size(); ++k) addItem(axes[k].name, axes[k].definition, axes[k].visible, 12, int(k), "axe-ref");
        for (size_t k = 0; k < points.size(); ++k) addItem(points[k].name, points[k].definition, points[k].visible, 13, int(k), "point-ref");
        group->setExpanded(true);
    }
    m_viewport->setRefPlanes(planes);
    m_viewport->setRefAxesPoints(axes, points);
    for (int i = 0; i < m_doc.count(); ++i) {
        const geom::Part& p = m_doc.part(i);
        auto* item = new QTreeWidgetItem(m_tree, {QString::fromStdString(p.name)});
        item->setData(0, Qt::UserRole, i);
        item->setData(0, Qt::UserRole + 1, -1);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsEditable);
        item->setCheckState(0, p.visible ? Qt::Checked : Qt::Unchecked);
        if (p.color >= 0) {
            QPixmap sw(12, 12);
            sw.fill(Qt::transparent);
            QPainter pa(&sw);
            pa.setRenderHint(QPainter::Antialiasing);
            pa.setPen(QColor(0, 0, 0, 120));
            pa.setBrush(QColor(QRgb(p.color)));
            pa.drawRoundedRect(QRectF(0.5, 0.5, 11, 11), 2.5, 2.5);
            pa.end();
            item->setIcon(0, QIcon(sw));
        }
        if (!p.visible) item->setForeground(0, m_tree->palette().color(QPalette::Disabled, QPalette::Text));
        if (i == current) cur = item;
        // Fonctions de construction (double-clic : modifier) ; l'esquisse en sous-élément.
        for (size_t k = 0; k < p.history.size(); ++k) {
            const geom::Feature& f = p.history[k];
            auto* fi = new QTreeWidgetItem(item, {QString::fromStdString(geom::featureSummary(f))});
            fi->setData(0, Qt::UserRole, i);
            fi->setData(0, Qt::UserRole + 1, int(k));
            fi->setData(0, Qt::UserRole + 2, 1);
            const char* icon = "longueur";
            switch (f.kind) {
            case geom::FeatureKind::Base: icon = "ouvrir"; break;
            case geom::FeatureKind::Extrude: icon = f.op == geom::FeatureOp::Cut ? "f-enlevement" : "extruder"; break;
            case geom::FeatureKind::Revolve: icon = "revolution"; break;
            case geom::FeatureKind::Box: icon = "boite"; break;
            case geom::FeatureKind::Cylinder: icon = "cylindre"; break;
            case geom::FeatureKind::Frozen: icon = "longueur"; break;
            case geom::FeatureKind::Move: icon = "deplacer"; break;
            case geom::FeatureKind::Fillet: icon = "f-conge"; break;
            case geom::FeatureKind::Chamfer: icon = "f-chanfrein"; break;
            }
            fi->setIcon(0, ribbonIcon(QLatin1String(icon)));
            fi->setToolTip(0, geom::isParametric(f.kind) || f.kind == geom::FeatureKind::Move
                                  ? QStringLiteral("Double-clic : modifier. Clic droit : autres actions.")
                                  : QStringLiteral("Forme figée (pièce importée ou modification directe) : non modifiable."));
            if (f.kind == geom::FeatureKind::Extrude || f.kind == geom::FeatureKind::Revolve) {
                auto* si = new QTreeWidgetItem(fi, {QStringLiteral("Esquisse (%1)").arg(QString::fromStdString(f.sketchLabel.empty() ? "plan" : f.sketchLabel))});
                si->setData(0, Qt::UserRole, i);
                si->setData(0, Qt::UserRole + 1, int(k));
                si->setData(0, Qt::UserRole + 2, 2);
                si->setIcon(0, ribbonIcon(QStringLiteral("mode-esquisse")));
                si->setToolTip(0, QStringLiteral("Double-clic : modifier l'esquisse, puis « Extruder » ou « Terminer » pour recalculer."));
            }
        }
        if (i == current && !p.history.empty()) item->setExpanded(true);
    }
    m_tree->setCurrentItem(cur);
    m_treeSync = false;
    m_viewport->select(cur ? current : -1);
    showProps(cur ? current : -1);
    hideMiniBar();
    updateActionStates();
}

void MainWindow::showAssistant() {
    m_aiDock->show();
    m_aiDock->raise();
    m_aiPanel->focusInput();
}

void MainWindow::syncFromDocument() {
    const int cur = std::min(currentPart(), m_doc.count() - 1);
    m_viewport->setParts(m_doc.parts());
    rebuildTree(cur);
}

void MainWindow::undoAction() {
    if (m_sketching) { m_canvas->undo(); return; }
    if (m_featEdit.part >= 0) cancelFeatureEdit();   // les indices de pièces / fonctions vont changer
    if (!m_doc.undo()) { statusBar()->showMessage(QStringLiteral("Rien à annuler."), 3000); return; }
    syncFromDocument();
    statusBar()->showMessage(QStringLiteral("Modification annulée."), 3000);
}

void MainWindow::redoAction() {
    if (m_sketching) { m_canvas->redo(); return; }
    if (m_featEdit.part >= 0) cancelFeatureEdit();   // les indices de pièces / fonctions vont changer
    if (!m_doc.redo()) { statusBar()->showMessage(QStringLiteral("Rien à rétablir."), 3000); return; }
    syncFromDocument();
    statusBar()->showMessage(QStringLiteral("Modification rétablie."), 3000);
}

void MainWindow::exportAs(bool stl) {
    if (m_doc.empty()) {
        QMessageBox::information(this, QStringLiteral("Exporter"),
                                 QStringLiteral("Aucune pièce à exporter. Ouvrez ou créez d'abord une pièce."));
        return;
    }
    QString path = QFileDialog::getSaveFileName(
        this, stl ? QStringLiteral("Exporter en STL") : QStringLiteral("Exporter en STEP"),
        inLastDir(DirKind::Save, QString::fromStdString(m_doc.part(0).name)),
        stl ? QStringLiteral("STL (*.stl)") : QStringLiteral("STEP (*.step *.stp)"));
    if (path.isEmpty()) return;
    rememberDir(DirKind::Save, path);
    const QString lower = path.toLower();
    if (stl && !lower.endsWith(".stl")) path += ".stl";
    if (!stl && !lower.endsWith(".step") && !lower.endsWith(".stp")) path += ".step";

    // Copies profondes : le calcul tourne en arrière-plan sans toucher aux formes affichées.
    // Le STEP garde une pièce nommée par entrée de l'arbre ; le STL n'exporte que les pièces visibles.
    std::vector<geom::NamedShape> parts;
    for (const geom::Part& part : m_doc.parts())
        parts.push_back({part.name, BRepBuilderAPI_Copy(part.shape, true, false).Shape()});
    const TopoDS_Shape visible = BRepBuilderAPI_Copy(m_doc.asCompound(true), true, false).Shape();
    const std::string p = path.toStdString();
    beginBusy(QStringLiteral("Export en cours…"));
    core::TaskScheduler::instance().submit([this, p, parts, visible, stl, path](const core::CancelToken&) {
        const geom::IoResult r = stl ? geom::writeStl(p, visible) : geom::writeStepParts(p, parts);
        QMetaObject::invokeMethod(this, [this, r, path] {
            endBusy();
            if (r.ok)
                statusBar()->showMessage(QStringLiteral("Exporté : %1").arg(path), 8000);
            else {
                statusBar()->clearMessage();
                showError(QStringLiteral("Export impossible"), QString::fromStdString(r.message));
            }
        }, Qt::QueuedConnection);
    });
}

// ---------- Création de pièces simples ----------

bool MainWindow::askValues(const QString& title, const QStringList& labels,
                           const QList<double>& defaults, QList<double>& out, bool allowNegative) {
    QDialog dlg(this);
    dlg.setWindowTitle(title);
    auto* form = new QFormLayout(&dlg);
    QList<QDoubleSpinBox*> spins;
    for (int i = 0; i < labels.size(); ++i) {
        auto* s = new ExprSpinBox(&dlg);
        s->setRange(allowNegative ? -100000.0 : 0.001, 100000.0);
        s->setDecimals(3);
        s->setSuffix(QStringLiteral(" mm"));
        s->setValue(defaults.value(i, 10.0));
        form->addRow(labels[i], s);
        spins << s;
    }
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return false;
    out.clear();
    for (auto* s : spins) out << s->value();
    return true;
}

void MainWindow::createBox() {
    QList<double> v;
    if (!askValues(QStringLiteral("Boîte"), {"Longueur (X)", "Largeur (Y)", "Hauteur (Z)"}, {50, 30, 20}, v))
        return;
    geom::Feature f;
    f.kind = geom::FeatureKind::Box;
    f.name = "Boîte";
    f.sx = v[0]; f.sy = v[1]; f.sz = v[2];
    TopoDS_Shape shape;
    if (const geom::IoResult r = geom::rebuildPart({f}, shape); !r.ok) {
        showError(QStringLiteral("Boîte"), QString::fromStdString(r.message));
        return;
    }
    addPart(QStringLiteral("Boîte %1").arg(m_doc.count() + 1), shape);
    m_doc.setHistory(m_doc.count() - 1, {f});
    rebuildTree(m_doc.count() - 1);
}

void MainWindow::createCylinder() {
    QList<double> v;
    if (!askValues(QStringLiteral("Cylindre"), {"Rayon", "Hauteur"}, {15, 40}, v)) return;
    geom::Feature f;
    f.kind = geom::FeatureKind::Cylinder;
    f.name = "Cylindre";
    f.radius = v[0];
    f.height = v[1];
    TopoDS_Shape shape;
    if (const geom::IoResult r = geom::rebuildPart({f}, shape); !r.ok) {
        showError(QStringLiteral("Cylindre"), QString::fromStdString(r.message));
        return;
    }
    addPart(QStringLiteral("Cylindre %1").arg(m_doc.count() + 1), shape);
    m_doc.setHistory(m_doc.count() - 1, {f});
    rebuildTree(m_doc.count() - 1);
}

// ---------- Plans 2D (DXF) ----------

void MainWindow::importDxfExtrude() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Importer un profil DXF"), lastDir(DirKind::Open), QStringLiteral("DXF (*.dxf)"));
    if (path.isEmpty()) return;
    rememberDir(DirKind::Open, path);
    QList<double> v;
    if (!askValues(QStringLiteral("Extrusion"), {QStringLiteral("Distance d'extrusion")}, {10}, v)) return;
    const double dist = v[0];
    const QString name = QFileInfo(path).completeBaseName();
    const std::string p = path.toStdString();
    statusBar()->showMessage(QStringLiteral("Import du DXF…"));

    core::TaskScheduler::instance().submit([this, p, name, dist](const core::CancelToken&) {
        geom::Drawing drawing;
        geom::DxfReport report;
        geom::ProfileResult profile;
        TopoDS_Shape shape;
        geom::IoResult r = geom::readDxf(p, drawing, report);
        if (r.ok) r = geom::buildProfile(drawing, profile);
        if (r.ok) r = geom::extrude(profile, dist, shape);
        QMetaObject::invokeMethod(this, [this, name, shape, r, report, profile] {
            statusBar()->clearMessage();
            if (!r.ok) {
                showError(QStringLiteral("Import DXF impossible"), QString::fromStdString(r.message));
                return;
            }
            addPart(name, shape);
            QStringList notes;
            if (!report.skipped.empty()) {
                QStringList l;
                for (const auto& kv : report.skipped)
                    l << QStringLiteral("%1 ×%2").arg(QString::fromStdString(kv.first)).arg(kv.second);
                notes << QStringLiteral("Entités ignorées (non prises en charge) : %1.").arg(l.join(QStringLiteral(", ")));
            }
            if (profile.openChains > 0)
                notes << QStringLiteral("%1 contour(s) non fermé(s) ignoré(s).").arg(profile.openChains);
            if (!notes.isEmpty())
                QMessageBox::information(this, QStringLiteral("Import DXF"), notes.join(QLatin1Char('\n')));
            statusBar()->showMessage(QStringLiteral("« %1 » extrudé.").arg(name), 6000);
        }, Qt::QueuedConnection);
    });
}

void MainWindow::exportFaceDxf() {
    TopoDS_Face face;
    int facePart = -1;
    if (!selectedFace(face, facePart)) {
        QMessageBox::information(this, QStringLiteral("Exporter le contour"),
            QStringLiteral("Activez « Sélectionner des faces » dans le menu Sélection, puis cliquez une face plane de la pièce."));
        return;
    }
    geom::Drawing drawing;
    const geom::IoResult fr = geom::faceToDrawing(face, drawing);
    if (!fr.ok) {
        showError(QStringLiteral("Export du contour"), QString::fromStdString(fr.message));
        return;
    }
    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Exporter le contour en DXF"),
                                                inLastDir(DirKind::Save, QStringLiteral("contour")), QStringLiteral("DXF (*.dxf)"));
    if (path.isEmpty()) return;
    rememberDir(DirKind::Save, path);
    if (!path.toLower().endsWith(QStringLiteral(".dxf"))) path += QStringLiteral(".dxf");
    const geom::IoResult wr = geom::writeDxf(path.toStdString(), drawing);
    if (!wr.ok) {
        showError(QStringLiteral("Export du contour"), QString::fromStdString(wr.message));
        return;
    }
    const geom::Bounds2D b = geom::boundsOf(drawing);
    statusBar()->showMessage(QStringLiteral("Contour exporté : %1 × %2 mm, %3 entités — %4")
                                 .arg(num(b.xmax - b.xmin, 2)).arg(num(b.ymax - b.ymin, 2))
                                 .arg(drawing.entities.size()).arg(path), 10000);
}

// ---------- Esquisse ----------

namespace {
QString planeName(geom::SketchPlane p) {
    switch (p) {
    case geom::SketchPlane::XY: return QStringLiteral("Dessus / Dessous");
    case geom::SketchPlane::XZ: return QStringLiteral("Face / Arrière");
    case geom::SketchPlane::YZ: return QStringLiteral("Gauche / Droite");
    }
    return QString();
}
}

QAction* MainWindow::setActionIcon(QAction* a, const QString& name) {
    a->setProperty("ribbonIcon", name);
    a->setIcon(ribbonIcon(name));
    if (!m_iconActions.contains(name)) m_iconActions.insert(name, a);
    return a;
}

QAction* MainWindow::iconAction(const QString& name) const {
    QAction* a = m_iconActions.value(name);
    Q_ASSERT_X(a, "iconAction", qPrintable(name));
    return a;
}

void MainWindow::buildRibbon() {
    // Ruban à icônes (demande de Vincent Belloy) : mêmes actions que les menus, regroupées par métier.
    m_ribbon = new Ribbon;
    auto* bar = new QToolBar(QStringLiteral("Ruban"), this);
    bar->setObjectName(QStringLiteral("ribbonBar"));
    bar->setMovable(false);
    bar->setFloatable(false);
    bar->toggleViewAction()->setEnabled(false);
    bar->addWidget(m_ribbon);
    bar->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    addToolBar(Qt::TopToolBarArea, bar);
    auto A = [this](const char* n) { return iconAction(QLatin1String(n)); };
    // Libellés courts du ruban (les menus gardent le texte complet, repris en info-bulle).
    const std::pair<const char*, const char*> shortLabels[] = {
        {"nouveau", "Nouveau"}, {"ouvrir", "Ouvrir"}, {"enregistrer-sous", "Enregistrer sous"},
        {"export-step", "Export STEP"}, {"export-stl", "Export STL"}, {"export-image", "Export image"}, {"ajuster", "Ajuster"},
        {"esquisse-plan", "Sur le plan Dessus"}, {"esquisse-face", "Sur une face"}, {"esquisse-contour", "Contour d'une face"},
        {"projection", "Projection"}, {"eclater-polylignes", "Éclater"}, {"import-dxf", "Importer DXF"},
        {"import-svg", "Importer SVG"}, {"export-dxf", "Exporter DXF"}, {"extruder", "Extruder"},
        {"revolution", "Révolution"}, {"quitter-esquisse", "Quitter"}, {"boite", "Boîte"}, {"cylindre", "Cylindre"},
        {"eclater-piece", "Éclater en corps"}, {"supprimer", "Supprimer"}, {"longueur", "Longueur"},
        {"trou-diametre", "Ø du trou"}, {"trou-deplacer", "Déplacer un trou"}, {"arrondi-rayon", "Rayon d'arrondi"},
        {"aide", "Comment faire ?"}, {"sel-pieces", "Pièces"}, {"sel-faces", "Faces"}, {"mesurer", "Mesure"},
        {"cote-garder", "Conserver la cote"}, {"cotes-effacer", "Effacer les cotes"}, {"plan-2d", "Plan 2D (DXF)"},
        {"contour-face-dxf", "Contour de face (DXF)"}, {"devis", "Nouveau devis"}, {"tarifs", "Tarifs"},
        {"dossier", "Devis enregistrés"}, {"deplacer", "Déplacer"}, {"f-conge", "Congé"}, {"f-chanfrein", "Chanfrein"},
        {"style-affichage", "Style"}, {"coupe", "Vue en coupe"}, {"section-props", "Propriétés de section"},
        {"orientation", "Orientation"}, {"perspective", "Perspective"}, {"fond", "Fond"},
        {"materiau", "Matériau"}, {"masse", "Masse"}, {"copier", "Copier"}, {"coller", "Coller"},
        {"tout-selectionner", "Tout sélectionner"}, {"plan-ref", "Plan"}, {"plan-decale", "Décalé"},
        {"plan-3points", "3 points"}, {"plan-milieu", "Milieu"}, {"plan-perpendiculaire", "Perpendiculaire"},
        {"plan-incline", "Incliné"}, {"plan-incline-arete", "Incliné sur arête"}, {"assistant-ia", "Assistant IA"}, {"axe-ref", "Axe"}, {"point-ref", "Point"}};
    for (const auto& [icon, label] : shortLabels) {
        QAction* a = A(icon);
        QString full = a->text();
        full.remove(QLatin1Char('&'));
        if (a->toolTip().remove(QLatin1Char('&')) == a->iconText()) a->setToolTip(full);
        a->setIconText(QString::fromUtf8(label));
    }

    const int home = m_ribbon->addTab(QStringLiteral("Accueil"));
    RibbonGroup* g = m_ribbon->addGroup(home, QStringLiteral("Fichier"));
    g->addLarge(A("nouveau"));
    g->addLarge(A("ouvrir"));
    g->addLarge(A("enregistrer"));
    g->addSmall(A("enregistrer-sous"));
    g->addSmall(A("export-step"));
    g->addSmall(A("export-stl"));
    g = m_ribbon->addGroup(home, QStringLiteral("Mode"));
    g->addLarge(m_mode3D);
    g->addLarge(m_modeSketch);
    g->addLarge(m_explodeAction);
    g->addTallWidget(m_explodeSlider);
    g = m_ribbon->addGroup(home, QStringLiteral("Vue"));
    g->addLarge(A("ajuster"));
    g->addSmall(A("vue-iso"));
    g->addSmall(A("vue-face"));
    g->addSmall(A("vue-dessus"));
    g->addSmall(A("vue-droite"));
    g->addSmall(A("plans"));
    g = m_ribbon->addGroup(home, QStringLiteral("Affichage"));
    if (QToolButton* b = g->addLarge(A("style-affichage"))) b->setPopupMode(QToolButton::InstantPopup);
    g->addLarge(A("coupe"));
    g->addSmall(A("orientation"));
    g->addSmall(A("perspective"));
    g->addSmall(A("fond"));
    g = m_ribbon->addGroup(home, QStringLiteral("Historique"));
    g->addLarge(A("annuler"));
    g->addLarge(A("retablir"));

    m_sketchTab = m_ribbon->addTab(QStringLiteral("Esquisse"));
    g = m_ribbon->addGroup(m_sketchTab, QStringLiteral("Créer"));
    // Groupes secondaires de l'onglet Esquisse en icônes seules (info-bulles) : l'onglet tient sur 1366 px.
    g->addIconGrid({A("esquisse-nouvelle"), A("esquisse-plan"), A("esquisse-face"), A("esquisse-contour")}, 3);
    g = m_ribbon->addGroup(m_sketchTab, QStringLiteral("Dessin"));
    for (QAction* a : m_sketchTools) {
        if (a->property("ribbonIcon").toString() == QLatin1String("selection")) g->addLarge(a);
    }
    for (QAction* a : m_sketchTools) {
        const QString n = a->property("ribbonIcon").toString();
        if (n == QLatin1String("ligne") || n == QLatin1String("rectangle") || n == QLatin1String("cercle") || n == QLatin1String("arc"))
            g->addLarge(a);
    }
    g = m_ribbon->addGroup(m_sketchTab, QStringLiteral("Modifier"));
    for (QAction* a : m_sketchTools) {
        const QString n = a->property("ribbonIcon").toString();
        if (n == QLatin1String("conge") || n == QLatin1String("chanfrein")) g->addSmall(a);
    }
    g->addSmall(m_editSketchAction);
    g->addLarge(A("eclater-polylignes"));
    g = m_ribbon->addGroup(m_sketchTab, QStringLiteral("Contraintes"));
    g->addLarge(m_dimensionAction);
    g->addIconGrid(m_constraintActions, 3);
    g = m_ribbon->addGroup(m_sketchTab, QStringLiteral("Affichage"));
    g->addSmallWidget(m_gridCheck);
    g->addSmallWidget(m_gridStep);
    g->addSmallWidget(m_dimsCheck);
    g = m_ribbon->addGroup(m_sketchTab, QStringLiteral("Saisie"));
    g->addTallWidget(m_valueEdit);
    g = m_ribbon->addGroup(m_sketchTab, QStringLiteral("Fichiers"));
    g->addIconGrid({A("import-dxf"), A("import-svg"), A("export-dxf")}, 3);
    g = m_ribbon->addGroup(m_sketchTab, QStringLiteral("Vers la 3D"));
    g->addLarge(A("extruder"));
    g->addLarge(A("revolution"));
    g->addLarge(A("quitter-esquisse"));

    const int feat = m_ribbon->addTab(QStringLiteral("Fonctions"));
    g = m_ribbon->addGroup(feat, QStringLiteral("Primitives"));
    g->addLarge(A("boite"));
    g->addLarge(A("cylindre"));
    g = m_ribbon->addGroup(feat, QStringLiteral("Référence"));
    if (QToolButton* b = g->addLarge(A("plan-ref"))) b->setPopupMode(QToolButton::MenuButtonPopup);
    g->addSmall(A("plan-3points"));
    g->addSmall(A("plan-milieu"));
    g->addSmall(A("plan-perpendiculaire"));
    g->addSmall(A("plan-incline"));
    if (QToolButton* b = g->addLarge(A("axe-ref"))) b->setPopupMode(QToolButton::MenuButtonPopup);
    if (QToolButton* b = g->addLarge(A("point-ref"))) b->setPopupMode(QToolButton::MenuButtonPopup);
    g = m_ribbon->addGroup(feat, QStringLiteral("Arêtes"));
    g->addLarge(A("f-conge"));
    g->addLarge(A("f-chanfrein"));
    g = m_ribbon->addGroup(feat, QStringLiteral("Pièce"));
    g->addSmall(A("copier"));
    g->addSmall(A("coller"));
    g->addSmall(A("tout-selectionner"));
    g->addLarge(A("deplacer"));
    g->addLarge(A("eclater-piece"));
    g->addLarge(A("supprimer"));
    g = m_ribbon->addGroup(feat, QStringLiteral("IA"));
    g->addLarge(A("assistant-ia"));

    const int direct = m_ribbon->addTab(QStringLiteral("Édition directe"));
    g = m_ribbon->addGroup(direct, QStringLiteral("Modifier la géométrie"));
    g->addLarge(A("longueur"));
    g->addLarge(A("trou-diametre"));
    g->addLarge(A("trou-deplacer"));
    g->addLarge(A("arrondi-rayon"));
    g = m_ribbon->addGroup(direct, QStringLiteral("Aide"));
    g->addLarge(A("aide"));

    const int eval = m_ribbon->addTab(QStringLiteral("Évaluer"));
    g = m_ribbon->addGroup(eval, QStringLiteral("Sélection"));
    g->addLarge(m_pickPart);
    g->addLarge(m_pickFace);
    g->addLarge(m_pickMeasure);
    g->addLarge(m_pickPoints);
    g = m_ribbon->addGroup(eval, QStringLiteral("Cotes"));
    g->addLarge(A("cote-garder"));
    g->addLarge(A("cotes-effacer"));
    g = m_ribbon->addGroup(eval, QStringLiteral("Masse"));
    g->addLarge(A("materiau"));
    g->addLarge(A("masse"));
    g = m_ribbon->addGroup(eval, QStringLiteral("Coupe"));
    g->addLarge(A("coupe"));
    g->addLarge(A("section-props"));

    const int drawing = m_ribbon->addTab(QStringLiteral("Mise en plan"));
    g = m_ribbon->addGroup(drawing, QStringLiteral("Plan"));
    g->addLarge(A("projection"));
    g->addLarge(A("plan-2d"));
    g->addLarge(A("contour-face-dxf"));
    g->addLarge(A("export-image"));

    const int quote = m_ribbon->addTab(QStringLiteral("Devis"));
    g = m_ribbon->addGroup(quote, QStringLiteral("Chiffrage"));
    g->addLarge(A("devis"));
    g->addLarge(A("tarifs"));
    g->addLarge(A("dossier"));
    m_ribbon->setCurrentTab(home);
}

void MainWindow::buildSketchToolbar() {
    // Outils d'esquisse : actions de la fenêtre (raccourcis actifs même si l'onglet n'est pas affiché),
    // placées dans l'onglet « Esquisse » du ruban par buildRibbon().
    auto* group = new QActionGroup(this);
    group->setExclusive(true);
    auto tool = [this, group](const QString& text, const char* icon, const QKeySequence& key, SketchCanvas::Tool t) {
        QAction* a = setActionIcon(new QAction(text, this), QLatin1String(icon));
        addAction(a);
        a->setCheckable(true);
        a->setShortcut(key);
        a->setToolTip(QStringLiteral("%1 (%2)").arg(text, key.toString(QKeySequence::NativeText)));
        group->addAction(a);
        connect(a, &QAction::triggered, this, [this, t] { m_canvas->setTool(t); });
        m_sketchOnly << a;
        return a;
    };
    tool(QStringLiteral("Sélection"), "selection", QKeySequence(Qt::Key_S), SketchCanvas::Tool::Select);
    QAction* line = tool(QStringLiteral("Ligne"), "ligne", QKeySequence(Qt::Key_L), SketchCanvas::Tool::Line);
    tool(QStringLiteral("Rectangle"), "rectangle", QKeySequence(Qt::Key_R), SketchCanvas::Tool::Rectangle);
    tool(QStringLiteral("Cercle"), "cercle", QKeySequence(Qt::Key_C), SketchCanvas::Tool::Circle);
    tool(QStringLiteral("Arc"), "arc", QKeySequence(Qt::Key_A), SketchCanvas::Tool::Arc);
    tool(QStringLiteral("Congé"), "conge", QKeySequence(Qt::Key_F), SketchCanvas::Tool::Fillet)
        ->setToolTip(QStringLiteral("Congé (F) : arrondi entre deux lignes, cliquez le coin. Rayon : tapez-le dans la zone de saisie + Entrée."));
    tool(QStringLiteral("Chanfrein"), "chanfrein", QKeySequence(Qt::Key_H), SketchCanvas::Tool::Chamfer)
        ->setToolTip(QStringLiteral("Chanfrein (H) entre deux lignes : cliquez le coin. Distance : tapez-la dans la zone de saisie + Entrée."));
    line->setChecked(true);
    m_canvas->setTool(SketchCanvas::Tool::Line);
    m_sketchTools = group->actions();

    m_gridCheck = new QCheckBox(QStringLiteral("Grille"));
    m_gridCheck->setChecked(true);
    connect(m_gridCheck, &QCheckBox::toggled, this, [this](bool on) { m_canvas->setGridSnap(on); });
    m_gridStep = new ExprSpinBox;
    m_gridStep->setRange(0.01, 1000.0);
    m_gridStep->setDecimals(2);
    m_gridStep->setValue(1.0);
    m_gridStep->setSuffix(QStringLiteral(" mm"));
    m_gridStep->setToolTip(QStringLiteral("Pas de la grille"));
    connect(m_gridStep, &QDoubleSpinBox::valueChanged, this, [this](double v) { m_canvas->setGridStep(v); });
    m_dimsCheck = new QCheckBox(QStringLiteral("Cotes"));
    m_dimsCheck->setToolTip(QStringLiteral("Affiche toutes les longueurs, diamètres, rayons et angles de l'esquisse."));
    connect(m_dimsCheck, &QCheckBox::toggled, this, [this](bool on) { m_canvas->setShowDimensions(on); });

    m_editSketchAction = setActionIcon(new QAction(QStringLiteral("Modifier"), this), QStringLiteral("modifier"));
    addAction(m_editSketchAction);
    m_editSketchAction->setShortcut(QKeySequence(Qt::Key_E));
    m_editSketchAction->setToolTip(QStringLiteral("Modifier (E) l'entité sélectionnée (longueur, angle, rayon…) ou l'angle entre deux lignes (Ctrl+clic)."));
    connect(m_editSketchAction, &QAction::triggered, this, [this] { m_canvas->editSelection(); });
    m_sketchOnly << m_editSketchAction;

    // Contraintes : cote pilotante (D) et relations, appliquées à la sélection de l'outil Sélection.
    m_dimensionAction = setActionIcon(new QAction(QStringLiteral("Coter"), this), QStringLiteral("coter"));
    addAction(m_dimensionAction);
    m_dimensionAction->setShortcut(QKeySequence(Qt::Key_D));
    m_dimensionAction->setToolTip(QStringLiteral("Coter (D) : cote pilotante sur la sélection — ligne : longueur ; cercle : Ø ; arc : R ; "
                                                 "deux lignes : angle (ou distance si parallèles) ; deux entités : distance.\n"
                                                 "Double-clic sur une cote pour changer sa valeur."));
    connect(m_dimensionAction, &QAction::triggered, this, [this] { m_canvas->dimensionSelection(); });
    m_sketchOnly << m_dimensionAction;
    struct Rel { const char* text; const char* icon; geom::ConstraintType type; const char* help; };
    const Rel rels[] = {
        {"Horizontale", "c-horizontal", geom::ConstraintType::Horizontal, "une ou plusieurs lignes"},
        {"Verticale", "c-vertical", geom::ConstraintType::Vertical, "une ou plusieurs lignes"},
        {"Coïncidente", "c-coincident", geom::ConstraintType::Coincident, "deux entités : leurs points les plus proches sont réunis"},
        {"Parallèle", "c-parallel", geom::ConstraintType::Parallel, "deux lignes"},
        {"Perpendiculaire", "c-perpendicular", geom::ConstraintType::Perpendicular, "deux lignes"},
        {"Égale", "c-equal", geom::ConstraintType::Equal, "lignes (même longueur) ou cercles / arcs (même rayon)"},
        {"Tangente", "c-tangent", geom::ConstraintType::Tangent, "une ligne et un cercle / arc, ou deux cercles / arcs"},
        {"Concentrique", "c-concentric", geom::ConstraintType::Concentric, "deux cercles / arcs"},
        {"Fixe", "c-fixed", geom::ConstraintType::Fixed, "entités qui ne doivent plus bouger"},
        {"Milieu", "c-midpoint", geom::ConstraintType::Midpoint, "une ligne et l'entité dont un point ira en son milieu"},
        {"Point sur", "c-pointon", geom::ConstraintType::PointOnEntity, "une entité et l'entité dont le point le plus proche ira dessus"},
    };
    QMenu* relMenu = nullptr;
    for (QAction* a : menuBar()->actions())
        if (a->menu() && a->text().contains(QStringLiteral("Esquisse"))) {
            relMenu = a->menu()->addMenu(QStringLiteral("&Contraintes"));
            relMenu->addAction(m_dimensionAction);
            relMenu->addSeparator();
            break;
        }
    for (const Rel& r : rels) {
        QAction* a = setActionIcon(new QAction(QString::fromUtf8(r.text), this), QLatin1String(r.icon));
        a->setToolTip(QStringLiteral("%1 : sélectionnez %2.").arg(QString::fromUtf8(r.text), QString::fromUtf8(r.help)));
        const geom::ConstraintType t = r.type;
        connect(a, &QAction::triggered, this, [this, t] { m_canvas->applyConstraint(t); });
        m_sketchOnly << a;
        m_constraintActions.push_back(a);
        if (relMenu) relMenu->addAction(a);
    }
    QAction* delRel = setActionIcon(new QAction(QStringLiteral("Supprimer les contraintes"), this), QStringLiteral("c-supprimer"));
    delRel->setToolTip(QStringLiteral("Supprime les contraintes et cotes des entités sélectionnées (toutes si rien n'est sélectionné)."));
    connect(delRel, &QAction::triggered, this, [this] { m_canvas->removeSelectionConstraints(); });
    m_sketchOnly << delRel;
    m_constraintActions.push_back(delRel);
    QAction* showRel = setActionIcon(new QAction(QStringLiteral("Afficher les relations"), this), QStringLiteral("c-afficher"));
    showRel->setCheckable(true);
    showRel->setChecked(true);
    showRel->setToolTip(QStringLiteral("Affiche ou masque les symboles des relations (H, V, //, ⊥…). Les cotes restent affichées."));
    connect(showRel, &QAction::toggled, this, [this](bool on) { m_canvas->setShowConstraints(on); });
    m_constraintActions.push_back(showRel);
    if (relMenu) {
        relMenu->addSeparator();
        relMenu->addAction(delRel);
        relMenu->addAction(showRel);
    }

    m_valueEdit = new QLineEdit;
    m_valueEdit->setPlaceholderText(QStringLiteral("Saisie : x;y, longueur;angle, rayon…"));
    m_valueEdit->setToolTip(QStringLiteral("x;y = point ; longueur;angle = ligne ; largeur;hauteur = rectangle ; rayon = cercle, congé ; distance = chanfrein"));
    m_valueEdit->setMinimumWidth(170);
    connect(m_valueEdit, &QLineEdit::returnPressed, this, [this] {
        m_canvas->enterValues(m_valueEdit->text());
        m_valueEdit->clear();
    });
}

void MainWindow::toggleSketch3D() {
    if (m_sketching) {
        setSketching(false);
        if (m_hasSketch && m_sketchPlaced && !m_canvas->drawing().entities.empty())
            statusBar()->showMessage(QStringLiteral("Vue 3D : l'esquisse reste affichée en bleu. F3 ou « Esquisse » pour y revenir."), 6000);
    } else if (m_hasSketch) {
        resumeSketch();
    } else {
        chooseSketchSupport();
    }
}

void MainWindow::chooseSketchSupport() {
    // Une face plane déjà sélectionnée : l'esquisse s'y pose directement.
    TopoDS_Face face;
    int part = -1;
    if (selectedFace(face, part) && !geom::isMeshFace(face)) {
        geom::Drawing outline;
        if (geom::faceToDrawing(face, outline).ok) {
            startSketchOnFace(false);
            return;
        }
    }
    if (m_doc.empty()) {   // rien à cliquer : plan XY directement
        startSketch(geom::SketchPlane::XY);
        return;
    }
    m_viewport->beginSketchSupportPick();
    const QString msg = QStringLiteral("Nouvelle esquisse : cliquez un plan (Face, Dessus, Droite, plan de référence) ou une face plane d'une pièce. Échap ou clic droit : annuler.");
    statusBar()->showMessage(msg);
    log(msg);
}

void MainWindow::updateSketchOverlay() {
    if (m_sketching || !m_hasSketch || !m_sketchPlaced || m_canvas->drawing().entities.empty()) {
        m_viewport->setSketchOverlay(TopoDS_Shape());
        return;
    }
    m_viewport->setSketchOverlay(geom::drawingToEdges(m_canvas->drawing(), m_sketchFrame));
}

void MainWindow::setSketching(bool on) {
    m_sketching = on;
    if (m_mode3D) {
        m_mode3D->setChecked(!on);
        m_modeSketch->setChecked(on);
    }
    updateSketchOverlay();
    m_stack->setCurrentWidget(on ? static_cast<QWidget*>(m_canvas) : static_cast<QWidget*>(m_viewport));
    if (m_ribbon) {
        // Onglet utile mis en avant : Esquisse pendant une esquisse, Accueil en revenant à la 3D.
        if (on) m_ribbon->setCurrentTab(m_sketchTab);
        else if (m_ribbon->currentTab() == m_sketchTab) m_ribbon->setCurrentTab(0);
    }
    for (QAction* a : m_sketchOnly) a->setEnabled(on);
    for (QAction* a : m_modelOnly) a->setEnabled(!on);
    hideMiniBar();
    updateActionStates();
    if (m_resumeSketchAction) m_resumeSketchAction->setEnabled(!on && m_hasSketch);
    if (on) {
        m_canvas->setFocus();
        statusBar()->showMessage(QStringLiteral("Esquisse : %1.").arg(m_sketchLabel), 6000);
    }
}

bool MainWindow::confirmReplaceSketch() {
    if (!m_hasSketch || m_canvas->drawing().entities.empty()) return true;
    return QMessageBox::question(this, QStringLiteral("Nouvelle esquisse"),
               QStringLiteral("L'esquisse actuelle sera remplacée (elle n'est pas enregistrée). Continuer ?"))
           == QMessageBox::Yes;
}

void MainWindow::startSketch(geom::SketchPlane plane) {
    if (!confirmReplaceSketch()) return;
    m_sketchFrame = geom::frameOf(plane);
    m_sketchLabel = QStringLiteral("plan %1").arg(planeName(plane));
    m_sketchTarget = m_tree->currentItem() ? m_tree->currentItem()->data(0, Qt::UserRole).toInt() : -1;
    m_sketchOnFace = false;
    m_sketchPlaced = true;
    m_canvas->newSketch();
    m_canvas->setReference(geom::Drawing{});
    m_hasSketch = true;
    setSketching(true);
}

void MainWindow::startSketchOnRefPlane(int index) {
    const auto& planes = m_doc.refPlanes();
    if (index < 0 || index >= int(planes.size())) return;
    if (m_featEdit.part >= 0) cancelFeatureEdit();
    if (!confirmReplaceSketch()) return;
    geom::Frame3 f = planes[size_t(index)].frame;
    geom::normalizeFrame(f);
    m_sketchFrame = f;
    m_sketchLabel = QString::fromStdString(planes[size_t(index)].name);
    // Pièce visée : la pièce choisie dans l'arbre, sinon la seule pièce du document.
    m_sketchTarget = currentPart() >= 0 ? currentPart() : (m_doc.count() == 1 ? 0 : -1);
    m_sketchOnFace = false;
    m_sketchPlaced = true;
    m_canvas->newSketch();
    m_canvas->setReference(geom::Drawing{});
    m_hasSketch = true;
    setSketching(true);
}

// ---------- Plans de référence ----------

void MainWindow::startRefPlane(RefPlaneMethod m) {
    if (m_sketching) setSketching(false);
    if (m_explodeAction && m_explodeAction->isChecked()) setExploded(false, false);   // positions réelles des pièces
    hideMiniBar();
    using K = OcctViewport::RefKind;
    std::vector<K> steps;
    QString msg;
    bool needsPart = true;
    switch (m) {
    case RefPlaneMethod::Offset:
        steps = {K::Plane};
        needsPart = false;
        msg = QStringLiteral("Plan décalé : cliquez le plan de départ (Face, Dessus, Droite, plan de référence) ou une face plane.");
        break;
    case RefPlaneMethod::ThreePoints:
        steps = {K::Point, K::Point, K::Point};
        msg = QStringLiteral("Plan par 3 points : cliquez trois sommets (ou des points sur des arêtes ou des faces).");
        break;
    case RefPlaneMethod::Mid:
        steps = {K::Plane, K::Plane};
        needsPart = false;
        msg = QStringLiteral("Plan milieu : cliquez deux plans ou faces planes (parallèles : à mi-distance ; sécants : plan bissecteur).");
        break;
    case RefPlaneMethod::NormalToEdge:
        steps = {K::Edge};
        msg = QStringLiteral("Plan perpendiculaire : cliquez l'arête (le plan passe par le point cliqué, position réglable ensuite).");
        break;
    case RefPlaneMethod::Angled:
        steps = {K::Edge, K::Plane};
        msg = QStringLiteral("Plan incliné : cliquez l'arête droite (ou l'axe) qui sert d'axe, puis le plan de départ (parallèle à l'arête).");
        break;
    case RefPlaneMethod::NormalToAxis:
        steps = {K::AxisSource, K::Point};
        msg = QStringLiteral("Plan perpendiculaire : cliquez l'axe (axe de référence, arête droite, cylindre…), puis le point par où il passe.");
        break;
    case RefPlaneMethod::AxisTwoPoints:
        steps = {K::Point, K::Point};
        msg = QStringLiteral("Axe par 2 points : cliquez deux sommets, points de référence ou points d'une pièce.");
        break;
    case RefPlaneMethod::AxisOfElement:
        steps = {K::AxisSource};
        msg = QStringLiteral("Axe : cliquez une arête droite ou circulaire, ou une face cylindrique / conique (son axe).");
        break;
    case RefPlaneMethod::AxisTwoPlanes:
        steps = {K::Plane, K::Plane};
        needsPart = false;
        msg = QStringLiteral("Axe d'intersection : cliquez deux plans ou faces planes non parallèles.");
        break;
    case RefPlaneMethod::PointAt:
        steps = {K::Point};
        msg = QStringLiteral("Point : cliquez un sommet (ou un point sur une arête ou une face).");
        break;
    case RefPlaneMethod::PointCenterEdge:
        steps = {K::Edge};
        msg = QStringLiteral("Point : cliquez un cercle ou un arc (son centre), ou une autre arête (son milieu).");
        break;
    case RefPlaneMethod::PointCenterFace:
        steps = {K::Face};
        msg = QStringLiteral("Point : cliquez une face (son centre).");
        break;
    }
    // Sans pièce, les axes et points de référence peuvent encore servir de sommets / d'axes.
    if (needsPart && m_doc.empty() && m_doc.refAxes().empty() && m_doc.refPoints().empty()) {
        QMessageBox::information(this, QStringLiteral("Géométrie de référence"),
                                 QStringLiteral("Cette construction s'appuie sur des sommets, des arêtes ou des faces de pièces : créez ou ouvrez d'abord une pièce."));
        return;
    }
    m_refMethod = m;
    m_viewport->beginRefPick(steps);
    statusBar()->showMessage(msg + QStringLiteral(" Échap : abandon."));
    log(msg);
}

void MainWindow::addRefPlane(const geom::Frame3& frame, const QString& definition) {
    geom::RefPlane rp;
    rp.name = geom::nextPlaneName(m_doc.refPlanes());
    rp.frame = frame;
    geom::normalizeFrame(rp.frame);
    rp.definition = definition.toStdString();
    m_doc.checkpoint();
    m_doc.addRefPlane(rp);
    rebuildTree(currentPart());
    if (m_doc.empty()) m_viewport->fitAll();   // pas encore de pièce : cadrer sur le plan
    const QString msg = QStringLiteral("%1 créé : %2.").arg(QString::fromStdString(rp.name), definition);
    statusBar()->showMessage(msg + QStringLiteral(" Double-clic dans l'arbre : esquisse sur ce plan (Ctrl+Z pour annuler)."), 8000);
    log(msg);
}

void MainWindow::finishRefPlane(RefPlaneMethod m, const std::vector<OcctViewport::RefPick>& picks) {
    auto nameOf = [this](const OcctViewport::RefPick& p) {
        if (!p.label.isEmpty()) return p.label;
        const QString part = p.part >= 0 && p.part < m_doc.count() ? QString::fromStdString(m_doc.part(p.part).name) : QStringLiteral("?");
        if (p.kind == OcctViewport::RefKind::Point) return QStringLiteral("point de « %1 »").arg(part);
        const bool edge = p.kind == OcctViewport::RefKind::Edge || (p.kind == OcctViewport::RefKind::AxisSource && !p.edge.IsNull());
        return (edge ? QStringLiteral("arête de « %1 »") : QStringLiteral("face de « %1 »")).arg(part);
    };
    // Aperçu du plan pendant le réglage (en plus des plans du document).
    auto preview = [this](const geom::Frame3* f) {
        std::vector<geom::RefPlane> v = m_doc.refPlanes();
        if (f) v.push_back({"Aperçu", *f, {}, true});
        m_viewport->setRefPlanes(v);
    };
    const QString title = QStringLiteral("Plan de référence");
    geom::Frame3 out;
    QString def;
    switch (m) {
    case RefPlaneMethod::Offset: {
        if (picks.size() != 1) return;
        const geom::Frame3 base = picks[0].plane;
        QDialog dlg(this);
        dlg.setWindowTitle(QStringLiteral("Plan décalé"));
        auto* form = new QFormLayout(&dlg);
        form->addRow(new QLabel(QStringLiteral("Depuis : %1").arg(nameOf(picks[0])), &dlg));
        auto* dist = mmSpin(&dlg, 10, 0, 100000);
        form->addRow(QStringLiteral("Distance"), dist);
        auto* rev = new QCheckBox(QStringLiteral("Sens inverse (de l'autre côté)"), &dlg);
        form->addRow(QString(), rev);
        auto update = [&] {
            geom::Frame3 f;
            if (geom::planeOffset(base, rev->isChecked() ? -dist->value() : dist->value(), f).ok) preview(&f);
        };
        connect(dist, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, update);
        connect(rev, &QCheckBox::toggled, &dlg, update);
        update();
        const bool okDlg = runDialog(dlg, form);
        preview(nullptr);
        if (!okDlg) return;
        const double d = rev->isChecked() ? -dist->value() : dist->value();
        if (!geom::planeOffset(base, d, out).ok) return;
        def = QStringLiteral("décalé de %1 mm de %2").arg(shortNum(d), nameOf(picks[0]));
        break;
    }
    case RefPlaneMethod::ThreePoints: {
        if (picks.size() != 3) return;
        const geom::IoResult r = geom::planeThreePoints(picks[0].point, picks[1].point, picks[2].point, out);
        if (!r.ok) { showError(title, QString::fromStdString(r.message)); return; }
        def = QStringLiteral("par 3 points");
        break;
    }
    case RefPlaneMethod::Mid: {
        if (picks.size() != 2) return;
        const geom::IoResult r = geom::planeMid(picks[0].plane, picks[1].plane, out);
        if (!r.ok) { showError(title, QString::fromStdString(r.message)); return; }
        def = QStringLiteral("plan milieu de %1 et %2").arg(nameOf(picks[0]), nameOf(picks[1]));
        break;
    }
    case RefPlaneMethod::NormalToEdge: {
        if (picks.size() != 1 || picks[0].edge.IsNull()) return;
        const TopoDS_Edge edge = picks[0].edge;
        QDialog dlg(this);
        dlg.setWindowTitle(QStringLiteral("Plan perpendiculaire à une arête"));
        auto* form = new QFormLayout(&dlg);
        form->addRow(new QLabel(QStringLiteral("Arête : %1").arg(nameOf(picks[0])), &dlg));
        auto* pos = new ExprSpinBox(&dlg);
        pos->setRange(0, 100);
        pos->setDecimals(1);
        pos->setSuffix(QStringLiteral(" %"));
        pos->setValue(std::round(geom::edgeFractionAt(edge, picks[0].point) * 1000.0) / 10.0);
        form->addRow(QStringLiteral("Position sur l'arête"), pos);
        auto* row = new QHBoxLayout;
        for (const auto& [label, v] : {std::pair{QStringLiteral("Début"), 0.0}, std::pair{QStringLiteral("Milieu"), 50.0},
                                       std::pair{QStringLiteral("Fin"), 100.0}}) {
            auto* b = new QPushButton(label, &dlg);
            const double value = v;
            connect(b, &QPushButton::clicked, &dlg, [pos, value] { pos->setValue(value); });
            row->addWidget(b);
        }
        form->addRow(QString(), row);
        auto update = [&] {
            geom::Frame3 f;
            if (geom::planeNormalToEdge(edge, pos->value() / 100.0, f).ok) preview(&f);
        };
        connect(pos, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, update);
        update();
        const bool okDlg = runDialog(dlg, form);
        preview(nullptr);
        if (!okDlg) return;
        const geom::IoResult r = geom::planeNormalToEdge(edge, pos->value() / 100.0, out);
        if (!r.ok) { showError(title, QString::fromStdString(r.message)); return; }
        def = QStringLiteral("perpendiculaire à : %1, à %2 % de sa longueur").arg(nameOf(picks[0]), shortNum(pos->value()));
        break;
    }
    case RefPlaneMethod::Angled: {
        if (picks.size() != 2 || picks[0].edge.IsNull()) return;
        const TopoDS_Edge edge = picks[0].edge;
        const geom::Frame3 base = picks[1].plane;
        geom::Frame3 probe;
        if (const geom::IoResult r = geom::planeAngled(base, edge, 0, probe); !r.ok) { showError(title, QString::fromStdString(r.message)); return; }
        QDialog dlg(this);
        dlg.setWindowTitle(QStringLiteral("Plan incliné"));
        auto* form = new QFormLayout(&dlg);
        form->addRow(new QLabel(QStringLiteral("Axe : %1\nDepuis : %2").arg(nameOf(picks[0]), nameOf(picks[1])), &dlg));
        auto* angle = new ExprSpinBox(&dlg);
        angle->setRange(-180, 180);
        angle->setDecimals(2);
        angle->setSuffix(QStringLiteral(" °"));
        angle->setValue(45);
        form->addRow(QStringLiteral("Angle"), angle);
        auto update = [&] {
            geom::Frame3 f;
            if (geom::planeAngled(base, edge, angle->value(), f).ok) preview(&f);
        };
        connect(angle, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, update);
        update();
        const bool okDlg = runDialog(dlg, form);
        preview(nullptr);
        if (!okDlg) return;
        if (!geom::planeAngled(base, edge, angle->value(), out).ok) return;
        def = QStringLiteral("incliné de %1° sur %2 (axe : %3)").arg(shortNum(angle->value()), nameOf(picks[1]), nameOf(picks[0]));
        break;
    }
    case RefPlaneMethod::NormalToAxis: {
        if (picks.size() != 2) return;
        geom::RefAxis axis;
        const geom::IoResult ra = !picks[0].edge.IsNull() ? geom::axisOfEdge(picks[0].edge, axis) : geom::axisOfFace(picks[0].face, axis);
        if (!ra.ok) { showError(title, QString::fromStdString(ra.message)); return; }
        if (const geom::IoResult r = geom::planeNormalToAxis(axis, picks[1].point, out); !r.ok) { showError(title, QString::fromStdString(r.message)); return; }
        def = QStringLiteral("perpendiculaire à %1, par %2").arg(nameOf(picks[0]), picks[1].label.isEmpty() ? QStringLiteral("un point cliqué") : picks[1].label);
        break;
    }
    case RefPlaneMethod::AxisTwoPoints:
    case RefPlaneMethod::AxisOfElement:
    case RefPlaneMethod::AxisTwoPlanes: {
        geom::RefAxis axis;
        geom::IoResult r;
        QString adef;
        if (m == RefPlaneMethod::AxisTwoPoints) {
            if (picks.size() != 2) return;
            r = geom::axisTwoPoints(picks[0].point, picks[1].point, axis);
            adef = QStringLiteral("Par 2 points");
        } else if (m == RefPlaneMethod::AxisOfElement) {
            if (picks.size() != 1) return;
            r = !picks[0].edge.IsNull() ? geom::axisOfEdge(picks[0].edge, axis) : geom::axisOfFace(picks[0].face, axis);
            adef = picks[0].label.isEmpty() ? QStringLiteral("Axe de la %1").arg(nameOf(picks[0])) : QStringLiteral("Axe de %1").arg(picks[0].label);
        } else {
            if (picks.size() != 2) return;
            r = geom::axisTwoPlanes(picks[0].plane, picks[1].plane, axis);
            adef = QStringLiteral("Intersection de %1 et %2").arg(nameOf(picks[0]), nameOf(picks[1]));
        }
        if (!r.ok) { showError(QStringLiteral("Axe de référence"), QString::fromStdString(r.message)); return; }
        addRefAxis(axis, adef);
        return;
    }
    case RefPlaneMethod::PointAt:
    case RefPlaneMethod::PointCenterEdge:
    case RefPlaneMethod::PointCenterFace: {
        if (picks.size() != 1) return;
        gp_Pnt p = picks[0].point;
        QString pdef = QStringLiteral("Point cliqué sur %1").arg(nameOf(picks[0]));
        geom::IoResult r{true, {}};
        if (m == RefPlaneMethod::PointCenterEdge) {
            r = geom::pointCenterOfEdge(picks[0].edge, p);
            pdef = QStringLiteral("Centre / milieu d'une %1").arg(nameOf(picks[0]));
        } else if (m == RefPlaneMethod::PointCenterFace) {
            r = geom::pointCenterOfFace(picks[0].face, p);
            pdef = QStringLiteral("Centre d'une %1").arg(nameOf(picks[0]));
        }
        if (!r.ok) { showError(QStringLiteral("Point de référence"), QString::fromStdString(r.message)); return; }
        addRefPoint(p, pdef);
        return;
    }
    }
    addRefPlane(out, def.left(1).toUpper() + def.mid(1));
}

void MainWindow::addRefAxis(const geom::RefAxis& axis, const QString& definition) {
    geom::RefAxis a = axis;
    a.name = geom::nextAxisName(m_doc.refAxes());
    a.definition = definition.toStdString();
    m_doc.checkpoint();
    m_doc.refAxesMut().push_back(a);
    rebuildTree(currentPart());
    const QString msg = QStringLiteral("%1 créé : %2, direction (%3 ; %4 ; %5).")
                            .arg(QString::fromStdString(a.name), definition, shortNum(a.dx), shortNum(a.dy), shortNum(a.dz));
    statusBar()->showMessage(msg + QStringLiteral(" (Ctrl+Z pour annuler)"), 8000);
    log(msg);
}

void MainWindow::addRefPoint(const gp_Pnt& at, const QString& definition) {
    geom::RefPoint p;
    p.name = geom::nextPointName(m_doc.refPoints());
    p.x = at.X(); p.y = at.Y(); p.z = at.Z();
    p.definition = definition.toStdString();
    m_doc.checkpoint();
    m_doc.refPointsMut().push_back(p);
    rebuildTree(currentPart());
    const QString msg = QStringLiteral("%1 créé en (%2 ; %3 ; %4) : %5.")
                            .arg(QString::fromStdString(p.name), shortNum(p.x), shortNum(p.y), shortNum(p.z), definition);
    statusBar()->showMessage(msg + QStringLiteral(" (Ctrl+Z pour annuler)"), 8000);
    log(msg);
}

void MainWindow::pointCoordinatesDialog() {
    if (m_sketching) setSketching(false);
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Point par coordonnées"));
    auto* form = new QFormLayout(&dlg);
    auto* x = mmSpin(&dlg, 0, -1e6, 1e6);
    auto* y = mmSpin(&dlg, 0, -1e6, 1e6);
    auto* z = mmSpin(&dlg, 0, -1e6, 1e6);
    form->addRow(QStringLiteral("X"), x);
    form->addRow(QStringLiteral("Y"), y);
    form->addRow(QStringLiteral("Z"), z);
    if (!runDialog(dlg, form)) return;
    addRefPoint(gp_Pnt(x->value(), y->value(), z->value()), QStringLiteral("Par coordonnées"));
    if (m_doc.empty()) m_viewport->fitAll();
}

void MainWindow::deleteRefItem(int role, int index) {
    const int n = role == 12 ? int(m_doc.refAxes().size()) : int(m_doc.refPoints().size());
    if (index < 0 || index >= n) return;
    m_doc.checkpoint();
    QString name;
    if (role == 12) {
        auto& v = m_doc.refAxesMut();
        name = QString::fromStdString(v[size_t(index)].name);
        v.erase(v.begin() + index);
    } else {
        auto& v = m_doc.refPointsMut();
        name = QString::fromStdString(v[size_t(index)].name);
        v.erase(v.begin() + index);
    }
    rebuildTree(currentPart());
    statusBar()->showMessage(QStringLiteral("« %1 » supprimé (Ctrl+Z pour annuler).").arg(name), 6000);
}

void MainWindow::refAxisPointMenu(int role, int index, const QPoint& globalPos) {
    const bool axis = role == 12;
    const int n = axis ? int(m_doc.refAxes().size()) : int(m_doc.refPoints().size());
    if (index < 0 || index >= n) return;
    const std::string name = axis ? m_doc.refAxes()[size_t(index)].name : m_doc.refPoints()[size_t(index)].name;
    const std::string def = axis ? m_doc.refAxes()[size_t(index)].definition : m_doc.refPoints()[size_t(index)].definition;
    const bool visible = axis ? m_doc.refAxes()[size_t(index)].visible : m_doc.refPoints()[size_t(index)].visible;
    QMenu menu(this);
    QAction* head = menu.addAction(QStringLiteral("%1 — %2").arg(QString::fromStdString(name), QString::fromStdString(def)));
    head->setEnabled(false);
    menu.addSeparator();
    if (axis) {
        const geom::RefAxis a = m_doc.refAxes()[size_t(index)];
        menu.addAction(QStringLiteral("Plan perpendiculaire à cet axe, par son origine"), this, [this, a] {
            geom::Frame3 f;
            if (geom::planeNormalToAxis(a, gp_Pnt(a.ox, a.oy, a.oz), f).ok)
                addRefPlane(f, QStringLiteral("Perpendiculaire à %1").arg(QString::fromStdString(a.name)));
        });
        menu.addAction(QStringLiteral("Regarder le long de cet axe"), this, [this, a] {
            if (m_sketching) setSketching(false);
            m_viewport->lookAlong(gp_Dir(a.dx, a.dy, a.dz));
        });
    } else {
        const geom::RefPoint p = m_doc.refPoints()[size_t(index)];
        menu.addAction(QStringLiteral("Copier les coordonnées"), this, [p] {
            QApplication::clipboard()->setText(QStringLiteral("%1 ; %2 ; %3").arg(shortNum(p.x), shortNum(p.y), shortNum(p.z)));
        });
    }
    menu.addSeparator();
    menu.addAction(visible ? QStringLiteral("Masquer") : QStringLiteral("Afficher"), this, [this, axis, index, visible] {
        m_doc.checkpoint();
        if (axis) m_doc.refAxesMut()[size_t(index)].visible = !visible;
        else m_doc.refPointsMut()[size_t(index)].visible = !visible;
        rebuildTree(currentPart());
    });
    menu.addAction(QStringLiteral("Renommer"), this, [this, role, index] {
        for (QTreeWidgetItemIterator it(m_tree); *it; ++it)
            if ((*it)->data(0, Qt::UserRole + 2).toInt() == role && (*it)->data(0, Qt::UserRole + 1).toInt() == index) {
                m_tree->setCurrentItem(*it);
                m_tree->editItem(*it, 0);
                return;
            }
    });
    menu.addAction(ribbonIcon(QStringLiteral("supprimer")), QStringLiteral("Supprimer"), this, [this, role, index] { deleteRefItem(role, index); });
    menu.exec(globalPos);
}

void MainWindow::angledPlaneDialog(int baseRefPlane) {
    if (m_sketching) setSketching(false);
    hideMiniBar();
    // Plans de départ et, pour chacun, les axes de rotation situés dans ce plan.
    struct Axis { QString name; gp_Pnt p; gp_Vec d; };
    struct Base { QString name; geom::Frame3 frame; std::vector<Axis> axes; };
    std::vector<Base> bases;
    const gp_Pnt o = gp::Origin();
    const Axis ax{QStringLiteral("axe X de l'origine"), o, gp_Vec(1, 0, 0)}, ay{QStringLiteral("axe Y de l'origine"), o, gp_Vec(0, 1, 0)},
        az{QStringLiteral("axe Z de l'origine"), o, gp_Vec(0, 0, 1)};
    bases.push_back({QStringLiteral("plan Dessus"), geom::frameOf(geom::SketchPlane::XY), {ax, ay}});
    bases.push_back({QStringLiteral("plan Face"), geom::frameOf(geom::SketchPlane::XZ), {ax, az}});
    bases.push_back({QStringLiteral("plan Droite"), geom::frameOf(geom::SketchPlane::YZ), {ay, az}});
    int start = 0;
    for (size_t k = 0; k < m_doc.refPlanes().size(); ++k) {
        geom::Frame3 f = m_doc.refPlanes()[k].frame;
        if (!geom::normalizeFrame(f)) continue;
        const gp_Vec n(f.nx, f.ny, f.nz), x(f.xx, f.xy, f.xz);
        const gp_Pnt po(f.ox, f.oy, f.oz);
        if (int(k) == baseRefPlane) start = int(bases.size());
        bases.push_back({QString::fromStdString(m_doc.refPlanes()[k].name), f,
                         {{QStringLiteral("axe X du plan"), po, x}, {QStringLiteral("axe Y du plan"), po, n ^ x}}});
    }
    auto preview = [this](const geom::Frame3* f) {
        std::vector<geom::RefPlane> v = m_doc.refPlanes();
        if (f) v.push_back({"Aperçu", *f, {}, true});
        m_viewport->setRefPlanes(v);
    };
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Plan incliné"));
    auto* form = new QFormLayout(&dlg);
    auto* hint = new QLabel(QStringLiteral("Le plan de départ tourne autour de l'axe choisi. Ensuite : double-clic sur le nouveau plan\n"
                                           "dans l'arbre pour y dessiner l'esquisse de la pièce inclinée."), &dlg);
    hint->setStyleSheet(QStringLiteral("color: gray;"));
    form->addRow(hint);
    auto* baseBox = new QComboBox(&dlg);
    for (const Base& b : bases) baseBox->addItem(b.name);
    form->addRow(QStringLiteral("Plan de départ"), baseBox);
    auto* axisBox = new QComboBox(&dlg);
    form->addRow(QStringLiteral("Axe de rotation"), axisBox);
    auto* angle = new ExprSpinBox(&dlg);
    angle->setRange(-180, 180);
    angle->setDecimals(2);
    angle->setSuffix(QStringLiteral(" °"));
    angle->setValue(30);
    form->addRow(QStringLiteral("Angle"), angle);
    auto compute = [&](geom::Frame3& f) {
        const int b = baseBox->currentIndex(), a = axisBox->currentIndex();
        if (b < 0 || a < 0 || a >= int(bases[size_t(b)].axes.size())) return false;
        const Axis& axis = bases[size_t(b)].axes[size_t(a)];
        return geom::planeAngledAboutLine(bases[size_t(b)].frame, axis.p, axis.d, angle->value(), f).ok;
    };
    auto update = [&] {
        geom::Frame3 f;
        if (compute(f)) preview(&f);
    };
    auto fillAxes = [&] {
        const QSignalBlocker blk(axisBox);
        axisBox->clear();
        for (const Axis& a : bases[size_t(std::max(0, baseBox->currentIndex()))].axes) axisBox->addItem(a.name);
        update();
    };
    connect(baseBox, &QComboBox::currentIndexChanged, &dlg, fillAxes);
    connect(axisBox, &QComboBox::currentIndexChanged, &dlg, update);
    connect(angle, qOverload<double>(&QDoubleSpinBox::valueChanged), &dlg, update);
    {
        const QSignalBlocker blk(baseBox);
        baseBox->setCurrentIndex(start);
    }
    fillAxes();
    if (m_doc.empty()) m_viewport->fitAll();   // document vide : cadrer l'aperçu (sinon minuscule)
    const bool okDlg = runDialog(dlg, form);
    preview(nullptr);
    if (!okDlg) return;
    geom::Frame3 out;
    if (!compute(out)) return;
    const QString baseName = baseBox->currentText();
    addRefPlane(out, QStringLiteral("Incliné de %1° sur %2%3, autour de l'%4")
                         .arg(shortNum(angle->value()), baseName.startsWith(QStringLiteral("plan ")) ? QStringLiteral("le ") : QString(),
                              baseName, axisBox->currentText()));
}

void MainWindow::deleteRefPlane(int index) {
    if (index < 0 || index >= int(m_doc.refPlanes().size())) return;
    const QString name = QString::fromStdString(m_doc.refPlanes()[size_t(index)].name);
    m_doc.checkpoint();
    m_doc.removeRefPlane(index);
    rebuildTree(currentPart());
    // Les esquisses et les extrusions « jusqu'au plan » gardent leur position (repères absolus).
    statusBar()->showMessage(QStringLiteral("« %1 » supprimé (Ctrl+Z pour annuler).").arg(name), 6000);
}

void MainWindow::refPlaneMenu(int index, const QPoint& globalPos) {
    const auto& planes = m_doc.refPlanes();
    if (index < 0 || index >= int(planes.size())) return;
    const geom::RefPlane rp = planes[size_t(index)];
    QMenu menu(this);
    QAction* head = menu.addAction(QStringLiteral("%1 — %2").arg(QString::fromStdString(rp.name),
                                                                  QString::fromStdString(rp.definition.empty() ? std::string("plan") : rp.definition)));
    head->setEnabled(false);
    menu.addSeparator();
    menu.addAction(ribbonIcon(QStringLiteral("mode-esquisse")), QStringLiteral("Esquisse sur ce plan"), this, [this, index] { startSketchOnRefPlane(index); });
    menu.addAction(ribbonIcon(QStringLiteral("plan-decale")), QStringLiteral("Plan décalé de ce plan…"), this, [this, rp] {
        OcctViewport::RefPick p;
        p.kind = OcctViewport::RefKind::Plane;
        p.plane = rp.frame;
        p.label = QString::fromStdString(rp.name);
        finishRefPlane(RefPlaneMethod::Offset, {p});
    });
    menu.addAction(ribbonIcon(QStringLiteral("plan-incline")), QStringLiteral("Plan incliné depuis ce plan…"), this, [this, index] { angledPlaneDialog(index); });
    QAction* cut = menu.addAction(ribbonIcon(QStringLiteral("coupe")), QStringLiteral("Vue en coupe sur ce plan"), this, [this, index] { sectionDialog(nullptr, index); });
    cut->setEnabled(!m_doc.empty() && !m_sketching);
    menu.addAction(QStringLiteral("Regarder ce plan de face"), this, [this, rp] {
        if (m_sketching) setSketching(false);
        m_viewport->lookAlong(gp_Dir(rp.frame.nx, rp.frame.ny, rp.frame.nz));
    });
    menu.addSeparator();
    menu.addAction(rp.visible ? QStringLiteral("Masquer") : QStringLiteral("Afficher"), this, [this, index, rp] {
        m_doc.checkpoint();
        m_doc.setRefPlaneVisible(index, !rp.visible);
        rebuildTree(currentPart());
    });
    menu.addAction(QStringLiteral("Renommer"), this, [this, index] {
        for (QTreeWidgetItemIterator it(m_tree); *it; ++it)
            if ((*it)->data(0, Qt::UserRole + 2).toInt() == 11 && (*it)->data(0, Qt::UserRole + 1).toInt() == index) {
                m_tree->setCurrentItem(*it);
                m_tree->editItem(*it, 0);
                return;
            }
    });
    menu.addAction(ribbonIcon(QStringLiteral("supprimer")), QStringLiteral("Supprimer"), this, [this, index] { deleteRefPlane(index); });
    menu.exec(globalPos);
}

std::vector<UpToChoice> MainWindow::extrudePlaneChoices(int targetPart, const geom::Frame3& sketchFrame) const {
    std::vector<UpToChoice> v;
    geom::Frame3 sf = sketchFrame;
    geom::normalizeFrame(sf);
    const gp_Vec sn(sf.nx, sf.ny, sf.nz);
    const gp_Pnt so(sf.ox, sf.oy, sf.oz);
    // Un plan perpendiculaire à l'esquisse n'est jamais atteint ; un plan confondu avec elle ne limite rien.
    // Plan parallèle : distance signée le long de la normale de l'esquisse dans le texte de la liste.
    auto add = [&](const QString& label, const geom::Frame3& f) {
        const gp_Vec n(f.nx, f.ny, f.nz);
        const double c = std::abs(n.Dot(sn));
        if (c < 1e-6) return;
        const double dist = gp_Vec(so, gp_Pnt(f.ox, f.oy, f.oz)).Dot(sn);
        const bool parallel = c > std::cos(1e-6);
        if (parallel && std::abs(dist) < 1e-6) return;
        const QString where = parallel ? QStringLiteral("à %1%2 mm").arg(dist > 0 ? QStringLiteral("+") : QString(), shortNum(dist))
                                       : QStringLiteral("incliné de %1°").arg(shortNum(std::round(std::acos(std::min(1.0, c)) * 1800.0 / 3.14159265358979323846) / 10.0));
        v.push_back({QStringLiteral("%1 (%2)").arg(label, where), label, f});
    };
    for (const geom::RefPlane& rp : m_doc.refPlanes()) {
        geom::Frame3 f = rp.frame;
        if (geom::normalizeFrame(f)) add(QString::fromStdString(rp.name), f);
    }
    add(QStringLiteral("plan Dessus"), geom::frameOf(geom::SketchPlane::XY));
    add(QStringLiteral("plan Face"), geom::frameOf(geom::SketchPlane::XZ));
    add(QStringLiteral("plan Droite"), geom::frameOf(geom::SketchPlane::YZ));
    // Pièces dont les faces sont proposées : la pièce visée, ou (nouvelle pièce) les pièces visibles, 8 au plus.
    std::vector<int> parts;
    if (targetPart >= 0 && targetPart < m_doc.count()) parts.push_back(targetPart);
    else
        for (int i = 0; i < m_doc.count() && parts.size() < 8; ++i)
            if (m_doc.part(i).visible) parts.push_back(i);
    for (int pi : parts) {
        // Faces planes : une entrée par plan distinct ; parallèles d'abord, les plus proches en tête.
        struct FacePlane { geom::Frame3 f; double key; };
        std::vector<FacePlane> faces;
        // Faces courbes (cylindre, cône, sphère, surface libre…) : « jusqu'à une face », les plus grandes d'abord.
        struct Curved { TopoDS_Face face; double area; QString what; };
        std::vector<Curved> curved;
        for (TopExp_Explorer ex(m_doc.part(pi).shape, TopAbs_FACE); ex.More() && faces.size() < 200; ex.Next()) {
            const TopoDS_Face face = TopoDS::Face(ex.Current());
            geom::Frame3 f;
            if (!geom::planeOfFace(face, f)) {
                BRepAdaptor_Surface su(face, Standard_True);
                GProp_GProps g;
                BRepGProp::SurfaceProperties(face, g);
                QString what;
                switch (su.GetType()) {
                case GeomAbs_Cylinder: what = QStringLiteral("cylindrique Ø %1").arg(shortNum(2 * su.Cylinder().Radius())); break;
                case GeomAbs_Cone: what = QStringLiteral("conique"); break;
                case GeomAbs_Sphere: what = QStringLiteral("sphérique R %1").arg(shortNum(su.Sphere().Radius())); break;
                case GeomAbs_Torus: what = QStringLiteral("torique"); break;
                default: what = QStringLiteral("gauche"); break;
                }
                curved.push_back({face, g.Mass(), what});
                continue;
            }
            const gp_Vec n(f.nx, f.ny, f.nz);
            bool dup = false;
            for (const FacePlane& o : faces) {
                const gp_Vec on(o.f.nx, o.f.ny, o.f.nz);
                dup = dup || (std::abs(on.Dot(n)) > std::cos(1e-6) && std::abs(gp_Vec(gp_Pnt(o.f.ox, o.f.oy, o.f.oz), gp_Pnt(f.ox, f.oy, f.oz)).Dot(on)) < 1e-6);
            }
            if (dup) continue;
            const double c = std::abs(n.Dot(sn));
            const double dist = std::abs(gp_Vec(so, gp_Pnt(f.ox, f.oy, f.oz)).Dot(sn));
            faces.push_back({f, (c > std::cos(1e-6) ? 0.0 : 1e9) + dist});
        }
        std::stable_sort(faces.begin(), faces.end(), [](const FacePlane& a, const FacePlane& b) { return a.key < b.key; });
        const QString pname = QString::fromStdString(m_doc.part(pi).name);
        for (const FacePlane& fp : faces) {
            const size_t before = v.size();
            add(QStringLiteral("face de « %1 »").arg(pname), fp.f);
            if (v.size() > before) v.back().label = v.back().display;   // une face : le texte complet sert de nom
        }
        std::stable_sort(curved.begin(), curved.end(), [](const Curved& a, const Curved& b) { return a.area > b.area; });
        if (curved.size() > 25) curved.resize(25);
        for (const Curved& c : curved) {
            UpToChoice u;
            u.label = QStringLiteral("face %1 de « %2 »").arg(c.what, pname);
            u.display = QStringLiteral("%1 (aire %2 mm²)").arg(u.label, shortNum(std::round(c.area)));
            u.face = c.face;
            v.push_back(u);
        }
    }
    return v;
}

void MainWindow::startSketchOnFace(bool importOutline) {
    TopoDS_Face face;
    int part = -1;
    if (!selectedFace(face, part)) {
        QMessageBox::information(this, QStringLiteral("Esquisse sur une face"),
            QStringLiteral("Activez « Sélectionner des faces » dans le menu Sélection, puis cliquez une face plane de la pièce."));
        return;
    }
    geom::Drawing outline;
    geom::Frame3 frame;
    const geom::IoResult r = geom::faceToDrawing(face, outline, false, &frame);
    if (!r.ok) {
        showError(QStringLiteral("Esquisse sur une face"), QString::fromStdString(r.message));
        return;
    }
    if (!confirmReplaceSketch()) return;
    m_sketchFrame = frame;
    m_sketchTarget = (part >= 0 && part < m_doc.count()) ? part : -1;
    m_sketchOnFace = true;
    m_sketchPlaced = true;
    m_sketchLabel = m_sketchTarget >= 0
        ? QStringLiteral("face de « %1 »").arg(QString::fromStdString(m_doc.part(m_sketchTarget).name))
        : QStringLiteral("face sélectionnée");
    m_canvas->newSketch();
    m_canvas->setReference(outline);                 // contour de la face affiché en pointillés, accrochable
    if (importOutline) m_canvas->appendDrawing(outline);   // et recopié en entités modifiables
    m_hasSketch = true;
    setSketching(true);
    m_canvas->fitView();
}

void MainWindow::resumeSketch() {
    if (!m_hasSketch) return;
    setSketching(true);
}

void MainWindow::finishSketch() {
    if (m_featEdit.part >= 0) {   // esquisse d'une fonction existante : on recalcule la pièce
        applyFeatureSketchEdit();
        return;
    }
    // Les arêtes cachées d'une projection (calque CACHE) ne font pas partie du profil.
    geom::Drawing d;
    for (const auto& e : m_canvas->drawing().entities)
        if (e.layer != geom::kHiddenLayer) d.entities.push_back(e);
    if (d.entities.empty()) {
        QMessageBox::information(this, QStringLiteral("Esquisse"), QStringLiteral("L'esquisse est vide."));
        return;
    }
    geom::ProfileResult profile;
    geom::IoResult r = geom::buildProfile(d, profile);
    if (!r.ok) {
        showError(QStringLiteral("Esquisse"), QString::fromStdString(r.message));
        return;
    }

    const bool hasTarget = m_sketchTarget >= 0 && m_sketchTarget < m_doc.count();
    // La fonction garde l'esquisse complète (contraintes comprises) pour être modifiée plus tard.
    geom::Feature feature = geom::makeExtrude(m_canvas->drawing(), m_sketchFrame, m_sketchLabel.toStdString(), geom::FeatureOp::NewBody,
                                              10.0, false, false);
    ExtrudeOps ops;
    ops.items = {QStringLiteral("Nouvelle pièce"), QStringLiteral("Ajouter à la pièce visée"), QStringLiteral("Enlever de la pièce visée")};
    ops.enabled = {true, hasTarget, hasTarget};
    ops.current = hasTarget ? (m_sketchOnFace ? 1 : 0) : 0;
    ops.cutIndex = 2;
    int mode = 0;
    const std::vector<UpToChoice> choices = extrudePlaneChoices(hasTarget ? m_sketchTarget : -1, m_sketchFrame);
    TopoDS_Shape tool;
    // En cas d'erreur (plan visé du mauvais côté…), le dialogue revient avec les valeurs saisies.
    for (;;) {
        if (!askExtrudeFeature(this, QStringLiteral("Extrusion"), ops, choices, feature, mode)) return;
        feature.op = static_cast<geom::FeatureOp>(mode);
        ops.current = mode;
        r = geom::featureSolid(feature, hasTarget ? m_doc.part(m_sketchTarget).shape : TopoDS_Shape(), tool);
        if (r.ok) break;
        showError(QStringLiteral("Extrusion"), QString::fromStdString(r.message));
    }
    if (!applySketchSolid(tool, mode, QStringLiteral("Esquisse"), std::move(feature))) return;
    if (profile.openChains > 0)
        QMessageBox::information(this, QStringLiteral("Esquisse"),
            QStringLiteral("%1 contour(s) non fermé(s) n'ont pas été utilisés.").arg(profile.openChains));
}

bool MainWindow::applySketchSolid(const TopoDS_Shape& solid, int mode, const QString& opName, geom::Feature feature) {
    if (mode == 0) {
        setSketching(false);
        feature.op = geom::FeatureOp::NewBody;
        feature.name = (feature.kind == geom::FeatureKind::Revolve ? "Révolution 1" : "Extrusion 1");
        addPart(QStringLiteral("%1 %2").arg(opName).arg(++m_sketchCounter), solid);
        m_doc.setHistory(m_doc.count() - 1, {std::move(feature)});
        rebuildTree(m_doc.count() - 1);
    } else {
        TopoDS_Shape combined;
        const geom::IoResult r = geom::combine(m_doc.part(m_sketchTarget).shape, solid,
                                               mode == 1 ? geom::BoolOp::Fuse : geom::BoolOp::Cut, combined);
        if (!r.ok) {
            showError(mode == 1 ? QStringLiteral("Ajout de matière") : QStringLiteral("Coupe"), QString::fromStdString(r.message));
            return false;   // on reste dans l'esquisse pour pouvoir corriger
        }
        const int idx = m_sketchTarget;
        // Historique : une pièce importée (sans historique) commence par sa forme de départ.
        std::vector<geom::Feature> h = m_doc.part(idx).history;
        if (h.empty()) {
            geom::Feature base;
            base.kind = geom::FeatureKind::Base;
            base.name = "Corps de départ";
            base.shape = m_doc.part(idx).shape;
            h.push_back(std::move(base));
        }
        feature.op = mode == 1 ? geom::FeatureOp::Add : geom::FeatureOp::Cut;
        feature.name = nextFeatureName(idx, feature.kind, feature.op).toStdString();
        h.push_back(std::move(feature));
        m_doc.checkpoint();
        m_doc.replace(idx, combined);
        m_doc.setHistory(idx, std::move(h));
        rebuildTree(idx);
        m_viewport->replaceShape(idx, combined);
        setSketching(false);
        showProps(idx);
        statusBar()->showMessage(QStringLiteral("« %1 » modifiée.").arg(QString::fromStdString(m_doc.part(idx).name)), 6000);
    }
    m_viewport->setSketchOverlay(TopoDS_Shape());   // l'esquisse est devenue de la matière : on ne la superpose plus
    // L'esquisse est conservée dans la fonction (arbre : double-clic pour la modifier) : la suivante repart de zéro.
    m_canvas->newSketch();
    m_hasSketch = false;
    return true;
}

void MainWindow::revolveSketch() {
    if (m_featEdit.part >= 0) {   // esquisse d'une fonction existante : même chose que « Terminer »
        applyFeatureSketchEdit();
        return;
    }
    const geom::Drawing& all = m_canvas->drawing();
    const auto& sel = m_canvas->selection();
    if (sel.size() != 1 || all.entities[size_t(sel[0])].kind != geom::EntityKind::Line) {
        QMessageBox::information(this, QStringLiteral("Révolution"),
            QStringLiteral("Sélectionnez d'abord la ligne qui sert d'axe (outil Sélection, un clic sur la ligne), puis relancez la révolution.\n"
                           "Le profil doit rester d'un seul côté de cet axe."));
        return;
    }
    const geom::Entity2D axis = all.entities[size_t(sel[0])];
    geom::Drawing d;   // profil : tout sauf l'axe et les arêtes cachées
    for (size_t k = 0; k < all.entities.size(); ++k)
        if (int(k) != sel[0] && all.entities[k].layer != geom::kHiddenLayer) d.entities.push_back(all.entities[k]);
    geom::ProfileResult profile;
    geom::IoResult r = geom::buildProfile(d, profile);
    if (!r.ok) {
        showError(QStringLiteral("Révolution"), QString::fromStdString(r.message));
        return;
    }
    const bool hasTarget = m_sketchTarget >= 0 && m_sketchTarget < m_doc.count();
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Révolution"));
    auto* form = new QFormLayout(&dlg);
    auto* angle = new ExprSpinBox(&dlg);
    angle->setRange(0.1, 360.0);
    angle->setDecimals(2);
    angle->setValue(360.0);
    angle->setSuffix(QStringLiteral(" °"));
    form->addRow(QStringLiteral("Angle"), angle);
    auto* mode = new QComboBox(&dlg);
    mode->addItem(QStringLiteral("Nouvelle pièce"));
    if (hasTarget) {
        mode->addItem(QStringLiteral("Ajouter à « %1 »").arg(QString::fromStdString(m_doc.part(m_sketchTarget).name)));
        mode->addItem(QStringLiteral("Enlever de « %1 »").arg(QString::fromStdString(m_doc.part(m_sketchTarget).name)));
    }
    form->addRow(QStringLiteral("Opération"), mode);
    form->addRow(new QLabel(QStringLiteral("Axe : la ligne sélectionnée (%1 mm).").arg(num(geom::lineLength(axis))), &dlg));
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;

    TopoDS_Shape solid;
    r = geom::revolve(profile, axis.a, axis.b, angle->value(), solid);
    if (!r.ok) {
        showError(QStringLiteral("Révolution"), QString::fromStdString(r.message));
        return;
    }
    geom::Feature feature;
    feature.kind = geom::FeatureKind::Revolve;
    feature.sketch = all;
    geom::ensureIds(feature.sketch);
    feature.axisId = axis.id;
    feature.angle = angle->value();
    feature.frame = m_sketchFrame;
    feature.sketchLabel = m_sketchLabel.toStdString();
    applySketchSolid(geom::placeOnFrame(solid, m_sketchFrame), mode->currentIndex(), QStringLiteral("Révolution"), std::move(feature));
}

void MainWindow::setExploded(bool on, bool animate) {
    if (!m_explodeAnim) {
        m_explodeAnim = new QVariantAnimation(this);
        m_explodeAnim->setDuration(450);
        m_explodeAnim->setEasingCurve(QEasingCurve::InOutCubic);
        connect(m_explodeAnim, &QVariantAnimation::valueChanged, this,
                [this](const QVariant& v) { m_viewport->setExplodeFactor(v.toDouble()); });
        connect(m_explodeAnim, &QVariantAnimation::finished, this, [this] { m_viewport->fitAll(); });
    }
    const double target = on ? 0.15 + m_explodeSlider->value() / 100.0 * 1.85 : 0.0;   // écartement de 0,15 à 2
    if (m_explodeAction->isChecked() != on) {
        const QSignalBlocker block(m_explodeAction);
        m_explodeAction->setChecked(on);
    }
    m_explodeAnim->stop();
    if (!animate) {
        m_viewport->setExplodeFactor(target);
        return;
    }
    m_explodeAnim->setStartValue(m_viewport->explodeFactor());
    m_explodeAnim->setEndValue(target);
    m_explodeAnim->start();
}

void MainWindow::importDxfIntoSketch() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Importer un DXF dans l'esquisse"), lastDir(DirKind::Open), QStringLiteral("DXF (*.dxf)"));
    if (path.isEmpty()) return;
    rememberDir(DirKind::Open, path);
    geom::Drawing drawing;
    geom::DxfReport report;
    const geom::IoResult r = geom::readDxf(path.toStdString(), drawing, report);
    if (!r.ok) {
        showError(QStringLiteral("Import DXF impossible"), QString::fromStdString(r.message));
        return;
    }
    m_canvas->appendDrawing(drawing);
    if (!report.skipped.empty()) {
        QStringList l;
        for (const auto& kv : report.skipped)
            l << QStringLiteral("%1 ×%2").arg(QString::fromStdString(kv.first)).arg(kv.second);
        QMessageBox::information(this, QStringLiteral("Import DXF"),
            QStringLiteral("Entités ignorées (non prises en charge) : %1.").arg(l.join(QStringLiteral(", "))));
    }
    statusBar()->showMessage(QStringLiteral("%1 entité(s) importée(s).").arg(report.imported), 6000);
}

void MainWindow::importSvgIntoSketch() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Importer un SVG dans l'esquisse"), lastDir(DirKind::Open), QStringLiteral("SVG (*.svg)"));
    if (path.isEmpty()) return;
    rememberDir(DirKind::Open, path);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        showError(QStringLiteral("Import SVG impossible"), QStringLiteral("Lecture impossible : %1").arg(file.errorString()));
        return;
    }
    const std::string text = file.readAll().toStdString();

    // 1re lecture : taille d'origine, pour proposer la mise à l'échelle.
    geom::Drawing probe;
    geom::SvgInfo natural;
    geom::IoResult r = geom::readSvgString(text, geom::SvgOptions{}, probe, &natural);
    if (!r.ok) {
        showError(QStringLiteral("Import SVG impossible"), QString::fromStdString(r.message));
        return;
    }

    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Importer un SVG"));
    auto* form = new QFormLayout(&dlg);
    form->addRow(new QLabel(QStringLiteral("« %1 » : %2 contour(s), %3 × %4 mm à la taille du fichier.")
                                .arg(QFileInfo(path).fileName()).arg(natural.contours)
                                .arg(num(natural.naturalWidth)).arg(num(natural.naturalHeight)), &dlg));
    auto* width = new ExprSpinBox(&dlg);
    width->setRange(0.01, 100000);
    width->setDecimals(3);
    width->setSuffix(QStringLiteral(" mm"));
    width->setValue(natural.naturalWidth);
    form->addRow(QStringLiteral("Largeur"), width);
    const double ratio = natural.naturalWidth > 0 ? natural.naturalHeight / natural.naturalWidth : 1.0;
    auto* height = new QLabel(&dlg);
    auto updateHeight = [height, width, ratio] {
        height->setText(QStringLiteral("%1 mm (proportions conservées)").arg(num(width->value() * ratio)));
    };
    updateHeight();
    connect(width, &QDoubleSpinBox::valueChanged, &dlg, updateHeight);
    form->addRow(QStringLiteral("Hauteur"), height);
    auto* center = new QCheckBox(QStringLiteral("Centrer sur l'origine (sinon coin bas-gauche en 0,0)"), &dlg);
    center->setChecked(true);
    form->addRow(center);
    auto* tol = new ExprSpinBox(&dlg);
    tol->setRange(0.001, 1);
    tol->setDecimals(3);
    tol->setSingleStep(0.005);
    tol->setValue(0.01);
    tol->setSuffix(QStringLiteral(" mm"));
    tol->setToolTip(QStringLiteral("Écart maximal entre les courbes du SVG et les segments créés.\n"
                                   "Plus petit = plus fidèle, mais plus de segments."));
    form->addRow(QStringLiteral("Précision des courbes"), tol);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);
    if (dlg.exec() != QDialog::Accepted) return;

    geom::SvgOptions opt;
    opt.targetWidth = width->value();
    opt.center = center->isChecked();
    opt.tolerance = tol->value();
    geom::Drawing drawing;
    geom::SvgInfo info;
    r = geom::readSvgString(text, opt, drawing, &info);
    if (!r.ok) {
        showError(QStringLiteral("Import SVG impossible"), QString::fromStdString(r.message));
        return;
    }
    // Ouvre l'esquisse si besoin : la reprend si elle existe, sinon nouvelle esquisse sur le plan XY.
    if (!m_sketching) {
        if (m_hasSketch) resumeSketch();
        else startSketch(geom::SketchPlane::XY);
        if (!m_sketching) return;   // remplacement refusé
    }
    m_canvas->appendDrawing(drawing);
    m_canvas->fitView();
    QStringList notes;
    if (info.skippedText > 0)
        notes << QStringLiteral("%1 texte(s) ignoré(s) : convertissez le texte en tracés avant l'export "
                                "(Inkscape : Chemin > Objet en chemin ; Illustrator : Texte > Vectoriser).").arg(info.skippedText);
    if (info.skippedImages > 0)
        notes << QStringLiteral("%1 image(s) bitmap ignorée(s) : seuls les tracés vectoriels sont importés.").arg(info.skippedImages);
    if (info.closedContours < info.contours)
        notes << QStringLiteral("%1 contour(s) ouvert(s) : ils seront ignorés à l'extrusion.").arg(info.contours - info.closedContours);
    if (!notes.isEmpty()) QMessageBox::information(this, QStringLiteral("Import SVG"), notes.join(QStringLiteral("\n\n")));
    const QString msg = QStringLiteral("SVG importé : %1 contour(s), %2 × %3 mm. « Extruder… » (Ctrl+Entrée) pour en faire un solide.")
                            .arg(info.contours).arg(num(info.width)).arg(num(info.height));
    statusBar()->showMessage(msg, 10000);
    log(msg);
}

void MainWindow::exportSketchDxf() {
    if (m_canvas->drawing().entities.empty()) {
        QMessageBox::information(this, QStringLiteral("Esquisse"), QStringLiteral("L'esquisse est vide."));
        return;
    }
    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Exporter l'esquisse en DXF"),
                                                inLastDir(DirKind::Save, QStringLiteral("esquisse")), QStringLiteral("DXF (*.dxf)"));
    if (path.isEmpty()) return;
    rememberDir(DirKind::Save, path);
    if (!path.toLower().endsWith(QStringLiteral(".dxf"))) path += QStringLiteral(".dxf");
    const geom::IoResult r = geom::writeDxf(path.toStdString(), m_canvas->drawing());
    if (!r.ok) {
        showError(QStringLiteral("Export DXF"), QString::fromStdString(r.message));
        return;
    }
    statusBar()->showMessage(QStringLiteral("Esquisse exportée : %1").arg(path), 8000);
}

// ---------- Mesure, trous, pièces ----------

void MainWindow::onMeasureChanged() {
    const auto& sel = m_viewport->measureSelection();
    if (sel.empty()) {
        showProps(currentPart());
        return;
    }
    if (sel.size() == 1) showMeasure(geom::measureOne(sel[0].shape, sel[0].point), sel[0].shape, sel[0].part);
    else showMeasure(geom::measureTwo(sel[0].shape, sel[1].shape, sel[0].point, sel[1].point), TopoDS_Shape(), -1);
}

void MainWindow::onPointsChanged() {
    const auto& pts = m_viewport->pointPicks();
    if (pts.empty()) {
        showProps(currentPart());
        if (m_viewport->pickMode() == OcctViewport::PickMode::Points)
            statusBar()->showMessage(QStringLiteral("Distance entre 2 points : cliquez le point A."));
        return;
    }
    if (pts.size() == 1) {
        m_props->clear();
        const gp_Pnt& a = pts[0].point;
        const QString xyz = QStringLiteral("%1 ; %2 ; %3 mm").arg(a.X(), 0, 'f', 3).arg(a.Y(), 0, 'f', 3).arg(a.Z(), 0, 'f', 3);
        new QTreeWidgetItem(m_props, {QStringLiteral("Mesure"), QStringLiteral("Distance entre 2 points")});
        new QTreeWidgetItem(m_props, {QStringLiteral("Point A (%1)").arg(QString::fromStdString(pts[0].kind)), xyz});
        statusBar()->showMessage(QStringLiteral("Point A (%1) : %2. Cliquez le point B.").arg(QString::fromStdString(pts[0].kind), xyz));
        return;
    }
    showMeasure(geom::measurePoints(pts[0].point, pts[1].point, pts[0].kind, pts[1].kind), TopoDS_Shape(), -1);
}

void MainWindow::showMeasure(geom::MeasureResult r, const TopoDS_Shape& single, int part) {
    const bool validPart = part >= 0 && part < m_doc.count();
    // Une face cylindrique concave est un trou : on complète avec son type et sa profondeur.
    QString holeLine;
    if (!single.IsNull() && single.ShapeType() == TopAbs_FACE && validPart) {
        geom::HoleInfo h;
        if (geom::analyseHole(m_doc.part(part).shape, TopoDS::Face(single), h).ok) {
            r.title = "Trou";
            r.items.push_back({"Type", 0, geom::MeasureKind::Info, h.through() ? "débouchant" : "borgne"});
            r.items.push_back({"Profondeur (partie cylindrique)", h.depth, geom::MeasureKind::Length, {}});
            holeLine = QStringLiteral("  (Ctrl+D pour modifier son diamètre)");
        }
    }

    m_props->clear();
    auto row = [this](const QString& k, const QString& v) { new QTreeWidgetItem(m_props, {k, v}); };
    row(QStringLiteral("Mesure"), QString::fromStdString(r.title));
    if (validPart) row(QStringLiteral("Pièce"), QString::fromStdString(m_doc.part(part).name));
    QStringList summary;
    for (const auto& it : r.items) {
        const QString v = QString::fromStdString(geom::formatValue(it));
        row(QString::fromStdString(it.label), v);
        if (it.kind != geom::MeasureKind::Info && it.kind != geom::MeasureKind::Coordinate && summary.size() < 3)
            summary << QStringLiteral("%1 = %2").arg(QString::fromStdString(it.label), v);
    }
    m_props->resizeColumnToContents(0);
    m_viewport->showAnnotation(r.annotation);
    const QString line = QStringLiteral("%1 : %2").arg(QString::fromStdString(r.title), summary.join(QStringLiteral(" ; ")));
    statusBar()->showMessage(line + holeLine);
    log(QStringLiteral("Mesure — ") + line);
}

void MainWindow::setPartVisible(int index, bool visible) {
    if (index < 0 || index >= m_doc.count() || m_doc.part(index).visible == visible) return;
    m_doc.setVisible(index, visible);
    m_viewport->setShapeVisible(index, visible);
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem* item = m_tree->topLevelItem(i);
        if (item->data(0, Qt::UserRole).toInt() != index) continue;
        m_treeSync = true;
        item->setCheckState(0, visible ? Qt::Checked : Qt::Unchecked);
        item->setForeground(0, m_tree->palette().color(visible ? QPalette::Active : QPalette::Disabled, QPalette::Text));
        m_treeSync = false;
    }
}

bool MainWindow::selectedFace(TopoDS_Face& face, int& part) const {
    if (!m_ctxFace.IsNull() && m_ctxFacePart >= 0 && m_ctxFacePart < m_doc.count()) {
        face = m_ctxFace;
        part = m_ctxFacePart;
        return true;
    }
    if (m_viewport->pickMode() == OcctViewport::PickMode::Measure) {
        for (const auto& p : m_viewport->measureSelection()) {
            if (p.shape.ShapeType() == TopAbs_FACE && p.part >= 0 && p.part < m_doc.count()) {
                face = TopoDS::Face(p.shape);
                part = p.part;
                return true;
            }
        }
        return false;
    }
    face = m_viewport->selectedFace();
    part = m_viewport->pickedIndex();
    return !face.IsNull() && part >= 0 && part < m_doc.count();
}

void MainWindow::resizeHoleDialog(double presetDiameter) {
    TopoDS_Face face;
    int part = -1;
    if (!selectedFace(face, part)) {
        QMessageBox::information(this, QStringLiteral("Modifier le diamètre du trou"),
            QStringLiteral("Cliquez d'abord la paroi du trou :\n"
                           "menu Sélection > Mesure (touche M) ou Sélectionner des faces, puis clic sur le trou."));
        return;
    }
    geom::HoleInfo h;
    geom::IoResult r = geom::analyseHole(m_doc.part(part).shape, face, h);
    if (!r.ok) {
        showError(QStringLiteral("Modifier le diamètre du trou"), QString::fromStdString(r.message));
        return;
    }
    double newDiameter = presetDiameter;
    if (newDiameter <= 0) {
        QDialog dlg(this);
        dlg.setWindowTitle(QStringLiteral("Modifier le diamètre du trou"));
        auto* form = new QFormLayout(&dlg);
        form->addRow(QStringLiteral("Pièce"), new QLabel(QString::fromStdString(m_doc.part(part).name), &dlg));
        form->addRow(QStringLiteral("Type"), new QLabel(h.through() ? QStringLiteral("débouchant")
                                                                    : QStringLiteral("borgne (la profondeur est conservée)"), &dlg));
        form->addRow(QStringLiteral("Diamètre actuel"), new QLabel(QStringLiteral("Ø %1 mm").arg(num(h.diameter)), &dlg));
        form->addRow(QStringLiteral("Profondeur"), new QLabel(QStringLiteral("%1 mm").arg(num(h.depth)), &dlg));
        auto* spin = new ExprSpinBox(&dlg);
        spin->setRange(0.01, 100000.0);
        spin->setDecimals(3);
        spin->setPrefix(QStringLiteral("Ø "));
        spin->setSuffix(QStringLiteral(" mm"));
        spin->setValue(h.diameter);
        spin->selectAll();
        form->addRow(QStringLiteral("Nouveau diamètre"), spin);
        if (!h.through())
            form->addRow(new QLabel(QStringLiteral("Réduction d'un trou borgne : le fond devient plat."), &dlg));
        auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        form->addRow(bb);
        connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        if (dlg.exec() != QDialog::Accepted) return;
        newDiameter = spin->value();
    }
    TopoDS_Shape result;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    r = geom::resizeHole(m_doc.part(part).shape, face, newDiameter, result);
    QApplication::restoreOverrideCursor();
    if (!r.ok) {
        showError(QStringLiteral("Modifier le diamètre du trou"), QString::fromStdString(r.message));
        return;
    }
    applyPartEdit(part, result,
                  QStringLiteral("Trou de « %1 » : Ø %2 → Ø %3 mm.").arg(QString::fromStdString(m_doc.part(part).name), num(h.diameter), num(newDiameter)),
                  QStringLiteral("Trou Ø %1 → Ø %2").arg(num(h.diameter, 1), num(newDiameter, 1)));
}

void MainWindow::explodePart() {
    if (m_featEdit.part >= 0) cancelFeatureEdit();   // les indices de pièces / fonctions vont changer
    const int idx = currentPart();
    if (idx < 0) {
        QMessageBox::information(this, QStringLiteral("Éclater"), QStringLiteral("Sélectionnez d'abord une pièce dans l'arbre."));
        return;
    }
    const geom::Part part = m_doc.part(idx);
    std::vector<geom::NamedShape> bodies = geom::splitSolids(part.shape, part.name);
    if (bodies.size() <= 1) {
        QMessageBox::information(this, QStringLiteral("Éclater"),
                                 QStringLiteral("« %1 » ne contient qu'un seul corps.").arg(QString::fromStdString(part.name)));
        return;
    }
    m_doc.checkpoint();
    m_doc.remove(idx);
    for (size_t i = 0; i < bodies.size(); ++i)
        m_doc.insert(idx + static_cast<int>(i), {bodies[i].name, bodies[i].shape, part.visible, part.material});
    m_viewport->setParts(m_doc.parts());
    rebuildTree(idx);
    const QString msg = QStringLiteral("« %1 » éclatée en %2 pièces.").arg(QString::fromStdString(part.name)).arg(bodies.size());
    statusBar()->showMessage(msg, 6000);
    log(msg);
}

void MainWindow::deletePart() {
    if (QTreeWidgetItem* it = m_tree->currentItem(); it && selectedParts().empty()) {
        const int role = it->data(0, Qt::UserRole + 2).toInt();
        if (role == 11) {
            deleteRefPlane(it->data(0, Qt::UserRole + 1).toInt());
            return;
        }
        if (role == 12 || role == 13) {
            deleteRefItem(role, it->data(0, Qt::UserRole + 1).toInt());
            return;
        }
    }
    if (m_featEdit.part >= 0) cancelFeatureEdit();   // les indices de pièces / fonctions vont changer
    std::vector<int> parts = selectedParts();
    if (parts.empty()) return;
    const QString name = parts.size() == 1 ? QStringLiteral("« %1 » supprimée").arg(QString::fromStdString(m_doc.part(parts.front()).name))
                                           : QStringLiteral("%1 pièces supprimées").arg(parts.size());
    m_doc.checkpoint();
    std::sort(parts.rbegin(), parts.rend());
    for (int i : parts) m_doc.remove(i);
    m_viewport->setParts(m_doc.parts());
    rebuildTree(std::min(parts.back(), m_doc.count() - 1));
    statusBar()->showMessage(name + QStringLiteral(" (Ctrl+Z pour annuler)."), 6000);
}

std::vector<int> MainWindow::selectedParts() const {
    std::vector<int> r;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem* it = m_tree->topLevelItem(i);
        const int idx = it->data(0, Qt::UserRole).toInt();
        if (it->isSelected() && idx >= 0 && idx < m_doc.count()) r.push_back(idx);
    }
    if (r.empty() && currentPart() >= 0) r.push_back(currentPart());
    return r;
}

void MainWindow::syncViewportSelection() {
    m_viewport->selectMany(selectedParts());
}

void MainWindow::copyAction() {
    if (m_sketching) {
        geom::Drawing clip = m_canvas->copySelection();
        if (clip.entities.empty()) {
            statusBar()->showMessage(QStringLiteral("Rien à copier : sélectionnez des entités de l'esquisse (outil Sélection)."), 6000);
            return;
        }
        statusBar()->showMessage(QStringLiteral("%1 entité(s) copiée(s), %2 contrainte(s) — Ctrl+V pour coller.")
                                     .arg(clip.entities.size()).arg(clip.constraints.size()), 6000);
        m_sketchClip = std::move(clip);
        m_pasteCount = 0;
        updateActionStates();
        return;
    }
    const std::vector<int> parts = selectedParts();
    if (parts.empty()) {
        statusBar()->showMessage(QStringLiteral("Rien à copier : sélectionnez une ou plusieurs pièces (arbre, Ctrl+clic)."), 6000);
        return;
    }
    m_partClip.clear();
    for (int i : parts) m_partClip.push_back(m_doc.part(i));   // la géométrie est partagée, pas recopiée
    m_pasteCount = 0;
    updateActionStates();
    const QString what = parts.size() == 1 ? QStringLiteral("« %1 » copiée").arg(QString::fromStdString(m_doc.part(parts.front()).name))
                                           : QStringLiteral("%1 pièces copiées").arg(parts.size());
    statusBar()->showMessage(what + QStringLiteral(" — Ctrl+V pour coller (copie décalée)."), 6000);
}

void MainWindow::pasteAction() {
    if (m_sketching) {
        if (m_sketchClip.entities.empty()) {
            statusBar()->showMessage(QStringLiteral("Rien à coller : Ctrl+C sur des entités de l'esquisse d'abord."), 6000);
            return;
        }
        const int n = m_canvas->pasteDrawing(m_sketchClip, ++m_pasteCount);
        if (n == 0) { --m_pasteCount; return; }
        statusBar()->showMessage(QStringLiteral("%1 entité(s) collée(s), décalées à droite (Ctrl+Z pour annuler).").arg(n), 6000);
        return;
    }
    if (m_partClip.empty()) {
        statusBar()->showMessage(QStringLiteral("Rien à coller : Ctrl+C sur une pièce d'abord."), 6000);
        return;
    }
    if (m_featEdit.part >= 0) cancelFeatureEdit();
    if (m_explodeAction && m_explodeAction->isChecked()) setExploded(false, false);
    // Copie décalée selon X de la largeur de l'ensemble copié + 10 % : elle arrive à côté, sans chevaucher.
    Bnd_Box box;
    for (const geom::Part& p : m_partClip) BRepBndLib::AddOptimal(p.shape, box, Standard_False, Standard_False);   // boîte exacte (sans tolérance)
    double width = 0;
    if (!box.IsVoid()) {
        double x0, y0, z0, x1, y1, z1;
        box.Get(x0, y0, z0, x1, y1, z1);
        width = x1 - x0;
    }
    ++m_pasteCount;
    const double dx = geom::pasteStep(width) * m_pasteCount;
    auto uniqueName = [this](const std::string& base) {
        auto exists = [this](const std::string& n) {
            for (const geom::Part& p : m_doc.parts())
                if (p.name == n) return true;
            return false;
        };
        std::string n = base + " (copie)";
        for (int k = 2; exists(n); ++k) n = base + " (copie " + std::to_string(k) + ")";
        return n;
    };
    m_doc.checkpoint();
    const int first = m_doc.count();
    for (const geom::Part& src : m_partClip) {
        geom::Part q = src;
        q.name = uniqueName(src.name);
        q.shape = geom::translated(src.shape, dx, 0, 0);
        if (!q.history.empty()) {
            // Pièce paramétrique : le décalage devient (ou complète) une fonction Déplacement, l'historique reste modifiable.
            if (q.history.back().kind == geom::FeatureKind::Move) {
                q.history.back().mx += dx;
            } else {
                geom::Feature mv;
                mv.kind = geom::FeatureKind::Move;
                mv.mx = dx;
                int n = 1;
                for (const geom::Feature& f : q.history)
                    if (f.name.rfind("Déplacement ", 0) == 0) ++n;
                mv.name = "Déplacement " + std::to_string(n);
                q.history.push_back(mv);
            }
        }
        m_doc.insert(m_doc.count(), std::move(q));
    }
    m_viewport->setParts(m_doc.parts());
    rebuildTree(first);
    m_treeSync = true;
    m_tree->clearSelection();
    for (int i = first; i < m_doc.count() && i < m_tree->topLevelItemCount(); ++i) m_tree->topLevelItem(i)->setSelected(true);
    m_treeSync = false;
    syncViewportSelection();
    const QString msg = QStringLiteral("%1 pièce(s) collée(s), décalée(s) de %2 mm selon X").arg(m_partClip.size()).arg(num(dx, 1));
    statusBar()->showMessage(msg + QStringLiteral(" (Ctrl+Z pour annuler)."), 8000);
    log(msg);
}

void MainWindow::selectAllAction() {
    if (m_sketching) {
        m_canvas->selectAll();
        return;
    }
    if (m_tree->topLevelItemCount() == 0) return;
    m_treeSync = true;
    m_tree->clearSelection();
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) m_tree->topLevelItem(i)->setSelected(true);
    m_treeSync = false;
    syncViewportSelection();
    statusBar()->showMessage(QStringLiteral("%1 pièce(s) sélectionnée(s).").arg(m_tree->topLevelItemCount()), 5000);
}

// ---------- Projection 2D, devis ----------

namespace {

struct ProjectionChoice {
    geom::ProjView view = geom::ProjView::Top;
    geom::ProjLayout layout = geom::ProjLayout::Together;
    geom::ProjOptions opt;
    bool selectedOnly = false;
    bool toSketch = true;
};

bool askProjection(QWidget* parent, bool hasSelection, ProjectionChoice& c) {
    QDialog dlg(parent);
    dlg.setWindowTitle(c.toSketch ? QStringLiteral("Esquisse depuis les pièces 3D") : QStringLiteral("Exporter les pièces en plan 2D (DXF)"));
    auto* form = new QFormLayout(&dlg);
    auto* view = new QComboBox(&dlg);
    const QList<QPair<QString, geom::ProjView>> views = {
        {QStringLiteral("Dessus"), geom::ProjView::Top}, {QStringLiteral("Face"), geom::ProjView::Front},
        {QStringLiteral("Gauche"), geom::ProjView::Left}, {QStringLiteral("Droite"), geom::ProjView::Right},
        {QStringLiteral("Dessous"), geom::ProjView::Bottom}, {QStringLiteral("Arrière"), geom::ProjView::Back}};
    for (const auto& v : views) view->addItem(v.first, static_cast<int>(v.second));
    form->addRow(QStringLiteral("Vue"), view);

    auto* together = new QRadioButton(QStringLiteral("Toutes les pièces dans une même vue"), &dlg);
    auto* side = new QRadioButton(QStringLiteral("Une vue par pièce, côte à côte (un calque par pièce, idéal découpe)"), &dlg);
    auto* three = new QRadioButton(QStringLiteral("Mise en plan 3 vues : face, dessus, gauche (méthode européenne)"), &dlg);
    auto* six = new QRadioButton(QStringLiteral("Mise en plan 6 vues : tous les côtés (méthode européenne)"), &dlg);
    together->setChecked(true);
    auto* layoutBox = new QVBoxLayout;
    layoutBox->addWidget(together);
    layoutBox->addWidget(side);
    layoutBox->addWidget(three);
    layoutBox->addWidget(six);
    form->addRow(QStringLiteral("Disposition"), layoutBox);

    auto* which = new QComboBox(&dlg);
    which->addItem(QStringLiteral("Toutes les pièces visibles"));
    which->addItem(QStringLiteral("Seulement la pièce sélectionnée"));
    if (!hasSelection) {
        if (auto* m = qobject_cast<QStandardItemModel*>(which->model())) m->item(1)->setEnabled(false);
    }
    form->addRow(QStringLiteral("Pièces"), which);
    auto* hidden = new QCheckBox(QStringLiteral("Arêtes cachées (pointillés, calque CACHE)"), &dlg);
    auto* tangent = new QCheckBox(QStringLiteral("Arêtes de raccordement (bords des congés)"), &dlg);
    tangent->setChecked(true);
    form->addRow(QString(), hidden);
    form->addRow(QString(), tangent);
    auto* precision = new QComboBox(&dlg);
    precision->addItem(QStringLiteral("Rapide : calcul sur maillage, droites / arcs / cercles reconstruits (recommandé)"));
    precision->addItem(QStringLiteral("Exacte : arêtes exactes (peut être très long sur des pièces complexes)"));
    form->addRow(QStringLiteral("Précision"), precision);
    auto* dest = new QComboBox(&dlg);
    dest->addItem(QStringLiteral("Ouvrir dans l'esquisse (modifiable, puis export DXF ou extrusion)"));
    dest->addItem(QStringLiteral("Enregistrer directement en DXF"));
    dest->setCurrentIndex(c.toSketch ? 0 : 1);
    form->addRow(QStringLiteral("Destination"), dest);
    auto multi = [view, three, six] { view->setEnabled(!three->isChecked() && !six->isChecked()); };
    QObject::connect(three, &QRadioButton::toggled, view, multi);
    QObject::connect(six, &QRadioButton::toggled, view, multi);

    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(bb);
    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return false;
    c.view = static_cast<geom::ProjView>(view->currentData().toInt());
    c.opt.exact = precision->currentIndex() == 1;
    c.layout = six->isChecked() ? geom::ProjLayout::SixViews
             : three->isChecked() ? geom::ProjLayout::ThreeViews
             : side->isChecked() ? geom::ProjLayout::SideBySide : geom::ProjLayout::Together;
    c.opt.hiddenLines = hidden->isChecked();
    c.opt.tangentEdges = tangent->isChecked();
    c.selectedOnly = which->currentIndex() == 1;
    c.toSketch = dest->currentIndex() == 0;
    return true;
}

} // namespace

void MainWindow::projectTo2D(bool toSketch) {
    if (m_doc.empty()) {
        QMessageBox::information(this, QStringLiteral("Projection 2D"), QStringLiteral("Ouvrez ou créez d'abord une pièce."));
        return;
    }
    const int cur = currentPart();
    ProjectionChoice c;
    c.toSketch = toSketch;
    if (!askProjection(this, cur >= 0, c)) return;

    std::vector<geom::NamedShape> parts;
    for (int i = 0; i < m_doc.count(); ++i) {
        const geom::Part& p = m_doc.part(i);
        if (c.selectedOnly ? i != cur : !p.visible) continue;
        parts.push_back({p.name, BRepBuilderAPI_Copy(p.shape, true, false).Shape()});   // copie : calcul en arrière-plan
    }
    if (parts.empty()) {
        QMessageBox::information(this, QStringLiteral("Projection 2D"), QStringLiteral("Aucune pièce visible à projeter."));
        return;
    }
    QString dxfPath;
    if (c.toSketch) {
        if (!confirmReplaceSketch()) return;
    } else {
        dxfPath = QFileDialog::getSaveFileName(this, QStringLiteral("Enregistrer le plan DXF"),
                                               inLastDir(DirKind::Save, QString::fromStdString(parts.size() == 1 ? parts[0].name : std::string("plan"))),
                                               QStringLiteral("DXF (*.dxf)"));
        if (dxfPath.isEmpty()) return;
        rememberDir(DirKind::Save, dxfPath);
        if (!dxfPath.endsWith(QStringLiteral(".dxf"), Qt::CaseInsensitive)) dxfPath += QStringLiteral(".dxf");
    }
    // Fenêtre de progression : pièces projetées / total, temps écoulé, annulation.
    auto cancel = std::make_shared<std::atomic_bool>(false);
    QPointer<QProgressDialog> dlg = new QProgressDialog(QStringLiteral("Projection de %1 pièce(s)…").arg(parts.size()),
                                                        QStringLiteral("Annuler"), 0, 100, this);
    dlg->setWindowTitle(QStringLiteral("Projection 2D"));
    dlg->setWindowModality(Qt::WindowModal);
    dlg->setMinimumDuration(300);   // pas de fenêtre pour un calcul instantané
    dlg->setAutoClose(false);
    dlg->setAutoReset(false);
    dlg->setValue(0);
    connect(dlg, &QProgressDialog::canceled, this, [cancel, dlg] {
        cancel->store(true);
        if (dlg) dlg->setLabelText(QStringLiteral("Annulation : fin des pièces en cours de calcul…"));
    });
    auto timer = std::make_shared<QElapsedTimer>();
    timer->start();
    beginBusy(QStringLiteral("Projection en cours…"));
    const int threads = core::TaskScheduler::instance().threadCount();
    core::TaskScheduler::instance().submit([this, parts, c, dxfPath, cancel, dlg, timer, threads](const core::CancelToken&) {
        geom::Drawing d;
        geom::ProjReport rep;
        geom::ProjControl ctl;
        ctl.cancel = cancel.get();
        ctl.threads = threads;
        ctl.progress = [dlg, timer, cancel](int done, int total) {
            QMetaObject::invokeMethod(qApp, [dlg, timer, cancel, done, total] {
                if (!dlg || cancel->load()) return;
                dlg->setMaximum(std::max(1, total));
                dlg->setValue(done);
                dlg->setLabelText(QStringLiteral("Projection : %1 / %2 pièce(s) — %3 s")
                                      .arg(done).arg(total).arg(timer->elapsed() / 1000.0, 0, 'f', 1));
            }, Qt::QueuedConnection);
        };
        geom::IoResult r = geom::projectParts(parts, c.view, c.layout, c.opt, d, &rep, &ctl);
        if (r.ok && !c.toSketch) r = geom::writeDxf(dxfPath.toStdString(), d);
        QMetaObject::invokeMethod(this, [this, d, rep, r, c, dxfPath, n = parts.size(), dlg, cancel, timer] {
            endBusy();
            if (dlg) dlg->deleteLater();
            statusBar()->clearMessage();
            if (cancel->load()) {
                statusBar()->showMessage(QStringLiteral("Projection annulée."), 5000);
                return;
            }
            if (!r.ok) {
                showError(QStringLiteral("Projection 2D"), QString::fromStdString(r.message));
                return;
            }
            log(QStringLiteral("Projection calculée en %1 s.").arg(timer->elapsed() / 1000.0, 0, 'f', 1));
            QString summary = QStringLiteral("%1 arête(s) visible(s)").arg(rep.visible);
            if (c.opt.hiddenLines) summary += QStringLiteral(", %1 cachée(s)").arg(rep.hidden);
            if (!rep.skipped.empty()) {
                QStringList names;
                for (const auto& s : rep.skipped) names << QString::fromStdString(s);
                QMessageBox::information(this, QStringLiteral("Projection 2D"),
                    QStringLiteral("Maillages (STL) ignorés, sans arêtes exactes : %1").arg(names.join(QStringLiteral(", "))));
            }
            if (!c.toSketch) {
                const geom::Bounds2D b = geom::boundsOf(d);
                const QString msg = QStringLiteral("Plan DXF enregistré (%1 ; %2 × %3 mm) : %4")
                                        .arg(summary, num(b.xmax - b.xmin, 1), num(b.ymax - b.ymin, 1), dxfPath);
                statusBar()->showMessage(msg, 10000);
                log(msg);
                return;
            }
            // Ouverture dans l'esquisse : une vue unique garde son repère 3D (extrusion au bon endroit).
            m_sketchFrame = c.layout == geom::ProjLayout::Together ? geom::viewFrame(c.view) : geom::frameOf(geom::SketchPlane::XY);
            if (c.layout == geom::ProjLayout::Together) {
                // Plan de l'esquisse posé devant les pièces (côté observateur) : visible en 3D, extrusion au bon endroit.
                Bnd_Box box;
                for (const geom::Part& p : m_doc.parts())
                    if (p.visible) BRepBndLib::Add(p.shape, box);
                if (!box.IsVoid()) {
                    double a[6];
                    box.Get(a[0], a[1], a[2], a[3], a[4], a[5]);
                    double front = -1e300;
                    for (int k = 0; k < 8; ++k)
                        front = std::max(front, a[(k & 1) ? 3 : 0] * m_sketchFrame.nx + a[(k & 2) ? 4 : 1] * m_sketchFrame.ny +
                                                    a[(k & 4) ? 5 : 2] * m_sketchFrame.nz);
                    m_sketchFrame.ox = m_sketchFrame.nx * front;
                    m_sketchFrame.oy = m_sketchFrame.ny * front;
                    m_sketchFrame.oz = m_sketchFrame.nz * front;
                }
            }
            m_sketchTarget = -1;
            m_sketchOnFace = false;
            m_sketchPlaced = c.layout == geom::ProjLayout::Together;   // une mise en plan multivue n'a pas de place en 3D
            m_sketchLabel = c.layout == geom::ProjLayout::SixViews ? QStringLiteral("mise en plan 6 vues")
                          : c.layout == geom::ProjLayout::ThreeViews
                ? QStringLiteral("mise en plan 3 vues")
                : QStringLiteral("projection, vue de %1").arg(QString::fromUtf8(geom::viewName(c.view)));
            m_canvas->newSketch();
            m_canvas->setReference(geom::Drawing{});
            m_canvas->appendDrawing(d);
            m_hasSketch = true;
            setSketching(true);
            m_canvas->fitView();   // cadrage une fois la zone de dessin affichée (sa taille est alors connue)
            log(QStringLiteral("Esquisse depuis %1 pièce(s) : %2. Cochez « Cotes » pour afficher les dimensions, "
                               "double-clic sur une entité pour la modifier.").arg(n).arg(summary));
        }, Qt::QueuedConnection);
    });
}

void MainWindow::editTariffs() {
    TariffsDialog dlg(m_tariffs, this);
    if (dlg.exec() != QDialog::Accepted) return;
    m_tariffs = dlg.tariffs();
    QString err;
    if (!m_tariffs.save(quote::Tariffs::defaultPath(), &err)) showError(QStringLiteral("Tarifs"), err);
    else statusBar()->showMessage(QStringLiteral("Tarifs enregistrés : %1").arg(quote::Tariffs::defaultPath()), 6000);
    showProps(currentPart());
}

void MainWindow::openQuote() {
    QList<int> indices;
    for (int i = 0; i < m_doc.count(); ++i)
        if (m_doc.part(i).visible) indices << i;
    if (indices.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Devis"), QStringLiteral("Aucune pièce visible à chiffrer."));
        return;
    }
    QList<QuoteSource> sources;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    std::vector<geom::PartMetrics> metrics(static_cast<size_t>(indices.size()));
    geom::parallelFor(static_cast<int>(indices.size()), [&](int k) {   // volumes, surfaces, contours : en parallèle
        metrics[static_cast<size_t>(k)] = geom::computeMetrics(m_doc.part(indices[k]).shape);
    });
    for (int k = 0; k < indices.size(); ++k) {
        const geom::Part& p = m_doc.part(indices[k]);
        // Matériau de la bibliothèque : le devis utilise la matière équivalente de ses tarifs.
        const geom::IndustrialMaterial* lib = geom::findMaterial(p.material);
        const QString forQuote = QString::fromStdString(lib ? lib->tariff : p.material);
        sources.push_back({QString::fromStdString(p.name), metrics[static_cast<size_t>(k)], forQuote});
    }
    QApplication::restoreOverrideCursor();
    QuoteDialog dlg(m_tariffs, sources, this);
    dlg.exec();
    // Les matières choisies restent affectées aux pièces (masse affichée dans les propriétés).
    const QStringList mats = dlg.chosenMaterials();
    for (int k = 0; k < indices.size() && k < mats.size(); ++k) {
        // Un matériau de la bibliothèque (plus précis) n'est pas remplacé par la matière de tarif du devis.
        if (geom::findMaterial(m_doc.part(indices[k]).material)) continue;
        m_doc.setMaterial(indices[k], mats[k].toStdString());
    }
    showProps(currentPart());
}

void MainWindow::beginBusy(const QString& text) {
    ++m_busyCount;
    m_busy->show();
    statusBar()->showMessage(text);
}

void MainWindow::endBusy() {
    if (m_busyCount > 0) --m_busyCount;
    if (m_busyCount == 0) m_busy->hide();
}

// ---------- Propriétés ----------

void MainWindow::showProps(int index) {
    m_props->clear();
    if (index < 0 || index >= m_doc.count()) return;
    const geom::Part& part = m_doc.part(index);
    const geom::ShapeProps p = geom::computeProps(part.shape);
    auto row = [this](const QString& k, const QString& v) { new QTreeWidgetItem(m_props, {k, v}); };

    row(QStringLiteral("Nom"), QString::fromStdString(part.name));
    row(QStringLiteral("Type"), p.solidCount > 0 ? QStringLiteral("Solide (%1)").arg(p.solidCount)
                                                 : QStringLiteral("Surface / maillage"));
    if (p.hasBox) {
        row(QStringLiteral("Dimensions X (mm)"), num(p.xmax - p.xmin));
        row(QStringLiteral("Dimensions Y (mm)"), num(p.ymax - p.ymin));
        row(QStringLiteral("Dimensions Z (mm)"), num(p.zmax - p.zmin));
    }
    if (p.hasVolume) {
        row(QStringLiteral("Volume (mm³)"), num(p.volume));
        row(QStringLiteral("Centre de gravité (mm)"), QStringLiteral("%1 ; %2 ; %3").arg(num(p.cx), num(p.cy), num(p.cz)));
    }
    if (p.hasArea) row(QStringLiteral("Surface (mm²)"), num(p.area));
    QString matLabel;
    const double rho = partDensity(index, &matLabel);
    if (rho > 0) {
        row(QStringLiteral("Matériau"), matLabel);
        if (const geom::IndustrialMaterial* m = geom::findMaterial(part.material))
            row(QStringLiteral("Désignation"), QString::fromStdString(m->designation));
        row(QStringLiteral("Masse volumique (g/cm³)"), num(rho, 2));
        if (p.hasVolume) row(QStringLiteral("Masse (kg)"), num(geom::massKg(p.volume, rho), 4));
    } else {
        row(QStringLiteral("Matériau"), QStringLiteral("non défini (clic droit > Matériau…)"));
    }
    m_props->resizeColumnToContents(0);
}

// ---------- Thème ----------

void MainWindow::applyTheme(bool dark) {
    m_dark = dark;
    setRibbonIconTheme(dark);
    for (QAction* a : m_iconActions) a->setIcon(ribbonIcon(a->property("ribbonIcon").toString()));
    for (QAction* a : {m_pickPart, m_pickFace, m_pickMeasure, m_pickPoints})
        if (a) a->setIcon(ribbonIcon(a->property("ribbonIcon").toString()));
    if (m_ribbon) m_ribbon->refreshIcons();
    const QColor blue(2, 131, 235);   // bleu VLCAD
    QPalette p;
    if (dark) {
        const QColor window(37, 44, 55), base(27, 32, 41), alt(34, 41, 52), button(47, 55, 68), text(232, 236, 241);
        const QColor off(120, 128, 140);
        p.setColor(QPalette::Window, window);
        p.setColor(QPalette::WindowText, text);
        p.setColor(QPalette::Base, base);
        p.setColor(QPalette::AlternateBase, alt);
        p.setColor(QPalette::Text, text);
        p.setColor(QPalette::Button, button);
        p.setColor(QPalette::ButtonText, text);
        p.setColor(QPalette::ToolTipBase, button);
        p.setColor(QPalette::ToolTipText, text);
        p.setColor(QPalette::PlaceholderText, QColor(140, 150, 164));
        p.setColor(QPalette::Highlight, blue);
        p.setColor(QPalette::HighlightedText, Qt::white);
        p.setColor(QPalette::Link, QColor(80, 170, 255));
        p.setColor(QPalette::Disabled, QPalette::Text, off);
        p.setColor(QPalette::Disabled, QPalette::ButtonText, off);
        p.setColor(QPalette::Disabled, QPalette::WindowText, off);
    } else {
        const QColor text(31, 38, 48);
        const QColor off(160, 168, 178);
        p.setColor(QPalette::Window, QColor(244, 246, 249));
        p.setColor(QPalette::WindowText, text);
        p.setColor(QPalette::Base, Qt::white);
        p.setColor(QPalette::AlternateBase, QColor(236, 240, 245));
        p.setColor(QPalette::Text, text);
        p.setColor(QPalette::Button, QColor(232, 236, 242));
        p.setColor(QPalette::ButtonText, text);
        p.setColor(QPalette::ToolTipBase, Qt::white);
        p.setColor(QPalette::ToolTipText, text);
        p.setColor(QPalette::PlaceholderText, QColor(120, 130, 144));
        p.setColor(QPalette::Highlight, blue);
        p.setColor(QPalette::HighlightedText, Qt::white);
        p.setColor(QPalette::Link, QColor(0, 100, 190));
        p.setColor(QPalette::Disabled, QPalette::Text, off);
        p.setColor(QPalette::Disabled, QPalette::ButtonText, off);
        p.setColor(QPalette::Disabled, QPalette::WindowText, off);
    }
    QApplication::setPalette(p);
    // Cases à cocher et boutons radio : le style Fusion les dessine presque invisibles sur fond sombre.
    const QString border = dark ? QStringLiteral("#8a94a6") : QStringLiteral("#7a8494");
    const QString bg = dark ? QStringLiteral("#1b2029") : QStringLiteral("#ffffff");
    qApp->setStyleSheet(QStringLiteral(
        "QCheckBox::indicator, QTreeView::indicator, QTableView::indicator, QListView::indicator,"
        "QMenu::indicator:non-exclusive {"
        "  width: 12px; height: 12px; border: 1px solid %1; border-radius: 2px; background: %2; }"
        "QCheckBox::indicator:checked, QTreeView::indicator:checked, QTableView::indicator:checked,"
        "QListView::indicator:checked, QMenu::indicator:non-exclusive:checked {"
        "  background: #0283EB; border-color: #0283EB; image: url(:/icons/check.png); }"
        "QCheckBox::indicator:disabled, QRadioButton::indicator:disabled { border-color: %3; }"
        "QRadioButton::indicator { width: 12px; height: 12px; border: 1px solid %1; border-radius: 7px; background: %2; }"
        "QRadioButton::indicator:checked { border: 4px solid #0283EB; width: 6px; height: 6px; background: %2; }"
        // Ruban
        "QToolBar#ribbonBar { border: none; padding: 0; spacing: 0; }"
        "QTabBar#ribbonTabs::tab { padding: 4px 14px; border: none; color: %5; background: transparent; }"
        "QTabBar#ribbonTabs::tab:selected { color: %4; border-bottom: 2px solid #0283EB; font-weight: bold; }"
        "QTabBar#ribbonTabs::tab:hover:!selected { color: %4; }"
        "QStackedWidget#ribbonPages { background: %6; border-top: 1px solid %7; border-bottom: 1px solid %7; }"
        "QWidget#ribbonPage { background: %6; }"
        "QStackedWidget#ribbonPages QScrollBar:horizontal { height: 6px; }"
        "QLabel#ribbonGroupTitle { color: %5; font-size: 8pt; }"
        "QFrame#ribbonSeparator { color: %7; }"
        "QToolButton#ribbonLarge, QToolButton#ribbonSmall { border: 1px solid transparent; border-radius: 3px; padding: 1px 2px; }"
        "QToolButton#ribbonLarge:hover, QToolButton#ribbonSmall:hover { border-color: %7; background: %8; }"
        "QToolButton#ribbonLarge:checked, QToolButton#ribbonSmall:checked { border-color: #0283EB; background: %9; }")
        .arg(border, bg, dark ? QStringLiteral("#4a5262") : QStringLiteral("#c0c6ce"),
             dark ? QStringLiteral("#e8ecf1") : QStringLiteral("#1f2630"),
             dark ? QStringLiteral("#9aa4b4") : QStringLiteral("#5a6474"),
             dark ? QStringLiteral("#2b3340") : QStringLiteral("#fbfcfd"),
             dark ? QStringLiteral("#3a4454") : QStringLiteral("#d4dae2"),
             dark ? QStringLiteral("#36404f") : QStringLiteral("#e6edf5"))
        .arg(dark ? QStringLiteral("#1d3a57") : QStringLiteral("#d6e9fb")));
}

// ---------- Vue en coupe ----------

gp_Pln MainWindow::sectionPlane() const {
    const SectionState& st = m_section;
    const gp_Pnt p = st.origin.Translated(gp_Vec(st.measure) * st.d);
    const gp_Dir n = st.flip ? st.hide.Reversed() : st.hide;
    return gp_Pln(gp_Ax3(p, n, st.xdir));
}

void MainWindow::sectionDialog(const TopoDS_Face* face, int refPlane) {
    if (m_sketching) return;
    // Face plane ou plan de référence imposé (clic droit) : le dialogue repart sur ce plan.
    if (m_sectionDlg && !(face && !face->IsNull()) && refPlane < 0) {
        m_sectionDlg->raise();
        m_sectionDlg->activateWindow();
        return;
    }
    if (m_sectionDlg) m_sectionDlg->close();
    if (m_explodeAction && m_explodeAction->isChecked()) setExploded(false, false);
    double x0, y0, z0, x1, y1, z1;
    if (!m_viewport->visibleBounds(x0, y0, z0, x1, y1, z1)) {
        QMessageBox::information(this, QStringLiteral("Vue en coupe"), QStringLiteral("Aucune pièce visible à couper."));
        return;
    }
    // Plan de la face choisie (repère du document).
    gp_Pln facePln;
    bool hasFace = false;
    if (face && !face->IsNull()) {
        try {
            BRepAdaptor_Surface surf(*face, true);
            if (surf.GetType() == GeomAbs_Plane) {
                facePln = surf.Plane();
                if (face->Orientation() == TopAbs_REVERSED) facePln.SetAxis(facePln.Axis().Reversed());
                hasFace = true;
            }
        } catch (const Standard_Failure&) {}
        if (!hasFace) {
            QMessageBox::information(this, QStringLiteral("Vue en coupe"), QStringLiteral("La coupe selon une face demande une face plane."));
            return;
        }
    }

    auto* dlg = new QDialog(this, Qt::Tool);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(QStringLiteral("Vue en coupe"));
    auto* form = new QFormLayout(dlg);
    auto* plane = new QComboBox(dlg);
    // Comme SolidWorks : le plan est désigné par la vue depuis laquelle on regarde la coupe ; le côté masqué est
    // celui de l'observateur de cette vue (Face : on enlève l'avant et on voit l'intérieur de face).
    plane->addItem(ribbonIcon(QStringLiteral("vue-face")), QStringLiteral("Face"));
    plane->addItem(QStringLiteral("Arrière"));
    plane->addItem(ribbonIcon(QStringLiteral("vue-dessus")), QStringLiteral("Dessus"));
    plane->addItem(QStringLiteral("Dessous"));
    plane->addItem(QStringLiteral("Gauche"));
    plane->addItem(ribbonIcon(QStringLiteral("vue-droite")), QStringLiteral("Droite"));
    // Modes 6 et suivants : face choisie, puis plans de référence (repère : origine, normale, axe X).
    struct CustomPlane { QString label; gp_Pnt origin; gp_Dir normal, xdir; bool face; };
    std::vector<CustomPlane> custom;
    if (hasFace) {
        custom.push_back({QStringLiteral("parallèle à la face choisie"), facePln.Location(), facePln.Axis().Direction(),
                          facePln.XAxis().Direction(), true});
        plane->addItem(ribbonIcon(QStringLiteral("sel-faces")), QStringLiteral("Parallèle à la face choisie"));
    }
    int refMode = -1;
    for (size_t k = 0; k < m_doc.refPlanes().size(); ++k) {
        geom::Frame3 f = m_doc.refPlanes()[k].frame;
        if (!geom::normalizeFrame(f)) continue;
        if (int(k) == refPlane) refMode = 6 + int(custom.size());
        const QString name = QString::fromStdString(m_doc.refPlanes()[k].name);
        custom.push_back({name, gp_Pnt(f.ox, f.oy, f.oz), gp_Dir(f.nx, f.ny, f.nz), gp_Dir(f.xx, f.xy, f.xz), false});
        plane->addItem(ribbonIcon(QStringLiteral("plan-ref")), name);
    }
    form->addRow(QStringLiteral("Plan de coupe"), plane);
    auto* slider = new QSlider(Qt::Horizontal, dlg);
    slider->setRange(0, 1000);
    slider->setMinimumWidth(260);
    form->addRow(QStringLiteral("Position"), slider);
    auto* value = mmSpin(dlg, 0);
    auto* valueLabel = new QLabel(dlg);
    form->addRow(valueLabel, value);
    auto* flip = new QCheckBox(QStringLiteral("Inverser le côté coupé"), dlg);
    form->addRow(flip);
    auto* help = new QLabel(QStringLiteral("Glissez le curseur (ou la molette sur le curseur) pour déplacer la coupe.\n"
                                           "Clic droit sur une face plane > Vue en coupe selon cette face."), dlg);
    help->setStyleSheet(QStringLiteral("color: gray;"));
    form->addRow(help);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Close, dlg);
    QPushButton* propsBtn = box->addButton(QStringLiteral("Propriétés de la section…"), QDialogButtonBox::ActionRole);
    propsBtn->setIcon(ribbonIcon(QStringLiteral("section-props")));
    form->addRow(box);

    // Bornes de la position le long de « measure » : étendue des pièces visibles (avec une petite marge).
    auto range = std::make_shared<std::pair<double, double>>(0.0, 0.0);
    auto setMode = [this, x0, y0, z0, x1, y1, z1, custom, range, slider, value, valueLabel](int mode) {
        SectionState& st = m_section;
        st.mode = mode;
        const gp_Pnt c((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
        st.origin = gp::Origin();
        // Côté masqué = côté de l'œil de la vue nommée (Face : œil vers −Y, Dessus : +Z, Droite : +X…).
        switch (mode) {
        case 0: st.hide = gp_Dir(0, -1, 0); st.measure = gp::DY(); st.xdir = gp::DX(); st.uName = "X"; st.vName = "Z"; break;
        case 1: st.hide = gp::DY();         st.measure = gp::DY(); st.xdir = gp::DX(); st.uName = "X"; st.vName = "Z"; break;
        case 2: st.hide = gp::DZ();         st.measure = gp::DZ(); st.xdir = gp::DX(); st.uName = "X"; st.vName = "Y"; break;
        case 3: st.hide = gp_Dir(0, 0, -1); st.measure = gp::DZ(); st.xdir = gp::DX(); st.uName = "X"; st.vName = "Y"; break;
        case 4: st.hide = gp_Dir(-1, 0, 0); st.measure = gp::DX(); st.xdir = gp::DY(); st.uName = "Y"; st.vName = "Z"; break;
        case 5: st.hide = gp::DX();         st.measure = gp::DX(); st.xdir = gp::DY(); st.uName = "Y"; st.vName = "Z"; break;
        default: {
            // Face choisie ou plan de référence : côté masqué tourné vers l'observateur (on voit l'intérieur depuis
            // la vue actuelle).
            const CustomPlane& cp = custom[size_t(mode - 6)];
            st.origin = cp.origin;
            st.hide = cp.normal;
            st.xdir = cp.xdir;
            st.uName = "u"; st.vName = "v";
            if (gp_Vec(st.hide).Dot(gp_Vec(m_viewport->eyeDirection())) < 0) st.hide.Reverse();
            // Face : distance depuis la face, comptée vers le milieu des pièces (positive). Plan de référence : décalage
            // le long de sa normale (0 = sur le plan).
            st.measure = cp.face ? st.hide : cp.normal;
            if (cp.face && gp_Vec(st.origin, c).Dot(gp_Vec(st.measure)) < 0) st.measure.Reverse();
            break;
        }
        }
        st.planeLabel = mode >= 6 ? custom[size_t(mode - 6)].label : QString();
        const bool onRefPlane = mode >= 6 && !custom[size_t(mode - 6)].face;
        double lo = 1e300, hi = -1e300;
        for (int k = 0; k < 8; ++k) {
            const gp_Pnt q((k & 1) ? x1 : x0, (k & 2) ? y1 : y0, (k & 4) ? z1 : z0);
            const double t = gp_Vec(st.origin, q).Dot(gp_Vec(st.measure));
            lo = std::min(lo, t);
            hi = std::max(hi, t);
        }
        if (onRefPlane) { lo = std::min(lo, 0.0); hi = std::max(hi, 0.0); }   // le plan lui-même reste atteignable
        const double margin = std::max(0.01 * (hi - lo), 0.01);
        *range = {lo - margin, hi + margin};
        // Départ : la coupe passe par le milieu des pièces (plan de référence : sur le plan).
        st.d = onRefPlane ? 0.0 : gp_Vec(st.origin, c).Dot(gp_Vec(st.measure));
        valueLabel->setText(onRefPlane ? QStringLiteral("Décalage depuis le plan")
                            : mode >= 6 ? QStringLiteral("Distance depuis la face")
                                      : QStringLiteral("Position (%1)").arg(mode <= 1 ? QStringLiteral("Y") : mode <= 3 ? QStringLiteral("Z") : QStringLiteral("X")));
        const QSignalBlocker b1(slider), b2(value);
        value->setRange(range->first, range->second);
        value->setValue(st.d);
        slider->setValue(int(std::lround((st.d - range->first) / (range->second - range->first) * 1000)));
        m_viewport->setSection(sectionPlane());
    };
    connect(plane, qOverload<int>(&QComboBox::currentIndexChanged), dlg, setMode);
    connect(slider, &QSlider::valueChanged, dlg, [this, range, value](int v) {
        m_section.d = range->first + (range->second - range->first) * v / 1000.0;
        const QSignalBlocker b(value);
        value->setValue(m_section.d);
        m_viewport->setSection(sectionPlane());
    });
    connect(value, qOverload<double>(&QDoubleSpinBox::valueChanged), dlg, [this, range, slider](double v) {
        m_section.d = v;
        const QSignalBlocker b(slider);
        slider->setValue(int(std::lround((v - range->first) / (range->second - range->first) * 1000)));
        m_viewport->setSection(sectionPlane());
    });
    connect(flip, &QCheckBox::toggled, dlg, [this](bool on) {
        m_section.flip = on;
        m_viewport->setSection(sectionPlane());
    });
    connect(propsBtn, &QPushButton::clicked, this, [this] { sectionPropsDialog(); });
    connect(box, &QDialogButtonBox::rejected, dlg, &QDialog::close);
    connect(dlg, &QObject::destroyed, this, [this] { m_viewport->clearSection(); });

    m_section.flip = false;
    m_sectionDlg = dlg;
    const int startMode = refMode >= 0 ? refMode : hasFace ? 6 : 0;
    {
        const QSignalBlocker b(plane);
        plane->setCurrentIndex(startMode);
    }
    setMode(startMode);
    // En haut à droite de la vue 3D : la coupe reste visible.
    dlg->adjustSize();
    dlg->move(m_viewport->mapToGlobal(QPoint(std::max(0, m_viewport->width() - dlg->width() - 12), 12)));
    dlg->show();
    log(QStringLiteral("Vue en coupe : glissez le curseur pour déplacer le plan ; Fermer pour revenir à la vue complète."));
}

void MainWindow::sectionPropsDialog() {
    if (!m_sectionDlg) {
        sectionDialog();
        if (!m_sectionDlg) return;
    }
    const gp_Pln pln = sectionPlane();
    // Une section par pièce visible (solides seulement) ; le total suit les cases cochées.
    struct Row { int part; geom::SectionProps s; };
    auto rows = std::make_shared<std::vector<Row>>();
    int meshes = 0;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (int i = 0; i < m_doc.count(); ++i) {
        const geom::Part& p = m_doc.part(i);
        if (!p.visible) continue;
        if (!TopExp_Explorer(p.shape, TopAbs_SOLID).More()) { ++meshes; continue; }
        geom::SectionProps s = geom::sectionOf(p.shape, pln);
        if (s.ok) rows->push_back({i, std::move(s)});
    }
    QApplication::restoreOverrideCursor();

    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Propriétés de la section"));
    auto* lay = new QVBoxLayout(&dlg);
    const gp_Pnt o = pln.Location();
    lay->addWidget(new QLabel(QStringLiteral("Plan de coupe : %1, passant par (%2 ; %3 ; %4) mm.")
                                  .arg(m_section.mode < 6 ? QStringList{QStringLiteral("Face"), QStringLiteral("Arrière"), QStringLiteral("Dessus"),
                                                                        QStringLiteral("Dessous"), QStringLiteral("Gauche"), QStringLiteral("Droite")}[m_section.mode]
                                                          : m_section.planeLabel,
                                       num(o.X()), num(o.Y()), num(o.Z())), &dlg));
    auto* table = new QTreeWidget(&dlg);
    table->setRootIsDecorated(false);
    table->setHeaderLabels({QStringLiteral("Pièce"), QStringLiteral("Aire (mm²)"), QStringLiteral("Zones")});
    for (const Row& r : *rows) {
        auto* it = new QTreeWidgetItem(table, {QString::fromStdString(m_doc.part(r.part).name), num(r.s.area), QString::number(r.s.faceCount)});
        it->setCheckState(0, Qt::Checked);
        it->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
    }
    table->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->setMinimumSize(520, 220);
    lay->addWidget(table);
    auto* total = new QLabel(&dlg);
    total->setTextInteractionFlags(Qt::TextSelectableByMouse);
    lay->addWidget(total);
    if (rows->empty()) {
        total->setText(meshes ? QStringLiteral("Le plan ne coupe aucune pièce volumique (les maillages STL / OBJ / 3MF n'ont pas de matière définie).")
                              : QStringLiteral("Le plan ne coupe aucune pièce visible."));
    }
    auto* box = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    QPushButton* copy = box->addButton(QStringLiteral("Copier"), QDialogButtonBox::ActionRole);
    lay->addWidget(box);
    auto text = std::make_shared<QString>();
    const QString u = m_section.uName, v = m_section.vName;
    auto update = [rows, table, total, text, pln, u, v, meshes] {
        std::vector<geom::SectionProps> sel;
        for (int i = 0; i < table->topLevelItemCount(); ++i)
            if (table->topLevelItem(i)->checkState(0) == Qt::Checked) sel.push_back((*rows)[size_t(i)].s);
        if (rows->empty()) return;
        const geom::SectionProps t = geom::combineSections(sel.data(), int(sel.size()), pln);
        if (!t.ok) {
            *text = QStringLiteral("Aucune pièce cochée.");
        } else {
            *text = QStringLiteral("Pièces cochées : %1 — aire totale %2 mm²\n"
                                   "Centre de gravité : X %3 ; Y %4 ; Z %5 mm\n"
                                   "Moments quadratiques au centre de gravité : I%6 = %7 mm⁴ ; I%8 = %9 mm⁴ ; polaire = %10 mm⁴")
                        .arg(sel.size()).arg(num(t.area))
                        .arg(num(t.centroid.X()), num(t.centroid.Y()), num(t.centroid.Z()))
                        .arg(u, num(t.iu, 2), v, num(t.iv, 2), num(t.ip, 2));
        }
        if (meshes) *text += QStringLiteral("\n%1 maillage(s) ignoré(s) (pas de matière définie).").arg(meshes);
        total->setText(*text);
    };
    connect(table, &QTreeWidget::itemChanged, &dlg, update);
    connect(copy, &QPushButton::clicked, &dlg, [table, text] {
        QString all;
        for (int i = 0; i < table->topLevelItemCount(); ++i) {
            const QTreeWidgetItem* it = table->topLevelItem(i);
            all += it->text(0) + QLatin1Char('\t') + it->text(1) + QStringLiteral(" mm²\n");
        }
        QGuiApplication::clipboard()->setText(all + *text + QLatin1Char('\n'));
    });
    connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    update();
    if (!rows->empty()) {
        // Journal : le total, pour garder une trace.
        log(QStringLiteral("Section : ") + QString(*text).replace(QLatin1Char('\n'), QStringLiteral(" | ")));
    }
    dlg.exec();
}

// ---------- Barre d'outils contextuelle ----------

void MainWindow::hideMiniBar() {
    if (m_miniBar) m_miniBar->deleteLater();
    m_miniBar = nullptr;
}

void MainWindow::showMiniBar(const QPoint& globalPos) {
    hideMiniBar();
    if (m_sketching || (m_miniBarAction && !m_miniBarAction->isChecked())) return;
    const OcctViewport::ContextPick cp = m_viewport->contextPick();
    const int part = (cp.part >= 0 && cp.part < m_doc.count()) ? cp.part : -1;
    if (part < 0 || cp.face.IsNull()) return;
    const TopoDS_Face face = cp.face;
    const TopoDS_Shape& shape = m_doc.part(part).shape;

    bool isMesh = false, isPlane = false;
    gp_Dir normal;
    try {
        TopLoc_Location loc;
        isMesh = BRep_Tool::Surface(face, loc).IsNull();
        if (!isMesh) {
            BRepAdaptor_Surface surf(face, false);
            if (surf.GetType() == GeomAbs_Plane) {
                isPlane = true;
                normal = surf.Plane().Axis().Direction();
                if (face.Orientation() == TopAbs_REVERSED) normal.Reverse();
            }
        }
    } catch (const Standard_Failure&) {}

    auto* bar = new QFrame(this, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
    bar->setAttribute(Qt::WA_ShowWithoutActivating);
    bar->setAttribute(Qt::WA_DeleteOnClose);
    bar->setFrameShape(QFrame::StyledPanel);
    bar->setObjectName(QStringLiteral("miniBar"));
    bar->setStyleSheet(QStringLiteral("#miniBar { border: 1px solid palette(mid); border-radius: 6px; background: palette(window); }"
                                      "QToolButton { border: none; padding: 3px; border-radius: 4px; }"
                                      "QToolButton:hover { background: palette(highlight); }"));
    auto* lay = new QHBoxLayout(bar);
    lay->setContentsMargins(4, 3, 4, 3);
    lay->setSpacing(2);
    auto add = [this, bar, lay](const char* icon, const QString& tip, std::function<void()> fn) {
        auto* b = new QToolButton(bar);
        b->setIcon(ribbonIcon(QString::fromLatin1(icon)));
        b->setIconSize(QSize(22, 22));
        b->setToolTip(tip);
        b->setAutoRaise(true);
        connect(b, &QToolButton::clicked, this, [this, fn] { hideMiniBar(); fn(); });
        lay->addWidget(b);
    };
    auto onFace = [this, face, part](void (MainWindow::*fn)()) {
        return [this, face, part, fn] {
            m_ctxFace = face; m_ctxFacePart = part;
            (this->*fn)();
            m_ctxFace.Nullify(); m_ctxFacePart = -1;
        };
    };
    auto sep = [bar, lay] {
        auto* l = new QFrame(bar);
        l->setFrameShape(QFrame::VLine);
        l->setFrameShadow(QFrame::Sunken);
        lay->addWidget(l);
    };

    // Arêtes choisies au Ctrl+clic sur cette pièce : congé / chanfrein sur toutes d'un coup.
    const std::vector<TopoDS_Edge> ctrlEdges = m_viewport->ctrlEdgePart() == part ? m_viewport->ctrlEdges() : std::vector<TopoDS_Edge>{};
    if (!ctrlEdges.empty()) {
        const int n = int(ctrlEdges.size());
        add("f-conge", QStringLiteral("Congé sur les %1 arêtes sélectionnées (Ctrl+clic pour en ajouter ou retirer)").arg(n),
            [this, part, ctrlEdges] { edgeFeatureDialog(part, false, nullptr, nullptr, ctrlEdges); });
        add("f-chanfrein", QStringLiteral("Chanfrein sur les %1 arêtes sélectionnées").arg(n),
            [this, part, ctrlEdges] { edgeFeatureDialog(part, true, nullptr, nullptr, ctrlEdges); });
        auto* cnt = new QLabel(QStringLiteral("%1 arête%2").arg(n).arg(n > 1 ? QStringLiteral("s") : QString()), bar);
        cnt->setToolTip(QStringLiteral("Arêtes choisies au Ctrl+clic. Clic simple ou Échap : abandonner."));
        lay->addWidget(cnt);
        sep();
    }
    // Arête proche du clic : ses fonctions d'abord.
    TopLoc_Location eloc;
    double f0 = 0, f1 = 0;
    if (ctrlEdges.empty() && !cp.edge.IsNull() && !BRep_Tool::Curve(cp.edge, eloc, f0, f1).IsNull()) {
        const TopoDS_Edge edge = cp.edge;
        add("f-conge", QStringLiteral("Congé sur cette arête"), [this, part, edge] { edgeFeatureDialog(part, false, nullptr, &edge); });
        add("f-chanfrein", QStringLiteral("Chanfrein sur cette arête"), [this, part, edge] { edgeFeatureDialog(part, true, nullptr, &edge); });
        add("mesurer", QStringLiteral("Mesurer cette arête"), [this, edge, part] { showMeasure(geom::measureOne(edge), edge, part); });
        const gp_Pnt at = cp.point;
        add("plan-perpendiculaire", QStringLiteral("Plan perpendiculaire à cette arête"), [this, edge, part, at] {
            OcctViewport::RefPick p;
            p.kind = OcctViewport::RefKind::Edge;
            p.edge = edge;
            p.point = at;
            p.part = part;
            finishRefPlane(RefPlaneMethod::NormalToEdge, {p});
        });
        sep();
    }
    if (!isMesh && isPlane)
        add("esquisse-face", QStringLiteral("Nouvelle esquisse sur cette face"), [this, face, part] {
            m_ctxFace = face; m_ctxFacePart = part;
            startSketchOnFace(false);
            m_ctxFace.Nullify(); m_ctxFacePart = -1;
        });
    if (isPlane) add("vue-face", QStringLiteral("Regarder cette face (vue normale)"), [this, normal] { m_viewport->lookAlong(normal); });
    if (!isMesh) {
        geom::StretchInfo si;
        geom::HoleInfo hi;
        try {
            if (geom::analyseStretch(shape, face, si, cp.hasPoint ? &cp.point : nullptr).ok)
                add("longueur", si.alongAxis ? QStringLiteral("Longueur de l'axe (%1 mm)").arg(num(si.length()))
                                             : QStringLiteral("Changer la longueur (%1 mm)").arg(num(si.length())),
                    onFace(&MainWindow::stretchDialog));
            if (geom::analyseHole(shape, face, hi).ok)
                add("trou-diametre", QStringLiteral("Diamètre du trou (Ø %1)").arg(num(hi.diameter)), [this, face, part] {
                    m_ctxFace = face; m_ctxFacePart = part;
                    resizeHoleDialog();
                    m_ctxFace.Nullify(); m_ctxFacePart = -1;
                });
        } catch (const Standard_Failure&) {}
        add("f-conge", QStringLiteral("Congé sur les arêtes de cette face"), [this, part, face] { edgeFeatureDialog(part, false, &face); });
        add("f-chanfrein", QStringLiteral("Chanfrein sur les arêtes de cette face"), [this, part, face] { edgeFeatureDialog(part, true, &face); });
        if (isPlane) {
            add("coupe", QStringLiteral("Vue en coupe selon cette face"), [this, face] { sectionDialog(&face); });
            add("plan-decale", QStringLiteral("Plan de référence décalé de cette face"), [this, face, part] {
                OcctViewport::RefPick p;
                p.kind = OcctViewport::RefKind::Plane;
                p.part = part;
                if (geom::planeOfFace(face, p.plane)) finishRefPlane(RefPlaneMethod::Offset, {p});
            });
        }
    }
    add("mesurer", QStringLiteral("Mesurer cette face"), [this, face, part, cp] {
        showMeasure(geom::measureOne(face, cp.hasPoint ? std::optional<gp_Pnt>(cp.point) : std::nullopt), face, part);
    });
    sep();
    add("materiau", QStringLiteral("Matériau de la pièce"), [this, part] { materialDialog(part); });
    add("deplacer", QStringLiteral("Déplacer la pièce (souris ou valeurs ΔX ΔY ΔZ)"), [this, part] { startDragMove(part); });
    add("deplacer-distance", QStringLiteral("Déplacer d'une distance… (axe, jusqu'au contact)"),
        [this, part, isPlane, normal] { movePartDialog(part, isPlane ? &normal : nullptr); });

    bar->adjustSize();
    // Au-dessus à droite du curseur, sans cacher le point cliqué ; reste dans l'écran.
    QPoint at = globalPos + QPoint(14, -bar->height() - 14);
    if (const QScreen* scr = QGuiApplication::screenAt(globalPos)) {
        const QRect r = scr->availableGeometry();
        at.setX(std::clamp(at.x(), r.left(), r.right() - bar->width()));
        if (at.y() < r.top()) at.setY(globalPos.y() + 20);
    }
    bar->move(at);
    bar->setWindowOpacity(1.0);
    bar->show();
    m_miniBar = bar;
    m_miniBarAnchor = globalPos;
    // S'efface quand la souris s'éloigne (comme SolidWorks) : opaque près de la barre, transparente puis fermée au loin.
    auto* timer = new QTimer(bar);
    connect(timer, &QTimer::timeout, bar, [this, bar] {
        const QPoint c = QCursor::pos();
        const QRect r = bar->frameGeometry().adjusted(-12, -12, 12, 12);
        const int dx = std::max({r.left() - c.x(), 0, c.x() - r.right()});
        const int dy = std::max({r.top() - c.y(), 0, c.y() - r.bottom()});
        const double d = std::hypot(double(dx), double(dy));
        const double dist = std::hypot(double(c.x() - m_miniBarAnchor.x()), double(c.y() - m_miniBarAnchor.y())) < 24 ? 0 : d;
        const double op = 1.0 - std::clamp((dist - 30.0) / 140.0, 0.0, 1.0);
        if (op < 0.12) { hideMiniBar(); return; }
        bar->setWindowOpacity(op);
    });
    timer->start(40);
}

// ---------- Commandes grisées ----------

void MainWindow::updateActionStates() {
    const bool model = !m_sketching;
    const bool hasDoc = !m_doc.empty();
    const bool hasSel = model && !selectedParts().empty();
    auto set = [this](const char* name, bool on) {
        if (QAction* a = iconAction(QString::fromLatin1(name))) a->setEnabled(on);
    };
    // Pièces sélectionnées requises.
    for (const char* n : {"materiau", "deplacer", "eclater-piece"}) set(n, model && hasSel);
    // Supprimer : pièces, ou plan de référence choisi dans l'arbre.
    const QTreeWidgetItem* cur = m_tree ? m_tree->currentItem() : nullptr;
    const int curRole = cur ? cur->data(0, Qt::UserRole + 2).toInt() : 0;
    set("supprimer", model && (hasSel || curRole == 11 || curRole == 12 || curRole == 13));
    // Document non vide requis.
    for (const char* n : {"export-step", "export-stl", "export-image", "coupe", "section-props", "masse"})
        set(n, model && hasDoc);
    // Presse-papiers : copier = une sélection (ou des entités en esquisse) ; coller = quelque chose de copié.
    set("copier", m_sketching || hasSel);
    set("coller", m_sketching ? !m_sketchClip.entities.empty() : !m_partClip.empty());
    set("tout-selectionner", m_sketching || hasDoc);
    const bool edgesSel = m_viewport && !m_viewport->ctrlEdges().empty();
    set("f-conge", model && (hasSel || edgesSel));
    set("f-chanfrein", model && (hasSel || edgesSel));
}

// ---------- Image de la vue ----------

void MainWindow::exportImage() {
    if (m_sketching) return;
    const QSize view = m_viewport->viewPixelSize();
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Exporter l'image de la vue"));
    auto* form = new QFormLayout(&dlg);
    form->addRow(new QLabel(QStringLiteral("L'image reprend la vue actuelle : orientation, coupe, style d'affichage et fond.\n"
                                           "Réglez la vue avant d'exporter (vue de face, en coupe…)."), &dlg));
    auto* size = new QComboBox(&dlg);
    const QList<QSize> sizes = {view, view * 2, QSize(1920, 1080), QSize(3840, 2160), QSize(2480, 3508)};
    const QStringList names = {QStringLiteral("Taille de la vue (%1 × %2)").arg(view.width()).arg(view.height()),
                               QStringLiteral("Double (%1 × %2)").arg(view.width() * 2).arg(view.height() * 2),
                               QStringLiteral("Full HD (1920 × 1080)"), QStringLiteral("4K (3840 × 2160)"),
                               QStringLiteral("A4 portrait 300 dpi (2480 × 3508)")};
    size->addItems(names);
    form->addRow(QStringLiteral("Taille"), size);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;
    const QSize wanted = sizes[size->currentIndex()];

    QString base = m_projectPath.isEmpty() ? QStringLiteral("vue") : QFileInfo(m_projectPath).completeBaseName();
    QString selected;
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Exporter l'image de la vue"), inLastDir(DirKind::Save, base + QStringLiteral(".png")),
                                                      QStringLiteral("Image PNG (*.png);;Image JPEG (*.jpg *.jpeg)"), &selected);
    if (path.isEmpty()) return;
    QString file = path;
    const bool jpeg = file.endsWith(QStringLiteral(".jpg"), Qt::CaseInsensitive) || file.endsWith(QStringLiteral(".jpeg"), Qt::CaseInsensitive)
                      || (QFileInfo(file).suffix().isEmpty() && selected.contains(QStringLiteral("JPEG")));
    if (QFileInfo(file).suffix().isEmpty()) file += jpeg ? QStringLiteral(".jpg") : QStringLiteral(".png");
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const QImage img = m_viewport->renderImage(wanted.width(), wanted.height());
    QApplication::restoreOverrideCursor();
    if (img.isNull()) { showError(QStringLiteral("Image"), QStringLiteral("Le rendu de la vue a échoué.")); return; }
    if (!img.save(file, jpeg ? "JPG" : "PNG", jpeg ? 92 : -1)) {
        showError(QStringLiteral("Image"), QStringLiteral("Impossible d'enregistrer %1%2.")
                                               .arg(QDir::toNativeSeparators(file), jpeg ? QStringLiteral(" (format JPEG indisponible ? essayez PNG)") : QString()));
        return;
    }
    rememberDir(DirKind::Save, file);
    const QString msg = QStringLiteral("Image enregistrée : %1 (%2 × %3)").arg(QDir::toNativeSeparators(file)).arg(img.width()).arg(img.height());
    statusBar()->showMessage(msg, 8000);
    log(msg);
}

// ---------- Matériaux et masse ----------

double MainWindow::partDensity(int part, QString* label) const {
    if (part < 0 || part >= m_doc.count()) return 0;
    const std::string& name = m_doc.part(part).material;
    if (const geom::IndustrialMaterial* m = geom::findMaterial(name)) {
        if (label) *label = QString::fromStdString(m->name);
        return m->density;
    }
    const int mi = m_tariffs.materialIndex(QString::fromStdString(name));   // projets anciens : matière des tarifs
    if (mi >= 0) {
        if (label) *label = m_tariffs.materials[mi].name;
        return m_tariffs.materials[mi].density;
    }
    return 0;
}

namespace {
QIcon swatchIcon(int rgb) {
    QPixmap px(16, 16);
    px.fill(Qt::transparent);
    QPainter pa(&px);
    pa.setRenderHint(QPainter::Antialiasing);
    pa.setPen(QColor(0, 0, 0, 120));
    pa.setBrush(QColor(QRgb(rgb)));
    pa.drawRoundedRect(QRectF(1.5, 1.5, 13, 13), 3, 3);
    return QIcon(px);
}
}

void MainWindow::materialDialog(int part) {
    if (part < 0 || part >= m_doc.count()) {
        QMessageBox::information(this, QStringLiteral("Matériau"), QStringLiteral("Sélectionnez d'abord une pièce (arbre ou clic droit sur la pièce)."));
        return;
    }
    const QString name = QString::fromStdString(m_doc.part(part).name);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const std::vector<int> same = identicalParts(part);
    const geom::ShapeProps props = geom::computeProps(m_doc.part(part).shape);
    QApplication::restoreOverrideCursor();

    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Matériau de « %1 »").arg(name));
    auto* lay = new QVBoxLayout(&dlg);
    auto* search = new QLineEdit(&dlg);
    search->setPlaceholderText(QStringLiteral("Rechercher : nom, désignation (ex. 316, 1.0038, POM, CW614N)…"));
    search->setClearButtonEnabled(true);
    lay->addWidget(search);
    auto* list = new QTreeWidget(&dlg);
    list->setHeaderLabels({QStringLiteral("Matériau"), QStringLiteral("Désignation"), QStringLiteral("ρ (g/cm³)")});
    list->setMinimumSize(640, 380);
    list->setUniformRowHeights(true);
    const auto& lib = geom::materialLibrary();
    QHash<QString, QTreeWidgetItem*> families;
    QTreeWidgetItem* current = nullptr;
    for (size_t i = 0; i < lib.size(); ++i) {
        const geom::IndustrialMaterial& m = lib[i];
        const QString fam = QString::fromStdString(m.family);
        QTreeWidgetItem*& f = families[fam];
        if (!f) {
            f = new QTreeWidgetItem(list, {fam});
            f->setFlags(Qt::ItemIsEnabled);
            QFont b = f->font(0);
            b.setBold(true);
            f->setFont(0, b);
        }
        auto* it = new QTreeWidgetItem(f, {QString::fromStdString(m.name), QString::fromStdString(m.designation), num(m.density, 2)});
        it->setIcon(0, swatchIcon(m.rgb));
        it->setData(0, Qt::UserRole, int(i));
        it->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
        if (m.name == m_doc.part(part).material) current = it;
    }
    list->expandAll();
    list->resizeColumnToContents(0);
    list->resizeColumnToContents(2);
    list->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    lay->addWidget(list);
    auto* info = new QLabel(&dlg);
    lay->addWidget(info);
    QCheckBox* sameBox = nullptr;
    if (!same.empty()) {
        sameBox = new QCheckBox(QStringLiteral("Appliquer aussi aux %1 objet(s) identique(s)").arg(same.size()), &dlg);
        sameBox->setChecked(true);
        lay->addWidget(sameBox);
    }
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    QPushButton* none = box->addButton(QStringLiteral("Aucun matériau"), QDialogButtonBox::ResetRole);
    lay->addWidget(box);

    auto selected = [list]() -> int {
        QTreeWidgetItem* it = list->currentItem();
        return (it && it->parent()) ? it->data(0, Qt::UserRole).toInt() : -1;
    };
    auto refresh = [&, selected] {
        const int i = selected();
        box->button(QDialogButtonBox::Ok)->setEnabled(i >= 0);
        if (i < 0) { info->setText(QStringLiteral("Choisissez un matériau dans la liste.")); return; }
        const geom::IndustrialMaterial& m = lib[size_t(i)];
        QString t = QStringLiteral("%1 — %2 — %3 g/cm³").arg(QString::fromStdString(m.name), QString::fromStdString(m.designation), num(m.density, 2));
        if (props.hasVolume) t += QStringLiteral("\nMasse de la pièce : %1 kg (volume %2 cm³)").arg(num(geom::massKg(props.volume, m.density), 4), num(props.volume / 1000.0, 3));
        else t += QStringLiteral("\nMaillage sans volume défini : masse non calculable.");
        info->setText(t);
    };
    connect(list, &QTreeWidget::currentItemChanged, &dlg, refresh);
    connect(list, &QTreeWidget::itemDoubleClicked, &dlg, [&, selected](QTreeWidgetItem*) { if (selected() >= 0) dlg.accept(); });
    connect(search, &QLineEdit::textChanged, &dlg, [list](const QString& text) {
        const QString q = text.trimmed();
        for (int f = 0; f < list->topLevelItemCount(); ++f) {
            QTreeWidgetItem* fam = list->topLevelItem(f);
            int shown = 0;
            for (int c = 0; c < fam->childCount(); ++c) {
                QTreeWidgetItem* it = fam->child(c);
                const bool ok = q.isEmpty() || it->text(0).contains(q, Qt::CaseInsensitive) || it->text(1).contains(q, Qt::CaseInsensitive)
                                || fam->text(0).contains(q, Qt::CaseInsensitive);
                it->setHidden(!ok);
                shown += ok;
            }
            fam->setHidden(shown == 0);
        }
        // Le premier résultat visible est sélectionné : Entrée valide directement.
        QTreeWidgetItem* cur = list->currentItem();
        if (!cur || cur->isHidden() || !cur->parent() || cur->parent()->isHidden()) {
            for (int f = 0; f < list->topLevelItemCount(); ++f) {
                QTreeWidgetItem* fam = list->topLevelItem(f);
                if (fam->isHidden()) continue;
                for (int c = 0; c < fam->childCount(); ++c)
                    if (!fam->child(c)->isHidden()) { list->setCurrentItem(fam->child(c)); return; }
            }
        }
    });
    connect(search, &QLineEdit::returnPressed, &dlg, [&, selected] { if (selected() >= 0) dlg.accept(); });
    bool clear = false;
    connect(none, &QPushButton::clicked, &dlg, [&] { clear = true; dlg.accept(); });
    connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (current) list->setCurrentItem(current);
    refresh();
    search->setFocus();
    if (dlg.exec() != QDialog::Accepted) return;

    std::vector<int> targets{part};
    if (sameBox && sameBox->isChecked()) targets.insert(targets.end(), same.begin(), same.end());
    m_doc.checkpoint();
    QString msg;
    if (clear) {
        for (int i : targets) {
            m_doc.setMaterial(i, std::string());
            m_viewport->setShapeLook(i, m_doc.part(i).color, -1);
        }
        msg = QStringLiteral("« %1 » : matériau retiré").arg(name);
    } else {
        const int sel = selected();
        if (sel < 0) return;
        const geom::IndustrialMaterial& m = lib[size_t(sel)];
        for (int i : targets) {
            m_doc.setMaterial(i, m.name);
            m_doc.setColor(i, m.rgb);   // aspect du matériau (la couleur reste modifiable par Couleur…)
            m_viewport->setShapeLook(i, m.rgb, static_cast<int>(m.finish));
        }
        msg = QStringLiteral("« %1 » : %2 (%3 g/cm³)").arg(name, QString::fromStdString(m.name), num(m.density, 2));
    }
    if (targets.size() > 1) msg += QStringLiteral(", et %1 objet(s) identique(s)").arg(targets.size() - 1);
    rebuildTree(part);
    showProps(part);
    statusBar()->showMessage(msg + QStringLiteral(" (Ctrl+Z pour annuler)"), 8000);
    log(msg);
}

void MainWindow::massDialog() {
    std::vector<int> idx;
    for (int i = 0; i < m_doc.count(); ++i)
        if (m_doc.part(i).visible) idx.push_back(i);
    if (idx.empty()) {
        QMessageBox::information(this, QStringLiteral("Masse"), QStringLiteral("Aucune pièce visible."));
        return;
    }
    std::vector<geom::ShapeProps> props(idx.size());
    QApplication::setOverrideCursor(Qt::WaitCursor);
    geom::parallelFor(int(idx.size()), [&](int k) { props[size_t(k)] = geom::computeProps(m_doc.part(idx[size_t(k)]).shape); });
    QApplication::restoreOverrideCursor();

    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Masse des pièces"));
    auto* lay = new QVBoxLayout(&dlg);
    auto* table = new QTreeWidget(&dlg);
    table->setRootIsDecorated(false);
    table->setHeaderLabels({QStringLiteral("Pièce"), QStringLiteral("Matériau"), QStringLiteral("Volume (cm³)"), QStringLiteral("Masse (kg)")});
    struct Row { double mass = 0; bool ok = false; gp_Pnt c; };
    auto rows = std::make_shared<std::vector<Row>>(idx.size());
    int noMat = 0;
    for (size_t k = 0; k < idx.size(); ++k) {
        QString mat;
        const double rho = partDensity(idx[k], &mat);
        const geom::ShapeProps& p = props[k];
        Row& r = (*rows)[k];
        r.ok = rho > 0 && p.hasVolume;
        if (r.ok) { r.mass = geom::massKg(p.volume, rho); r.c = gp_Pnt(p.cx, p.cy, p.cz); }
        if (rho <= 0) ++noMat;
        auto* it = new QTreeWidgetItem(table, {QString::fromStdString(m_doc.part(idx[k]).name),
                                               rho > 0 ? mat : QStringLiteral("—"),
                                               p.hasVolume ? num(p.volume / 1000.0, 3) : QStringLiteral("—"),
                                               r.ok ? num(r.mass, 4) : QStringLiteral("—")});
        it->setCheckState(0, Qt::Checked);
        it->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
        it->setTextAlignment(3, Qt::AlignRight | Qt::AlignVCenter);
    }
    table->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->resizeColumnToContents(1);
    table->setMinimumSize(680, 360);
    lay->addWidget(table);
    auto* total = new QLabel(&dlg);
    total->setTextInteractionFlags(Qt::TextSelectableByMouse);
    lay->addWidget(total);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    QPushButton* copy = box->addButton(QStringLiteral("Copier"), QDialogButtonBox::ActionRole);
    lay->addWidget(box);
    auto text = std::make_shared<QString>();
    auto update = [rows, table, total, text, noMat] {
        double m = 0, x = 0, y = 0, z = 0;
        int n = 0, missing = 0;
        for (int i = 0; i < table->topLevelItemCount(); ++i) {
            if (table->topLevelItem(i)->checkState(0) != Qt::Checked) continue;
            const Row& r = (*rows)[size_t(i)];
            if (!r.ok) { ++missing; continue; }
            ++n;
            m += r.mass;
            x += r.c.X() * r.mass; y += r.c.Y() * r.mass; z += r.c.Z() * r.mass;
        }
        *text = QStringLiteral("Masse totale (%1 pièce(s)) : %2 kg").arg(n).arg(num(m, 4));
        if (m > 0) *text += QStringLiteral("\nCentre de gravité : X %1 ; Y %2 ; Z %3 mm").arg(num(x / m), num(y / m), num(z / m));
        if (missing) *text += QStringLiteral("\n%1 pièce(s) cochée(s) sans matériau ou sans volume, non comptée(s) : clic droit > Matériau…").arg(missing);
        (void)noMat;
        total->setText(*text);
    };
    connect(table, &QTreeWidget::itemChanged, &dlg, update);
    connect(copy, &QPushButton::clicked, &dlg, [table, text] {
        QString all;
        for (int i = 0; i < table->topLevelItemCount(); ++i) {
            const QTreeWidgetItem* it = table->topLevelItem(i);
            all += QStringList{it->text(0), it->text(1), it->text(2), it->text(3)}.join(QLatin1Char('\t')) + QLatin1Char('\n');
        }
        QGuiApplication::clipboard()->setText(all + *text + QLatin1Char('\n'));
    });
    connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    update();
    log(QStringLiteral("Masse : ") + QString(*text).replace(QLatin1Char('\n'), QStringLiteral(" | ")));
    dlg.exec();
}

// ---------- Fond et orientation ----------

void MainWindow::backgroundDialog() {
    QSettings st;
    int top = st.value(QStringLiteral("view/bgTop"), 0xA2ADBF).toInt();
    int bottom = st.value(QStringLiteral("view/bgBottom"), 0x595961).toInt();
    bool grad = st.value(QStringLiteral("view/bgGradient"), true).toBool();
    const int oldTop = top, oldBottom = bottom;
    const bool oldGrad = grad;

    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Fond de la vue 3D"));
    auto* form = new QFormLayout(&dlg);
    auto* presets = new QComboBox(&dlg);
    struct Preset { const char* name; int top, bottom; bool grad; };
    static const Preset kPresets[] = {
        {"VLCAD (bleu-gris, dégradé)", 0xA2ADBF, 0x595961, true},
        {"Clair (dégradé, confort des yeux)", 0xF2F4F7, 0xB8C2CF, true},
        {"SolidWorks (blanc bleuté)", 0xFFFFFF, 0xC9D7E8, true},
        {"CATIA (bleu nuit)", 0x6E86B8, 0x1C2440, true},
        {"Gris uni", 0x8A9099, 0x8A9099, false},
        {"Noir uni", 0x101012, 0x101012, false},
        {"Blanc uni", 0xFFFFFF, 0xFFFFFF, false},
    };
    presets->addItem(QStringLiteral("Personnalisé"));
    for (const Preset& p : kPresets) presets->addItem(QString::fromUtf8(p.name));
    form->addRow(QStringLiteral("Modèle"), presets);
    auto* gradBox = new QCheckBox(QStringLiteral("Dégradé du haut vers le bas"), &dlg);
    form->addRow(gradBox);
    auto* topBtn = new QPushButton(&dlg);
    auto* bottomBtn = new QPushButton(&dlg);
    form->addRow(QStringLiteral("Couleur du haut"), topBtn);
    form->addRow(QStringLiteral("Couleur du bas"), bottomBtn);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(bb);
    auto swatch = [](QPushButton* b, int rgb) {
        QPixmap px(48, 16);
        px.fill(QColor::fromRgb(QRgb(rgb)));
        b->setIcon(QIcon(px));
        b->setIconSize(px.size());
        b->setText(QColor::fromRgb(QRgb(rgb)).name());
    };
    auto apply = [this, &top, &bottom, &grad, topBtn, bottomBtn, gradBox, swatch] {
        swatch(topBtn, top);
        swatch(bottomBtn, bottom);
        bottomBtn->setEnabled(grad);
        const QSignalBlocker b(gradBox);
        gradBox->setChecked(grad);
        m_viewport->setBackground(top, bottom, grad);   // aperçu en direct
    };
    connect(presets, qOverload<int>(&QComboBox::currentIndexChanged), &dlg, [&, apply](int i) {
        if (i <= 0) return;
        const Preset& p = kPresets[i - 1];
        top = p.top; bottom = p.bottom; grad = p.grad;
        apply();
    });
    connect(gradBox, &QCheckBox::toggled, &dlg, [&, apply](bool on) { grad = on; presets->setCurrentIndex(0); apply(); });
    auto pick = [&, apply](int& rgb, const QString& title) {
        const QColor c = QColorDialog::getColor(QColor::fromRgb(QRgb(rgb)), &dlg, title);
        if (!c.isValid()) return;
        rgb = int(c.rgb() & 0xFFFFFF);
        presets->setCurrentIndex(0);
        apply();
    };
    connect(topBtn, &QPushButton::clicked, &dlg, [&, pick] { pick(top, QStringLiteral("Couleur du haut")); });
    connect(bottomBtn, &QPushButton::clicked, &dlg, [&, pick] { pick(bottom, QStringLiteral("Couleur du bas")); });
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    apply();
    if (dlg.exec() != QDialog::Accepted) {
        m_viewport->setBackground(oldTop, oldBottom, oldGrad);
        return;
    }
    st.setValue(QStringLiteral("view/bgTop"), top);
    st.setValue(QStringLiteral("view/bgBottom"), bottom);
    st.setValue(QStringLiteral("view/bgGradient"), grad);
}

void MainWindow::showOrientationMenu() {
    if (m_sketching) return;
    QMenu menu(this);
    using V = OcctViewport::StdView;
    auto add = [this, &menu](const char* icon, const QString& text, V v) {
        menu.addAction(icon ? ribbonIcon(QString::fromLatin1(icon)) : QIcon(), text, this, [this, v] { m_viewport->setStdView(v); });
    };
    add("vue-iso", QStringLiteral("Isométrique"), V::Iso);
    menu.addSeparator();
    add("vue-face", QStringLiteral("Face"), V::Front);
    add(nullptr, QStringLiteral("Arrière"), V::Back);
    add("vue-dessus", QStringLiteral("Dessus"), V::Top);
    add(nullptr, QStringLiteral("Dessous"), V::Bottom);
    add(nullptr, QStringLiteral("Gauche"), V::Left);
    add("vue-droite", QStringLiteral("Droite"), V::Right);
    TopoDS_Face f;
    int part = -1;
    if (selectedFace(f, part)) {
        try {
            BRepAdaptor_Surface surf(f, true);
            if (surf.GetType() == GeomAbs_Plane) {
                gp_Dir n = surf.Plane().Axis().Direction();
                if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
                menu.addSeparator();
                menu.addAction(ribbonIcon(QStringLiteral("sel-faces")), QStringLiteral("Normal à la face sélectionnée"), this,
                               [this, n] { m_viewport->lookAlong(n); });
            }
        } catch (const Standard_Failure&) {}
    }
    menu.addSeparator();
    menu.addAction(iconAction(QStringLiteral("perspective")));
    QPoint at = QCursor::pos();
    if (!m_viewport->rect().contains(m_viewport->mapFromGlobal(at)))
        at = m_viewport->mapToGlobal(m_viewport->rect().center());
    menu.exec(at);
}

} // namespace cao::ui
