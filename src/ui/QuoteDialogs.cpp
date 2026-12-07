#include "ExprSpinBox.h"
#include "QuoteDialogs.h"
#include "ui/RecentDirs.h"

#include <algorithm>

#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPageLayout>
#include <QPageSize>
#include <QPdfWriter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextDocument>
#include <QUrl>
#include <QVBoxLayout>

#include "core/Version.h"

namespace cao::ui {

using quote::Material;
using quote::Process;
using quote::ProcessRates;

namespace {

QString money(double v) { return QLocale(QLocale::French).toString(v, 'f', 2) + QStringLiteral(" €"); }
QString dec(double v, int d) { return QLocale(QLocale::French).toString(v, 'f', d); }

QDoubleSpinBox* makeSpin(QWidget* parent, double lo, double hi, int decimals, const QString& suffix) {
    auto* s = new ExprSpinBox(parent);
    s->setRange(lo, hi);
    s->setDecimals(decimals);
    s->setSuffix(suffix);
    return s;
}

double cellNumber(QTableWidget* t, int row, int col, bool* ok) {
    const QTableWidgetItem* it = t->item(row, col);
    QString s = it ? it->text().trimmed() : QString();
    s.replace(QLatin1Char(','), QLatin1Char('.'));
    return s.toDouble(ok);
}

enum MatCol { MName, MCategory, MDensity, MPrice, MMill, MCut, MPrint, MCount };
enum QCol { QName, QMaterial, QProcess, QQty, QExtras, QLabour, QMass, QUnit, QTotal, QNote, QCount };

} // namespace

// =====================================================================================
// Tarifs
// =====================================================================================

TariffsDialog::TariffsDialog(const quote::Tariffs& tariffs, QWidget* parent) : QDialog(parent), m_t(tariffs) {
    setWindowTitle(QStringLiteral("Tarifs et matériaux"));
    resize(920, 620);
    auto* lay = new QVBoxLayout(this);
    auto* note = new QLabel(QStringLiteral("Valeurs de base indicatives (ordres de grandeur) : remplacez-les par vos prix d'achat et vos taux "
                                           "réels. Elles sont enregistrées sur ce poste et servent à tous les devis."), this);
    note->setWordWrap(true);
    lay->addWidget(note);
    auto* tabs = new QTabWidget(this);
    lay->addWidget(tabs);

    // --- Matières ---
    auto* matPage = new QWidget(tabs);
    auto* ml = new QVBoxLayout(matPage);
    m_materials = new QTableWidget(0, MCount, matPage);
    m_materials->setHorizontalHeaderLabels({QStringLiteral("Nom"), QStringLiteral("Catégorie"), QStringLiteral("Densité (g/cm³)"),
                                            QStringLiteral("Prix (€/kg)"), QStringLiteral("Débit usinage (cm³/min)"),
                                            QStringLiteral("Coef. découpe"), QStringLiteral("Filament 3D")});
    m_materials->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_materials->horizontalHeader()->setSectionResizeMode(MName, QHeaderView::Stretch);
    m_materials->setToolTip(QStringLiteral("Débit d'usinage 0 = matière non usinable ; coefficient de découpe 0 = non découpable "
                                           "(acier = 1, inox ≈ 1,6, aluminium ≈ 1,4)."));
    ml->addWidget(m_materials);
    auto* mb = new QHBoxLayout;
    auto* addBtn = new QPushButton(QStringLiteral("Ajouter une matière"), matPage);
    auto* delBtn = new QPushButton(QStringLiteral("Supprimer la ligne"), matPage);
    mb->addWidget(addBtn);
    mb->addWidget(delBtn);
    mb->addStretch();
    ml->addLayout(mb);
    connect(addBtn, &QPushButton::clicked, this, [this] {
        addMaterialRow({QStringLiteral("Nouvelle matière"), QStringLiteral("Métal"), 7.85, 2.0, 8.0, 1.0, false});
        m_materials->scrollToBottom();
        m_materials->editItem(m_materials->item(m_materials->rowCount() - 1, MName));
    });
    connect(delBtn, &QPushButton::clicked, this, [this] {
        const int r = m_materials->currentRow();
        if (r >= 0) m_materials->removeRow(r);
    });
    tabs->addTab(matPage, QStringLiteral("Matières"));

    // --- Procédés ---
    struct RateField { const char* group; const char* label; double ProcessRates::* ptr; const char* suffix; int decimals; double max; };
    const RateField fields[] = {
        {"Usinage CNC", "Taux horaire", &ProcessRates::cncHourly, " €/h", 2, 10000},
        {"Usinage CNC", "Frais de série (programmation, réglage)", &ProcessRates::cncSetup, " €", 2, 100000},
        {"Usinage CNC", "Surépaisseur du brut (par face)", &ProcessRates::cncStock, " mm", 1, 1000},
        {"Usinage CNC", "Finition", &ProcessRates::cncFinishMinPerDm2, " min/dm²", 2, 1000},
        {"Usinage CNC", "Temps minimum par pièce", &ProcessRates::cncMinMinutes, " min", 1, 10000},
        {"Impression 3D", "Taux horaire machine", &ProcessRates::printHourly, " €/h", 2, 10000},
        {"Impression 3D", "Débit effectif", &ProcessRates::printRate, " cm³/h", 1, 10000},
        {"Impression 3D", "Part du volume imprimée (parois + remplissage)", &ProcessRates::printFill, "", 2, 1},
        {"Impression 3D", "Frais de série (préparation, tranchage)", &ProcessRates::printSetup, " €", 2, 100000},
        {"Impression 3D", "Post-traitement par pièce", &ProcessRates::printPostMinutes, " min", 1, 10000},
        {"Découpe laser", "Prix de coupe de base (acier)", &ProcessRates::laserPerMeterBase, " €/m", 2, 1000},
        {"Découpe laser", "Supplément par mm d'épaisseur", &ProcessRates::laserPerMeterPerMm, " €/m/mm", 2, 1000},
        {"Découpe laser", "Amorçage", &ProcessRates::laserPierce, " €", 2, 100},
        {"Découpe laser", "Frais de série", &ProcessRates::laserSetup, " €", 2, 100000},
        {"Découpe laser", "Épaisseur maximale", &ProcessRates::laserMaxThickness, " mm", 1, 1000},
        {"Découpe plasma", "Prix de coupe de base (acier)", &ProcessRates::plasmaPerMeterBase, " €/m", 2, 1000},
        {"Découpe plasma", "Supplément par mm d'épaisseur", &ProcessRates::plasmaPerMeterPerMm, " €/m/mm", 2, 1000},
        {"Découpe plasma", "Amorçage", &ProcessRates::plasmaPierce, " €", 2, 100},
        {"Découpe plasma", "Frais de série", &ProcessRates::plasmaSetup, " €", 2, 100000},
        {"Découpe plasma", "Épaisseur maximale", &ProcessRates::plasmaMaxThickness, " mm", 1, 1000},
        {"Tôle (laser et plasma)", "Marge autour de la pièce", &ProcessRates::sheetMargin, " mm", 1, 1000},
        {"Tôle (laser et plasma)", "Chute", &ProcessRates::sheetScrap, " %", 1, 1000},
        {"Main-d'œuvre", "Taux horaire (assemblage, finitions, ébavurage)", &ProcessRates::labourHourly, " €/h", 2, 10000},
    };
    auto* scroll = new QScrollArea(tabs);
    scroll->setWidgetResizable(true);
    auto* procPage = new QWidget(scroll);
    auto* pl = new QVBoxLayout(procPage);
    QString currentGroup;
    QFormLayout* form = nullptr;
    for (const RateField& f : fields) {
        if (currentGroup != QString::fromUtf8(f.group)) {
            currentGroup = QString::fromUtf8(f.group);
            auto* box = new QGroupBox(currentGroup, procPage);
            form = new QFormLayout(box);
            pl->addWidget(box);
        }
        auto* s = makeSpin(procPage, 0, f.max, f.decimals, QString::fromUtf8(f.suffix));
        form->addRow(QString::fromUtf8(f.label), s);
        m_rateFields.append({s, f.ptr});
    }
    pl->addStretch();
    scroll->setWidget(procPage);
    tabs->addTab(scroll, QStringLiteral("Procédés"));

    // --- Entreprise ---
    auto* compPage = new QWidget(tabs);
    auto* cf = new QFormLayout(compPage);
    m_company = new QLineEdit(compPage);
    m_address = new QPlainTextEdit(compPage);
    m_address->setMaximumHeight(80);
    m_phone = new QLineEdit(compPage);
    m_email = new QLineEdit(compPage);
    m_siret = new QLineEdit(compPage);
    m_logo = new QLineEdit(compPage);
    auto* logoRow = new QHBoxLayout;
    auto* browse = new QPushButton(QStringLiteral("Parcourir…"), compPage);
    logoRow->addWidget(m_logo);
    logoRow->addWidget(browse);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString p = QFileDialog::getOpenFileName(this, QStringLiteral("Logo du devis"),
                                                       m_logo->text().isEmpty() ? lastDir(DirKind::Open) : m_logo->text(),
                                                       QStringLiteral("Images (*.png *.jpg *.jpeg *.bmp)"));
        if (!p.isEmpty()) { m_logo->setText(p); rememberDir(DirKind::Open, p); }
    });
    cf->addRow(QStringLiteral("Raison sociale"), m_company);
    cf->addRow(QStringLiteral("Adresse"), m_address);
    cf->addRow(QStringLiteral("Téléphone"), m_phone);
    cf->addRow(QStringLiteral("E-mail"), m_email);
    cf->addRow(QStringLiteral("SIRET / RCS"), m_siret);
    cf->addRow(QStringLiteral("Logo"), logoRow);
    tabs->addTab(compPage, QStringLiteral("Entreprise"));

    // --- Conditions ---
    auto* condPage = new QWidget(tabs);
    auto* kf = new QFormLayout(condPage);
    m_margin = makeSpin(condPage, 0, 1000, 1, QStringLiteral(" %"));
    m_vat = makeSpin(condPage, 0, 100, 1, QStringLiteral(" %"));
    m_prefix = new QLineEdit(condPage);
    m_nextNumber = new QSpinBox(condPage);
    m_nextNumber->setRange(1, 999999);
    m_validity = new QSpinBox(condPage);
    m_validity->setRange(1, 3650);
    m_validity->setSuffix(QStringLiteral(" jours"));
    m_conditions = new QPlainTextEdit(condPage);
    kf->addRow(QStringLiteral("Marge sur le coût de revient"), m_margin);
    kf->addRow(QStringLiteral("TVA"), m_vat);
    kf->addRow(QStringLiteral("Préfixe des numéros de devis"), m_prefix);
    kf->addRow(QStringLiteral("Prochain numéro"), m_nextNumber);
    kf->addRow(QStringLiteral("Validité du devis"), m_validity);
    kf->addRow(QStringLiteral("Conditions commerciales"), m_conditions);
    tabs->addTab(condPage, QStringLiteral("Conditions"));

    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    auto* reset = bb->addButton(QStringLiteral("Valeurs de base"), QDialogButtonBox::ResetRole);
    lay->addWidget(bb);
    connect(reset, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this, QStringLiteral("Valeurs de base"),
                QStringLiteral("Remettre les matières et les procédés aux valeurs de base ?\n"
                               "L'entreprise, les conditions et la numérotation sont conservées.")) != QMessageBox::Yes)
            return;
        const quote::Tariffs d = quote::Tariffs::defaults();
        m_t.materials = d.materials;
        m_t.rates = d.rates;
        fill();
    });
    connect(bb, &QDialogButtonBox::accepted, this, [this] {
        QString err;
        if (!collect(err)) {
            QMessageBox::warning(this, QStringLiteral("Tarifs"), err);
            return;
        }
        accept();
    });
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    fill();
}

