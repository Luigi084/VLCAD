// Contraintes d'assemblage (bêta 0.2) : création en désignant deux faces de pièces différentes, résolution
// (mouvement rigide des pièces libres), arbre, pièces fixes.
#include "MainWindow.h"
#include "OcctViewport.h"
#include "core/I18n.h"
#include "geom/Assembly.h"
#include "geom/Feature.h"
#include "ui/Ribbon.h"

#include <algorithm>
#include <cmath>

#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QTimer>
#include <QTreeWidget>

#include "ExprSpinBox.h"

namespace cao::ui {

namespace {
QString mateWord(geom::MateType t) { return vt(geom::mateTypeName(t)); }
bool alignable(geom::MateType t) { return t == geom::MateType::Coincident || t == geom::MateType::Distance; }
const char* mateIcon(geom::MateType t) {
    switch (t) {
    case geom::MateType::Coincident: return "asm-coincidence";
    case geom::MateType::Distance: return "asm-distance";
    case geom::MateType::Concentric: return "asm-concentrique";
    case geom::MateType::Parallel: return "asm-parallele";
    case geom::MateType::Angle: return "asm-angle";
    case geom::MateType::Tangent: return "asm-tangence";
    case geom::MateType::Gear: return "asm-engrenage";
    case geom::MateType::RackPinion: return "asm-cremaillere";
    }
    return "asm-coincidence";
}
} // namespace

QString MainWindow::mateLabel(const geom::Mate& m) const {
    auto partName = [this](unsigned id) {
        const int i = m_doc.indexOfId(id);
        return i >= 0 ? QString::fromStdString(m_doc.part(i).name) : vt("pièce absente");
    };
    QString t = vt("%1 — « %2 » / « %3 »").arg(QString::fromStdString(m.name), partName(m.a.part), partName(m.b.part));
    const bool limited = m.limited && (m.type == geom::MateType::Distance || m.type == geom::MateType::Angle);
    const QLocale loc;
    if (limited)
        t += m.type == geom::MateType::Distance ? QStringLiteral(" — %1 … %2 mm").arg(loc.toString(m.min, 'g', 6), loc.toString(m.max, 'g', 6))
                                                : QStringLiteral(" — %1 … %2°").arg(loc.toString(m.min, 'g', 6), loc.toString(m.max, 'g', 6));
    else if (m.type == geom::MateType::Distance) t += QStringLiteral(" — %1 mm").arg(loc.toString(m.value, 'g', 6));
    else if (m.type == geom::MateType::Angle) t += QStringLiteral(" — %1°").arg(loc.toString(m.value, 'g', 6));
    if (m.flip && alignable(m.type)) t += vt(" (alignées)");
    if (m.flip && m.type == geom::MateType::Tangent) t += vt(" (intérieure)");
    if (m.type == geom::MateType::Gear) t += vt(" — rapport %1%2").arg(loc.toString(m.value, 'g', 6), m.flip ? vt(", même sens") : QString());
    if (m.type == geom::MateType::RackPinion) t += vt(" — R %1 mm%2").arg(loc.toString(m.value, 'g', 6), m.flip ? vt(", sens inversé") : QString());
    return t;
}

bool MainWindow::applyMates(std::vector<geom::Mate> mates, const QString& title, const QString& okMessage) {
    geom::MateSolve s;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const geom::IoResult r = geom::solveMates(m_doc.parts(), mates, s);
    QApplication::restoreOverrideCursor();
    if (!r.ok) {
        showError(title, QString::fromStdString(r.message));
        return false;
    }
    if (m_explodeAction && m_explodeAction->isChecked()) setExploded(false, false);
    m_doc.checkpoint();
    geom::refreshMateRefs(m_doc.parts(), mates);
    m_doc.setMates(std::move(mates));
    for (const auto& [i, t] : s.moves) {
        m_doc.moveRigid(i, t, nextFeatureName(i, geom::FeatureKind::Move, geom::FeatureOp::Add).toStdString());
        m_viewport->replaceShape(i, m_doc.part(i).shape);
    }
    m_viewport->clearMeasureSelection();
    rebuildTree(currentPart());
    QString msg = okMessage;
    if (!s.moves.empty()) msg += QLatin1Char(' ') + vt("%1 pièce(s) déplacée(s).").arg(s.moves.size());
    if (!s.broken.empty())
        msg += QLatin1Char(' ') + vt("%1 contrainte(s) ignorée(s) : face introuvable (pièce modifiée) — supprimez-les ou refaites-les.")
                                      .arg(s.broken.size());
    statusBar()->showMessage(msg + vt(" (Ctrl+Z pour annuler)"), 10000);
    log(msg);
    return true;
}

// Bêta 0.15 : aperçu de la nouvelle contrainte (dernière de « mates ») avant de la valider : les pièces sont montrées
// à leur place calculée, sans toucher au document ; « Inverser le sens » quand l'autre sens donne une autre place.
void MainWindow::previewMate(std::vector<geom::Mate> mates, const QString& title, const QString& okMessage) {
    if (mates.empty()) return;
    auto solveWith = [&](bool flip, geom::MateSolve& s) {
        std::vector<geom::Mate> m = mates;
        m.back().flip = flip;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const geom::IoResult r = geom::solveMates(m_doc.parts(), m, s);
        QApplication::restoreOverrideCursor();
        return r;
    };
    geom::MateSolve s0;
    const bool flip0 = mates.back().flip;
    if (const geom::IoResult r = solveWith(flip0, s0); !r.ok) {
        showError(title, QString::fromStdString(r.message));
        return;
    }
    if (s0.moves.empty()) {   // déjà en place : rien à montrer
        applyMates(std::move(mates), title, okMessage);
        return;
    }
    // L'autre sens donne-t-il une autre place ? (contraintes de coïncidence, distance, tangence)
    geom::MateSolve s1;
    bool canFlip = false;
    const geom::MateType type = mates.back().type;
    if (type == geom::MateType::Coincident || type == geom::MateType::Distance || type == geom::MateType::Tangent) {
        if (solveWith(!flip0, s1).ok) {
            canFlip = s1.moves.size() != s0.moves.size();
            for (size_t k = 0; k < s0.moves.size() && !canFlip; ++k) {
                const gp_Trsf &a = s0.moves[k].second, &b = s1.moves[k].second;
                if (s0.moves[k].first != s1.moves[k].first || (a.TranslationPart() - b.TranslationPart()).Modulus() > 1e-6) canFlip = true;
                for (int i = 1; i <= 3 && !canFlip; ++i)
                    for (int j = 1; j <= 3; ++j)
                        if (std::abs(a.Value(i, j) - b.Value(i, j)) > 1e-9) canFlip = true;
            }
        }
    }
    std::vector<int> shown;
    auto restore = [this, &shown] {
        for (int i : shown)
            if (i >= 0 && i < m_doc.count()) m_viewport->replaceShape(i, m_doc.part(i).shape);
        shown.clear();
    };
    auto show = [this, &shown, &restore](const geom::MateSolve& s) {
        restore();
        for (const auto& [i, t] : s.moves) {
            m_viewport->replaceShape(i, geom::rigidMoved(m_doc.part(i).shape, t));
            shown.push_back(i);
        }
    };
    bool flip = flip0;
    show(s0);

    QDialog dlg(this);
    dlg.setWindowTitle(vt("Aperçu — %1").arg(title));
    auto* form = new QFormLayout(&dlg);
    auto* info = new QLabel(vt("La pièce est montrée à la place que lui donne la contrainte. Validez, ou annulez pour la laisser où "
                               "elle était."), &dlg);
    info->setWordWrap(true);
    form->addRow(info);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    if (canFlip) {
        QPushButton* fb = buttons->addButton(vt("Inverser le sens"), QDialogButtonBox::ActionRole);
        fb->setToolTip(vt("Retourne la pièce : faces de même sens au lieu d'opposées (ou tangence de l'autre côté)"));
        connect(fb, &QPushButton::clicked, &dlg, [&] {
            flip = !flip;
            show(flip == flip0 ? s0 : s1);
        });
    }
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);
    // En bas à gauche de la vue, pour ne pas cacher les pièces.
    dlg.adjustSize();
    const QPoint corner = m_viewport->mapToGlobal(QPoint(12, m_viewport->height() - dlg.sizeHint().height() - 40));
    dlg.move(corner);
    const bool ok = dlg.exec() == QDialog::Accepted;
    restore();
    if (!ok) {
        statusBar()->showMessage(vt("Contrainte d'assemblage abandonnée."), 4000);
        return;
    }
    mates.back().flip = flip;
    applyMates(std::move(mates), title, okMessage);
}

