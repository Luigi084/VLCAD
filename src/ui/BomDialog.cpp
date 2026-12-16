// Nomenclature (bêta 0.4) : pièces identiques regroupées, quantités, matériaux, masses, encombrements ; export CSV.
#include "MainWindow.h"
#include "RecentDirs.h"
#include "core/I18n.h"
#include "geom/Bom.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFont>
#include <QFileDialog>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace cao::ui {

namespace {
QString mass(double kg) { return kg >= 0 ? QString::number(kg, 'f', 4) : QStringLiteral("—"); }
QString sizeText(const double s[3]) {
    if (s[0] <= 0) return QStringLiteral("—");
    return QStringLiteral("%1 × %2 × %3").arg(QString::number(s[0], 'f', 1), QString::number(s[1], 'f', 1), QString::number(s[2], 'f', 1));
}
} // namespace

std::vector<std::string> MainWindow::bomHeaders(bool forTable) const {
    if (forTable)
        return {vt("Rep.").toStdString(), vt("Qté").toStdString(), vt("Désignation").toStdString(), vt("Matériau").toStdString(),
                vt("Masse (kg)").toStdString()};
    return {vt("Repère").toStdString(), vt("Désignation").toStdString(), vt("Quantité").toStdString(), vt("Matériau").toStdString(),
            vt("Masse unitaire (kg)").toStdString(), vt("Masse totale (kg)").toStdString(), vt("Encombrement (mm)").toStdString(),
            vt("Pièces").toStdString()};
}