void TariffsDialog::addMaterialRow(const Material& m) {
    const int r = m_materials->rowCount();
    m_materials->insertRow(r);
    auto num = [](double v) { return new QTableWidgetItem(QString::number(v, 'g', 6)); };
    m_materials->setItem(r, MName, new QTableWidgetItem(m.name));
    m_materials->setItem(r, MCategory, new QTableWidgetItem(m.category));
    m_materials->setItem(r, MDensity, num(m.density));
    m_materials->setItem(r, MPrice, num(m.pricePerKg));
    m_materials->setItem(r, MMill, num(m.millingRate));
    m_materials->setItem(r, MCut, num(m.cutFactor));
    auto* chk = new QTableWidgetItem;
    chk->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    chk->setCheckState(m.printable ? Qt::Checked : Qt::Unchecked);
    m_materials->setItem(r, MPrint, chk);
}

void TariffsDialog::fill() {
    m_materials->setRowCount(0);
    for (const Material& m : m_t.materials) addMaterialRow(m);
    for (auto& f : m_rateFields) f.first->setValue(m_t.rates.*(f.second));
    const quote::Commercial& c = m_t.commercial;
    m_margin->setValue(c.marginPercent);
    m_vat->setValue(c.vatPercent);
    m_prefix->setText(c.quotePrefix);
    m_nextNumber->setValue(c.nextQuoteNumber);
    m_validity->setValue(c.validityDays);
    m_company->setText(c.companyName);
    m_address->setPlainText(c.companyAddress);
    m_phone->setText(c.companyPhone);
    m_email->setText(c.companyEmail);
    m_siret->setText(c.companySiret);
    m_logo->setText(c.logoPath);
    m_conditions->setPlainText(c.conditions);
}

