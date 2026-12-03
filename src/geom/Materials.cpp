#include "geom/Materials.h"

namespace cao::geom {

namespace {

using F = MaterialFinish;

std::vector<IndustrialMaterial> build() {
    std::vector<IndustrialMaterial> v;
    auto m = [&v](const char* name, const char* designation, const char* family, double rho, int rgb, F finish,
                  const char* tariff = "") {
        v.push_back({name, designation, family, rho, rgb, finish, tariff});
    };
    // Teintes : aciers gris bleuté, inox plus clairs, aluminiums gris clair, cuivreux jaunes / rouges.
    const int steel = 0x8E959E, stainless = 0xC3C9D0, castIron = 0x5E6166, alu = 0xD0D4D9;

    // ---- Aciers (EN 10025, EN 10083, EN 10084, EN 10130, EN 10346)
    m("Acier S235JR", "EN 10025-2 — 1.0038", "Aciers", 7.85, steel, F::Metal, "Acier S235");
    m("Acier S355J2", "EN 10025-2 — 1.0577", "Aciers", 7.85, steel, F::Metal, "Acier S235");
    m("Acier C45", "EN 10083-2 — 1.0503", "Aciers", 7.85, steel, F::Metal, "Acier C45");
    m("Acier 42CrMo4", "EN 10083-3 — 1.7225", "Aciers", 7.85, steel, F::Metal, "Acier C45");
    m("Acier 16MnCr5", "EN 10084 — 1.7131", "Aciers", 7.85, steel, F::Metal, "Acier C45");
    m("Acier 100Cr6", "EN ISO 683-17 — 1.3505", "Aciers", 7.81, steel, F::Metal, "Acier C45");
    m("Acier 11SMnPb30 (décolletage)", "EN 10087 — 1.0718", "Aciers", 7.85, steel, F::Metal, "Acier S235");
    m("Tôle DC01", "EN 10130 — 1.0330", "Aciers", 7.85, steel, F::Metal, "Acier S235");
    m("Tôle galvanisée DX51D+Z", "EN 10346 — 1.0226", "Aciers", 7.85, 0xB7BEC6, F::Metal, "Acier S235");

    // ---- Aciers inoxydables (EN 10088)
    m("Inox 304L", "X2CrNi18-9 — 1.4307 (AISI 304L)", "Aciers inoxydables", 7.90, stainless, F::Metal, "Inox 304L");
    m("Inox 304", "X5CrNi18-10 — 1.4301 (AISI 304)", "Aciers inoxydables", 7.90, stainless, F::Metal, "Inox 304L");
    m("Inox 316L", "X2CrNiMo17-12-2 — 1.4404 (AISI 316L)", "Aciers inoxydables", 8.00, stainless, F::Metal, "Inox 316L");
    m("Inox 303", "X8CrNiS18-9 — 1.4305 (AISI 303)", "Aciers inoxydables", 7.90, stainless, F::Metal, "Inox 304L");
    m("Inox 430", "X6Cr17 — 1.4016 (AISI 430)", "Aciers inoxydables", 7.70, stainless, F::Metal, "Inox 304L");
    m("Inox 420", "X20Cr13 — 1.4021 (AISI 420)", "Aciers inoxydables", 7.70, stainless, F::Metal, "Inox 304L");
    m("Inox 17-4 PH", "X5CrNiCuNb16-4 — 1.4542 (AISI 630)", "Aciers inoxydables", 7.80, stainless, F::Metal, "Inox 316L");

    // ---- Fontes (EN 1561, EN 1563)
    m("Fonte grise EN-GJL-250", "EN 1561 — 5.1301", "Fontes", 7.20, castIron, F::Metal);
    m("Fonte GS EN-GJS-400-15", "EN 1563 — 5.3106", "Fontes", 7.10, castIron, F::Metal);

    // ---- Aluminiums (EN 573, EN 1706)
    m("Aluminium 1050A", "EN AW-1050A — Al99,5", "Aluminiums", 2.71, alu, F::Metal, "Aluminium 5083");
    m("Aluminium 2017A", "EN AW-2017A — AlCu4MgSi(A)", "Aluminiums", 2.79, alu, F::Metal, "Aluminium 2017");
    m("Aluminium 2024", "EN AW-2024 — AlCu4Mg1", "Aluminiums", 2.78, alu, F::Metal, "Aluminium 2017");
    m("Aluminium 5083", "EN AW-5083 — AlMg4,5Mn0,7", "Aluminiums", 2.66, alu, F::Metal, "Aluminium 5083");
    m("Aluminium 5754", "EN AW-5754 — AlMg3", "Aluminiums", 2.67, alu, F::Metal, "Aluminium 5083");
    m("Aluminium 6060", "EN AW-6060 — AlMgSi", "Aluminiums", 2.70, alu, F::Metal, "Aluminium 6061");
    m("Aluminium 6061", "EN AW-6061 — AlMg1SiCu", "Aluminiums", 2.70, alu, F::Metal, "Aluminium 6061");
    m("Aluminium 6082", "EN AW-6082 — AlSi1MgMn", "Aluminiums", 2.70, alu, F::Metal, "Aluminium 6061");
    m("Aluminium 7075", "EN AW-7075 — AlZn5,5MgCu", "Aluminiums", 2.81, alu, F::Metal, "Aluminium 2017");
    m("Aluminium AlSi10Mg", "EN AC-43000 (fonderie, impression métal)", "Aluminiums", 2.68, 0xB9BDC2, F::Metal);

    // ---- Cuivreux (EN 12163 / 12164 / 1982)
    m("Cuivre Cu-ETP", "CW004A", "Cuivreux", 8.94, 0xC8774E, F::Metal, "Cuivre Cu-ETP");
    m("Laiton CuZn39Pb3", "CW614N (laiton de décolletage)", "Cuivreux", 8.47, 0xD4B25C, F::Metal, "Laiton CuZn39Pb3");
    m("Laiton CuZn37", "CW508L", "Cuivreux", 8.44, 0xD8B865, F::Metal, "Laiton CuZn39Pb3");
    m("Bronze CuSn8", "CW453K", "Cuivreux", 8.80, 0xB98A4E, F::Metal, "Laiton CuZn39Pb3");
    m("Bronze CuSn12-C", "CC483K (fonderie)", "Cuivreux", 8.70, 0xB08048, F::Metal, "Laiton CuZn39Pb3");
    m("Cupro-aluminium CuAl10Fe5Ni5", "CW307G", "Cuivreux", 7.60, 0xC9A35E, F::Metal, "Laiton CuZn39Pb3");
    m("Cuivre-béryllium CuBe2", "CW101C", "Cuivreux", 8.25, 0xCF9A62, F::Metal, "Cuivre Cu-ETP");

    // ---- Titane
    m("Titane grade 2", "3.7035 — Ti99,4 (ASTM B348 gr. 2)", "Titane", 4.51, 0xA4A7AB, F::Metal);
    m("Titane grade 5 (TA6V)", "3.7165 — Ti-6Al-4V", "Titane", 4.43, 0x9EA2A6, F::Metal);

    // ---- Autres métaux
    m("Zamak 5", "ZnAl4Cu1 — EN 12844 ZP0410", "Autres métaux", 6.70, 0xA9AEB4, F::Metal);
    m("Magnésium AZ91D", "EN-MCMgAl9Zn1(A)", "Autres métaux", 1.81, 0xBFC3C7, F::Metal);

    // ---- Plastiques techniques (usinage, injection)
    m("POM-C (Delrin)", "Polyoxyméthylène copolymère", "Plastiques techniques", 1.41, 0xEDEDE6, F::Plastic, "POM-C (Delrin)");
    m("POM-H", "Polyoxyméthylène homopolymère", "Plastiques techniques", 1.42, 0xF0F0EA, F::Plastic, "POM-C (Delrin)");
    m("PA6 (Nylon)", "Polyamide 6", "Plastiques techniques", 1.14, 0xEFE9D8, F::Plastic, "PA6 (Nylon)");
    m("PA66", "Polyamide 6.6", "Plastiques techniques", 1.14, 0xEDE6D3, F::Plastic, "PA6 (Nylon)");
    m("PA6 GF30", "Polyamide 6 chargé 30 % fibre de verre", "Plastiques techniques", 1.36, 0x3A3D40, F::Plastic, "PA6 (Nylon)");
    m("PEHD", "Polyéthylène haute densité (PE 300)", "Plastiques techniques", 0.95, 0xF4F4F2, F::Plastic, "PEHD");
    m("PE-UHMW", "Polyéthylène très haut poids moléculaire (PE 1000)", "Plastiques techniques", 0.93, 0xF6F6F4, F::Plastic, "PEHD");
    m("PP", "Polypropylène", "Plastiques techniques", 0.91, 0xF2F2EE, F::Plastic, "PEHD");
    m("PVC rigide", "PVC-U", "Plastiques techniques", 1.40, 0x8B9096, F::Plastic, "PEHD");
    m("PMMA (Plexiglas)", "Polyméthacrylate de méthyle", "Plastiques techniques", 1.19, 0xDDE8EE, F::Plastic, "PMMA (Plexiglas)");
    m("PC (polycarbonate)", "Polycarbonate", "Plastiques techniques", 1.20, 0xE4ECF0, F::Plastic, "PMMA (Plexiglas)");
    m("ABS", "Acrylonitrile butadiène styrène", "Plastiques techniques", 1.05, 0xEAE6DC, F::Plastic, "ABS");
    m("PTFE (Téflon)", "Polytétrafluoroéthylène", "Plastiques techniques", 2.17, 0xF7F7F5, F::Plastic, "POM-C (Delrin)");
    m("PEEK", "Polyétheréthercétone", "Plastiques techniques", 1.31, 0xC9B79A, F::Plastic, "POM-C (Delrin)");
    m("PET", "Polyéthylène téréphtalate", "Plastiques techniques", 1.38, 0xF0F0EC, F::Plastic, "POM-C (Delrin)");

    // ---- Impression 3D (filaments, poudres)
    m("PLA (impression 3D)", "Acide polylactique", "Impression 3D", 1.24, 0xE8E8E8, F::Plastic, "PLA");
    m("PETG (impression 3D)", "PET glycolisé", "Impression 3D", 1.27, 0xDCE6EA, F::Plastic, "PETG");
    m("ABS (impression 3D)", "Acrylonitrile butadiène styrène", "Impression 3D", 1.04, 0xE6E2D8, F::Plastic, "ABS");
    m("ASA (impression 3D)", "Acrylonitrile styrène acrylate", "Impression 3D", 1.07, 0xE3E1DA, F::Plastic, "ASA");
    m("TPU 95A (impression 3D)", "Polyuréthane thermoplastique", "Impression 3D", 1.21, 0x2E3135, F::Rubber, "TPU 95A");
    m("PA12-CF (impression 3D)", "Polyamide 12 chargé fibre de carbone", "Impression 3D", 1.15, 0x2B2D30, F::Plastic, "PA12-CF");
    m("PA12 (frittage SLS / MJF)", "Polyamide 12 en poudre", "Impression 3D", 1.01, 0x9EA1A4, F::Plastic, "PA12-CF");
    m("Résine photopolymère standard", "Impression SLA / DLP", "Impression 3D", 1.15, 0xBFC4C8, F::Plastic);

    // ---- Bois et dérivés (humidité 12 %)
    m("Hêtre", "Fagus sylvatica", "Bois et dérivés", 0.72, 0xD9B38C, F::Wood);
    m("Chêne", "Quercus robur", "Bois et dérivés", 0.71, 0xB88C5A, F::Wood);
    m("Contreplaqué bouleau", "Panneau multiplis", "Bois et dérivés", 0.68, 0xE2C9A0, F::Wood);
    m("MDF", "Panneau de fibres moyenne densité", "Bois et dérivés", 0.75, 0xB5946A, F::Wood);

    // ---- Élastomères
    m("Caoutchouc NBR 70 Shore A", "Nitrile (joints)", "Élastomères", 1.20, 0x26282B, F::Rubber);
    m("EPDM 70 Shore A", "Éthylène-propylène-diène", "Élastomères", 1.15, 0x2A2C2F, F::Rubber);
    m("Silicone 60 Shore A", "VMQ", "Élastomères", 1.15, 0xD34A3C, F::Rubber);
    return v;
}

} // namespace

const std::vector<IndustrialMaterial>& materialLibrary() {
    static const std::vector<IndustrialMaterial> lib = build();
    return lib;
}

const IndustrialMaterial* findMaterial(const std::string& name) {
    if (name.empty()) return nullptr;
    for (const IndustrialMaterial& m : materialLibrary())
        if (m.name == name) return &m;
    return nullptr;
}

} // namespace cao::geom
