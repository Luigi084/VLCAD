// Coque, répétitions linéaire et circulaire, symétrie (alpha 0.34) : dialogues non modaux à côté de la vue,
// avec désignation des faces, axes et plans dans la vue (comme les congés).
#include "MainWindow.h"
#include "ExprSpinBox.h"
#include "core/I18n.h"
#include "geom/Feature.h"
#include "geom/Pattern.h"
#include "geom/RefGeometry.h"
#include "geom/Text.h"
#include "ui/Ribbon.h"

#include <algorithm>
#include <cmath>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QSpinBox>
#include <QTimer>
#include <QStatusBar>
#include <QTreeWidget>
#include <QVariant>

namespace cao::ui {

namespace {

QDoubleSpinBox* valueSpin(QWidget* parent, double value, double lo, double hi, const QString& suffix) {
    auto* s = new ExprSpinBox(parent);
    s->setRange(lo, hi);
    s->setDecimals(3);
    s->setSuffix(suffix);
    s->setValue(value);
    return s;
}

// Expression liée à une cote nommée (ExprSpinBox), écrite dans la fonction ; vide : lien retiré.
void storeExpr(geom::Feature& f, const char* key, QDoubleSpinBox* spin) {
    const QString e = spin ? static_cast<ExprSpinBox*>(spin)->expression() : QString();
    if (e.isEmpty()) f.exprs.erase(key);
    else f.exprs[key] = e.toStdString();
}
void showExpr(const geom::Feature& f, const char* key, QDoubleSpinBox* spin) {
    if (spin && f.exprs.count(key)) static_cast<ExprSpinBox*>(spin)->setExpression(QString::fromStdString(f.exprs.at(key)));
}

QString partName(const geom::Document& doc, int part) { return QString::fromStdString(doc.part(part).name); }

// Choix d'une direction, d'un axe ou d'un plan dans une liste : données de l'élément = 6 réels
// (point puis direction ; pour un plan : origine puis normale, puis axe X : 9 réels).
QVariant pack(const std::vector<double>& v) {
    QVariantList l;
    for (double x : v) l << x;
    return l;
}
std::vector<double> unpack(const QVariant& v) {
    std::vector<double> out;
    for (const QVariant& x : v.toList()) out.push_back(x.toDouble());
    return out;
}

const char* kPickInView = "@pick";   // élément « Choisir dans la vue… »

void addPickEntry(QComboBox* c) { c->addItem(vt("Choisir dans la vue…"), QString::fromLatin1(kPickInView)); }

// Ajoute (ou retrouve) un choix juste avant « Choisir dans la vue… » et le sélectionne.
void selectChoice(QComboBox* c, const QString& label, const std::vector<double>& data) {
    for (int i = 0; i < c->count(); ++i)
        if (c->itemText(i) == label && unpack(c->itemData(i)) == data) {
            c->setCurrentIndex(i);
            return;
        }
    const int at = std::max(0, c->count() - 1);
    c->insertItem(at, label, pack(data));
    c->setCurrentIndex(at);
}

bool isPickEntry(const QComboBox* c, int i) { return c->itemData(i).toString() == QLatin1String(kPickInView); }

// Axes de l'origine et axes de référence : point (3) + direction (3).
void fillAxes(QComboBox* c, const std::vector<geom::RefAxis>& axes) {
    c->addItem(vt("axe X"), pack({0, 0, 0, 1, 0, 0}));
    c->addItem(vt("axe Y"), pack({0, 0, 0, 0, 1, 0}));
    c->addItem(vt("axe Z"), pack({0, 0, 0, 0, 0, 1}));
    for (const geom::RefAxis& a : axes) c->addItem(QString::fromStdString(a.name), pack({a.ox, a.oy, a.oz, a.dx, a.dy, a.dz}));
    addPickEntry(c);
}

std::vector<double> frameData(const geom::Frame3& f) { return {f.ox, f.oy, f.oz, f.nx, f.ny, f.nz, f.xx, f.xy, f.xz}; }
geom::Frame3 frameFrom(const std::vector<double>& v) {
    geom::Frame3 f;
    if (v.size() < 9) return f;
    f.ox = v[0]; f.oy = v[1]; f.oz = v[2];
    f.nx = v[3]; f.ny = v[4]; f.nz = v[5];
    f.xx = v[6]; f.xy = v[7]; f.xz = v[8];
    return f;
}

void fillPlanes(QComboBox* c, const std::vector<geom::RefPlane>& planes) {
    c->addItem(vt("plan Dessus"), pack(frameData(geom::frameOf(geom::SketchPlane::XY))));
    c->addItem(vt("plan Face"), pack(frameData(geom::frameOf(geom::SketchPlane::XZ))));
    c->addItem(vt("plan Droite"), pack(frameData(geom::frameOf(geom::SketchPlane::YZ))));
    for (const geom::RefPlane& p : planes) c->addItem(QString::fromStdString(p.name), pack(frameData(p.frame)));
    addPickEntry(c);
}

// Icône de la fonction (comme dans l'arbre).
QString iconFor(const geom::Feature& f) {
    switch (f.kind) {
    case geom::FeatureKind::Extrude: return f.op == geom::FeatureOp::Cut ? QStringLiteral("f-enlevement") : QStringLiteral("extruder");
    case geom::FeatureKind::Revolve: return QStringLiteral("revolution");
    case geom::FeatureKind::Box: return QStringLiteral("boite");
    case geom::FeatureKind::Cylinder: return QStringLiteral("cylindre");
    case geom::FeatureKind::LinearPattern: return QStringLiteral("f-repetition-lineaire");
    case geom::FeatureKind::CircularPattern: return QStringLiteral("f-repetition-circulaire");
    case geom::FeatureKind::Mirror: return QStringLiteral("f-symetrie");
    case geom::FeatureKind::Hole: return QStringLiteral("f-percage");
    default: return QStringLiteral("extruder");
    }
}

QString kindTitle(geom::FeatureKind k) {
    switch (k) {
    case geom::FeatureKind::LinearPattern: return vt("Répétition linéaire");
    case geom::FeatureKind::CircularPattern: return vt("Répétition circulaire");
    case geom::FeatureKind::Mirror: return vt("Symétrie");
    case geom::FeatureKind::Shell: return vt("Coque");
    default: return vt("Fonction");
    }
}

} // namespace

int MainWindow::featurePart() const {
    int p = currentPart();
    if (p < 0 && m_doc.count() == 1) p = 0;
    return p;
}

// ---------- Coque ----------

void MainWindow::shellDialog(int part, int editIndex) {
    const QString what = vt("Coque");
    if (part < 0 || part >= m_doc.count()) {
        QMessageBox::information(this, what, vt("Sélectionnez d'abord la pièce dans l'arbre."));
        return;
    }
    if (m_sketching) return;
    if (m_edgeDlg) m_edgeDlg->close();
    if (m_explodeAction && m_explodeAction->isChecked()) setExploded(false, false);
    const QString pname = partName(m_doc, part);
    const std::vector<geom::Feature>& hist = m_doc.part(part).history;
    const bool editing = editIndex >= 0 && editIndex < int(hist.size()) && hist[size_t(editIndex)].kind == geom::FeatureKind::Shell;
    if (editIndex >= 0 && !editing) return;

    // Forme avant la coque : la pièce actuelle, ou l'historique rejoué jusqu'à la coque modifiée (affichée le temps
    // du choix, pour pouvoir cliquer les faces retirées).
    TopoDS_Shape base = m_doc.part(part).shape;
    std::vector<TopoDS_Face> initial;
    double thickness = QSettings().value(QStringLiteral("features/lastShell"), 2.0).toDouble();
    bool outward = false;
    if (editing) {
        const geom::Feature& f = hist[size_t(editIndex)];
        std::vector<geom::Feature> before(hist.begin(), hist.begin() + editIndex);
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const geom::IoResult r = geom::rebuildPart(before, base);
        QApplication::restoreOverrideCursor();
        if (!r.ok) {
            showError(what, QString::fromStdString(r.message));
            return;
        }
        initial = geom::findFaces(base, f.faces);
        thickness = f.distance;
        outward = f.reverse;
        m_viewport->replaceShape(part, base);
    }

    auto* dlg = new QDialog(this, Qt::Tool);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(QStringLiteral("%1 — « %2 »").arg(editing ? QString::fromStdString(hist[size_t(editIndex)].name) : what, pname));
    auto* form = new QFormLayout(dlg);
    form->addRow(new QLabel(vt("Dans la vue : clic sur les faces à retirer (ouvertures) ; un second clic retire la face\n"
                               "de la liste. Sans face : pièce creuse fermée. Échap ou Annuler pour abandonner."), dlg));
    auto* value = valueSpin(dlg, thickness > 0 ? thickness : 2.0, 0.001, 1e5, QStringLiteral(" mm"));
    if (editing) showExpr(hist[size_t(editIndex)], "thickness", value);
    form->addRow(vt("Épaisseur"), value);
    auto* out = new QCheckBox(vt("Matière vers l'extérieur (cotes intérieures conservées)"), dlg);
    out->setChecked(outward);
    form->addRow(out);
    auto* count = new QLabel(dlg);
    form->addRow(vt("Faces retirées"), count);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dlg);
    form->addRow(box);
    auto setCount = [count](int n) {
        count->setText(n == 0 ? vt("aucune (pièce creuse fermée)") : QString::number(n));
    };
    setCount(int(initial.size()));
    connect(m_viewport, &OcctViewport::edgePickChanged, dlg, setCount);
    connect(m_viewport, &OcctViewport::edgePickCancelled, dlg, &QDialog::close);
    connect(box, &QDialogButtonBox::rejected, dlg, &QDialog::close);
    auto restore = [this, part, editing] {
        m_viewport->endEdgePick();
        if (editing && part < m_doc.count()) m_viewport->replaceShape(part, m_doc.part(part).shape);
    };
    connect(dlg, &QDialog::finished, this, restore);
    connect(dlg, &QObject::destroyed, this, [this] { m_viewport->endEdgePick(); });
    connect(box, &QDialogButtonBox::accepted, dlg, [this, dlg, part, editIndex, editing, value, out, base, what, pname] {
        if (part >= m_doc.count()) { dlg->close(); return; }
        const std::vector<TopoDS_Face> faces = m_viewport->pickedFaces();
        const double t = value->value();
        const bool outwardOn = out->isChecked();
        std::vector<geom::Feature> h = m_doc.part(part).history;
        const QString msg = faces.empty()
                                ? vt("« %1 » : coque fermée de %2 mm.").arg(pname, QString::number(t))
                                : vt("« %1 » : coque de %2 mm, %3 face(s) retirée(s).").arg(pname, QString::number(t)).arg(faces.size());
        if (h.empty()) {
            // Pièce importée sans historique : la forme est modifiée directement (Ctrl+Z pour annuler).
            TopoDS_Shape result;
            QApplication::setOverrideCursor(Qt::WaitCursor);
            const geom::IoResult r = geom::shellSolid(base, faces, t, outwardOn, result);
            QApplication::restoreOverrideCursor();
            if (!r.ok) { showError(what, QString::fromStdString(r.message)); return; }
            QSettings().setValue(QStringLiteral("features/lastShell"), t);
            m_viewport->endEdgePick();
            applyPartEdit(part, result, msg, what);
            dlg->close();
            return;
        }
        geom::Feature f;
        if (editing) f = h[size_t(editIndex)];
        f.kind = geom::FeatureKind::Shell;
        f.op = geom::FeatureOp::Add;
        f.distance = t;
        storeExpr(f, "thickness", value);
        f.reverse = outwardOn;
        f.faces.clear();
        for (const TopoDS_Face& face : faces) f.faces.push_back(geom::faceRef(face));
        if (editing) {
            h[size_t(editIndex)] = f;
            if (!dropFrozenAfter(part, editIndex, h)) return;
        } else {
            f.name = nextFeatureName(part, f.kind, f.op).toStdString();
            h.push_back(f);
        }
        // En cas d'échec, applyHistory affiche la raison et ne change rien : le dialogue reste ouvert pour corriger.
        if (!applyHistory(part, std::move(h), editing ? vt("« %1 » modifiée, pièce recalculée.").arg(QString::fromStdString(f.name)) : msg))
            return;
        QSettings().setValue(QStringLiteral("features/lastShell"), t);
        dlg->close();
    });
    m_edgeDlg = dlg;
    m_viewport->beginFacePick(part, initial);
    dlg->show();
    dlg->move(mapToGlobal(QPoint(width() - dlg->sizeHint().width() - 260, 170)));
    value->setFocus();
    value->selectAll();
    const QString msg = vt("Coque sur « %1 » : cliquez les faces à retirer dans la vue, réglez l'épaisseur, puis OK.").arg(pname);
    statusBar()->showMessage(msg);
    log(msg);
}