bool TariffsDialog::collect(QString& error) {
    QList<Material> mats;
    QStringList names;
    for (int r = 0; r < m_materials->rowCount(); ++r) {
        Material m;
        m.name = m_materials->item(r, MName) ? m_materials->item(r, MName)->text().trimmed() : QString();
        if (m.name.isEmpty()) { error = QStringLiteral("Ligne %1 : la matière n'a pas de nom.").arg(r + 1); return false; }
        if (names.contains(m.name)) { error = QStringLiteral("La matière « %1 » apparaît deux fois.").arg(m.name); return false; }
        names << m.name;
        m.category = m_materials->item(r, MCategory) ? m_materials->item(r, MCategory)->text().trimmed() : QString();
        bool ok1, ok2, ok3, ok4;
        m.density = cellNumber(m_materials, r, MDensity, &ok1);
        m.pricePerKg = cellNumber(m_materials, r, MPrice, &ok2);
        m.millingRate = cellNumber(m_materials, r, MMill, &ok3);
        m.cutFactor = cellNumber(m_materials, r, MCut, &ok4);
        if (!ok1 || !ok2 || !ok3 || !ok4 || m.density <= 0 || m.pricePerKg < 0 || m.millingRate < 0 || m.cutFactor < 0) {
            error = QStringLiteral("« %1 » : densité (> 0), prix, débit et coefficient doivent être des nombres positifs.").arg(m.name);
            return false;
        }
        m.printable = m_materials->item(r, MPrint) && m_materials->item(r, MPrint)->checkState() == Qt::Checked;
        mats.push_back(m);
    }
    if (mats.isEmpty()) { error = QStringLiteral("La bibliothèque doit contenir au moins une matière."); return false; }
    m_t.materials = mats;
    for (auto& f : m_rateFields) m_t.rates.*(f.second) = f.first->value();
    quote::Commercial& c = m_t.commercial;
    c.marginPercent = m_margin->value();
    c.vatPercent = m_vat->value();
    c.quotePrefix = m_prefix->text().trimmed();
    c.nextQuoteNumber = m_nextNumber->value();
    c.validityDays = m_validity->value();
    c.companyName = m_company->text().trimmed();
    c.companyAddress = m_address->toPlainText().trimmed();
    c.companyPhone = m_phone->text().trimmed();
    c.companyEmail = m_email->text().trimmed();
    c.companySiret = m_siret->text().trimmed();
    c.logoPath = m_logo->text().trimmed();
    c.conditions = m_conditions->toPlainText().trimmed();
    return true;
}

