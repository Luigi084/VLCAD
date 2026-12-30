#include "geom/Materials.h"
#include "geom/Text.h"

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
    m(GT_NOOP("Acier S235JR"), GT_NOOP("EN 10025-2 — 1.0038"), GT_NOOP("Aciers"), 7.85, steel, F::Metal, "Acier S235");
    m(GT_NOOP("Acier S355J2"), GT_NOOP("EN 10025-2 — 1.0577"), GT_NOOP("Aciers"), 7.85, steel, F::Metal, "Acier S235");
    m(GT_NOOP("Acier C45"), GT_NOOP("EN 10083-2 — 1.0503"), GT_NOOP("Aciers"), 7.85, steel, F::Metal, "Acier C45");
    m(GT_NOOP("Acier 42CrMo4"), GT_NOOP("EN 10083-3 — 1.7225"), GT_NOOP("Aciers"), 7.85, steel, F::Metal, "Acier C45");
    m(GT_NOOP("Acier 16MnCr5"), GT_NOOP("EN 10084 — 1.7131"), GT_NOOP("Aciers"), 7.85, steel, F::Metal, "Acier C45");
    m(GT_NOOP("Acier 100Cr6"), GT_NOOP("EN ISO 683-17 — 1.3505"), GT_NOOP("Aciers"), 7.81, steel, F::Metal, "Acier C45");
    m(GT_NOOP("Acier 11SMnPb30 (décolletage)"), GT_NOOP("EN 10087 — 1.0718"), GT_NOOP("Aciers"), 7.85, steel, F::Metal, "Acier S235");
    m(GT_NOOP("Tôle DC01"), GT_NOOP("EN 10130 — 1.0330"), GT_NOOP("Aciers"), 7.85, steel, F::Metal, "Acier S235");
    m(GT_NOOP("Tôle galvanisée DX51D+Z"), GT_NOOP("EN 10346 — 1.0226"), GT_NOOP("Aciers"), 7.85, 0xB7BEC6, F::Metal, "Acier S235");

    // ---- Aciers inoxydables (EN 10088)
    m(GT_NOOP("Inox 304L"), GT_NOOP("X2CrNi18-9 — 1.4307 (AISI 304L)"), GT_NOOP("Aciers inoxydables"), 7.90, stainless, F::Metal, "Inox 304L");
    m(GT_NOOP("Inox 304"), GT_NOOP("X5CrNi18-10 — 1.4301 (AISI 304)"), GT_NOOP("Aciers inoxydables"), 7.90, stainless, F::Metal, "Inox 304L");
    m(GT_NOOP("Inox 316L"), GT_NOOP("X2CrNiMo17-12-2 — 1.4404 (AISI 316L)"), GT_NOOP("Aciers inoxydables"), 8.00, stainless, F::Metal, "Inox 316L");
    m(GT_NOOP("Inox 303"), GT_NOOP("X8CrNiS18-9 — 1.4305 (AISI 303)"), GT_NOOP("Aciers inoxydables"), 7.90, stainless, F::Metal, "Inox 304L");
    m(GT_NOOP("Inox 430"), GT_NOOP("X6Cr17 — 1.4016 (AISI 430)"), GT_NOOP("Aciers inoxydables"), 7.70, stainless, F::Metal, "Inox 304L");
    m(GT_NOOP("Inox 420"), GT_NOOP("X20Cr13 — 1.4021 (AISI 420)"), GT_NOOP("Aciers inoxydables"), 7.70, stainless, F::Metal, "Inox 304L");
    m(GT_NOOP("Inox 17-4 PH"), GT_NOOP("X5CrNiCuNb16-4 — 1.4542 (AISI 630)"), GT_NOOP("Aciers inoxydables"), 7.80, stainless, F::Metal, "Inox 316L");

    // ---- Fontes (EN 1561, EN 1563)
    m(GT_NOOP("Fonte grise EN-GJL-250"), GT_NOOP("EN 1561 — 5.1301"), GT_NOOP("Fontes"), 7.20, castIron, F::Metal);
    m(GT_NOOP("Fonte GS EN-GJS-400-15"), GT_NOOP("EN 1563 — 5.3106"), GT_NOOP("Fontes"), 7.10, castIron, F::Metal);

    // ---- Aluminiums (EN 573, EN 1706)
    m(GT_NOOP("Aluminium 1050A"), GT_NOOP("EN AW-1050A — Al99,5"), GT_NOOP("Aluminiums"), 2.71, alu, F::Metal, "Aluminium 5083");
    m(GT_NOOP("Aluminium 2017A"), GT_NOOP("EN AW-2017A — AlCu4MgSi(A)"), GT_NOOP("Aluminiums"), 2.79, alu, F::Metal, "Aluminium 2017");
    m(GT_NOOP("Aluminium 2024"), GT_NOOP("EN AW-2024 — AlCu4Mg1"), GT_NOOP("Aluminiums"), 2.78, alu, F::Metal, "Aluminium 2017");
    m(GT_NOOP("Aluminium 5083"), GT_NOOP("EN AW-5083 — AlMg4,5Mn0,7"), GT_NOOP("Aluminiums"), 2.66, alu, F::Metal, "Aluminium 5083");
    m(GT_NOOP("Aluminium 5754"), GT_NOOP("EN AW-5754 — AlMg3"), GT_NOOP("Aluminiums"), 2.67, alu, F::Metal, "Aluminium 5083");
    m(GT_NOOP("Aluminium 6060"), GT_NOOP("EN AW-6060 — AlMgSi"), GT_NOOP("Aluminiums"), 2.70, alu, F::Metal, "Aluminium 6061");
    m(GT_NOOP("Aluminium 6061"), GT_NOOP("EN AW-6061 — AlMg1SiCu"), GT_NOOP("Aluminiums"), 2.70, alu, F::Metal, "Aluminium 6061");
    m(GT_NOOP("Aluminium 6082"), GT_NOOP("EN AW-6082 — AlSi1MgMn"), GT_NOOP("Aluminiums"), 2.70, alu, F::Metal, "Aluminium 6061");
    m(GT_NOOP("Aluminium 7075"), GT_NOOP("EN AW-7075 — AlZn5,5MgCu"), GT_NOOP("Aluminiums"), 2.81, alu, F::Metal, "Aluminium 2017");
    m(GT_NOOP("Aluminium AlSi10Mg"), GT_NOOP("EN AC-43000 (fonderie, impression métal)"), GT_NOOP("Aluminiums"), 2.68, 0xB9BDC2, F::Metal);

    // ---- Cuivreux (EN 12163 / 12164 / 1982)
    m(GT_NOOP("Cuivre Cu-ETP"), GT_NOOP("CW004A"), GT_NOOP("Cuivreux"), 8.94, 0xC8774E, F::Metal, "Cuivre Cu-ETP");
    m(GT_NOOP("Laiton CuZn39Pb3"), GT_NOOP("CW614N (laiton de décolletage)"), GT_NOOP("Cuivreux"), 8.47, 0xD4B25C, F::Metal, "Laiton CuZn39Pb3");
    m(GT_NOOP("Laiton CuZn37"), GT_NOOP("CW508L"), GT_NOOP("Cuivreux"), 8.44, 0xD8B865, F::Metal, "Laiton CuZn39Pb3");
    m(GT_NOOP("Bronze CuSn8"), GT_NOOP("CW453K"), GT_NOOP("Cuivreux"), 8.80, 0xB98A4E, F::Metal, "Laiton CuZn39Pb3");
    m(GT_NOOP("Bronze CuSn12-C"), GT_NOOP("CC483K (fonderie)"), GT_NOOP("Cuivreux"), 8.70, 0xB08048, F::Metal, "Laiton CuZn39Pb3");
    m(GT_NOOP("Cupro-aluminium CuAl10Fe5Ni5"), GT_NOOP("CW307G"), GT_NOOP("Cuivreux"), 7.60, 0xC9A35E, F::Metal, "Laiton CuZn39Pb3");
    m(GT_NOOP("Cuivre-béryllium CuBe2"), GT_NOOP("CW101C"), GT_NOOP("Cuivreux"), 8.25, 0xCF9A62, F::Metal, "Cuivre Cu-ETP");

    // ---- Titane
    m(GT_NOOP("Titane grade 2"), GT_NOOP("3.7035 — Ti99,4 (ASTM B348 gr. 2)"), GT_NOOP("Titane"), 4.51, 0xA4A7AB, F::Metal);
    m(GT_NOOP("Titane grade 5 (TA6V)"), GT_NOOP("3.7165 — Ti-6Al-4V"), GT_NOOP("Titane"), 4.43, 0x9EA2A6, F::Metal);

    // ---- Autres métaux
    m(GT_NOOP("Zamak 5"), GT_NOOP("ZnAl4Cu1 — EN 12844 ZP0410"), GT_NOOP("Autres métaux"), 6.70, 0xA9AEB4, F::Metal);
    m(GT_NOOP("Magnésium AZ91D"), GT_NOOP("EN-MCMgAl9Zn1(A)"), GT_NOOP("Autres métaux"), 1.81, 0xBFC3C7, F::Metal);

    // ---- Plastiques techniques (usinage, injection)
    m(GT_NOOP("POM-C (Delrin)"), GT_NOOP("Polyoxyméthylène copolymère"), GT_NOOP("Plastiques techniques"), 1.41, 0xEDEDE6, F::Plastic, "POM-C (Delrin)");
    m(GT_NOOP("POM-H"), GT_NOOP("Polyoxyméthylène homopolymère"), GT_NOOP("Plastiques techniques"), 1.42, 0xF0F0EA, F::Plastic, "POM-C (Delrin)");
    m(GT_NOOP("PA6 (Nylon)"), GT_NOOP("Polyamide 6"), GT_NOOP("Plastiques techniques"), 1.14, 0xEFE9D8, F::Plastic, "PA6 (Nylon)");
    m(GT_NOOP("PA66"), GT_NOOP("Polyamide 6.6"), GT_NOOP("Plastiques techniques"), 1.14, 0xEDE6D3, F::Plastic, "PA6 (Nylon)");
    m(GT_NOOP("PA6 GF30"), GT_NOOP("Polyamide 6 chargé 30 % fibre de verre"), GT_NOOP("Plastiques techniques"), 1.36, 0x3A3D40, F::Plastic, "PA6 (Nylon)");
    m(GT_NOOP("PEHD"), GT_NOOP("Polyéthylène haute densité (PE 300)"), GT_NOOP("Plastiques techniques"), 0.95, 0xF4F4F2, F::Plastic, "PEHD");
    m(GT_NOOP("PE-UHMW"), GT_NOOP("Polyéthylène très haut poids moléculaire (PE 1000)"), GT_NOOP("Plastiques techniques"), 0.93, 0xF6F6F4, F::Plastic, "PEHD");
    m(GT_NOOP("PP"), GT_NOOP("Polypropylène"), GT_NOOP("Plastiques techniques"), 0.91, 0xF2F2EE, F::Plastic, "PEHD");
    m(GT_NOOP("PVC rigide"), GT_NOOP("PVC-U"), GT_NOOP("Plastiques techniques"), 1.40, 0x8B9096, F::Plastic, "PEHD");
    m(GT_NOOP("ABS"), GT_NOOP("Acrylonitrile butadiène styrène"), GT_NOOP("Plastiques techniques"), 1.05, 0xEAE6DC, F::Plastic, "ABS");
    m(GT_NOOP("PTFE (Téflon)"), GT_NOOP("Polytétrafluoroéthylène"), GT_NOOP("Plastiques techniques"), 2.17, 0xF7F7F5, F::Plastic, "POM-C (Delrin)");
    m(GT_NOOP("PEEK"), GT_NOOP("Polyétheréthercétone"), GT_NOOP("Plastiques techniques"), 1.31, 0xC9B79A, F::Plastic, "POM-C (Delrin)");
    m(GT_NOOP("PET"), GT_NOOP("Polyéthylène téréphtalate"), GT_NOOP("Plastiques techniques"), 1.38, 0xF0F0EC, F::Plastic, "POM-C (Delrin)");

    // ---- Plastiques transparents et translucides
    m(GT_NOOP("PMMA (Plexiglas)"), GT_NOOP("Polyméthacrylate de méthyle"), GT_NOOP("Plastiques transparents"), 1.19, 0xDDE8EE, F::ClearPlastic, "PMMA (Plexiglas)");
    m(GT_NOOP("PMMA fumé"), GT_NOOP("PMMA teinté gris"), GT_NOOP("Plastiques transparents"), 1.19, 0x3C4248, F::ClearPlastic, "PMMA (Plexiglas)");
    m(GT_NOOP("PMMA opale (translucide)"), GT_NOOP("PMMA diffusant blanc"), GT_NOOP("Plastiques transparents"), 1.19, 0xF2F4F5, F::Translucent, "PMMA (Plexiglas)");
    m(GT_NOOP("PC (polycarbonate)"), GT_NOOP("Polycarbonate"), GT_NOOP("Plastiques transparents"), 1.20, 0xE4ECF0, F::ClearPlastic, "PMMA (Plexiglas)");
    m(GT_NOOP("PC fumé"), GT_NOOP("Polycarbonate teinté gris"), GT_NOOP("Plastiques transparents"), 1.20, 0x3A3F45, F::ClearPlastic, "PMMA (Plexiglas)");
    m(GT_NOOP("PC opale (translucide)"), GT_NOOP("Polycarbonate diffusant blanc"), GT_NOOP("Plastiques transparents"), 1.20, 0xEEF1F2, F::Translucent, "PMMA (Plexiglas)");
    m(GT_NOOP("PETG transparent (plaque)"), GT_NOOP("PET glycolisé"), GT_NOOP("Plastiques transparents"), 1.27, 0xE0EAEE, F::ClearPlastic, "PMMA (Plexiglas)");
    m(GT_NOOP("PVC cristal"), GT_NOOP("PVC-U transparent"), GT_NOOP("Plastiques transparents"), 1.35, 0xD6E2EA, F::ClearPlastic, "PMMA (Plexiglas)");
    m(GT_NOOP("PVC souple cristal"), GT_NOOP("PVC-P transparent (lanières, bâches)"), GT_NOOP("Plastiques transparents"), 1.22, 0xD9E4E8, F::ClearPlastic);
    m(GT_NOOP("PS cristal"), GT_NOOP("Polystyrène standard (GPPS)"), GT_NOOP("Plastiques transparents"), 1.05, 0xE6EDF0, F::ClearPlastic, "PMMA (Plexiglas)");
    m(GT_NOOP("SAN"), GT_NOOP("Styrène acrylonitrile"), GT_NOOP("Plastiques transparents"), 1.08, 0xE3EBE8, F::ClearPlastic, "PMMA (Plexiglas)");

    // ---- Verres
    m(GT_NOOP("Verre flotté clair"), GT_NOOP("EN 572-2 — silico-sodo-calcique"), GT_NOOP("Verres"), 2.50, 0xCFE3DC, F::Glass);
    m(GT_NOOP("Verre trempé"), GT_NOOP("EN 12150-1"), GT_NOOP("Verres"), 2.50, 0xCFE3DC, F::Glass);
    m(GT_NOOP("Verre feuilleté"), GT_NOOP("EN ISO 12543 — intercalaire PVB"), GT_NOOP("Verres"), 2.45, 0xCADFD8, F::Glass);
    m(GT_NOOP("Verre teinté gris"), GT_NOOP("EN 572-2 — teinté dans la masse"), GT_NOOP("Verres"), 2.50, 0x4A5054, F::Glass);
    m(GT_NOOP("Verre teinté vert (automobile)"), GT_NOOP("EN 572-2 — teinté dans la masse"), GT_NOOP("Verres"), 2.50, 0x7FA596, F::Glass);
    m(GT_NOOP("Verre dépoli (sablé)"), GT_NOOP("Verre flotté dépoli — translucide"), GT_NOOP("Verres"), 2.50, 0xE4EEEC, F::Translucent);
    m(GT_NOOP("Verre opale"), GT_NOOP("Verre blanc diffusant"), GT_NOOP("Verres"), 2.50, 0xF4F6F6, F::Translucent);
    m(GT_NOOP("Verre borosilicate"), GT_NOOP("ISO 3585 — type Pyrex, Borofloat"), GT_NOOP("Verres"), 2.23, 0xE2ECEC, F::Glass);
    m(GT_NOOP("Silice fondue (quartz)"), GT_NOOP("SiO₂ — verre de quartz"), GT_NOOP("Verres"), 2.20, 0xEAF1F3, F::Glass);
    m(GT_NOOP("Vitrocéramique"), GT_NOOP("Type Ceran, Neoceram"), GT_NOOP("Verres"), 2.53, 0x2A2622, F::Glass);

    // ---- Impression 3D (filaments, poudres)
    m(GT_NOOP("PLA (impression 3D)"), GT_NOOP("Acide polylactique"), GT_NOOP("Impression 3D"), 1.24, 0xE8E8E8, F::Plastic, "PLA");
    m(GT_NOOP("PETG (impression 3D)"), GT_NOOP("PET glycolisé"), GT_NOOP("Impression 3D"), 1.27, 0xDCE6EA, F::Plastic, "PETG");
    m(GT_NOOP("PETG translucide (impression 3D)"), GT_NOOP("PET glycolisé non teinté"), GT_NOOP("Impression 3D"), 1.27, 0xE3ECEF, F::Translucent, "PETG");
    m(GT_NOOP("PC translucide (impression 3D)"), GT_NOOP("Polycarbonate non teinté"), GT_NOOP("Impression 3D"), 1.20, 0xE6ECEE, F::Translucent, "PETG");
    m(GT_NOOP("ABS (impression 3D)"), GT_NOOP("Acrylonitrile butadiène styrène"), GT_NOOP("Impression 3D"), 1.04, 0xE6E2D8, F::Plastic, "ABS");
    m(GT_NOOP("ASA (impression 3D)"), GT_NOOP("Acrylonitrile styrène acrylate"), GT_NOOP("Impression 3D"), 1.07, 0xE3E1DA, F::Plastic, "ASA");
    m(GT_NOOP("TPU 95A (impression 3D)"), GT_NOOP("Polyuréthane thermoplastique"), GT_NOOP("Impression 3D"), 1.21, 0x2E3135, F::Rubber, "TPU 95A");
    m(GT_NOOP("PA12-CF (impression 3D)"), GT_NOOP("Polyamide 12 chargé fibre de carbone"), GT_NOOP("Impression 3D"), 1.15, 0x2B2D30, F::Plastic, "PA12-CF");
    m(GT_NOOP("PA12 (frittage SLS / MJF)"), GT_NOOP("Polyamide 12 en poudre"), GT_NOOP("Impression 3D"), 1.01, 0x9EA1A4, F::Plastic, "PA12-CF");
    m(GT_NOOP("Résine photopolymère standard"), GT_NOOP("Impression SLA / DLP"), GT_NOOP("Impression 3D"), 1.15, 0xBFC4C8, F::Plastic);
    m(GT_NOOP("Résine photopolymère transparente"), GT_NOOP("Impression SLA / DLP"), GT_NOOP("Impression 3D"), 1.15, 0xDCE8EC, F::ClearPlastic);

    // ---- Bois et dérivés (humidité 12 %)
    m(GT_NOOP("Hêtre"), GT_NOOP("Fagus sylvatica"), GT_NOOP("Bois et dérivés"), 0.72, 0xD9B38C, F::Wood);
    m(GT_NOOP("Chêne"), GT_NOOP("Quercus robur"), GT_NOOP("Bois et dérivés"), 0.71, 0xB88C5A, F::Wood);
    m(GT_NOOP("Contreplaqué bouleau"), GT_NOOP("Panneau multiplis"), GT_NOOP("Bois et dérivés"), 0.68, 0xE2C9A0, F::Wood);
    m(GT_NOOP("MDF"), GT_NOOP("Panneau de fibres moyenne densité"), GT_NOOP("Bois et dérivés"), 0.75, 0xB5946A, F::Wood);

    // ---- Élastomères
    m(GT_NOOP("Caoutchouc NBR 70 Shore A"), GT_NOOP("Nitrile (joints)"), GT_NOOP("Élastomères"), 1.20, 0x26282B, F::Rubber);
    m(GT_NOOP("EPDM 70 Shore A"), GT_NOOP("Éthylène-propylène-diène"), GT_NOOP("Élastomères"), 1.15, 0x2A2C2F, F::Rubber);
    m(GT_NOOP("Silicone 60 Shore A"), GT_NOOP("VMQ"), GT_NOOP("Élastomères"), 1.15, 0xD34A3C, F::Rubber);
    m(GT_NOOP("Silicone translucide 60 Shore A"), GT_NOOP("VMQ non teinté"), GT_NOOP("Élastomères"), 1.15, 0xEEF0EE, F::Translucent);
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

double finishOpacity(MaterialFinish f) {
    switch (f) {
    case MaterialFinish::Glass: return 0.28;
    case MaterialFinish::ClearPlastic: return 0.35;
    case MaterialFinish::Translucent: return 0.75;
    default: return 1;
    }
}

Surface materialSurface(const IndustrialMaterial& m, int rgb) {
    Surface s;
    s.name = m.name;
    setSurfaceColor(s, rgb >= 0 ? rgb : m.rgb);
    s.color[3] = float(finishOpacity(m.finish));
    switch (m.finish) {
    case MaterialFinish::Metal: s.metallic = 1; s.roughness = 0.35f; break;
    case MaterialFinish::Plastic: s.roughness = 0.45f; break;
    case MaterialFinish::Wood: s.roughness = 0.8f; break;
    case MaterialFinish::Rubber: s.roughness = 0.9f; break;
    case MaterialFinish::Glass: s.roughness = 0.02f; break;
    case MaterialFinish::ClearPlastic: s.roughness = 0.08f; break;
    case MaterialFinish::Translucent: s.roughness = 0.6f; break;
    }
    return s;
}

} // namespace cao::geom