// ---------- Répétitions et symétrie ----------

void MainWindow::patternDialog(int part, geom::FeatureKind kind, int editIndex) {
    const QString what = kindTitle(kind);
    if (part < 0 || part >= m_doc.count()) {
        QMessageBox::information(this, what, vt("Sélectionnez d'abord la pièce (ou la fonction à reproduire) dans l'arbre."));
        return;
    }
    if (m_sketching) return;
    if (m_edgeDlg) m_edgeDlg->close();
    if (m_explodeAction && m_explodeAction->isChecked()) setExploded(false, false);
    const QString pname = partName(m_doc, part);
    const std::vector<geom::Feature>& hist = m_doc.part(part).history;
    const bool editing = editIndex >= 0 && editIndex < int(hist.size()) && hist[size_t(editIndex)].kind == kind;
    if (editIndex >= 0 && !editing) return;
    const bool mirror = kind == geom::FeatureKind::Mirror;

    // Fonctions reproductibles placées avant (toutes, pour une nouvelle fonction).
    const size_t limit = editing ? size_t(editIndex) : hist.size();
    std::vector<size_t> candidates;
    for (size_t i = 0; i < limit; ++i)
        if (geom::isPatternable(hist[i].kind)) candidates.push_back(i);
    if (candidates.empty() && !mirror) {
        QMessageBox::information(this, what,
            hist.empty() ? vt("« %1 » n'a pas d'historique de construction (pièce importée) : une répétition reproduit des "
                              "fonctions de l'historique (extrusion, enlèvement, révolution…).").arg(pname)
                         : vt("« %1 » n'a aucune fonction à reproduire : une répétition reproduit une extrusion, un enlèvement, "
                              "une révolution, une boîte, un cylindre, ou une autre répétition ou symétrie.").arg(pname));
        return;
    }
    // Préchoix : la fonction sélectionnée dans l'arbre (nouvelle fonction), ou les sources (modification).
    std::vector<unsigned> preset;
    if (editing) {
        preset = hist[size_t(editIndex)].sources;
    } else if (QTreeWidgetItem* it = m_tree->currentItem(); it && it->parent() && it->data(0, Qt::UserRole).toInt() == part) {
        const int k = it->data(0, Qt::UserRole + 1).toInt();
        if (k >= 0 && k < int(hist.size()) && geom::isPatternable(hist[size_t(k)].kind)) preset.push_back(hist[size_t(k)].id);
    }
    const geom::Feature cur = editing ? hist[size_t(editIndex)] : geom::Feature{};

    auto* dlg = new QDialog(this, Qt::Tool);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(QStringLiteral("%1 — « %2 »").arg(editing ? QString::fromStdString(cur.name) : what, pname));
    auto* form = new QFormLayout(dlg);

    // Symétrie : des fonctions, ou toute la pièce.
    QRadioButton* byFeatures = nullptr;
    QRadioButton* wholeBody = nullptr;
    if (mirror) {
        auto* modes = new QWidget(dlg);
        auto* ml = new QHBoxLayout(modes);
        ml->setContentsMargins(0, 0, 0, 0);
        byFeatures = new QRadioButton(vt("Fonctions choisies"), modes);
        wholeBody = new QRadioButton(vt("Toute la pièce"), modes);
        ml->addWidget(byFeatures);
        ml->addWidget(wholeBody);
        ml->addStretch();
        const bool body = editing ? cur.wholeBody : (preset.empty() || candidates.empty());
        (body ? wholeBody : byFeatures)->setChecked(true);
        byFeatures->setEnabled(!candidates.empty());
        form->addRow(vt("Symétrie de"), modes);
    }

    auto* list = new QListWidget(dlg);
    for (size_t i : candidates) {
        const geom::Feature& f = hist[i];
        auto* item = new QListWidgetItem(ribbonIcon(iconFor(f)), QString::fromStdString(geom::featureSummary(f)), list);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(std::find(preset.begin(), preset.end(), f.id) != preset.end() ? Qt::Checked : Qt::Unchecked);
        item->setData(Qt::UserRole, f.id);
    }
    {
        const int rows = std::min(8, std::max(3, int(candidates.size())));
        const int row = std::max(list->sizeHintForRow(0), 20);
        list->setFixedHeight(rows * row + 2 * list->frameWidth() + 4);
    }
    if (!candidates.empty()) form->addRow(mirror ? vt("Fonctions") : vt("Fonctions à répéter"), list);
    else list->hide();

    // Directions / axe / plan.
    QComboBox* dir1 = nullptr;
    QCheckBox* rev1 = nullptr;
    QDoubleSpinBox* spacing1 = nullptr;
    QSpinBox* count1 = nullptr;
    QGroupBox* second = nullptr;
    QComboBox* dir2 = nullptr;
    QCheckBox* rev2 = nullptr;
    QDoubleSpinBox* spacing2 = nullptr;
    QSpinBox* count2 = nullptr;
    QDoubleSpinBox* angle = nullptr;
    QCheckBox* equal = nullptr;
    QComboBox* plane = nullptr;
    auto countSpin = [dlg](int v, int lo) {
        auto* s = new QSpinBox(dlg);
        s->setRange(lo, 1000);
        s->setValue(v);
        return s;
    };
    auto withReverse = [dlg](QComboBox* c, QCheckBox*& rev) {
        auto* w = new QWidget(dlg);
        auto* l = new QHBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        l->addWidget(c, 1);
        rev = new QCheckBox(vt("Inverser"), w);
        l->addWidget(rev);
        return w;
    };
    const auto& axes = m_doc.refAxes();
    if (kind == geom::FeatureKind::LinearPattern) {
        dir1 = new QComboBox(dlg);
        fillAxes(dir1, axes);
        form->addRow(vt("Direction"), withReverse(dir1, rev1));
        spacing1 = valueSpin(dlg, editing ? cur.distance : 20.0, -1e5, 1e5, QStringLiteral(" mm"));
        form->addRow(vt("Pas"), spacing1);
        count1 = countSpin(editing ? cur.count1 : 3, 1);
        form->addRow(vt("Nombre (original compris)"), count1);
        second = new QGroupBox(vt("Deuxième direction"), dlg);
        second->setCheckable(true);
        second->setChecked(editing && cur.twoSided);
        auto* f2 = new QFormLayout(second);
        dir2 = new QComboBox(second);
        fillAxes(dir2, axes);
        dir2->setCurrentIndex(1);
        f2->addRow(vt("Direction"), withReverse(dir2, rev2));
        spacing2 = valueSpin(second, editing && cur.twoSided ? cur.side2.distance : 20.0, -1e5, 1e5, QStringLiteral(" mm"));
        f2->addRow(vt("Pas"), spacing2);
        count2 = countSpin(editing && cur.twoSided ? cur.count2 : 2, 1);
        f2->addRow(vt("Nombre (original compris)"), count2);
        form->addRow(second);
        showExpr(cur, "spacing", spacing1);
        showExpr(cur, "spacing2", spacing2);
        if (editing) {
            selectChoice(dir1, QString::fromStdString(cur.dirLabel), {0, 0, 0, cur.dir1x, cur.dir1y, cur.dir1z});
            if (cur.twoSided) selectChoice(dir2, QString::fromStdString(cur.dir2Label), {0, 0, 0, cur.dir2x, cur.dir2y, cur.dir2z});
        }
    } else if (kind == geom::FeatureKind::CircularPattern) {
        dir1 = new QComboBox(dlg);
        fillAxes(dir1, axes);
        dir1->setCurrentIndex(2);
        form->addRow(vt("Axe"), withReverse(dir1, rev1));
        count1 = countSpin(editing ? cur.count1 : 6, 2);
        form->addRow(vt("Nombre (original compris)"), count1);
        angle = valueSpin(dlg, editing ? cur.angle : 360.0, -360, 360, QStringLiteral(" °"));
        showExpr(cur, "angle", angle);
        form->addRow(vt("Angle"), angle);
        equal = new QCheckBox(vt("Espacement égal (angle total ; sinon angle entre deux copies)"), dlg);
        equal->setChecked(editing ? cur.equalSpacing : true);
        form->addRow(equal);
        if (editing) selectChoice(dir1, QString::fromStdString(cur.dirLabel), {cur.axisX, cur.axisY, cur.axisZ, cur.dir1x, cur.dir1y, cur.dir1z});
    } else {
        plane = new QComboBox(dlg);
        fillPlanes(plane, m_doc.refPlanes());
        plane->setCurrentIndex(2);   // plan Droite : symétrie gauche / droite
        form->addRow(vt("Plan de symétrie"), plane);
        if (editing) selectChoice(plane, QString::fromStdString(cur.sketchLabel), frameData(cur.frame));
    }
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dlg);
    form->addRow(box);
    if (mirror) {
        auto sync = [list, byFeatures] { list->setEnabled(byFeatures->isChecked()); };
        connect(byFeatures, &QRadioButton::toggled, dlg, sync);
        sync();
    }

    // « Choisir dans la vue… » : le dialogue s'efface le temps d'un clic sur une arête, un axe, une face ou un plan.
    auto hookPick = [this, dlg, pname](QComboBox* c, bool planePick) {
        auto previous = std::make_shared<int>(0);
        connect(c, qOverload<int>(&QComboBox::currentIndexChanged), dlg, [c, previous](int i) {
            if (!isPickEntry(c, i)) *previous = i;
        });
        connect(c, qOverload<int>(&QComboBox::activated), dlg, [this, dlg, c, previous, planePick, pname](int i) {
            if (!isPickEntry(c, i)) return;
            QPointer<QDialog> guard(dlg);
            QPointer<QComboBox> combo(c);
            dlg->hide();
            m_refPickHandler = [this, guard, combo, previous, planePick](const std::vector<OcctViewport::RefPick>& picks) {
                if (!guard || !combo) return;
                guard->show();
                if (picks.empty()) { combo->setCurrentIndex(*previous); return; }
                const OcctViewport::RefPick& p = picks.front();
                const QString owner = p.part >= 0 && p.part < m_doc.count() ? partName(m_doc, p.part) : QString();
                if (planePick) {
                    const QString label = !p.label.isEmpty() ? p.label : vt("face de « %1 »").arg(owner);
                    selectChoice(combo, label, frameData(p.plane));
                    return;
                }
                geom::RefAxis ax;
                geom::IoResult r;
                if (!p.face.IsNull() && p.edge.IsNull()) r = geom::axisOfFace(p.face, ax);
                else r = geom::axisOfEdge(p.edge, ax);
                if (!r.ok) {
                    showError(vt("Axe"), QString::fromStdString(r.message));
                    combo->setCurrentIndex(*previous);
                    return;
                }
                const QString label = !p.label.isEmpty() ? p.label
                                      : !p.face.IsNull() && p.edge.IsNull() ? vt("axe d'une face de « %1 »").arg(owner)
                                                                            : vt("arête de « %1 »").arg(owner);
                // Sens par défaut : composante principale positive (une arête le long de X donne +X) ; « Inverser » sinon.
                const double m[3] = {ax.dx, ax.dy, ax.dz};
                int big = 0;
                for (int k = 1; k < 3; ++k)
                    if (std::abs(m[k]) > std::abs(m[big]) + 1e-12) big = k;
                const double sgn = m[big] < 0 ? -1.0 : 1.0;
                selectChoice(combo, label, {ax.ox, ax.oy, ax.oz, sgn * ax.dx, sgn * ax.dy, sgn * ax.dz});
            };
            m_refPickCancelHandler = [guard, combo, previous] {
                if (!guard || !combo) return;
                guard->show();
                combo->setCurrentIndex(*previous);
            };
            using K = OcctViewport::RefKind;
            m_viewport->beginRefPick({planePick ? K::Plane : K::AxisSource});
            statusBar()->showMessage(planePick ? vt("Cliquez le plan de symétrie : plan Face, Dessus, Droite, plan de référence ou face plane. "
                                                    "Échap : abandon.")
                                               : vt("Cliquez une arête droite (direction), une arête circulaire ou une face cylindrique "
                                                    "(son axe), ou un axe de référence. Échap : abandon."));
            (void)pname;
        });
    };
    if (dir1) hookPick(dir1, false);
    if (dir2) hookPick(dir2, false);
    if (plane) hookPick(plane, true);

    connect(box, &QDialogButtonBox::rejected, dlg, &QDialog::close);
    connect(dlg, &QDialog::finished, this, [this] {
        if (m_refPickHandler) {
            m_refPickHandler = nullptr;
            m_refPickCancelHandler = nullptr;
            m_viewport->endRefPick();
        }
    });
    // Lecture du dialogue -> fonction (faux avec la raison si un réglage manque).
    auto makeFeature = [=](geom::Feature& f, QString& why) {
        f = cur;
        f.kind = kind;
        f.op = geom::FeatureOp::Add;
        f.sources.clear();
        for (int i = 0; i < list->count(); ++i)
            if (list->item(i)->checkState() == Qt::Checked) f.sources.push_back(list->item(i)->data(Qt::UserRole).toUInt());
        f.wholeBody = mirror && wholeBody->isChecked();
        if (f.wholeBody) f.sources.clear();
        if (!f.wholeBody && f.sources.empty()) {
            why = vt("Cochez au moins une fonction à reproduire.");
            return false;
        }
        auto axisOf = [](QComboBox* c, QCheckBox* rev, double* p, double* d) {
            const std::vector<double> v = unpack(c->currentData());
            if (v.size() < 6) return false;
            const double sgn = rev && rev->isChecked() ? -1.0 : 1.0;
            for (int k = 0; k < 3; ++k) {
                p[k] = v[size_t(k)];
                d[k] = sgn * v[size_t(k) + 3];
            }
            return true;
        };
        if (kind == geom::FeatureKind::LinearPattern) {
            double p[3], d[3];
            if (!axisOf(dir1, rev1, p, d)) return false;
            f.dir1x = d[0]; f.dir1y = d[1]; f.dir1z = d[2];
            f.dirLabel = dir1->currentText().toStdString();
            f.distance = spacing1->value();
            storeExpr(f, "spacing", spacing1);
            f.count1 = count1->value();
            f.twoSided = second->isChecked();
            if (f.twoSided) {
                if (!axisOf(dir2, rev2, p, d)) return false;
                f.dir2x = d[0]; f.dir2y = d[1]; f.dir2z = d[2];
                f.dir2Label = dir2->currentText().toStdString();
                f.side2.distance = spacing2->value();
                storeExpr(f, "spacing2", spacing2);
                f.count2 = count2->value();
            }
            if (f.count1 * (f.twoSided ? f.count2 : 1) < 2) {
                why = vt("Il faut au moins 2 positions (original compris).");
                return false;
            }
            for (const char* key : {"count", "count2"})   // nombre lié (Lier aux cotes nommées) puis changé ici : lien retiré
                if (const int* c = geom::featureCount(f, key); c && f.exprs.count(key) && *c != (std::string(key) == "count" ? cur.count1 : cur.count2))
                    f.exprs.erase(key);
        } else if (kind == geom::FeatureKind::CircularPattern) {
            double p[3], d[3];
            if (!axisOf(dir1, rev1, p, d)) return false;
            f.axisX = p[0]; f.axisY = p[1]; f.axisZ = p[2];
            f.dir1x = d[0]; f.dir1y = d[1]; f.dir1z = d[2];
            f.dirLabel = dir1->currentText().toStdString();
            f.count1 = count1->value();
            if (f.exprs.count("count") && f.count1 != cur.count1) f.exprs.erase("count");
            f.angle = angle->value();
            storeExpr(f, "angle", angle);
            f.equalSpacing = equal->isChecked();
            if (std::abs(f.angle) < 1e-9) {
                why = vt("Angle nul : les copies seraient toutes au même endroit.");
                return false;
            }
        } else {
            const std::vector<double> v = unpack(plane->currentData());
            if (v.size() < 9) return false;
            f.frame = frameFrom(v);
            f.sketchLabel = plane->currentText().toStdString();
        }
        return true;
    };
    // Historique avec la fonction (ajoutée, ou à la place de celle modifiée).
    auto withFeature = [=, this](const geom::Feature& f) {
        std::vector<geom::Feature> h = m_doc.part(part).history;
        if (editing) h[size_t(editIndex)] = f;
        else h.push_back(f);
        return h;
    };

    // Aperçu dans la vue, recalculé peu après chaque réglage ; avertissement si des copies tombent hors de la pièce.
    auto* status = new QLabel(dlg);
    status->setWordWrap(true);
    status->setMinimumWidth(360);
    form->insertRow(form->rowCount() - 1, status);
    auto* timer = new QTimer(dlg);
    timer->setSingleShot(true);
    timer->setInterval(350);
    auto preview = [=, this] {
        if (part >= m_doc.count() || !dlg->isVisible()) return;
        geom::Feature f;
        QString why;
        if (!makeFeature(f, why)) {
            status->setText(why);
            status->setStyleSheet(QStringLiteral("color: #e07000;"));
            m_viewport->replaceShape(part, m_doc.part(part).shape);
            return;
        }
        if (!editing) f.name = nextFeatureName(part, kind, f.op).toStdString();   // nom des messages
        TopoDS_Shape shape;
        std::string warning;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const geom::IoResult r = m_doc.part(part).history.empty()
                                     ? geom::mirrorBody(m_doc.part(part).shape, f.frame, shape)
                                     : geom::rebuildPart(withFeature(f), shape, nullptr, &warning);
        QApplication::restoreOverrideCursor();
        if (!r.ok) {
            status->setText(QString::fromStdString(r.message));
            status->setStyleSheet(QStringLiteral("color: #e05050;"));
            m_viewport->replaceShape(part, m_doc.part(part).shape);
            return;
        }
        m_viewport->replaceShape(part, shape);
        status->setText(warning.empty() ? vt("Aperçu dans la vue.") : QString::fromStdString(warning));
        status->setStyleSheet(warning.empty() ? QString() : QStringLiteral("color: #e07000;"));
    };
    connect(timer, &QTimer::timeout, dlg, preview);
    auto later = [timer] { timer->start(); };
    connect(list, &QListWidget::itemChanged, dlg, later);
    for (QComboBox* c : {dir1, dir2, plane})
        if (c) connect(c, qOverload<int>(&QComboBox::currentIndexChanged), dlg, [c, later](int i) { if (!isPickEntry(c, i)) later(); });
    for (QCheckBox* c : {rev1, rev2, equal})
        if (c) connect(c, &QCheckBox::toggled, dlg, later);
    for (QDoubleSpinBox* sp : {spacing1, spacing2, angle})
        if (sp) connect(sp, qOverload<double>(&QDoubleSpinBox::valueChanged), dlg, later);
    for (QSpinBox* sp : {count1, count2})
        if (sp) connect(sp, qOverload<int>(&QSpinBox::valueChanged), dlg, later);
    if (second) connect(second, &QGroupBox::toggled, dlg, later);
    if (wholeBody) connect(wholeBody, &QRadioButton::toggled, dlg, later);
    connect(dlg, &QDialog::finished, this, [this, part] {
        if (part < m_doc.count()) m_viewport->replaceShape(part, m_doc.part(part).shape);   // fin de l'aperçu
    });

    connect(box, &QDialogButtonBox::accepted, dlg, [=, this] {
        if (part >= m_doc.count()) { dlg->close(); return; }
        timer->stop();
        geom::Feature f;
        QString why;
        if (!makeFeature(f, why)) {
            if (!why.isEmpty()) QMessageBox::information(dlg, what, why);
            return;
        }
        if (m_doc.part(part).history.empty()) {
            // Pièce importée : seule la symétrie de toute la pièce s'applique, comme une modification directe.
            TopoDS_Shape result;
            QApplication::setOverrideCursor(Qt::WaitCursor);
            const geom::IoResult r = geom::mirrorBody(m_doc.part(part).shape, f.frame, result);
            QApplication::restoreOverrideCursor();
            if (!r.ok) { showError(what, QString::fromStdString(r.message)); return; }
            applyPartEdit(part, result, vt("« %1 » : symétrie par rapport à %2.").arg(pname, QString::fromStdString(f.sketchLabel)), what);
            dlg->close();
            return;
        }
        if (!editing) f.name = nextFeatureName(part, kind, f.op).toStdString();
        std::vector<geom::Feature> h = withFeature(f);
        if (editing && !dropFrozenAfter(part, editIndex, h)) return;
        const QString msg = editing ? vt("« %1 » modifiée, pièce recalculée.").arg(QString::fromStdString(f.name))
                                    : vt("« %1 » : %2 ajoutée.").arg(pname, QString::fromStdString(f.name));
        if (!applyHistory(part, std::move(h), msg)) return;   // raison affichée, dialogue laissé ouvert
        dlg->close();
    });
    m_edgeDlg = dlg;
    dlg->show();
    dlg->move(mapToGlobal(QPoint(width() - dlg->sizeHint().width() - 260, 170)));
    timer->start();
    const QString msg = mirror ? vt("Symétrie sur « %1 » : choisissez les fonctions (ou toute la pièce) et le plan, puis OK.").arg(pname)
                               : vt("%1 sur « %2 » : cochez les fonctions à répéter, réglez la répétition, puis OK.").arg(what, pname);
    statusBar()->showMessage(msg);
    log(msg);
}