void MainWindow::autoSolveMates(int part) {
    if (!m_autoSolve || m_autoSolveSuspended || m_doc.mates().empty()) return;
    if (part >= 0) {
        if (part >= m_doc.count()) return;
        const unsigned id = m_doc.part(part).id;
        if (std::none_of(m_doc.mates().begin(), m_doc.mates().end(), [id](const geom::Mate& m) { return m.a.part == id || m.b.part == id; }))
            return;
    }
    geom::MateSolve s;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const geom::IoResult r = geom::solveMates(m_doc.parts(), m_doc.mates(), s);
    QApplication::restoreOverrideCursor();
    if (!r.ok) {   // la modification reste ; l'arbre montre les contraintes non satisfaites
        const QString msg = vt("Assemblage non recalé : %1").arg(QString::fromStdString(r.message));
        statusBar()->showMessage(msg, 12000);
        log(msg);
        rebuildTree(currentPart());
        return;
    }
    // Même étape d'annulation que la modification qui a déclenché le recalage (pas de nouveau point).
    for (const auto& [i, t] : s.moves) {
        m_doc.moveRigid(i, t, nextFeatureName(i, geom::FeatureKind::Move, geom::FeatureOp::Add).toStdString());
        m_viewport->replaceShape(i, m_doc.part(i).shape);
    }
    std::vector<geom::Mate> mates = m_doc.mates();
    const int refreshed = geom::refreshMateRefs(m_doc.parts(), mates);
    if (refreshed > 0) m_doc.setMates(std::move(mates));
    if (s.moves.empty() && refreshed == 0 && s.broken.empty()) return;
    rebuildTree(currentPart());
    if (!s.moves.empty()) {
        QString msg = vt("Assemblage recalé : %1 pièce(s) déplacée(s).").arg(s.moves.size());
        if (!s.broken.empty()) msg += QLatin1Char(' ') + vt("%1 contrainte(s) ignorée(s) : face introuvable (pièce modifiée) — supprimez-les ou refaites-les.")
                                                             .arg(s.broken.size());
        statusBar()->showMessage(msg + vt(" (Ctrl+Z pour annuler)"), 8000);
        log(msg);
    }
}