// =====================================================================================
// Devis
// =====================================================================================

QuoteDialog::QuoteDialog(quote::Tariffs& tariffs, const QList<QuoteSource>& parts, QWidget* parent)
    : QDialog(parent), m_t(tariffs), m_parts(parts) {
    setWindowTitle(QStringLiteral("Devis"));
    resize(1250, 640);
    auto* lay = new QVBoxLayout(this);

    auto* head = new QHBoxLayout;
    auto* left = new QFormLayout;
    m_client = new QLineEdit(this);
    m_clientAddress = new QPlainTextEdit(this);
    m_clientAddress->setMaximumHeight(60);
    left->addRow(QStringLiteral("Client"), m_client);
    left->addRow(QStringLiteral("Coordonnées"), m_clientAddress);
    auto* right = new QFormLayout;
    m_project = new QLineEdit(this);
    m_subject = new QLineEdit(this);
    right->addRow(QStringLiteral("Référence projet"), m_project);
    right->addRow(QStringLiteral("Objet"), m_subject);
    head->addLayout(left, 1);
    head->addLayout(right, 1);
    lay->addLayout(head);

    m_table = new QTableWidget(0, QCount, this);
    m_table->setHorizontalHeaderLabels({QStringLiteral("Pièce"), QStringLiteral("Matière"), QStringLiteral("Procédé"),
                                        QStringLiteral("Qté"), QStringLiteral("Finitions / traitements (€/pc)"),
                                        QStringLiteral("Main-d'œuvre (min/pc)"), QStringLiteral("Masse (kg)"),
                                        QStringLiteral("PU HT"), QStringLiteral("Total HT"), QStringLiteral("Remarque")});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(QNote, QHeaderView::Stretch);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    lay->addWidget(m_table, 1);

    m_detail = new QLabel(this);
    m_detail->setWordWrap(true);
    m_detail->setTextInteractionFlags(Qt::TextSelectableByMouse);
    lay->addWidget(m_detail);

    m_totals = new QLabel(this);
    m_totals->setAlignment(Qt::AlignRight);
    QFont tf = m_totals->font();
    tf.setPointSizeF(tf.pointSizeF() * 1.15);
    tf.setBold(true);
    m_totals->setFont(tf);
    lay->addWidget(m_totals);

    auto* note = new QLabel(QStringLiteral("Estimation à partir de la géométrie et des tarifs : à vérifier avant envoi au client."), this);
    note->setEnabled(false);
    lay->addWidget(note);

    auto* bb = new QDialogButtonBox(this);
    auto* tariffsBtn = bb->addButton(QStringLiteral("Tarifs…"), QDialogButtonBox::ActionRole);
    auto* csvBtn = bb->addButton(QStringLiteral("Exporter CSV…"), QDialogButtonBox::ActionRole);
    auto* pdfBtn = bb->addButton(QStringLiteral("Exporter le devis PDF…"), QDialogButtonBox::AcceptRole);
    bb->addButton(QStringLiteral("Fermer"), QDialogButtonBox::RejectRole);
    lay->addWidget(bb);
    connect(tariffsBtn, &QPushButton::clicked, this, [this] { editTariffs(); });
    connect(csvBtn, &QPushButton::clicked, this, [this] { exportCsv(); });
    connect(pdfBtn, &QPushButton::clicked, this, [this] { exportPdf(); });
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::accept);   // fermer garde les matières choisies
    connect(m_table, &QTableWidget::currentCellChanged, this, [this](int row) { showDetail(row); });

    buildTable();
    recompute();
    if (m_table->rowCount() > 0) m_table->selectRow(0);
}