// Répétition de composants d'un assemblage — copies des pièces choisies, décalées d'un pas le long d'une direction, ou
// tournées autour d'un axe. Bêta 0.16 : paramétrique — les copies suivent les pièces répétées, et nombre, pas et
// direction se changent après coup (editIndex : répétition modifiée).
void MainWindow::componentPatternDialog(bool circular, int editIndex) {
    const bool editing = editIndex >= 0 && editIndex < int(m_doc.patterns().size());
    const geom::ComponentPattern current = editing ? m_doc.patterns()[size_t(editIndex)] : geom::ComponentPattern{};
    if (editing) circular = current.circular;
    const QString what = editing ? vt("Modifier « %1 »").arg(QString::fromStdString(current.name))
                         : circular ? vt("Répétition circulaire de composants") : vt("Répétition linéaire de composants");
    if (m_sketching) return;
    if (m_doc.empty()) {
        QMessageBox::information(this, what, vt("Aucune pièce à répéter."));
        return;
    }
    if (m_edgeDlg) m_edgeDlg->close();
    if (m_featEdit.part >= 0) cancelFeatureEdit();
    if (m_explodeAction && m_explodeAction->isChecked()) setExploded(false, false);
    std::vector<int> preset = selectedParts();
    if (editing) {
        preset.clear();
        for (unsigned id : current.sources)
            if (const int i = m_doc.indexOfId(id); i >= 0) preset.push_back(i);
    }

    auto* dlg = new QDialog(this, Qt::Tool);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(what);
    auto* form = new QFormLayout(dlg);
    auto* list = new QListWidget(dlg);
    for (int i = 0; i < m_doc.count(); ++i) {
        // Les copies d'une répétition ne se répètent pas (elles suivent leur original).
        if (m_doc.patternOfCopy(m_doc.part(i).id) >= 0) continue;
        auto* item = new QListWidgetItem(partName(m_doc, i), list);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(std::find(preset.begin(), preset.end(), i) != preset.end() ? Qt::Checked : Qt::Unchecked);
        item->setData(Qt::UserRole, m_doc.part(i).id);
    }
    {
        const int rows = std::min(8, std::max(3, m_doc.count()));
        const int row = std::max(list->sizeHintForRow(0), 20);
        list->setFixedHeight(rows * row + 2 * list->frameWidth() + 4);
    }
    form->addRow(vt("Pièces à répéter"), list);
    auto* dir = new QComboBox(dlg);
    fillAxes(dir, m_doc.refAxes());
    if (circular) dir->setCurrentIndex(2);
    auto* rev = new QCheckBox(vt("Inverser"), dlg);
    {
        auto* w = new QWidget(dlg);
        auto* l = new QHBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        l->addWidget(dir, 1);
        l->addWidget(rev);
        form->addRow(circular ? vt("Axe") : vt("Direction"), w);
    }
    QSettings st;
    const QString key = circular ? QStringLiteral("componentPattern/circular/") : QStringLiteral("componentPattern/linear/");
    if (editing) {
        rev->setChecked(false);
        selectChoice(dir, QString::fromStdString(current.axisLabel.empty() ? std::string("?") : current.axisLabel),
                     {current.ox, current.oy, current.oz, current.dx, current.dy, current.dz});
    }
    auto* count = new QSpinBox(dlg);
    count->setRange(2, 500);
    count->setValue(editing ? current.count : st.value(key + QStringLiteral("count"), circular ? 6 : 3).toInt());
    form->addRow(vt("Nombre (original compris)"), count);
    QDoubleSpinBox* step = circular ? valueSpin(dlg, st.value(key + QStringLiteral("angle"), 360.0).toDouble(), -360, 360, QStringLiteral(" °"))
                                    : valueSpin(dlg, st.value(key + QStringLiteral("step"), 50.0).toDouble(), -1e5, 1e5, QStringLiteral(" mm"));
    if (editing) step->setValue(current.step);
    form->addRow(circular ? vt("Angle") : vt("Pas"), step);
    QCheckBox* equal = nullptr;
    if (circular) {
        equal = new QCheckBox(vt("Espacement égal (angle total ; sinon angle entre deux copies)"), dlg);
        equal->setChecked(editing ? current.equal : st.value(key + QStringLiteral("equal"), true).toBool());
        form->addRow(equal);
    }
    auto* status = new QLabel(dlg);
    status->setWordWrap(true);
    status->setMinimumWidth(360);
    form->addRow(status);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dlg);
    form->addRow(box);

    auto checked = [list, this] {
        std::vector<int> r;
        for (int i = 0; i < list->count(); ++i)
            if (list->item(i)->checkState() == Qt::Checked) {
                const int idx = m_doc.indexOfId(list->item(i)->data(Qt::UserRole).toUInt());
                if (idx >= 0) r.push_back(idx);
            }
        return r;
    };
    auto refresh = [=] {
        const int n = int(checked().size());
        status->setText(n == 0 ? vt("Cochez au moins une pièce.")
                        : editing ? vt("%1 copie(s) en tout (%2 pièce(s) × %3 position(s) de plus).").arg(n * (count->value() - 1)).arg(n).arg(count->value() - 1)
                                  : vt("%1 copie(s) seront ajoutées (%2 pièce(s) × %3 position(s) de plus).")
                                        .arg(n * (count->value() - 1)).arg(n).arg(count->value() - 1));
        status->setStyleSheet(n == 0 ? QStringLiteral("color: #e07000;") : QString());
    };
    connect(list, &QListWidget::itemChanged, dlg, refresh);
    connect(count, qOverload<int>(&QSpinBox::valueChanged), dlg, refresh);
    refresh();

    // « Choisir dans la vue… » : arête, face cylindrique ou axe de référence.
    auto previous = std::make_shared<int>(dir->currentIndex());
    connect(dir, qOverload<int>(&QComboBox::currentIndexChanged), dlg, [dir, previous](int i) {
        if (!isPickEntry(dir, i)) *previous = i;
    });
    connect(dir, qOverload<int>(&QComboBox::activated), dlg, [this, dlg, dir, previous](int i) {
        if (!isPickEntry(dir, i)) return;
        QPointer<QDialog> guard(dlg);
        QPointer<QComboBox> combo(dir);
        dlg->hide();
        m_refPickHandler = [this, guard, combo, previous](const std::vector<OcctViewport::RefPick>& picks) {
            if (!guard || !combo) return;
            guard->show();
            if (picks.empty()) { combo->setCurrentIndex(*previous); return; }
            const OcctViewport::RefPick& p = picks.front();
            const QString owner = p.part >= 0 && p.part < m_doc.count() ? partName(m_doc, p.part) : QString();
            geom::RefAxis ax;
            const geom::IoResult r = !p.face.IsNull() && p.edge.IsNull() ? geom::axisOfFace(p.face, ax) : geom::axisOfEdge(p.edge, ax);
            if (!r.ok) {
                showError(vt("Axe"), QString::fromStdString(r.message));
                combo->setCurrentIndex(*previous);
                return;
            }
            const QString label = !p.label.isEmpty() ? p.label
                                  : !p.face.IsNull() && p.edge.IsNull() ? vt("axe d'une face de « %1 »").arg(owner)
                                                                        : vt("arête de « %1 »").arg(owner);
            const double m[3] = {ax.dx, ax.dy, ax.dz};
            int big = 0;
            for (int k = 1; k < 3; ++k)
                if (std::abs(m[k]) > std::abs(m[big]) + 1e-12) big = k;
            const double sgn = m[big] < 0 ? -1.0 : 1.0;
            selectChoice(combo, label, {ax.ox, ax.oy, ax.oz, sgn * ax.dx, sgn * ax.dy, sgn * ax.dz});
        };
        m_refPickCancelHandler = [guard, combo, previous] {
            if (!guard || !combo) return;
            guard->show();
            combo->setCurrentIndex(*previous);
        };
        m_viewport->beginRefPick({OcctViewport::RefKind::AxisSource});
        statusBar()->showMessage(vt("Cliquez une arête droite (direction), une arête circulaire ou une face cylindrique "
                                    "(son axe), ou un axe de référence. Échap : abandon."));
    });
    connect(box, &QDialogButtonBox::rejected, dlg, &QDialog::close);
    connect(dlg, &QDialog::finished, this, [this] {
        if (m_refPickHandler) {
            m_refPickHandler = nullptr;
            m_refPickCancelHandler = nullptr;
            m_viewport->endRefPick();
        }
    });
    connect(box, &QDialogButtonBox::accepted, dlg, [=, this] {
        const std::vector<int> parts = checked();
        if (parts.empty()) {
            QMessageBox::information(dlg, what, vt("Cochez au moins une pièce."));
            return;
        }
        const std::vector<double> v = unpack(dir->currentData());
        if (v.size() < 6) return;
        const double sgn = rev->isChecked() ? -1.0 : 1.0;
        geom::ComponentPattern pt = current;
        pt.circular = circular;
        pt.sources.clear();
        for (int i : parts) pt.sources.push_back(m_doc.part(i).id);
        pt.ox = v[0];
        pt.oy = v[1];
        pt.oz = v[2];
        pt.dx = sgn * v[3];
        pt.dy = sgn * v[4];
        pt.dz = sgn * v[5];
        pt.axisLabel = (rev->isChecked() ? QStringLiteral("−") : QString()).append(dir->currentText()).toStdString();
        pt.step = step->value();
        pt.count = count->value();
        pt.equal = equal ? equal->isChecked() : true;
        if (const geom::IoResult r = geom::validatePattern(pt); !r.ok) {
            QMessageBox::information(dlg, what, QString::fromStdString(r.message));
            return;
        }
        QSettings out;
        out.setValue(key + QStringLiteral("count"), count->value());
        out.setValue(key + (circular ? QStringLiteral("angle") : QStringLiteral("step")), step->value());
        if (equal) out.setValue(key + QStringLiteral("equal"), equal->isChecked());
        m_doc.checkpoint();
        const int before = m_doc.count();
        int added = 0;
        if (editing) {
            if (const geom::IoResult r = m_doc.updatePattern(editIndex, pt); !r.ok) {
                m_doc.undo();
                QMessageBox::information(dlg, what, QString::fromStdString(r.message));
                return;
            }
            added = m_doc.count() - before;
        } else {
            added = m_doc.addPattern(pt);
        }
        bool all = false;
        m_doc.takeFollowed(all);
        syncFromDocument();
        m_treeSync = true;
        m_tree->clearSelection();
        for (int i = before; i < m_doc.count(); ++i)
            if (QTreeWidgetItem* it = partItem(i)) it->setSelected(true);
        m_treeSync = false;
        syncViewportSelection();
        const QString how = circular ? vt("%1 positions sur %2°").arg(count->value()).arg(QString::number(step->value(), 'g', 7))
                                     : vt("%1 positions au pas de %2 mm").arg(count->value()).arg(QString::number(step->value(), 'g', 7));
        QString msg;
        if (editing) {
            int copies = 0;
            for (const auto& row : m_doc.patterns()[size_t(editIndex)].copies)
                for (unsigned c : row) copies += c != 0 && m_doc.indexOfId(c) >= 0;
            msg = vt("« %1 » modifiée — %2 : %3 copie(s).").arg(QString::fromStdString(current.name), how).arg(copies);
        }
        else
            msg = (circular ? vt("%1 : %2 copie(s) ajoutée(s) — %3, autour de « %4 ».") : vt("%1 : %2 copie(s) ajoutée(s) — %3, selon « %4 »."))
                      .arg(what).arg(added).arg(how, dir->currentText());
        statusBar()->showMessage(msg + vt(" (Ctrl+Z pour annuler)."), 10000);
        log(msg);
        dlg->close();
    });
    m_edgeDlg = dlg;
    dlg->show();
    dlg->move(mapToGlobal(QPoint(width() - dlg->sizeHint().width() - 260, 170)));
    const QString msg = vt("%1 : cochez les pièces, choisissez la direction (ou l'axe) et le pas, puis OK.").arg(what);
    statusBar()->showMessage(msg);
    log(msg);
}

