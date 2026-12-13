// Cotes nommées (alpha 0.35) : tableau des cotes du document, et liens d'une fonction (paramètres et cotes
// d'esquisse) vers ces cotes. Comme les « Équations / variables globales » de SolidWorks.
#include "MainWindow.h"
#include "OcctViewport.h"
#include "core/I18n.h"
#include "geom/Feature.h"
#include "geom/Text.h"
#include "geom/SketchSolver.h"
#include "project/Equations.h"
#include "ui/ExprSpinBox.h"

#include <cmath>
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
#include <QTableWidget>
#include <QVBoxLayout>

namespace cao::ui {

namespace {

QString shortValue(double v) {
    QString t = QString::number(v, 'f', 3);
    while (t.contains('.') && (t.endsWith('0') || t.endsWith('.'))) t.chop(1);
    return t;
}

} // namespace

void MainWindow::refreshVariables() {
    std::vector<geom::NamedValue> vars = m_doc.variables();
    QString err;
    core::Variables table;
    if (!project::recomputeVariables(vars, table, &err)) {
        // Projet abîmé (édité à la main) : on garde les valeurs enregistrées.
        table.clear();
        for (const geom::NamedValue& v : vars) table.insert(QString::fromStdString(v.name).toLower(), v.value);
    }
    m_varTable = table;
    ExprSpinBox::setVariables(&m_varTable);
}

void MainWindow::namedDimensionsDialog() {
    QDialog dlg(this);
    dlg.setWindowTitle(vt("Cotes nommées"));
    dlg.resize(620, 420);
    auto* lay = new QVBoxLayout(&dlg);
    auto* help = new QLabel(vt("Une cote nommée se tape dans n'importe quelle case de valeur (« épaisseur * 2 ») : la fonction reste liée et "
                               "suit quand la cote change ici. Clic droit sur une fonction > Lier aux cotes nommées pour ses cotes "
                               "d'esquisse. Une expression peut citer les autres cotes (« largeur = épaisseur * 12 »)."),
                            &dlg);
    help->setWordWrap(true);
    lay->addWidget(help);
    auto* table = new QTableWidget(0, 4, &dlg);
    table->setHorizontalHeaderLabels({vt("Nom"), vt("Expression"), vt("Valeur"), vt("Utilisée par")});
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    table->verticalHeader()->hide();
    lay->addWidget(table, 1);
    auto* status = new QLabel(&dlg);
    status->setWordWrap(true);
    lay->addWidget(status);
    auto* row = new QHBoxLayout;
    auto* add = new QPushButton(vt("Ajouter"), &dlg);
    auto* del = new QPushButton(vt("Supprimer"), &dlg);
    row->addWidget(add);
    row->addWidget(del);
    row->addStretch();
    lay->addLayout(row);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    lay->addWidget(bb);

    // Pièces et fonctions qui citent une cote.
    auto users = [this](const QString& name) {
        QStringList out;
        for (int i = 0; i < m_doc.count(); ++i) {
            const QStringList f = project::featuresUsing(m_doc.part(i).history, name);
            if (!f.isEmpty()) out << vt("« %1 » (%2)").arg(QString::fromStdString(m_doc.part(i).name), f.join(QStringLiteral(", ")));
        }
        return out.join(QStringLiteral(" ; "));
    };
    bool filling = false;
    auto addRow = [table, &filling, users](const QString& name, const QString& expr) {
        filling = true;
        const int r = table->rowCount();
        table->insertRow(r);
        table->setItem(r, 0, new QTableWidgetItem(name));
        table->setItem(r, 1, new QTableWidgetItem(expr));
        for (int c : {2, 3}) {
            auto* it = new QTableWidgetItem(c == 3 ? users(name) : QString());
            it->setFlags(it->flags() & ~Qt::ItemIsEditable);
            table->setItem(r, c, it);
        }
        filling = false;
    };
    for (const geom::NamedValue& v : m_doc.variables()) addRow(QString::fromStdString(v.name), QString::fromStdString(v.expr));

    // Lecture du tableau et calcul ; met à jour la colonne Valeur et la ligne d'état.
    auto read = [table](std::vector<geom::NamedValue>& vars) {
        vars.clear();
        for (int r = 0; r < table->rowCount(); ++r) {
            geom::NamedValue v;
            v.name = table->item(r, 0) ? table->item(r, 0)->text().trimmed().toStdString() : std::string();
            v.expr = table->item(r, 1) ? table->item(r, 1)->text().trimmed().toStdString() : std::string();
            if (v.name.empty() && v.expr.empty()) continue;
            vars.push_back(v);
        }
    };
    auto recompute = [&] {
        if (filling) return false;
        std::vector<geom::NamedValue> vars;
        read(vars);
        core::Variables t;
        QString err;
        const bool ok = project::recomputeVariables(vars, t, &err);
        filling = true;
        for (int r = 0; r < table->rowCount(); ++r) {
            const QString key = table->item(r, 0) ? table->item(r, 0)->text().trimmed().toLower() : QString();
            if (QTableWidgetItem* it = table->item(r, 2)) it->setText(ok && t.contains(key) ? shortValue(t.value(key)) : QStringLiteral("—"));
            if (QTableWidgetItem* it = table->item(r, 3)) it->setText(users(table->item(r, 0) ? table->item(r, 0)->text().trimmed() : QString()));
        }
        filling = false;
        status->setText(ok ? vt("%1 cote(s) nommée(s).").arg(vars.size()) : err);
        status->setStyleSheet(ok ? QString() : QStringLiteral("color: #e05050;"));
        bb->button(QDialogButtonBox::Ok)->setEnabled(ok);
        return ok;
    };
    connect(table, &QTableWidget::itemChanged, &dlg, [&] { recompute(); });
    connect(add, &QPushButton::clicked, &dlg, [&] {
        // Premier nom libre « cote1 », « cote2 »…
        int n = 1;
        auto taken = [table](const QString& name) {
            for (int r = 0; r < table->rowCount(); ++r)
                if (table->item(r, 0) && table->item(r, 0)->text().trimmed().compare(name, Qt::CaseInsensitive) == 0) return true;
            return false;
        };
        while (taken(QStringLiteral("cote%1").arg(n))) ++n;
        addRow(QStringLiteral("cote%1").arg(n), QStringLiteral("10"));
        recompute();
        table->setCurrentCell(table->rowCount() - 1, 0);
        table->editItem(table->item(table->rowCount() - 1, 0));
    });
    connect(del, &QPushButton::clicked, &dlg, [&] {
        const int r = table->currentRow();
        if (r < 0) return;
        table->removeRow(r);
        recompute();
    });
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    connect(bb, &QDialogButtonBox::accepted, &dlg, [&] {
        if (!recompute()) return;
        std::vector<geom::NamedValue> vars;
        read(vars);
        core::Variables t;
        QString err;
        project::recomputeVariables(vars, t, &err);
        // Toutes les pièces liées sont recalculées ; au moindre échec, rien ne change (le dialogue reste ouvert).
        struct Update { int part; std::vector<geom::Feature> history; TopoDS_Shape shape; };
        std::vector<Update> updates;
        QStringList problems;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        for (int i = 0; i < m_doc.count(); ++i) {
            std::vector<geom::Feature> h = m_doc.part(i).history;
            bool changed = false;
            if (!project::applyExpressions(h, t, &changed, &err)) {
                problems << vt("« %1 » : %2").arg(QString::fromStdString(m_doc.part(i).name), err);
                continue;
            }
            if (!changed) continue;
            TopoDS_Shape s;
            const geom::IoResult r = geom::rebuildPart(h, s);
            if (!r.ok) {
                problems << vt("« %1 » : %2").arg(QString::fromStdString(m_doc.part(i).name), QString::fromStdString(r.message));
                continue;
            }
            updates.push_back({i, std::move(h), s});
        }
        QApplication::restoreOverrideCursor();
        if (!problems.isEmpty()) {
            showError(vt("Cotes nommées"), vt("Ces cotes ne peuvent pas être appliquées (rien n'a changé) :\n\n%1").arg(problems.join('\n')));
            return;
        }
        m_doc.checkpoint();
        m_doc.setVariables(vars);
        for (Update& u : updates) {
            m_doc.replace(u.part, u.shape);
            m_doc.setHistory(u.part, std::move(u.history));
            m_viewport->replaceShape(u.part, u.shape);
        }
        refreshVariables();
        rebuildTree(currentPart());
        const QString msg = vt("Cotes nommées enregistrées : %1 pièce(s) recalculée(s).").arg(updates.size());
        statusBar()->showMessage(msg + vt(" (Ctrl+Z pour annuler)"), 8000);
        log(msg);
        if (!updates.empty()) autoSolveMates(-1);
        dlg.accept();
    });
    recompute();
    dlg.exec();
}

void MainWindow::linkDimensionsDialog(int part, int feature) {
    if (part < 0 || part >= m_doc.count()) return;
    std::vector<geom::Feature> h = m_doc.part(part).history;
    if (feature < 0 || feature >= int(h.size())) return;
    geom::Feature& f = h[size_t(feature)];
    const QString title = vt("Cotes nommées — « %1 »").arg(QString::fromStdString(f.name));
    QDialog dlg(this);
    dlg.setWindowTitle(title);
    auto* lay = new QVBoxLayout(&dlg);
    auto* help = new QLabel(vt("Tapez le nom d'une cote nommée ou un calcul qui en cite (« épaisseur * 2 ») ; case vide : valeur fixe.\n"
                               "Cotes disponibles : %1")
                                .arg(m_doc.variables().empty() ? vt("aucune (Outils > Cotes nommées pour en créer)")
                                                               : [this] {
                                                                     QStringList n;
                                                                     for (const auto& v : m_doc.variables())
                                                                         n << QStringLiteral("%1 = %2").arg(QString::fromStdString(v.name), shortValue(v.value));
                                                                     return n.join(QStringLiteral(", "));
                                                                 }()),
                            &dlg);
    help->setWordWrap(true);
    lay->addWidget(help);

    struct Row { QLineEdit* edit; QLabel* value; bool angle; std::string key; geom::SketchConstraint* dim; };
    std::vector<Row> rows;
    auto addRow = [&](QFormLayout* form, const QString& label, double current, bool angle, const std::string& expr, const std::string& key,
                      geom::SketchConstraint* dim) {
        auto* w = new QWidget(&dlg);
        auto* l = new QHBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        auto* e = new QLineEdit(QString::fromStdString(expr), w);
        e->setPlaceholderText(shortValue(current) + (angle ? QStringLiteral(" °") : key == "count" || key == "count2" ? QString() : QStringLiteral(" mm")));
        auto* v = new QLabel(w);
        v->setMinimumWidth(110);
        l->addWidget(e, 1);
        l->addWidget(v);
        form->addRow(label, w);
        rows.push_back({e, v, angle, key, dim});
    };
    if (!geom::featureParams(f).empty() || geom::featureCount(f, "count")) {
        auto* box = new QGroupBox(vt("Paramètres de la fonction"), &dlg);
        auto* form = new QFormLayout(box);
        for (const geom::FeatureParam& p : geom::featureParams(f))
            addRow(form, QString::fromStdString(geom::tr(p.label)), *p.value, p.angle, f.exprs.count(p.key) ? f.exprs.at(p.key) : std::string(), p.key, nullptr);
        for (const char* k : {"count", "count2"})
            if (int* c = geom::featureCount(f, k))
                addRow(form, std::string(k) == "count" ? vt("Nombre (original compris)") : vt("Nombre (2e direction)"), *c, true,
                       f.exprs.count(k) ? f.exprs.at(k) : std::string(), k, nullptr);
        lay->addWidget(box);
    }
    auto sketchDims = [&](geom::Drawing& d, const QString& what) {
        bool any = false;
        for (geom::SketchConstraint& c : d.constraints) any = any || geom::isDimension(c.type);
        if (!any) return;
        auto* box = new QGroupBox(what, &dlg);
        auto* form = new QFormLayout(box);
        int k = 0;
        for (geom::SketchConstraint& c : d.constraints) {
            if (!geom::isDimension(c.type)) continue;
            ++k;
            addRow(form, QStringLiteral("%1 %2").arg(QString::fromStdString(geom::constraintName(c.type))).arg(k), c.value, c.type == geom::ConstraintType::Angle,
                   c.expr, std::string(), &c);
        }
        lay->addWidget(box);
    };
    sketchDims(f.sketch, f.kind == geom::FeatureKind::Sweep ? vt("Cotes de l'esquisse du profil") : vt("Cotes de l'esquisse"));
    if (f.kind == geom::FeatureKind::Sweep) sketchDims(f.path, vt("Cotes de l'esquisse du chemin"));
    if (rows.empty()) {
        QMessageBox::information(this, title, vt("Cette fonction n'a pas de cote à lier (ajoutez des cotes pilotantes dans son esquisse)."));
        return;
    }
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    lay->addWidget(bb);
    auto check = [&rows, this, bb] {
        bool ok = true;
        for (Row& r : rows) {
            const QString t = r.edit->text().trimmed();
            if (t.isEmpty()) {
                r.value->setText(QString());
                continue;
            }
            QString err;
            const std::optional<double> v = core::evaluateExpression(t, !r.angle, &err, &m_varTable);
            r.value->setText(v ? QStringLiteral("= %1").arg(shortValue(*v)) : err);
            r.value->setStyleSheet(v ? QString() : QStringLiteral("color: #e05050;"));
            ok = ok && v;
        }
        bb->button(QDialogButtonBox::Ok)->setEnabled(ok);
    };
    for (Row& r : rows) connect(r.edit, &QLineEdit::textChanged, &dlg, check);
    check();
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;
    for (Row& r : rows) {
        const std::string t = r.edit->text().trimmed().toStdString();
        if (r.dim) {
            r.dim->expr = t;
        } else if (t.empty()) {
            f.exprs.erase(r.key);
        } else {
            f.exprs[r.key] = t;
        }
    }
    const QString msg = vt("« %1 » : liens aux cotes nommées mis à jour.").arg(QString::fromStdString(f.name));
    if (!dropFrozenAfter(part, feature, h)) return;
    applyHistory(part, std::move(h), msg);
}

} // namespace cao::ui