void MainWindow::mateCommand(geom::MateType type) {
    if (m_sketching) return;
    if (m_doc.count() < 2) {
        QMessageBox::information(this, mateWord(type), vt("Il faut au moins deux pièces pour les contraindre l'une par rapport à l'autre."));
        return;
    }
    if (m_explodeAction && m_explodeAction->isChecked()) setExploded(false, false);   // faces en position réelle
    QString what;
    switch (type) {
    case geom::MateType::Concentric: what = vt("une face cylindrique ou conique, ou une arête droite ou circulaire"); break;
    case geom::MateType::Parallel: what = vt("une face plane, cylindrique ou conique, ou une arête"); break;
    case geom::MateType::Angle: what = vt("une face plane ou cylindrique, ou une arête"); break;
    case geom::MateType::Tangent: what = vt("une face plane ou cylindrique"); break;
    case geom::MateType::Gear: what = vt("une face cylindrique ou conique (ou une arête circulaire) de la roue"); break;
    case geom::MateType::RackPinion: what = vt("la face cylindrique du pignon ou une arête droite de la crémaillère"); break;
    default: what = vt("une face plane, une arête ou un sommet"); break;
    }
    m_refPickHandler = [this, type](const std::vector<OcctViewport::RefPick>& picks) {
        if (picks.size() != 2) return;
        const OcctViewport::RefPick &pa = picks[0], &pb = picks[1];
        const QString title = mateWord(type);
        if (pa.part < 0 || pb.part < 0 || pa.part >= m_doc.count() || pb.part >= m_doc.count()) return;
        if (pa.part == pb.part) {
            showError(title, vt("Les deux éléments sont sur la même pièce : choisissez un élément sur chacune des deux pièces."));
            return;
        }
        const TopoDS_Shape ea = pa.element.IsNull() ? TopoDS_Shape(pa.face) : pa.element;
        const TopoDS_Shape eb = pb.element.IsNull() ? TopoDS_Shape(pb.face) : pb.element;
        if (const geom::IoResult r = geom::checkMateElements(type, ea, eb); !r.ok) {
            showError(title, QString::fromStdString(r.message));
            return;
        }
        geom::Mate m;
        m.type = type;
        m.a = geom::mateRefOf(m_doc.part(pa.part).id, ea);
        m.b = geom::mateRefOf(m_doc.part(pb.part).id, eb);
        if (type == geom::MateType::Distance) {
            // Écart actuel proposé (plans : le long de la normale du premier).
            double now = 0;
            if (!geom::currentMateValue(m_doc.parts(), m, now)) now = 0;
            bool ok = false;
            m.value = QInputDialog::getDouble(this, title, vt("Distance (mm) :"), std::abs(now) < 1e-9 ? 10.0 : std::abs(now),
                                              -100000, 100000, 3, &ok);
            if (!ok) return;
        }
        if (type == geom::MateType::Angle) {   // angle actuel proposé
            double now = -1;
            if (!geom::currentMateValue(m_doc.parts(), m, now)) now = -1;
            bool ok = false;
            m.value = QInputDialog::getDouble(this, title, vt("Angle entre les normales (ou les axes), en degrés :"),
                                              now >= 0 ? std::round(now * 1000) / 1000 : 90.0, 0, 180, 3, &ok);
            if (!ok) return;
        }
        if (type == geom::MateType::Gear) {   // bêta 0.16 : rapport proposé d'après les rayons
            const double ra = geom::mateElementRadius(ea), rb = geom::mateElementRadius(eb);
            bool ok = false;
            m.value = QInputDialog::getDouble(this, title, vt("Rapport : tours de la seconde roue pour un tour de la première (rayon 1 / rayon 2, "
                                                             "ou dents 1 / dents 2) :"),
                                              ra > 0 && rb > 0 ? std::round(ra / rb * 1e6) / 1e6 : 1.0, 1e-4, 1e4, 4, &ok);
            if (!ok) return;
        }
        if (type == geom::MateType::RackPinion) {   // rayon primitif proposé : celui du pignon
            const double r = std::max(geom::mateElementRadius(ea), geom::mateElementRadius(eb));
            bool ok = false;
            m.value = QInputDialog::getDouble(this, title, vt("Rayon primitif du pignon (mm) : avance de la crémaillère par radian :"),
                                              r > 0 ? r : 10.0, 1e-4, 1e5, 3, &ok);
            if (!ok) return;
        }
        int n = 1;
        for (const geom::Mate& o : m_doc.mates())
            if (o.type == type) ++n;
        m.name = QStringLiteral("%1 %2").arg(mateWord(type)).arg(n).toStdString();
        std::vector<geom::Mate> all = m_doc.mates();
        all.push_back(m);
        previewMate(std::move(all), title, vt("Contrainte « %1 » ajoutée.").arg(QString::fromStdString(m.name)));
    };
    m_refPickCancelHandler = [this] { statusBar()->showMessage(vt("Contrainte d'assemblage abandonnée."), 4000); };
    const auto kind = type == geom::MateType::Tangent ? OcctViewport::RefKind::Face : OcctViewport::RefKind::Element;
    m_viewport->beginRefPick({kind, kind});
    const QString msg = vt("%1 : cliquez %2 de la pièce qui reste en place, puis %2 de la pièce à placer. Échap : abandon.").arg(mateWord(type), what);
    statusBar()->showMessage(msg);
    log(msg);
}