void QuoteDialog::buildTable() {
    m_building = true;
    m_table->setRowCount(0);
    for (int r = 0; r < m_parts.size(); ++r) {
        const QuoteSource& src = m_parts[r];
        m_table->insertRow(r);
        auto* name = new QTableWidgetItem(src.name);
        name->setFlags(name->flags() & ~Qt::ItemIsEditable);
        m_table->setItem(r, QName, name);

        auto* mat = new QComboBox(m_table);
        for (const Material& m : m_t.materials) mat->addItem(QStringLiteral("%1 (%2)").arg(m.name, m.category), m.name);
        int mi = m_t.materialIndex(src.material);
        auto* proc = new QComboBox(m_table);
        for (Process p : quote::allProcesses()) proc->addItem(quote::processName(p), static_cast<int>(p));
        // Procédé proposé : tôle -> laser ; sinon usinage (ou impression si la matière est un filament)
        Process guess = src.metrics.flat && src.metrics.thickness <= m_t.rates.laserMaxThickness ? Process::Laser : Process::Cnc;
        if (mi < 0) mi = std::max(0, m_t.materialIndex(QStringLiteral("Acier S235")));
        if (mi < m_t.materials.size() && m_t.materials[mi].printable) guess = Process::Print3D;
        mat->setCurrentIndex(mi);
        proc->setCurrentIndex(proc->findData(static_cast<int>(guess)));
        m_table->setCellWidget(r, QMaterial, mat);
        m_table->setCellWidget(r, QProcess, proc);

        auto* qty = new QSpinBox(m_table);
        qty->setRange(1, 1000000);
        qty->setValue(1);
        m_table->setCellWidget(r, QQty, qty);
        auto* extras = makeSpin(m_table, 0, 1e6, 2, QStringLiteral(" €"));
        m_table->setCellWidget(r, QExtras, extras);
        auto* labour = makeSpin(m_table, 0, 1e6, 1, QStringLiteral(" min"));
        m_table->setCellWidget(r, QLabour, labour);
        for (int c : {QMass, QUnit, QTotal, QNote}) {
            auto* it = new QTableWidgetItem;
            it->setFlags(it->flags() & ~Qt::ItemIsEditable);
            if (c != QNote) it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            m_table->setItem(r, c, it);
        }
        auto changed = [this, r] { if (!m_building) { recompute(); m_table->selectRow(r); } };
        connect(mat, &QComboBox::currentIndexChanged, this, changed);
        connect(proc, &QComboBox::currentIndexChanged, this, changed);
        connect(qty, &QSpinBox::valueChanged, this, changed);
        connect(extras, &QDoubleSpinBox::valueChanged, this, changed);
        connect(labour, &QDoubleSpinBox::valueChanged, this, changed);
    }
    m_building = false;
}

quote::LineInput QuoteDialog::inputFor(int row) const {
    quote::LineInput in;
    in.name = m_parts[row].name;
    in.metrics = m_parts[row].metrics;
    const auto* mat = qobject_cast<QComboBox*>(m_table->cellWidget(row, QMaterial));
    const auto* proc = qobject_cast<QComboBox*>(m_table->cellWidget(row, QProcess));
    in.material = m_t.materialIndex(mat->currentData().toString());
    in.process = static_cast<Process>(proc->currentData().toInt());
    in.quantity = qobject_cast<QSpinBox*>(m_table->cellWidget(row, QQty))->value();
    in.extrasPerPiece = qobject_cast<QDoubleSpinBox*>(m_table->cellWidget(row, QExtras))->value();
    in.labourMinutes = qobject_cast<QDoubleSpinBox*>(m_table->cellWidget(row, QLabour))->value();
    return in;
}

