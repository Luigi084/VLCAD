// Contraintes d'assemblage (bêta 0.2) : création en désignant deux faces de pièces différentes, résolution
// (mouvement rigide des pièces libres), arbre, pièces fixes.
#include "MainWindow.h"
#include "OcctViewport.h"
#include "core/I18n.h"
#include "geom/Assembly.h"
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
#include <QStatusBar>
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
    if (m.type == geom::MateType::Distance) t += QStringLiteral(" — %1 mm").arg(QLocale().toString(m.value, 'g', 6));
    if (m.type == geom::MateType::Angle) t += QStringLiteral(" — %1°").arg(QLocale().toString(m.value, 'g', 6));
    if (m.flip && alignable(m.type)) t += vt(" (alignées)");
    if (m.flip && m.type == geom::MateType::Tangent) t += vt(" (intérieure)");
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
    case geom::MateType::Concentric: what = vt("une face cylindrique ou conique"); break;
    case geom::MateType::Parallel: what = vt("une face plane, cylindrique ou conique"); break;
    case geom::MateType::Angle: what = vt("une face plane (ou cylindrique)"); break;
    case geom::MateType::Tangent: what = vt("une face plane ou cylindrique"); break;
    default: what = vt("une face plane"); break;
    }
    m_refPickHandler = [this, type](const std::vector<OcctViewport::RefPick>& picks) {
        if (picks.size() != 2) return;
        const OcctViewport::RefPick &pa = picks[0], &pb = picks[1];
        const QString title = mateWord(type);
        if (pa.part < 0 || pb.part < 0 || pa.part >= m_doc.count() || pb.part >= m_doc.count()) return;
        if (pa.part == pb.part) {
            showError(title, vt("Les deux faces sont sur la même pièce : choisissez une face sur chacune des deux pièces."));
            return;
        }
        if (const geom::IoResult r = geom::checkMatePair(type, pa.face, pb.face); !r.ok) {
            showError(title, QString::fromStdString(r.message));
            return;
        }
        geom::Mate m;
        m.type = type;
        m.a = {m_doc.part(pa.part).id, geom::faceRef(pa.face)};
        m.b = {m_doc.part(pb.part).id, geom::faceRef(pb.face)};
        if (type == geom::MateType::Distance) {
            // Écart actuel proposé (le long de la normale de la 1re face).
            const double now = (m.b.face.center.XYZ() - m.a.face.center.XYZ()).Dot(m.a.face.dir.XYZ());
            bool ok = false;
            m.value = QInputDialog::getDouble(this, title, vt("Distance entre les faces (mm) :"), std::abs(now) < 1e-9 ? 10.0 : std::abs(now),
                                              -100000, 100000, 3, &ok);
            if (!ok) return;
        }
        if (type == geom::MateType::Angle) {   // angle actuel proposé
            const double now = geom::currentMateAngle(pa.face, pb.face);
            bool ok = false;
            m.value = QInputDialog::getDouble(this, title, vt("Angle entre les normales (ou les axes), en degrés :"),
                                              now >= 0 ? std::round(now * 1000) / 1000 : 90.0, 0, 180, 3, &ok);
            if (!ok) return;
        }
        int n = 1;
        for (const geom::Mate& o : m_doc.mates())
            if (o.type == type) ++n;
        m.name = QStringLiteral("%1 %2").arg(mateWord(type)).arg(n).toStdString();
        std::vector<geom::Mate> all = m_doc.mates();
        all.push_back(m);
        applyMates(std::move(all), title, vt("Contrainte « %1 » ajoutée.").arg(QString::fromStdString(m.name)));
    };
    m_refPickCancelHandler = [this] { statusBar()->showMessage(vt("Contrainte d'assemblage abandonnée."), 4000); };
    m_viewport->beginRefPick({OcctViewport::RefKind::Face, OcctViewport::RefKind::Face});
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
    QCheckBox* flip = nullptr;
    if (alignable(m.type) || m.type == geom::MateType::Tangent) {
        flip = new QCheckBox(m.type == geom::MateType::Tangent
                                 ? vt("Tangence intérieure (cylindre de l'autre côté du plan, ou dans l'autre cylindre)")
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
    if (flip) m.flip = flip->isChecked();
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
        } else {
            it->setToolTip(0, vt("Satisfaite. Double-clic : modifier. Clic droit : autres actions."));
        }
    }
    group->setExpanded(true);
}

} // namespace cao::ui