void MainWindow::solveAssembly() {
    if (m_sketching) return;
    if (m_doc.mates().empty()) {
        QMessageBox::information(this, vt("Assemblage"),
            vt("Aucune contrainte d'assemblage. Onglet Assemblage : Coïncidence, Distance ou Concentricité, puis cliquez une face sur chacune des deux pièces."));
        return;
    }
    applyMates(m_doc.mates(), vt("Assemblage"), vt("Contraintes d'assemblage résolues."));
}

void MainWindow::setPartFixed(int part, bool on) {
    if (part < 0 || part >= m_doc.count() || m_doc.part(part).fixed == on) return;
    m_doc.checkpoint();
    m_doc.setFixed(part, on);
    rebuildTree(part);
    const QString name = QString::fromStdString(m_doc.part(part).name);
    statusBar()->showMessage(on ? vt("« %1 » est fixe : les contraintes d'assemblage ne la déplacent plus.").arg(name)
                                : vt("« %1 » n'est plus fixe.").arg(name), 6000);
}

void MainWindow::editMate(int k) {
    if (k < 0 || k >= int(m_doc.mates().size())) return;
    std::vector<geom::Mate> all = m_doc.mates();
    geom::Mate& m = all[size_t(k)];
    const QString title = QString::fromStdString(m.name);
    QDialog dlg(this);
    dlg.setWindowTitle(title);
    auto* form = new QFormLayout(&dlg);
    form->addRow(new QLabel(mateLabel(m), &dlg));
    ExprSpinBox* value = nullptr;
    if (m.type == geom::MateType::Distance) {
        value = new ExprSpinBox(&dlg);
        value->setRange(-100000, 100000);
        value->setDecimals(3);
        value->setSuffix(QStringLiteral(" mm"));
        value->setValue(m.value);
        form->addRow(vt("Distance"), value);
    }
    if (m.type == geom::MateType::Angle) {
        value = new ExprSpinBox(&dlg);
        value->setRange(0, 180);
        value->setDecimals(3);
        value->setSuffix(QStringLiteral(" °"));
        value->setValue(m.value);
        form->addRow(vt("Angle"), value);
    }
    ExprSpinBox* mech = nullptr;   // bêta 0.16 : rapport d'engrenage, rayon primitif
    if (m.type == geom::MateType::Gear || m.type == geom::MateType::RackPinion) {
        mech = new ExprSpinBox(&dlg);
        mech->setRange(1e-4, m.type == geom::MateType::Gear ? 1e4 : 1e5);
        mech->setDecimals(4);
        if (m.type == geom::MateType::RackPinion) mech->setSuffix(QStringLiteral(" mm"));
        mech->setValue(m.value);
        form->addRow(m.type == geom::MateType::Gear ? vt("Rapport") : vt("Rayon primitif"), mech);
    }
    // Bornes (bêta 0.14) : la distance ou l'angle peut varier librement entre un minimum et un maximum.
    QCheckBox* limited = nullptr;
    ExprSpinBox *lo = nullptr, *hi = nullptr;
    if (value) {
        const bool dist = m.type == geom::MateType::Distance;
        limited = new QCheckBox(dist ? vt("Distance libre entre deux bornes (coulisse, course limitée)")
                                     : vt("Angle libre entre deux bornes (charnière, débattement limité)"), &dlg);
        limited->setChecked(m.limited);
        form->addRow(limited);
        for (ExprSpinBox** b : {&lo, &hi}) {
            *b = new ExprSpinBox(&dlg);
            (*b)->setRange(dist ? -100000 : 0, dist ? 100000 : 180);
            (*b)->setDecimals(3);
            (*b)->setSuffix(dist ? QStringLiteral(" mm") : QStringLiteral(" °"));
        }
        // Par défaut : de la valeur actuelle à la valeur visée (ou une course de 10 mm / 30° si elles sont égales).
        double now = m.value;
        if (!geom::currentMateValue(m_doc.parts(), m, now)) now = m.value;
        double a = std::min(m.value, now), b = std::max(m.value, now);
        if (b - a < 1e-9) b = dist ? a + 10 : std::min(180.0, a + 30);
        lo->setValue(m.limited ? m.min : a);
        hi->setValue(m.limited ? m.max : b);
        form->addRow(vt("Minimum"), lo);
        form->addRow(vt("Maximum"), hi);
        auto sync = [value, limited, lo, hi] {
            value->setEnabled(!limited->isChecked());
            lo->setEnabled(limited->isChecked());
            hi->setEnabled(limited->isChecked());
        };
        sync();
        connect(limited, &QCheckBox::toggled, &dlg, sync);
    }
    QCheckBox* flip = nullptr;
    if (alignable(m.type) || m.type == geom::MateType::Tangent || m.type == geom::MateType::Gear || m.type == geom::MateType::RackPinion) {
        flip = new QCheckBox(m.type == geom::MateType::Tangent
                                 ? vt("Tangence intérieure (cylindre de l'autre côté du plan, ou dans l'autre cylindre)")
                             : m.type == geom::MateType::Gear       ? vt("Même sens de rotation (courroie, couronne à denture intérieure)")
                             : m.type == geom::MateType::RackPinion ? vt("Sens d'avance inversé")
                                                                    : vt("Faces alignées (normales de même sens) au lieu d'être en vis-à-vis"), &dlg);
        flip->setChecked(m.flip);
        form->addRow(flip);
    }
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(bb);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;
    if (value) m.value = value->value();
    if (mech) m.value = mech->value();
    if (flip) m.flip = flip->isChecked();
    if (limited) {
        m.limited = limited->isChecked();
        m.min = std::min(lo->value(), hi->value());
        m.max = std::max(lo->value(), hi->value());
    }
    applyMates(std::move(all), title, vt("« %1 » modifiée.").arg(title));
}

