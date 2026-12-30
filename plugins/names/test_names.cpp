// Traduction des noms : vocabulaire réel (Forza, CAO, Blender), accords, positions, stabilité.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "Dictionary.h"
#include "Names.h"

using names::translate;

static void same(const std::string& language, const std::vector<std::pair<std::string, std::string>>& cases) {
    std::vector<std::string> in{"wheelLF"};   // une voiture
    for (const auto& c : cases) in.push_back(c.first);
    const std::vector<std::string> out = translate(in, language), again = translate(out, language);
    for (size_t i = 0; i < cases.size(); ++i)
        if (out[i + 1] != cases[i].second || again[i + 1] != out[i + 1]) {
            std::printf("ECHEC %s : %s -> « %s » puis « %s », attendu « %s »\n", language.c_str(), cases[i].first.c_str(), out[i + 1].c_str(), again[i + 1].c_str(), cases[i].second.c_str());
            std::exit(1);
        }
}

int main() {
    same("fr", {{"wingMirrorR_a", "Rétroviseur droit"}, {"bumperR_a", "Pare-chocs arrière"}, {"bumperFBadge_b", "Logo (pare-chocs avant) (b)"},
                {"glassRRInt_a", "Vitre arrière droite intérieure"}, {"HON_caliperLF_005", "Étrier de frein avant gauche HON 005"},
                {"bumperfbadge_a", "Logo (pare-chocs avant)"}, {"wing_race", "Aileron (course)"}, {"HON_CivicTypeR_07", "HON_CivicTypeR_07"},
                {"bolt M8x20", "Boulon M8x20"}, {"Vis M6 (2)", "Vis M6 (2)"}, {"Cube.001", "Cube.001"}, {"body_a", "Carrosserie"},
                {"wingMirrorSideMarkerL_a", "Répétiteur gauche (rétroviseur)"}, {"", ""}, {"()", "()"}, {"_", "_"}, {"\xFF\xC3", "\xFF\xC3"}});
    same("en", {{"wingMirrorR_a", "Right wing mirror"}, {"doorHandleLF_a", "Front left door handle"}, {"Étrier de frein avant gauche", "Front left brake caliper"}});
    same("de", {{"wheelRR", "Rad hinten rechts"}, {"bumperFBadge_a", "Emblem (Stoßfänger vorne)"}});
    same("es", {{"doorHandleLF_a", "Tirador de puerta delantero izquierdo"}, {"wheels rear", "Ruedas traseras"}, {"glassRF_a", "Cristal delantero derecho"}});
    same("it", {{"wheelRF", "Ruota anteriore destra"}, {"wing_race", "Alettone (corsa)"}});
    if (translate({"Body"}, "fr")[0] != "Corps") { std::puts("ECHEC : Body hors d'une voiture"); return 1; }
    // Dictionnaire complet : chaque ligne a ses six colonnes et un genre là où la langue accorde.
    for (size_t i = 0; i < names::kDictionarySize; ++i) {
        const std::string line = names::kDictionary[i];
        if (std::count(line.begin(), line.end(), '|') != 5 || std::count(line.begin(), line.end(), '/') != 3) {
            std::printf("ECHEC : ligne « %s »\n", line.c_str());
            return 1;
        }
    }
    std::puts("OK");
    return 0;
}