// Bêta 0.16 : les répétitions dans l'arbre (rôles : UserRole + 2 = 24 groupe, 25 répétition ; UserRole + 1 = rang).
void MainWindow::addPatternTreeItems() {
    const auto& pats = m_doc.patterns();
    if (pats.empty()) return;
    auto* group = new QTreeWidgetItem(m_tree, {vt("Répétitions de composants (%1)").arg(pats.size())});
    group->setData(0, Qt::UserRole, -1);
    group->setData(0, Qt::UserRole + 1, -1);
    group->setData(0, Qt::UserRole + 2, 24);
    group->setIcon(0, ribbonIcon(QStringLiteral("asm-repetition-lineaire")));
    group->setFlags(group->flags() & ~Qt::ItemIsEditable);
    for (size_t k = 0; k < pats.size(); ++k) {
        const geom::ComponentPattern& p = pats[k];
        QStringList names;
        for (unsigned id : p.sources)
            if (const int i = m_doc.indexOfId(id); i >= 0) names << QString::fromStdString(m_doc.part(i).name);
        int copies = 0;
        for (const auto& row : p.copies)
            for (unsigned c : row) copies += c != 0 && m_doc.indexOfId(c) >= 0;
        const QString how = p.circular ? vt("%1 × %2°").arg(p.count).arg(QString::number(p.step, 'g', 7))
                                       : vt("%1 × %2 mm").arg(p.count).arg(QString::number(p.step, 'g', 7));
        auto* it = new QTreeWidgetItem(group, {QStringLiteral("%1 — %2, %3").arg(QString::fromStdString(p.name), how, names.join(QStringLiteral(", ")))});
        it->setData(0, Qt::UserRole, -1);
        it->setData(0, Qt::UserRole + 1, int(k));
        it->setData(0, Qt::UserRole + 2, 25);
        it->setFlags(it->flags() & ~Qt::ItemIsEditable);
        it->setIcon(0, ribbonIcon(p.circular ? QStringLiteral("asm-repetition-circulaire") : QStringLiteral("asm-repetition-lineaire")));
        it->setToolTip(0, vt("%1 copie(s), %2 « %3 ». Elles suivent les pièces répétées. Double-clic : modifier ; clic droit : "
                             "autres actions.").arg(copies).arg(p.circular ? vt("autour de") : vt("selon"),
                                                                QString::fromStdString(p.axisLabel)));
        // Copies : signalées dans l'arbre.
        for (const auto& row : p.copies)
            for (unsigned c : row)
                if (const int i = m_doc.indexOfId(c); i >= 0)
                    if (QTreeWidgetItem* pi = partItem(i)) {
                        pi->setToolTip(0, vt("Copie de « %1 » : suit la pièce répétée (modifiez l'original). Elle est fixe pour "
                                             "les contraintes d'assemblage.").arg(QString::fromStdString(p.name)));
                        QFont f = pi->font(0);
                        f.setItalic(true);
                        pi->setFont(0, f);
                    }
    }
    group->setExpanded(true);
}

