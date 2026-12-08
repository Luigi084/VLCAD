// Détection d'interférences entre les pièces visibles (alpha 0.37) : dialogue non modal, volumes communs en rouge.
#include "MainWindow.h"
#include "OcctViewport.h"
#include "core/I18n.h"
#include "geom/Interference.h"

#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QStatusBar>
#include <QTableWidget>
#include <QVBoxLayout>

namespace cao::ui {

void MainWindow::interferenceDialog() {
    if (m_sketching) return;
    if (m_interferenceDlg) {
        m_interferenceDlg->raise();
        m_interferenceDlg->activateWindow();
        return;
    }
    if (m_explodeAction && m_explodeAction->isChecked()) setExploded(false, false);   // volumes en position réelle
    auto* dlg = new QDialog(this, Qt::Tool);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(vt("Interférences"));
    auto* lay = new QVBoxLayout(dlg);
    auto* summary = new QLabel(dlg);
    summary->setWordWrap(true);
    lay->addWidget(summary);
    auto* table = new QTableWidget(0, 3, dlg);
    table->setHorizontalHeaderLabels({vt("Pièce"), vt("Pièce"), vt("Volume commun (mm³)")});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->verticalHeader()->setVisible(false);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setMinimumWidth(460);
    lay->addWidget(table);
    auto* notes = new QLabel(dlg);
    notes->setWordWrap(true);
    lay->addWidget(notes);
    auto* hint = new QLabel(vt("Cliquez une ligne pour cadrer le volume commun. Seules les pièces visibles sont vérifiées."), dlg);
    hint->setWordWrap(true);
    hint->setEnabled(false);
    lay->addWidget(hint);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, dlg);
    QPushButton* again = buttons->addButton(vt("Recalculer"), QDialogButtonBox::ActionRole);
    lay->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, dlg, &QDialog::close);

    auto name = [this](int part) { return QString::fromStdString(m_doc.part(part).name); };
    auto run = [this, dlg, summary, table, notes, name] {
        std::vector<int> index;   // pièce du document pour chaque forme donnée au calcul
        std::vector<TopoDS_Shape> shapes;
        for (int i = 0; i < m_doc.count(); ++i)
            if (m_doc.part(i).visible) {
                index.push_back(i);
                shapes.push_back(m_doc.part(i).shape);
            }
        geom::InterferenceReport r;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const geom::IoResult res = geom::findInterferences(shapes, r);
        QApplication::restoreOverrideCursor();
        table->setRowCount(0);
        notes->clear();
        if (!res.ok) {
            m_viewport->setInterferences({});
            summary->setText(QString::fromStdString(res.message));
            return;
        }
        std::vector<TopoDS_Shape> volumes;
        double total = 0;
        for (const auto& p : r.interferences) {
            const int row = table->rowCount();
            table->insertRow(row);
            table->setItem(row, 0, new QTableWidgetItem(name(index[size_t(p.a)])));
            table->setItem(row, 1, new QTableWidgetItem(name(index[size_t(p.b)])));
            auto* v = new QTableWidgetItem(QString::number(p.volume, 'f', 3));
            v->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            table->setItem(row, 2, v);
            volumes.push_back(p.common);
            total += p.volume;
        }
        m_viewport->setInterferences(volumes);
        const int checked = int(shapes.size() - r.skipped.size());
        if (r.interferences.empty())
            summary->setText(vt("Aucune interférence entre les %1 pièces vérifiées.").arg(checked));
        else
            summary->setText(vt("%1 interférence(s) entre les %2 pièces vérifiées, %3 mm³ en tout : volumes communs en rouge.")
                                 .arg(r.interferences.size()).arg(checked).arg(QString::number(total, 'f', 3)));
        QStringList extra;
        if (!r.contacts.empty()) {
            QStringList pairs;
            for (const auto& [a, b] : r.contacts) pairs << QStringLiteral("%1 / %2").arg(name(index[size_t(a)]), name(index[size_t(b)]));
            extra << vt("En contact sans interférence : %1.").arg(pairs.join(QStringLiteral(" ; ")));
        }
        if (!r.skipped.empty()) {
            QStringList parts;
            for (int k : r.skipped) parts << name(index[size_t(k)]);
            extra << vt("Non vérifiées (maillage ou surfaces, pas de solide exact) : %1.").arg(parts.join(QStringLiteral(", ")));
        }
        if (!r.failed.empty()) {
            QStringList pairs;
            for (const auto& [a, b] : r.failed) pairs << QStringLiteral("%1 / %2").arg(name(index[size_t(a)]), name(index[size_t(b)]));
            extra << vt("Calcul impossible : %1.").arg(pairs.join(QStringLiteral(" ; ")));
        }
        notes->setText(extra.join(QLatin1Char('\n')));
        notes->setVisible(!extra.isEmpty());
        statusBar()->showMessage(summary->text(), 8000);
        dlg->adjustSize();
    };
    connect(again, &QPushButton::clicked, dlg, run);
    connect(table, &QTableWidget::itemSelectionChanged, dlg, [this, table] {
        const auto rows = table->selectionModel()->selectedRows();
        m_viewport->focusInterference(rows.isEmpty() ? -1 : rows.first().row());
    });
    // Pièces modifiées (annuler, recalcul, déplacement…) : résultats périmés, à recalculer.
    connect(m_viewport, &OcctViewport::interferencesCleared, dlg, [summary, table, notes] {
        table->setRowCount(0);
        notes->clear();
        summary->setText(vt("Les pièces ont changé : « Recalculer » pour vérifier à nouveau."));
    });
    connect(dlg, &QDialog::destroyed, this, [this] {
        if (m_viewport->hasInterferences()) m_viewport->setInterferences({});
    });
    m_interferenceDlg = dlg;
    dlg->show();
    run();
}

} // namespace cao::ui