void QuoteDialog::recompute() {
    m_results.clear();
    const QColor errColor(220, 70, 70), warnColor(230, 160, 40);
    for (int r = 0; r < m_table->rowCount(); ++r) {
        const quote::LineResult res = quote::computeLine(m_t, inputFor(r));
        m_results.push_back(res);
        m_table->item(r, QMass)->setText(res.ok ? dec(res.partMassKg, 3) : QString());
        m_table->item(r, QUnit)->setText(res.ok ? money(res.unitPrice) : QString());
        m_table->item(r, QTotal)->setText(res.ok ? money(res.totalHT) : QString());
        QTableWidgetItem* note = m_table->item(r, QNote);
        note->setText(!res.ok ? res.error : res.warning);
        note->setForeground(!res.ok ? errColor : warnColor);
    }
    const quote::Totals t = quote::computeTotals(m_t, m_results);
    m_totals->setText(QStringLiteral("Total HT %1    TVA %2 % : %3    Total TTC %4")
                          .arg(money(t.ht), dec(m_t.commercial.vatPercent, 1), money(t.vat), money(t.ttc)));
    showDetail(m_table->currentRow());
}

void QuoteDialog::showDetail(int row) {
    if (row < 0 || row >= m_results.size()) { m_detail->clear(); return; }
    const quote::LineResult& r = m_results[row];
    if (!r.ok) { m_detail->setText(QStringLiteral("<b>%1</b> : %2").arg(m_parts[row].name.toHtmlEscaped(), r.error.toHtmlEscaped())); return; }
    m_detail->setText(QStringLiteral("<b>%1</b> — %2<br>Par pièce : matière %3 + machine / coupe %4 + série %5 + main-d'œuvre %6 "
                                     "+ finitions %7 = <b>revient %8</b> → PU HT %9 (marge %10 %)")
                          .arg(m_parts[row].name.toHtmlEscaped(), r.detail.toHtmlEscaped(), money(r.materialCost), money(r.machineCost),
                               money(r.setupPerPiece), money(r.labourCost), money(r.extras), money(r.unitCost), money(r.unitPrice))
                          .arg(dec(m_t.commercial.marginPercent, 1)));
}

QStringList QuoteDialog::chosenMaterials() const {
    QStringList l;
    for (int r = 0; r < m_table->rowCount(); ++r)
        l << qobject_cast<QComboBox*>(m_table->cellWidget(r, QMaterial))->currentData().toString();
    return l;
}

void QuoteDialog::editTariffs() {
    TariffsDialog dlg(m_t, this);
    if (dlg.exec() != QDialog::Accepted) return;
    // Saisies de chaque ligne conservées : la liste des matières a pu changer, il faut reconstruire le tableau.
    struct RowState { int process; int qty; double extras; double labour; };
    QList<RowState> rows;
    for (int r = 0; r < m_table->rowCount(); ++r) {
        const quote::LineInput in = inputFor(r);
        rows.push_back({static_cast<int>(in.process), in.quantity, in.extrasPerPiece, in.labourMinutes});
    }
    const QStringList keep = chosenMaterials();
    m_t = dlg.tariffs();
    QString err;
    if (!m_t.save(quote::Tariffs::defaultPath(), &err)) QMessageBox::warning(this, QStringLiteral("Tarifs"), err);
    for (int r = 0; r < m_parts.size() && r < keep.size(); ++r) m_parts[r].material = keep[r];
    buildTable();
    m_building = true;
    for (int r = 0; r < rows.size() && r < m_table->rowCount(); ++r) {
        auto* proc = qobject_cast<QComboBox*>(m_table->cellWidget(r, QProcess));
        proc->setCurrentIndex(proc->findData(rows[r].process));
        qobject_cast<QSpinBox*>(m_table->cellWidget(r, QQty))->setValue(rows[r].qty);
        qobject_cast<QDoubleSpinBox*>(m_table->cellWidget(r, QExtras))->setValue(rows[r].extras);
        qobject_cast<QDoubleSpinBox*>(m_table->cellWidget(r, QLabour))->setValue(rows[r].labour);
    }
    m_building = false;
    recompute();
}

QString QuoteDialog::nextNumber() const {
    return QStringLiteral("%1-%2-%3").arg(m_t.commercial.quotePrefix).arg(QDate::currentDate().year())
        .arg(m_t.commercial.nextQuoteNumber, 4, 10, QLatin1Char('0'));
}