void MainWindow::deleteMate(int k) {
    if (k < 0 || k >= int(m_doc.mates().size())) return;
    std::vector<geom::Mate> all = m_doc.mates();
    const QString name = QString::fromStdString(all[size_t(k)].name);
    all.erase(all.begin() + k);
    m_doc.checkpoint();
    m_doc.setMates(std::move(all));   // les pièces restent où elles sont
    rebuildTree(currentPart());
    statusBar()->showMessage(vt("Contrainte « %1 » supprimée (les pièces restent en place).").arg(name), 6000);
}

void MainWindow::mateMenu(int k, const QPoint& globalPos) {
    if (k < 0 || k >= int(m_doc.mates().size())) return;
    const geom::Mate& m = m_doc.mates()[size_t(k)];
    QMenu menu(this);
    menu.addAction(vt("Modifier « %1 »…").arg(QString::fromStdString(m.name)), this, [this, k] { editMate(k); });
    if (alignable(m.type) || m.type == geom::MateType::Tangent)
        menu.addAction(m.type == geom::MateType::Tangent ? vt("Retourner (tangence intérieure / extérieure)")
                                                         : vt("Retourner (faces alignées / en vis-à-vis)"), this, [this, k] {
            std::vector<geom::Mate> all = m_doc.mates();
            all[size_t(k)].flip = !all[size_t(k)].flip;
            const QString title = QString::fromStdString(all[size_t(k)].name);
            applyMates(std::move(all), title, vt("Contrainte retournée."));
        });
    menu.addAction(ribbonIcon(QStringLiteral("asm-resoudre")), vt("Résoudre l'assemblage"), this, [this] { solveAssembly(); });
    menu.addSeparator();
    menu.addAction(ribbonIcon(QStringLiteral("supprimer")), vt("Supprimer la contrainte"), this, [this, k] { deleteMate(k); });
    menu.exec(globalPos);
}

