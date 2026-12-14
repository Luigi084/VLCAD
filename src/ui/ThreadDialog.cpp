// Filetage et taraudage modélisés (bêta 0.5) : filet hélicoïdal réel sur une face cylindrique (arbre ou trou), diamètre
// et pas normalisés (ISO 261 / 262) ou libres.
#include "MainWindow.h"
#include "ExprSpinBox.h"
#include "OcctViewport.h"
#include "core/I18n.h"
#include "geom/Boolean.h"
#include "geom/Feature.h"
#include "geom/Text.h"
#include "geom/Thread.h"

#include <cmath>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QStatusBar>

namespace cao::ui {

namespace {
ExprSpinBox* spinBox(QWidget* parent, double lo, double hi, int decimals = 3) {
    auto* s = new ExprSpinBox(parent);
    s->setRange(lo, hi);
    s->setDecimals(decimals);
    s->setSuffix(QStringLiteral(" mm"));
    return s;
}
QString loc(double v) { return QLocale().toString(v, 'g', 6); }

} // namespace

bool MainWindow::askThread(const QString& title, geom::Feature& f, const TopoDS_Shape* part, const TopoDS_Face* face) {
    geom::Feature w = f;   // valeurs en cours
    const double faceD = 2.0 * w.radius;
    QDialog dlg(this);
    dlg.setWindowTitle(title);
    auto* form = new QFormLayout(&dlg);
    auto* where = new QLabel(&dlg);
    where->setWordWrap(true);
    form->addRow(where);
    auto* size = new QComboBox(&dlg);
    form->addRow(vt("Désignation"), size);
    auto* diameter = spinBox(&dlg, 1, 200);
    form->addRow(vt("Diamètre nominal"), diameter);
    auto* pitch = spinBox(&dlg, 0.2, 6);
    form->addRow(vt("Pas"), pitch);
    auto* length = spinBox(&dlg, 0.2, 100000);
    form->addRow(vt("Longueur filetée"), length);
    auto* whole = new QCheckBox(&dlg);
    form->addRow(whole);
    auto* otherEnd = new QCheckBox(vt("Partir de l'autre extrémité"), &dlg);
    form->addRow(otherEnd);
    form->setRowVisible(otherEnd, part && face);
    auto* left = new QCheckBox(vt("Filet à gauche"), &dlg);
    left->setChecked(w.thread.leftHand);
    form->addRow(left);
    auto* note = new QLabel(vt("Profil de base ISO 68-1 (60°), sans tolérance : une vis et un taraudage de même désignation se "
                               "touchent sur les flancs. Le filet commence en entrée de cylindre et s'arrête net à la longueur "
                               "filetée. Taraudage : percez d'abord au Ø d − pas ; filetage : arbre au Ø nominal."),
                            &dlg);
    note->setWordWrap(true);
    note->setFixedWidth(440);
    form->addRow(note);

    bool loading = false;
    auto describe = [&] {
        const QString kind = w.thread.internal ? vt("Taraudage dans un trou de Ø %1 mm").arg(loc(faceD))
                                               : vt("Filetage sur un arbre de Ø %1 mm").arg(loc(faceD));
        where->setText(vt("%1, cylindre de %2 mm.").arg(kind, loc(w.distance)));
    };
    // Désignations qui conviennent au cylindre (toutes si son diamètre est inconnu), puis « Autre ».
    auto fillSizes = [&] {
        loading = true;
        size->clear();
        for (const geom::ThreadSize& t : geom::threadSizes()) {
            geom::ThreadSpec s;
            s.diameter = t.d;
            s.pitch = t.pitch;
            s.internal = w.thread.internal;
            if (faceD > 0 && !geom::checkThreadFits(s, faceD).ok) continue;
            const QString name = QStringLiteral("M%1 × %2").arg(loc(t.d), loc(t.pitch));
            size->addItem(vt("%1 (%2)").arg(name, t.coarse ? vt("pas gros") : vt("pas fin")), QVariantList{t.d, t.pitch});
        }
        size->addItem(vt("Autre (diamètre et pas libres)"), QVariant());
        int k = size->count() - 1;
        for (int i = 0; i + 1 < size->count(); ++i) {
            const QVariantList v = size->itemData(i).toList();
            if (std::abs(v[0].toDouble() - w.thread.diameter) < 1e-9 && std::abs(v[1].toDouble() - w.thread.pitch) < 1e-9) k = i;
        }
        size->setCurrentIndex(k);
        loading = false;
    };
    auto syncWhole = [&] {
        whole->setText(vt("Sur toute la longueur (%1 mm)").arg(loc(w.distance)));
        length->setEnabled(!whole->isChecked());
        if (whole->isChecked()) {
            length->setValue(w.distance);   // le pas de dépassement d'un trou débouchant n'est pas affiché
        }
    };
    describe();
    fillSizes();
    diameter->setValue(w.thread.diameter);
    pitch->setValue(w.thread.pitch);
    length->setValue(w.thread.length);
    whole->setChecked(w.end == geom::ExtrudeEnd::ThroughAll);
    syncWhole();

    QObject::connect(size, &QComboBox::currentIndexChanged, &dlg, [&] {
        if (loading) return;
        const QVariantList v = size->currentData().toList();
        if (v.size() != 2) return;   // « Autre » : valeurs libres
        loading = true;
        diameter->setValue(v[0].toDouble());
        pitch->setValue(v[1].toDouble());
        loading = false;
        syncWhole();
    });
    auto manual = [&] {   // saisie libre : la liste suit
        if (loading) return;
        loading = true;
        int k = size->count() - 1;
        for (int i = 0; i + 1 < size->count(); ++i) {
            const QVariantList v = size->itemData(i).toList();
            if (std::abs(v[0].toDouble() - diameter->value()) < 1e-9 && std::abs(v[1].toDouble() - pitch->value()) < 1e-9) k = i;
        }
        size->setCurrentIndex(k);
        loading = false;
        syncWhole();
    };
    QObject::connect(diameter, &QDoubleSpinBox::valueChanged, &dlg, manual);
    QObject::connect(pitch, &QDoubleSpinBox::valueChanged, &dlg, manual);
    QObject::connect(whole, &QCheckBox::toggled, &dlg, syncWhole);
    QObject::connect(otherEnd, &QCheckBox::toggled, &dlg, [&](bool on) {
        geom::ThreadPlacement p;
        if (!part || !face || !geom::threadPlacement(*part, *face, on, p).ok) return;
        geom::setThreadPlacement(w, p);
        describe();
        syncWhole();
    });

    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(bb);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, [&] {
        geom::ThreadSpec s = w.thread;
        s.diameter = diameter->value();
        s.pitch = pitch->value();
        s.leftHand = left->isChecked();
        w.thread = s;
        s.length = whole->isChecked() ? geom::threadWholeLength(w) : length->value();
        geom::IoResult r = geom::validateThread(s);
        if (r.ok && faceD > 0) r = geom::checkThreadFits(s, faceD);
        if (r.ok && !whole->isChecked() && w.distance > 0 && s.length > w.distance + 1e-9)
            r = {false, vt("La longueur filetée dépasse le cylindre (%1 mm) : cochez « Sur toute la longueur ».")
                            .arg(loc(w.distance)).toStdString()};
        if (!r.ok) {
            QMessageBox::warning(&dlg, title, QString::fromStdString(r.message));
            return;
        }
        w.thread = s;
        w.end = whole->isChecked() ? geom::ExtrudeEnd::ThroughAll : geom::ExtrudeEnd::Blind;
        dlg.accept();
    });
    if (dlg.exec() != QDialog::Accepted) return false;
    f = w;
    return true;
}