QString QuoteDialog::buildHtml(const QString& number) const {
    const quote::Commercial& c = m_t.commercial;
    const QDate today = QDate::currentDate();
    auto esc = [](const QString& s) { return s.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>")); };
    QString h;
    h += QStringLiteral("<html><body style='font-family:sans-serif; font-size:9pt;'>");
    h += QStringLiteral("<table width='100%' cellspacing='0' cellpadding='0'><tr><td width='55%' valign='top'>");
    if (!c.logoPath.isEmpty() && QFileInfo::exists(c.logoPath)) h += QStringLiteral("<img src='logo' height='70'><br>");
    h += QStringLiteral("<b style='font-size:12pt;'>%1</b><br>%2").arg(esc(c.companyName), esc(c.companyAddress));
    if (!c.companyPhone.isEmpty()) h += QStringLiteral("<br>Tél. %1").arg(esc(c.companyPhone));
    if (!c.companyEmail.isEmpty()) h += QStringLiteral("<br>%1").arg(esc(c.companyEmail));
    if (!c.companySiret.isEmpty()) h += QStringLiteral("<br>%1").arg(esc(c.companySiret));
    h += QStringLiteral("</td><td width='45%' valign='top' align='right'>"
                        "<span style='font-size:18pt; color:#0283EB;'><b>DEVIS</b></span><br>"
                        "N° <b>%1</b><br>Date : %2<br>Valable jusqu'au : %3</td></tr></table><br>")
             .arg(esc(number), today.toString(QStringLiteral("dd/MM/yyyy")),
                  today.addDays(c.validityDays).toString(QStringLiteral("dd/MM/yyyy")));
    h += QStringLiteral("<table width='100%'><tr><td width='55%' valign='top'>");
    if (!m_project->text().isEmpty()) h += QStringLiteral("Référence projet : <b>%1</b><br>").arg(esc(m_project->text()));
    if (!m_subject->text().isEmpty()) h += QStringLiteral("Objet : %1").arg(esc(m_subject->text()));
    h += QStringLiteral("</td><td width='45%' valign='top' style='border:1px solid #888;'><b>%1</b><br>%2</td></tr></table><br>")
             .arg(esc(m_client->text()), esc(m_clientAddress->toPlainText()));

    h += QStringLiteral("<table width='100%' border='1' cellspacing='0' cellpadding='4' style='border-collapse:collapse;'>"
                        "<tr style='background-color:#0283EB; color:white;'><th align='left'>Désignation</th><th>Matière</th>"
                        "<th>Procédé</th><th align='right'>Qté</th><th align='right'>Masse unit.</th>"
                        "<th align='right'>PU HT</th><th align='right'>Total HT</th></tr>");
    for (int r = 0; r < m_results.size(); ++r) {
        const quote::LineResult& res = m_results[r];
        if (!res.ok) continue;
        const quote::LineInput in = inputFor(r);
        h += QStringLiteral("<tr><td>%1</td><td>%2</td><td>%3</td><td align='right'>%4</td><td align='right'>%5 kg</td>"
                            "<td align='right'>%6</td><td align='right'>%7</td></tr>")
                 .arg(esc(in.name), esc(m_t.materials[in.material].name), esc(quote::processName(in.process)))
                 .arg(in.quantity).arg(dec(res.partMassKg, 3), money(res.unitPrice), money(res.totalHT));
    }
    const quote::Totals t = quote::computeTotals(m_t, m_results);
    h += QStringLiteral("</table><br><table width='100%'><tr><td width='60%'></td><td width='40%'>"
                        "<table width='100%' cellpadding='3'><tr><td>Total HT</td><td align='right'>%1</td></tr>"
                        "<tr><td>TVA %2 %</td><td align='right'>%3</td></tr>"
                        "<tr><td><b>Total TTC</b></td><td align='right'><b>%4</b></td></tr></table></td></tr></table><br>")
             .arg(money(t.ht), dec(c.vatPercent, 1), money(t.vat), money(t.ttc));
    if (!c.conditions.isEmpty()) h += QStringLiteral("<p><b>Conditions</b><br>%1</p>").arg(esc(c.conditions));
    h += QStringLiteral("<p>Bon pour accord (date, signature et cachet) :<br><br><br></p>");
    h += QStringLiteral("<p style='color:#888; font-size:7pt;'>Devis établi avec VLCAD %1.</p></body></html>")
             .arg(QStringLiteral(VLCAD_VERSION_LABEL));
    return h;
}

void QuoteDialog::exportPdf() {
    bool any = false;
    for (const auto& r : m_results) any = any || r.ok;
    if (!any) {
        QMessageBox::information(this, QStringLiteral("Devis"), QStringLiteral("Aucune ligne chiffrable : corrigez les remarques en rouge."));
        return;
    }
    if (m_client->text().trimmed().isEmpty() &&
        QMessageBox::question(this, QStringLiteral("Devis"), QStringLiteral("Aucun client n'est indiqué. Exporter quand même ?")) != QMessageBox::Yes)
        return;
    const QString number = nextNumber();
    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Exporter le devis"), inLastDir(DirKind::Save, number + QStringLiteral(".pdf")),
                                                QStringLiteral("PDF (*.pdf)"));
    if (path.isEmpty()) return;
    rememberDir(DirKind::Save, path);
    if (!path.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive)) path += QStringLiteral(".pdf");

    QPdfWriter writer(path);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setPageMargins(QMarginsF(15, 15, 15, 15), QPageLayout::Millimeter);
    writer.setTitle(QStringLiteral("Devis %1").arg(number));
    writer.setCreator(QStringLiteral("VLCAD %1").arg(QStringLiteral(VLCAD_VERSION_LABEL)));
    QTextDocument doc;
    if (!m_t.commercial.logoPath.isEmpty()) {
        const QImage logo(m_t.commercial.logoPath);
        if (!logo.isNull()) doc.addResource(QTextDocument::ImageResource, QUrl(QStringLiteral("logo")), logo);
    }
    doc.setHtml(buildHtml(number));
    doc.print(&writer);
    if (!QFileInfo::exists(path)) {
        QMessageBox::warning(this, QStringLiteral("Devis"), QStringLiteral("Le PDF n'a pas pu être écrit : %1").arg(path));
        return;
    }
    saveHistory(number, path);
    ++m_t.commercial.nextQuoteNumber;   // numéro consommé
    QString err;
    if (!m_t.save(quote::Tariffs::defaultPath(), &err)) QMessageBox::warning(this, QStringLiteral("Devis"), err);
    QMessageBox::information(this, QStringLiteral("Devis"), QStringLiteral("Devis %1 enregistré :\n%2").arg(number, path));
}