void MainWindow::addMateTreeItems() {
    const auto& mates = m_doc.mates();
    if (mates.empty()) return;
    // Rôles : UserRole = -1 (pas une pièce), UserRole + 1 = rang de la contrainte, UserRole + 2 = 20 (groupe) / 21.
    auto* group = new QTreeWidgetItem(m_tree, {vt("Contraintes d'assemblage (%1)").arg(mates.size())});
    group->setData(0, Qt::UserRole, -1);
    group->setData(0, Qt::UserRole + 1, -1);
    group->setData(0, Qt::UserRole + 2, 20);
    group->setIcon(0, ribbonIcon(QStringLiteral("asm-coincidence")));
    group->setFlags(group->flags() & ~Qt::ItemIsEditable);
    // Degrés de liberté et contraintes redondantes (bêta 0.14).
    geom::DofReport dof;
    const bool dofOk = geom::mateDof(m_doc.parts(), mates, dof).ok;
    for (size_t k = 0; k < mates.size(); ++k) {
        const geom::Mate& m = mates[k];
        auto* it = new QTreeWidgetItem(group, {mateLabel(m)});
        it->setData(0, Qt::UserRole, -1);
        it->setData(0, Qt::UserRole + 1, int(k));
        it->setData(0, Qt::UserRole + 2, 21);
        it->setFlags(it->flags() & ~Qt::ItemIsEditable);
        it->setIcon(0, ribbonIcon(QLatin1String(mateIcon(m.type))));
        const double err = geom::mateError(m_doc.parts(), m);
        if (err < 0) {
            it->setForeground(0, QColor(0xe0, 0x70, 0x00));
            it->setToolTip(0, vt("Face introuvable (pièce modifiée) : supprimez la contrainte ou refaites-la."));
        } else if (err > 1e-6) {
            it->setForeground(0, QColor(0xe0, 0x70, 0x00));
            it->setToolTip(0, vt("Pas encore satisfaite (écart %1 mm) : « Résoudre » replace les pièces.").arg(QLocale().toString(err, 'g', 4)));
        } else if (dofOk && std::find(dof.redundantMates.begin(), dof.redundantMates.end(), int(k)) != dof.redundantMates.end()) {
            it->setForeground(0, QColor(0x2a, 0x7f, 0xd4));
            it->setText(0, it->text(0) + vt(" (redondante)"));
            it->setToolTip(0, vt("Satisfaite mais redondante : elle ne retire aucun mouvement que les autres contraintes ne retirent "
                                 "déjà. Sans danger tant que les pièces ne changent pas ; supprimez-la si elle gêne une modification."));
        } else {
            it->setToolTip(0, vt("Satisfaite. Double-clic : modifier. Clic droit : autres actions."));
        }
    }
    group->setExpanded(true);
    if (!dofOk) return;
    // Une ligne par pièce citée par une contrainte : ce qui lui reste libre.
    auto* dg = new QTreeWidgetItem(m_tree, {vt("Degrés de liberté")});
    dg->setData(0, Qt::UserRole, -1);
    dg->setData(0, Qt::UserRole + 1, -1);
    dg->setData(0, Qt::UserRole + 2, 23);
    dg->setIcon(0, ribbonIcon(QStringLiteral("asm-ddl")));
    dg->setFlags(dg->flags() & ~Qt::ItemIsEditable);
    dg->setToolTip(0, vt("Mouvements qui restent possibles à chaque pièce contrainte, dans sa position actuelle."));
    int free = 0;
    for (const geom::PartDof& d : dof.parts) {
        if (!d.constrained || d.part < 0 || d.part >= m_doc.count()) continue;
        const QString name = QString::fromStdString(m_doc.part(d.part).name);
        QString text, tip;
        if (d.fixed) {
            text = vt("« %1 » : fixe").arg(name);
        } else if (d.reference) {
            text = vt("« %1 » : référence (aucune pièce fixée)").arg(name);
            tip = vt("Sans pièce fixe dans ce groupe, la première pièce reste en place et sert de référence aux autres.");
        } else if (d.dof == 0) {
            text = vt("« %1 » : complètement contrainte").arg(name);
        } else {
            ++free;
            QStringList parts;
            if (d.translations > 0) parts << vt("%1 translation(s)").arg(d.translations);
            if (d.rotations > 0) parts << vt("%1 rotation(s)").arg(d.rotations);
            text = vt("« %1 » : libre en %2").arg(name, parts.join(vt(" et ")));
            tip = vt("« Glisser en respectant les contraintes » (onglet Assemblage) montre ces mouvements à la souris.");
        }
        auto* it = new QTreeWidgetItem(dg, {text});
        it->setData(0, Qt::UserRole, d.part);
        it->setData(0, Qt::UserRole + 1, -1);
        it->setData(0, Qt::UserRole + 2, 22);
        it->setFlags(it->flags() & ~Qt::ItemIsEditable);
        if (!tip.isEmpty()) it->setToolTip(0, tip);
        if (d.dof > 0 && !d.fixed && !d.reference) it->setForeground(0, QColor(0x2a, 0x7f, 0xd4));
    }
    dg->setText(0, free == 0 ? vt("Degrés de liberté : tout est contraint") : vt("Degrés de liberté : %1 pièce(s) encore libre(s)").arg(free));
    if (dof.redundant > 0) dg->setText(0, dg->text(0) + vt(", %1 contrainte(s) redondante(s)").arg(dof.redundant));
    dg->setExpanded(free > 0);
}