void MainWindow::patternMenu(int k, const QPoint& globalPos) {
    if (k < 0 || k >= int(m_doc.patterns().size())) return;
    const geom::ComponentPattern p = m_doc.patterns()[size_t(k)];
    const QString name = QString::fromStdString(p.name);
    QMenu menu(this);
    menu.addAction(vt("Modifier « %1 »…").arg(name), this, [this, k, p] { componentPatternDialog(p.circular, k); });
    menu.addSeparator();
    menu.addAction(vt("Rendre les copies indépendantes"), this, [this, k, name] {
        m_doc.checkpoint();
        m_doc.removePattern(k, false);
        bool all = false;
        m_doc.takeFollowed(all);
        syncFromDocument();
        const QString msg = vt("« %1 » supprimée : ses copies restent, comme pièces indépendantes (Ctrl+Z pour annuler).").arg(name);
        statusBar()->showMessage(msg, 8000);
        log(msg);
    });
    menu.addAction(ribbonIcon(QStringLiteral("supprimer")), vt("Supprimer la répétition et ses copies"), this, [this, k, name] {
        m_doc.checkpoint();
        m_doc.removePattern(k, true);
        bool all = false;
        m_doc.takeFollowed(all);
        syncFromDocument();
        const QString msg = vt("« %1 » et ses copies supprimées (Ctrl+Z pour annuler).").arg(name);
        statusBar()->showMessage(msg, 8000);
        log(msg);
    });
    menu.exec(globalPos);
}

} // namespace cao::ui