std::vector<geom::BomLine> MainWindow::computeBom(const geom::BomOptions& opt, const std::vector<int>* only) const {
    std::vector<geom::Part> parts;
    std::vector<int> index;   // indice dans le document de chaque pièce retenue
    for (int i = 0; i < m_doc.count(); ++i) {
        if (only && std::find(only->begin(), only->end(), i) == only->end()) continue;
        parts.push_back(m_doc.part(i));
        index.push_back(i);
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    std::vector<geom::BomLine> lines = geom::buildBom(parts, [this, &index](int k, std::string& label) {
        QString l;
        const double rho = partDensity(index[size_t(k)], &l);
        label = l.toStdString();
        return rho;
    }, opt);
    QApplication::restoreOverrideCursor();
    for (geom::BomLine& l : lines)
        for (int& p : l.parts) p = index[size_t(p)];
    return lines;
}

std::vector<geom::BomLine> MainWindow::computeIndentedBom(const geom::BomOptions& opt) const {
    std::vector<geom::Part> parts;
    for (int i = 0; i < m_doc.count(); ++i) parts.push_back(m_doc.part(i));
    QApplication::setOverrideCursor(Qt::WaitCursor);
    std::vector<geom::BomLine> lines = geom::buildIndentedBom(parts, [this](int k, std::string& label) {
        QString l;
        const double rho = partDensity(k, &l);
        label = l.toStdString();
        return rho;
    }, opt);
    QApplication::restoreOverrideCursor();
    return lines;
}

void MainWindow::bomDialog() {
    if (m_doc.empty()) {
        QMessageBox::information(this, vt("Nomenclature"), vt("Ouvrez ou créez d'abord une pièce."));
        return;
    }
    QDialog dlg(this);
    dlg.setWindowTitle(vt("Nomenclature"));
    auto* lay = new QVBoxLayout(&dlg);
    auto* opts = new QHBoxLayout;
    auto* group = new QCheckBox(vt("Regrouper les pièces identiques"), &dlg);
    group->setChecked(true);
    group->setToolTip(vt("Même géométrie (volume, aire, moments d'inertie) et même matériau, quelles que soient la position et "
                         "l'orientation."));
    auto* hidden = new QCheckBox(vt("Compter les pièces masquées"), &dlg);
    hidden->setChecked(true);
    auto* bySub = new QCheckBox(vt("Par sous-ensemble"), &dlg);
    bool anySub = false;
    for (int i = 0; i < m_doc.count(); ++i) anySub = anySub || !m_doc.part(i).assembly.empty();
    bySub->setChecked(anySub);
    bySub->setEnabled(anySub);
    bySub->setToolTip(vt("Nomenclature indentée : chaque sous-ensemble suivi de son contenu, quantités par exemplaire du "
                         "sous-ensemble, repères 2, 2.1, 2.2…"));
    opts->addWidget(group);
    opts->addWidget(hidden);
    opts->addWidget(bySub);
    opts->addStretch();
    lay->addLayout(opts);
    auto* table = new QTreeWidget(&dlg);
    table->setRootIsDecorated(false);
    table->setAlternatingRowColors(true);
    table->setHeaderLabels({vt("Rep."), vt("Désignation"), vt("Qté"), vt("Matériau"), vt("Masse unitaire (kg)"),
                            vt("Masse totale (kg)"), vt("Encombrement (mm)")});
    table->setMinimumSize(820, 360);
    lay->addWidget(table);
    auto* total = new QLabel(&dlg);
    total->setTextInteractionFlags(Qt::TextSelectableByMouse);
    total->setWordWrap(true);
    lay->addWidget(total);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    QPushButton* csv = box->addButton(vt("Exporter en CSV…"), QDialogButtonBox::ActionRole);
    QPushButton* copy = box->addButton(vt("Copier"), QDialogButtonBox::ActionRole);
    lay->addWidget(box);

    std::vector<geom::BomLine> lines;
    auto fill = [&] {
        geom::BomOptions o;
        o.groupIdentical = group->isChecked();
        o.includeHidden = hidden->isChecked();
        lines = bySub->isChecked() ? computeIndentedBom(o) : computeBom(o);
        table->clear();
        table->setRootIsDecorated(bySub->isChecked());
        std::vector<QTreeWidgetItem*> parents;   // parents[d] : sous-ensemble qui contient les lignes de profondeur d
        for (const geom::BomLine& l : lines) {
            const size_t d = size_t(std::max(0, l.depth));
            parents.resize(d + 1, nullptr);
            auto* it = d > 0 && parents[d] ? new QTreeWidgetItem(parents[d]) : new QTreeWidgetItem(table);
            it->setText(0, l.label.empty() ? QString::number(l.item) : QString::fromStdString(l.label));
            const QStringList cells = {QString::number(l.item), QString::fromStdString(l.name), QString::number(l.quantity),
                                                   l.material.empty() ? QStringLiteral("—") : QString::fromStdString(l.material),
                                                   mass(l.unitMass), l.unitMass >= 0 ? mass(l.unitMass * l.quantity) : QStringLiteral("—"),
                                                   sizeText(l.size)};
            for (int c = 1; c < cells.size(); ++c) it->setText(c, cells[c]);
            if (l.assembly) {
                QFont f = it->font(1);
                f.setBold(true);
                it->setFont(1, f);
                it->setText(3, QString());
                it->setText(6, QString());
                parents.resize(d + 2);
                parents[d + 1] = it;
            }
            QStringList names;
            for (const std::string& n : l.names) names << QString::fromStdString(n);
            it->setToolTip(1, vt("Pièces : %1").arg(names.join(QStringLiteral(", "))));
            it->setData(0, Qt::UserRole, l.parts.front());
            for (int c : {0, 2, 4, 5}) it->setTextAlignment(c, Qt::AlignRight | Qt::AlignVCenter);
        }
        table->expandAll();
        for (int c = 0; c < table->columnCount(); ++c) table->resizeColumnToContents(c);
        const geom::BomTotals t = geom::bomTotals(lines);
        QString s = vt("%1 pièce(s), %2 ligne(s) ; masse totale : %3 kg").arg(t.pieces).arg(lines.size()).arg(mass(t.mass));
        if (t.unknownMass)
            s += QLatin1Char('\n') + vt("%1 ligne(s) sans masse (matériau manquant ou pas de volume), non comptée(s) : clic droit sur la "
                                        "pièce > Matériau…").arg(t.unknownMass);
        s += QLatin1Char('\n') + vt("Encombrement : boîte orientée minimale, côtés du plus grand au plus petit. Double-clic : sélectionner "
                                    "la pièce.");
        total->setText(s);
    };
    connect(group, &QCheckBox::toggled, &dlg, fill);
    connect(hidden, &QCheckBox::toggled, &dlg, fill);
    connect(bySub, &QCheckBox::toggled, &dlg, fill);
    connect(table, &QTreeWidget::itemDoubleClicked, &dlg, [this](QTreeWidgetItem* it) {
        const int part = it->data(0, Qt::UserRole).toInt();
        rebuildTree(part);
        showProps(part);
    });
    connect(csv, &QPushButton::clicked, &dlg, [&] {
        QString path = QFileDialog::getSaveFileName(&dlg, vt("Exporter la nomenclature"), inLastDir(DirKind::Save, vt("nomenclature") + QStringLiteral(".csv")),
                                                    vt("CSV (*.csv)"));
        if (path.isEmpty()) return;
        rememberDir(DirKind::Save, path);
        if (!path.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive)) path += QStringLiteral(".csv");
        // Virgule décimale (français, allemand…) : séparateur « ; », comme l'attend Excel ; sinon « , ».
        const bool comma = QLocale().decimalPoint() == QStringLiteral(",");
        const std::string text = geom::bomCsv(lines, bomHeaders(false), comma ? ';' : ',', comma);
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly) || f.write(text.data(), qint64(text.size())) != qint64(text.size())) {
            showError(vt("Nomenclature"), vt("Impossible d'écrire le fichier : %1").arg(path));
            return;
        }
        const QString msg = vt("Nomenclature exportée : %1").arg(path);
        statusBar()->showMessage(msg, 8000);
        log(msg);
    });
    connect(copy, &QPushButton::clicked, &dlg, [&] {
        // Tabulations : collage direct dans un tableur.
        std::string t = geom::bomCsv(lines, bomHeaders(false), '\t', QLocale().decimalPoint() == QStringLiteral(","));
        t.erase(0, 3);   // sans l'en-tête UTF-8 du fichier
        QGuiApplication::clipboard()->setText(QString::fromStdString(t));
        statusBar()->showMessage(vt("Nomenclature copiée."), 4000);
    });
    connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    fill();
    dlg.exec();
}

} // namespace cao::ui