void MainWindow::setMateDrag(bool on) {
    if (m_mateDragAction && m_mateDragAction->isChecked() != on) {
        const QSignalBlocker b(m_mateDragAction);
        m_mateDragAction->setChecked(on);
    }
    if (!on) {
        m_viewport->endMateDrag();
        m_mdPart = -1;
        return;
    }
    if (m_sketching || m_doc.count() == 0) {
        setMateDrag(false);
        return;
    }
    if (m_explodeAction && m_explodeAction->isChecked()) setExploded(false, false);   // pièces en position réelle
    m_viewport->beginMateDrag();
    const QString msg = vt("Glisser en respectant les contraintes : saisissez une pièce et glissez ; elle ne bouge que selon ce que ses "
                           "contraintes lui laissent libre. Échap ou clic droit : terminer.");
    statusBar()->showMessage(msg);
    log(msg);
}

void MainWindow::mateDragStep() {
    m_mdPending = false;
    if (m_mdPart < 0 || m_mdPart >= m_doc.count()) return;
    geom::MateSolve s;
    const geom::IoResult r = geom::dragWithMates(m_doc.parts(), m_doc.mates(), m_mdPart, m_mdGrab, m_mdTarget, s);
    if (!r.ok) {   // position refusée : l'aperçu reste au dernier état valable
        statusBar()->showMessage(QString::fromStdString(r.message), 4000);
        return;
    }
    m_viewport->setPreviewMoves(s.moves);
}

