#include "Quote.h"

#include <algorithm>
#include <cmath>

namespace cao::quote {

QString processName(Process p) {
    switch (p) {
    case Process::Cnc: return QStringLiteral("Usinage CNC");
    case Process::Print3D: return QStringLiteral("Impression 3D");
    case Process::Laser: return QStringLiteral("Découpe laser");
    case Process::Plasma: return QStringLiteral("Découpe plasma");
    case Process::Manual: return QStringLiteral("Fabrication / assemblage");
    }
    return {};
}

QList<Process> allProcesses() {
    return {Process::Cnc, Process::Print3D, Process::Laser, Process::Plasma, Process::Manual};
}

namespace {
QString n(double v, int d = 2) { return QString::number(v, 'f', d); }
}

LineResult computeLine(const Tariffs& t, const LineInput& in) {
    LineResult r;
    const ProcessRates& R = t.rates;
    if (in.material < 0 || in.material >= t.materials.size()) {
        r.error = QStringLiteral("Matière inconnue.");
        return r;
    }
    if (!in.metrics.valid || !in.metrics.solid || in.metrics.volume <= 0) {
        r.error = QStringLiteral("Pas de solide : impossible de calculer la masse (surface ou maillage STL).");
        return r;
    }
    const Material& M = t.materials[in.material];
    const geom::PartMetrics& g = in.metrics;
    const int qty = std::max(1, in.quantity);
    r.partMassKg = massKg(g.volume, M.density);

    switch (in.process) {
    case Process::Cnc: {
        if (M.millingRate <= 0) {
            r.error = QStringLiteral("« %1 » n'est pas prévue pour l'usinage (débit d'usinage nul dans les tarifs).").arg(M.name);
            return r;
        }
        const double s = 2.0 * R.cncStock;
        const double stockVol = (g.dx + s) * (g.dy + s) * (g.dz + s);
        r.stockMassKg = massKg(stockVol, M.density);
        r.materialCost = r.stockMassKg * M.pricePerKg;
        const double removedCm3 = std::max(0.0, stockVol - g.volume) / 1000.0;
        const double rough = removedCm3 / M.millingRate;
        const double finish = g.area / 1e4 * R.cncFinishMinPerDm2;
        r.machineMinutes = std::max(R.cncMinMinutes, rough + finish);
        r.machineCost = r.machineMinutes / 60.0 * R.cncHourly;
        r.setupPerPiece = R.cncSetup / qty;
        r.detail = QStringLiteral("Brut %1×%2×%3 mm (%4 kg) ; enlèvement %5 cm³ → %6 min ; finition %7 min")
                       .arg(n(g.dx + s, 1), n(g.dy + s, 1), n(g.dz + s, 1), n(r.stockMassKg, 3), n(removedCm3, 1),
                            n(rough, 1), n(finish, 1));
        if (r.machineMinutes == R.cncMinMinutes) r.detail += QStringLiteral(" ; temps minimum appliqué");
        break;
    }
    case Process::Print3D: {
        if (!M.printable) {
            r.error = QStringLiteral("« %1 » n'est pas un filament d'impression 3D.").arg(M.name);
            return r;
        }
        const double effCm3 = g.volume / 1000.0 * std::clamp(R.printFill, 0.05, 1.0);
        r.stockMassKg = effCm3 * M.density / 1000.0;
        r.partMassKg = r.stockMassKg;   // la pièce imprimée pèse ce qui est déposé
        r.materialCost = r.stockMassKg * M.pricePerKg;
        r.machineMinutes = R.printRate > 0 ? effCm3 / R.printRate * 60.0 : 0;
        r.machineCost = r.machineMinutes / 60.0 * R.printHourly;
        r.setupPerPiece = R.printSetup / qty;
        r.labourCost += R.printPostMinutes / 60.0 * R.labourHourly;
        r.detail = QStringLiteral("Volume imprimé %1 cm³ (%2 % du volume) → %3 g, %4 h d'impression")
                       .arg(n(effCm3, 1), n(R.printFill * 100, 0), n(r.stockMassKg * 1000, 0), n(r.machineMinutes / 60.0, 2));
        if (std::max({g.dx, g.dy, g.dz}) > 350)
            r.warning = QStringLiteral("Pièce de plus de 350 mm : vérifier le volume d'impression de la machine.");
        break;
    }
    case Process::Laser:
    case Process::Plasma: {
        const bool laser = in.process == Process::Laser;
        if (M.cutFactor <= 0) {
            r.error = QStringLiteral("« %1 » n'est pas prévue pour la découpe (coefficient de découpe nul dans les tarifs).").arg(M.name);
            return r;
        }
        if (!g.flat || g.cutLength <= 0) {
            r.error = QStringLiteral("La pièce n'est pas une pièce plate (tôle) : découpe impossible à chiffrer.");
            return r;
        }
        const double maxT = laser ? R.laserMaxThickness : R.plasmaMaxThickness;
        if (g.thickness > maxT)
            r.warning = QStringLiteral("Épaisseur %1 mm supérieure au maximum réglé (%2 mm).").arg(n(g.thickness, 1), n(maxT, 1));
        const double m2 = 2.0 * R.sheetMargin;
        const double sheetVol = (g.sheetW + m2) * (g.sheetH + m2) * g.thickness * (1.0 + R.sheetScrap / 100.0);
        r.stockMassKg = massKg(sheetVol, M.density);
        r.materialCost = r.stockMassKg * M.pricePerKg;
        const double perM = ((laser ? R.laserPerMeterBase : R.plasmaPerMeterBase) +
                             (laser ? R.laserPerMeterPerMm : R.plasmaPerMeterPerMm) * g.thickness) * M.cutFactor;
        const double meters = g.cutLength / 1000.0;
        r.machineCost = meters * perM + g.pierces * (laser ? R.laserPierce : R.plasmaPierce);
        r.setupPerPiece = (laser ? R.laserSetup : R.plasmaSetup) / qty;
        r.detail = QStringLiteral("Tôle ép. %1 mm, format %2×%3 mm (%4 kg avec chute) ; coupe %5 m à %6 €/m ; %7 amorçage(s)")
                       .arg(n(g.thickness, 1), n(g.sheetW + m2, 0), n(g.sheetH + m2, 0), n(r.stockMassKg, 3),
                            n(meters, 3), n(perM, 2)).arg(g.pierces);
        break;
    }
    case Process::Manual: {
        r.stockMassKg = r.partMassKg;
        r.materialCost = r.partMassKg * M.pricePerKg;
        r.detail = QStringLiteral("Matière au poids de la pièce (%1 kg) ; temps de main-d'œuvre saisi").arg(n(r.partMassKg, 3));
        if (in.labourMinutes <= 0)
            r.warning = QStringLiteral("Aucun temps de main-d'œuvre saisi pour cette fabrication.");
        break;
    }
    }

    r.labourCost += std::max(0.0, in.labourMinutes) / 60.0 * R.labourHourly;
    r.extras = std::max(0.0, in.extrasPerPiece) + std::max(0.0, in.subcontractPerPiece);
    r.unitCost = r.materialCost + r.machineCost + r.setupPerPiece + r.labourCost + r.extras;
    r.unitPrice = r.unitCost * (1.0 + t.commercial.marginPercent / 100.0);
    r.totalHT = r.unitPrice * qty;
    r.ok = true;
    return r;
}

Totals computeTotals(const Tariffs& t, const QList<LineResult>& lines) {
    Totals s;
    for (const LineResult& l : lines) {
        if (!l.ok) continue;
        s.ht += l.totalHT;
        s.costTotal += l.unitCost * (l.unitPrice > 0 ? l.totalHT / l.unitPrice : 0);
    }
    s.vat = s.ht * t.commercial.vatPercent / 100.0;
    s.ttc = s.ht + s.vat;
    s.margin = s.ht - s.costTotal;
    return s;
}

} // namespace cao::quote
