#pragma once
#include <QList>
#include <QString>
#include "Tariffs.h"
#include "geom/QuoteMetrics.h"

namespace cao::quote {

enum class Process { Cnc, Print3D, Laser, Plasma, Manual };
QString processName(Process p);
QList<Process> allProcesses();

struct LineInput {
    QString name;
    geom::PartMetrics metrics;
    int material = 0;              // index dans Tariffs::materials
    Process process = Process::Cnc;
    int quantity = 1;
    double extrasPerPiece = 0;     // finitions, traitements thermiques / de surface, € par pièce
    double subcontractPerPiece = 0;
    double labourMinutes = 0;      // main-d'œuvre supplémentaire par pièce (ébavurage, assemblage…)
};

struct LineResult {
    bool ok = false;
    QString error;                 // calcul impossible (pas de solide, matière inadaptée…)
    QString warning;               // calcul fait, mais à vérifier
    double partMassKg = 0;         // masse de la pièce finie
    double stockMassKg = 0;        // masse de matière achetée (brut, tôle, filament)
    double materialCost = 0;       // € par pièce
    double machineMinutes = 0;     // par pièce
    double machineCost = 0;        // € par pièce
    double setupPerPiece = 0;      // frais de série répartis
    double labourCost = 0;         // € par pièce
    double extras = 0;             // finitions + sous-traitance, € par pièce
    double unitCost = 0;           // coût de revient unitaire
    double unitPrice = 0;          // prix de vente unitaire HT (coût × (1 + marge))
    double totalHT = 0;
    QString detail;                // explication lisible du calcul
};

LineResult computeLine(const Tariffs& t, const LineInput& in);

struct Totals {
    double costTotal = 0;          // coût de revient total
    double ht = 0, vat = 0, ttc = 0;
    double margin = 0;             // ht - coût
};
Totals computeTotals(const Tariffs& t, const QList<LineResult>& lines);

// Masse (kg) d'un volume en mm³ pour une densité en g/cm³.
inline double massKg(double volumeMm3, double densityGcm3) { return volumeMm3 * densityGcm3 * 1e-6; }

} // namespace cao::quote
