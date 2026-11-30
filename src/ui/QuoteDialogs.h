#pragma once
#include <QDialog>
#include <QList>
#include <QString>

#include "geom/QuoteMetrics.h"
#include "quote/Quote.h"
#include "quote/Tariffs.h"

class QCheckBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QSpinBox;
class QTableWidget;

namespace cao::ui {

// Édition des tarifs : matières, procédés, entreprise et conditions. Enregistré en JSON (Tariffs::defaultPath()).
class TariffsDialog : public QDialog {
    Q_OBJECT
public:
    TariffsDialog(const quote::Tariffs& tariffs, QWidget* parent = nullptr);
    const quote::Tariffs& tariffs() const { return m_t; }

private:
    void fill();
    bool collect(QString& error);
    void addMaterialRow(const quote::Material& m);

    quote::Tariffs m_t;
    QTableWidget* m_materials = nullptr;
    QList<QPair<QDoubleSpinBox*, double quote::ProcessRates::*>> m_rateFields;
    QDoubleSpinBox* m_margin = nullptr;
    QDoubleSpinBox* m_vat = nullptr;
    QLineEdit* m_prefix = nullptr;
    QSpinBox* m_nextNumber = nullptr;
    QSpinBox* m_validity = nullptr;
    QLineEdit* m_company = nullptr;
    QPlainTextEdit* m_address = nullptr;
    QLineEdit* m_phone = nullptr;
    QLineEdit* m_email = nullptr;
    QLineEdit* m_siret = nullptr;
    QLineEdit* m_logo = nullptr;
    QPlainTextEdit* m_conditions = nullptr;
};

// Pièce proposée au devis.
struct QuoteSource {
    QString name;
    geom::PartMetrics metrics;
    QString material;   // matière déjà affectée (peut être vide)
};

// Devis : une ligne par pièce, recalcul immédiat, export PDF / CSV, historique.
class QuoteDialog : public QDialog {
    Q_OBJECT
public:
    QuoteDialog(quote::Tariffs& tariffs, const QList<QuoteSource>& parts, QWidget* parent = nullptr);
    // Matière choisie pour chaque pièce (même ordre que les sources), pour la mémoriser sur la pièce.
    QStringList chosenMaterials() const;

private:
    void buildTable();
    void recompute();
    void showDetail(int row);
    void editTariffs();
    void exportPdf();
    void exportCsv();
    QString nextNumber() const;
    QString buildHtml(const QString& number) const;
    quote::LineInput inputFor(int row) const;
    void saveHistory(const QString& number, const QString& pdfPath) const;

    quote::Tariffs& m_t;
    QList<QuoteSource> m_parts;
    QList<quote::LineResult> m_results;
    QLineEdit* m_client = nullptr;
    QPlainTextEdit* m_clientAddress = nullptr;
    QLineEdit* m_project = nullptr;
    QLineEdit* m_subject = nullptr;
    QTableWidget* m_table = nullptr;
    QLabel* m_totals = nullptr;
    QLabel* m_detail = nullptr;
    bool m_building = false;
};

} // namespace cao::ui
