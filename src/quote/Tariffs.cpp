#include "Tariffs.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace cao::quote {

Tariffs Tariffs::defaults() {
    Tariffs t;
    // Ordres de grandeur (France, petites quantités, fin 2026) : à ajuster selon vos fournisseurs.
    auto m = [&t](const char* name, const char* cat, double rho, double eurKg, double mill, double cut, bool print = false) {
        t.materials.push_back({QString::fromUtf8(name), QString::fromUtf8(cat), rho, eurKg, mill, cut, print});
    };
    m("Acier S235", "Métal", 7.85, 2.0, 8.0, 1.0);
    m("Acier C45", "Métal", 7.85, 2.6, 6.0, 1.0);
    m("Inox 304L", "Métal", 7.90, 5.5, 4.0, 1.6);
    m("Inox 316L", "Métal", 8.00, 7.0, 3.5, 1.7);
    m("Aluminium 5083", "Métal", 2.66, 6.0, 25.0, 1.4);
    m("Aluminium 6061", "Métal", 2.70, 7.0, 30.0, 1.4);
    m("Aluminium 2017", "Métal", 2.79, 8.0, 30.0, 1.4);
    m("Laiton CuZn39Pb3", "Métal", 8.47, 9.0, 20.0, 2.0);
    m("Cuivre Cu-ETP", "Métal", 8.94, 11.0, 12.0, 2.5);
    m("POM-C (Delrin)", "Plastique", 1.41, 9.0, 40.0, 0.0);
    m("PA6 (Nylon)", "Plastique", 1.14, 8.0, 40.0, 0.0);
    m("PEHD", "Plastique", 0.95, 5.0, 45.0, 0.0);
    m("PMMA (Plexiglas)", "Plastique", 1.19, 7.0, 35.0, 0.6);
    m("PLA", "Filament 3D", 1.24, 20.0, 0.0, 0.0, true);
    m("PETG", "Filament 3D", 1.27, 22.0, 0.0, 0.0, true);
    m("ABS", "Filament 3D", 1.04, 22.0, 0.0, 0.0, true);
    m("ASA", "Filament 3D", 1.07, 28.0, 0.0, 0.0, true);
    m("PA12-CF", "Filament 3D", 1.15, 60.0, 0.0, 0.0, true);
    m("TPU 95A", "Filament 3D", 1.21, 30.0, 0.0, 0.0, true);
    return t;
}

int Tariffs::materialIndex(const QString& name) const {
    for (int i = 0; i < materials.size(); ++i)
        if (materials[i].name == name) return i;
    return -1;
}

QString Tariffs::defaultPath() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("tarifs.json"));
}

namespace {

// Champs numériques : une seule table pour l'écriture et la lecture, sans risque d'oubli.
template <typename F>
void forEachRate(ProcessRates& r, F f) {
    f("cncHourly", r.cncHourly); f("cncSetup", r.cncSetup); f("cncStock", r.cncStock);
    f("cncFinishMinPerDm2", r.cncFinishMinPerDm2); f("cncMinMinutes", r.cncMinMinutes);
    f("printHourly", r.printHourly); f("printRate", r.printRate); f("printFill", r.printFill);
    f("printSetup", r.printSetup); f("printPostMinutes", r.printPostMinutes);
    f("laserPerMeterBase", r.laserPerMeterBase); f("laserPerMeterPerMm", r.laserPerMeterPerMm);
    f("laserPierce", r.laserPierce); f("laserSetup", r.laserSetup); f("laserMaxThickness", r.laserMaxThickness);
    f("plasmaPerMeterBase", r.plasmaPerMeterBase); f("plasmaPerMeterPerMm", r.plasmaPerMeterPerMm);
    f("plasmaPierce", r.plasmaPierce); f("plasmaSetup", r.plasmaSetup); f("plasmaMaxThickness", r.plasmaMaxThickness);
    f("sheetMargin", r.sheetMargin); f("sheetScrap", r.sheetScrap);
    f("labourHourly", r.labourHourly);
}

} // namespace