void QuoteDialog::saveHistory(const QString& number, const QString& pdfPath) const {
    QJsonArray lines;
    for (int r = 0; r < m_results.size(); ++r) {
        const quote::LineResult& res = m_results[r];
        if (!res.ok) continue;
        const quote::LineInput in = inputFor(r);
        lines.append(QJsonObject{{"piece", in.name}, {"matiere", m_t.materials[in.material].name},
                                 {"procede", quote::processName(in.process)}, {"quantite", in.quantity},
                                 {"masseKg", res.partMassKg}, {"coutRevientUnitaire", res.unitCost},
                                 {"prixUnitaireHT", res.unitPrice}, {"totalHT", res.totalHT}});
    }
    const quote::Totals t = quote::computeTotals(m_t, m_results);
    const QJsonObject root{{"numero", number}, {"date", QDate::currentDate().toString(Qt::ISODate)},
                           {"client", m_client->text()}, {"coordonnees", m_clientAddress->toPlainText()},
                           {"projet", m_project->text()}, {"objet", m_subject->text()}, {"lignes", lines},
                           {"totalHT", t.ht}, {"tva", t.vat}, {"totalTTC", t.ttc}, {"pdf", pdfPath}};
    const QString dir = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("devis"));
    QDir().mkpath(dir);
    QSaveFile f(QDir(dir).filePath(number + QStringLiteral(".json")));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        f.commit();
    }
}

void QuoteDialog::exportCsv() {
    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Exporter en CSV"), inLastDir(DirKind::Save, QStringLiteral("devis.csv")),
                                                QStringLiteral("CSV (*.csv)"));
    if (path.isEmpty()) return;
    rememberDir(DirKind::Save, path);
    if (!path.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive)) path += QStringLiteral(".csv");
    auto cell = [](QString s) {
        s.replace(QLatin1Char('"'), QStringLiteral("\"\""));
        return QLatin1Char('"') + s + QLatin1Char('"');
    };
    QStringList rows;
    rows << QStringLiteral("Pièce;Matière;Procédé;Quantité;Masse unitaire (kg);Coût de revient unitaire;PU HT;Total HT;Remarque");
    for (int r = 0; r < m_results.size(); ++r) {
        const quote::LineResult& res = m_results[r];
        const quote::LineInput in = inputFor(r);
        rows << QStringList{cell(in.name), cell(in.material >= 0 ? m_t.materials[in.material].name : QString()),
                            cell(quote::processName(in.process)), QString::number(in.quantity),
                            res.ok ? dec(res.partMassKg, 3) : QString(), res.ok ? dec(res.unitCost, 2) : QString(),
                            res.ok ? dec(res.unitPrice, 2) : QString(), res.ok ? dec(res.totalHT, 2) : QString(),
                            cell(res.ok ? res.warning : res.error)}.join(QLatin1Char(';'));
    }
    const quote::Totals t = quote::computeTotals(m_t, m_results);
    rows << QStringLiteral(";;;;;;Total HT;%1;").arg(dec(t.ht, 2));
    rows << QStringLiteral(";;;;;;TVA;%1;").arg(dec(t.vat, 2));
    rows << QStringLiteral(";;;;;;Total TTC;%1;").arg(dec(t.ttc, 2));
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, QStringLiteral("CSV"), f.errorString());
        return;
    }
    f.write("\xEF\xBB\xBF");   // BOM : Excel reconnaît l'UTF-8 (accents)
    f.write(rows.join(QStringLiteral("\r\n")).toUtf8());
    if (!f.commit()) QMessageBox::warning(this, QStringLiteral("CSV"), f.errorString());
}

} // namespace cao::ui