void MainWindow::mateDragRelease(int part, const gp_Pnt& grab, const gp_Pnt& target) {
    m_mdPart = -1;
    m_mdPending = false;
    m_viewport->clearPreviewMoves();
    if (part < 0 || part >= m_doc.count()) return;
    geom::MateSolve s;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const geom::IoResult r = geom::dragWithMates(m_doc.parts(), m_doc.mates(), part, grab, target, s);
    QApplication::restoreOverrideCursor();
    if (!r.ok) {
        showError(vt("Glisser"), QString::fromStdString(r.message));
        return;
    }
    if (s.moves.empty()) return;
    m_doc.checkpoint();
    for (const auto& [i, t] : s.moves) {
        m_doc.moveRigid(i, t, nextFeatureName(i, geom::FeatureKind::Move, geom::FeatureOp::Add).toStdString());
        m_viewport->replaceShape(i, m_doc.part(i).shape);
    }
    std::vector<geom::Mate> mates = m_doc.mates();
    if (geom::refreshMateRefs(m_doc.parts(), mates) > 0) m_doc.setMates(std::move(mates));
    rebuildTree(part);
    const QString msg = vt("« %1 » glissée : %2 pièce(s) déplacée(s), contraintes respectées.")
                            .arg(QString::fromStdString(m_doc.part(part).name))
                            .arg(s.moves.size());
    statusBar()->showMessage(msg + vt(" (Ctrl+Z pour annuler)"), 8000);
    log(msg);
}

} // namespace cao::ui