bool Tariffs::save(const QString& path, QString* error) const {
    QJsonArray mats;
    for (const Material& m : materials) {
        mats.append(QJsonObject{{"name", m.name}, {"category", m.category}, {"density", m.density},
                                {"pricePerKg", m.pricePerKg}, {"millingRate", m.millingRate},
                                {"cutFactor", m.cutFactor}, {"printable", m.printable}});
    }
    QJsonObject rates;
    ProcessRates r = this->rates;
    forEachRate(r, [&rates](const char* k, double& v) { rates.insert(QLatin1String(k), v); });
    const Commercial& c = commercial;
    const QJsonObject com{{"marginPercent", c.marginPercent}, {"vatPercent", c.vatPercent},
                          {"quotePrefix", c.quotePrefix}, {"nextQuoteNumber", c.nextQuoteNumber},
                          {"validityDays", c.validityDays}, {"companyName", c.companyName},
                          {"companyAddress", c.companyAddress}, {"companyPhone", c.companyPhone},
                          {"companyEmail", c.companyEmail}, {"companySiret", c.companySiret},
                          {"logoPath", c.logoPath}, {"conditions", c.conditions}};
    const QJsonObject root{{"format", "vlcad-tarifs"}, {"version", 1}, {"materials", mats}, {"rates", rates}, {"commercial", com}};

    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);   // écriture atomique : pas de fichier à moitié écrit en cas de coupure
    if (!f.open(QIODevice::WriteOnly)) {
        if (error) *error = QStringLiteral("Impossible d'écrire %1 : %2").arg(path, f.errorString());
        return false;
    }
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        if (error) *error = QStringLiteral("Impossible d'enregistrer %1 : %2").arg(path, f.errorString());
        return false;
    }
    return true;
}

bool Tariffs::load(const QString& path, QString* error) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("Fichier de tarifs absent : %1").arg(path);
        return false;
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = QStringLiteral("Fichier de tarifs illisible (%1) : %2").arg(pe.errorString(), path);
        return false;
    }
    const QJsonObject root = doc.object();
    Tariffs t = defaults();   // un champ absent garde sa valeur de base (fichiers d'anciennes versions)
    const QJsonArray mats = root.value("materials").toArray();
    if (!mats.isEmpty()) {
        t.materials.clear();
        for (const auto& v : mats) {
            const QJsonObject o = v.toObject();
            Material m;
            m.name = o.value("name").toString();
            if (m.name.isEmpty()) continue;
            m.category = o.value("category").toString();
            m.density = o.value("density").toDouble(m.density);
            m.pricePerKg = o.value("pricePerKg").toDouble(m.pricePerKg);
            m.millingRate = o.value("millingRate").toDouble(m.millingRate);
            m.cutFactor = o.value("cutFactor").toDouble(m.cutFactor);
            m.printable = o.value("printable").toBool(false);
            t.materials.push_back(m);
        }
    }
    const QJsonObject rates = root.value("rates").toObject();
    forEachRate(t.rates, [&rates](const char* k, double& v) { v = rates.value(QLatin1String(k)).toDouble(v); });
    const QJsonObject c = root.value("commercial").toObject();
    Commercial& cm = t.commercial;
    cm.marginPercent = c.value("marginPercent").toDouble(cm.marginPercent);
    cm.vatPercent = c.value("vatPercent").toDouble(cm.vatPercent);
    cm.quotePrefix = c.value("quotePrefix").toString(cm.quotePrefix);
    cm.nextQuoteNumber = c.value("nextQuoteNumber").toInt(cm.nextQuoteNumber);
    cm.validityDays = c.value("validityDays").toInt(cm.validityDays);
    cm.companyName = c.value("companyName").toString();
    cm.companyAddress = c.value("companyAddress").toString();
    cm.companyPhone = c.value("companyPhone").toString();
    cm.companyEmail = c.value("companyEmail").toString();
    cm.companySiret = c.value("companySiret").toString();
    cm.logoPath = c.value("logoPath").toString();
    cm.conditions = c.value("conditions").toString(cm.conditions);
    *this = t;
    return true;
}

Tariffs Tariffs::loadOrDefaults(const QString& path) {
    Tariffs t;
    if (!t.load(path)) t = defaults();
    return t;
}

} // namespace cao::quote
