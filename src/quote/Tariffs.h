#pragma once
#include <QList>
#include <QString>

namespace cao::quote {

// Matière de la bibliothèque. Les valeurs de base sont des ORDRES DE GRANDEUR à remplacer par vos prix.
struct Material {
    QString name;
    QString category;            // Métal, Plastique, Filament 3D…
    double density = 7.85;       // g/cm³
    double pricePerKg = 2.0;     // € / kg
    double millingRate = 8.0;    // débit d'ébauche en usinage, cm³ / min (0 : non usinable)
    double cutFactor = 1.0;      // coefficient de prix de découpe laser / plasma (acier = 1 ; 0 : non découpable)
    bool printable = false;      // filament d'impression 3D
};

struct ProcessRates {
    // Usinage CNC
    double cncHourly = 65.0;          // € / h machine + opérateur
    double cncSetup = 45.0;           // € par série (programmation, réglage)
    double cncStock = 3.0;            // surépaisseur du brut sur chaque face, mm
    double cncFinishMinPerDm2 = 2.0;  // finition : minutes par dm² de surface
    double cncMinMinutes = 10.0;      // temps minimum par pièce
    // Impression 3D (FDM)
    double printHourly = 4.0;         // € / h machine (amortissement, énergie, usure)
    double printRate = 15.0;          // débit effectif, cm³ / h
    double printFill = 0.5;           // part du volume réellement imprimée (parois + remplissage)
    double printSetup = 5.0;          // € par série (préparation, tranchage)
    double printPostMinutes = 5.0;    // minutes de main-d'œuvre par pièce (retrait supports…)
    // Découpe laser
    double laserPerMeterBase = 0.9;   // € / m de coupe à épaisseur nulle (acier)
    double laserPerMeterPerMm = 0.6;  // + € / m par mm d'épaisseur
    double laserPierce = 0.08;        // € par amorçage
    double laserSetup = 25.0;         // € par série
    double laserMaxThickness = 20.0;  // mm (acier)
    // Découpe plasma
    double plasmaPerMeterBase = 0.8;
    double plasmaPerMeterPerMm = 0.25;
    double plasmaPierce = 0.15;
    double plasmaSetup = 25.0;
    double plasmaMaxThickness = 40.0;
    double sheetMargin = 5.0;         // marge autour de la pièce dans la tôle, mm
    double sheetScrap = 15.0;         // chute de tôle, %
    // Main-d'œuvre (assemblage, finitions, ébavurage)
    double labourHourly = 45.0;       // € / h
};

struct Commercial {
    double marginPercent = 25.0;      // marge appliquée au coût de revient
    double vatPercent = 20.0;
    QString quotePrefix = QStringLiteral("DEV");
    int nextQuoteNumber = 1;
    int validityDays = 30;
    QString companyName, companyAddress, companyPhone, companyEmail, companySiret, logoPath;
    QString conditions = QStringLiteral("Devis valable 30 jours. Acompte de 30 % à la commande, solde à la livraison. "
                                        "Délai de fabrication à confirmer à la commande.");
};

struct Tariffs {
    QList<Material> materials;
    ProcessRates rates;
    Commercial commercial;

    static Tariffs defaults();
    int materialIndex(const QString& name) const;   // -1 si absente

    // Fichier JSON dans le dossier de données de l'application.
    static QString defaultPath();
    bool load(const QString& path, QString* error = nullptr);   // faux : fichier absent ou illisible
    bool save(const QString& path, QString* error = nullptr) const;
    static Tariffs loadOrDefaults(const QString& path);
};

} // namespace cao::quote