void MainWindow::threadCommand() {
    const QString title = vt("Filetage / taraudage");
    TopoDS_Face face;
    int part = -1;
    if (!selectedFace(face, part)) {
        QMessageBox::information(this, title, vt("Cliquez d'abord la face cylindrique à fileter (arbre) ou à tarauder (trou) : "
                                                 "menu Sélection > Sélectionner des faces, puis clic sur la face ; ou clic droit "
                                                 "sur la face."));
        return;
    }
    const TopoDS_Shape shape = m_doc.part(part).shape;
    geom::IoResult r{true, {}};

    geom::Feature f;
    r = geom::threadFeatureOn(shape, face, false, f);
    if (!r.ok) { showError(title, QString::fromStdString(r.message)); return; }

    TopoDS_Shape tool, combined;
    for (;;) {
        if (!askThread(title, f, &shape, &face)) return;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        r = geom::featureSolid(f, shape, tool);
        if (r.ok) r = geom::combine(shape, tool, geom::BoolOp::Cut, combined);
        QApplication::restoreOverrideCursor();
        if (r.ok) break;
        showError(title, QString::fromStdString(r.message));
    }
    std::vector<geom::Feature> h = m_doc.part(part).history;
    if (h.empty()) {   // pièce importée : sa forme de départ ouvre l'historique
        geom::Feature base;
        base.kind = geom::FeatureKind::Base;
        base.name = geom::tr("Corps de départ");
        base.shape = shape;
        h.push_back(std::move(base));
    }
    const QString baseName = f.thread.internal ? vt("Taraudage") : vt("Filetage");
    int n = 1;
    for (const geom::Feature& g : h)
        if (QString::fromStdString(g.name).startsWith(baseName + QLatin1Char(' '))) ++n;
    f.name = QStringLiteral("%1 %2").arg(baseName).arg(n).toStdString();
    const std::string summary = geom::featureSummary(f);
    h.push_back(std::move(f));
    m_doc.checkpoint();
    m_doc.replace(part, combined);
    m_doc.setHistory(part, std::move(h));
    rebuildTree(part);
    m_viewport->replaceShape(part, combined);
    showProps(part);
    const QString msg = vt("« %1 » : %2.").arg(QString::fromStdString(m_doc.part(part).name), QString::fromStdString(summary));
    statusBar()->showMessage(msg, 8000);
    log(msg);
    autoSolveMates(part);
}

} // namespace cao::ui
