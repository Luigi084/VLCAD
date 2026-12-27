#pragma once
// Nomenclature (bêta 0.4) : liste des pièces du document, pièces identiques regroupées, quantités, matériaux,
// masses, encombrements ; export CSV et tableau pour le plan DXF.
#include <functional>
#include <string>
#include <vector>
#include "Entity2D.h"
#include "IoResult.h"

namespace cao::geom {

struct Part;

struct BomLine {
    int item = 0;                    // repère (1, 2, 3…)
    std::string name;                // désignation : nom de la première pièce du groupe
    std::vector<int> parts;          // indices des pièces regroupées (ordre du document)
    std::vector<std::string> names;  // leurs noms
    int quantity = 0;
    std::string material;            // libellé du matériau, vide si non défini
    double unitVolume = -1;          // mm³, -1 : pas de volume (maillage ouvert, surface)
    double unitMass = -1;            // kg, -1 : inconnue (sans matériau ou sans volume)
    double size[3] = {0, 0, 0};      // encombrement : boîte orientée minimale, côtés du plus grand au plus petit (mm)
    // bêta 0.10, nomenclature par sous-ensemble : repère hiérarchique (« 2.1 »), profondeur, ligne de sous-ensemble.
    // Les lignes d'un sous-ensemble suivent la sienne ; leurs quantités sont par exemplaire du sous-ensemble.
    std::string label;
    int depth = 0;
    bool assembly = false;
};

struct BomOptions {
    bool groupIdentical = true;   // regrouper les pièces de même géométrie (volume, aire, moments principaux) et
                                  // de même matériau, quelle que soit leur position ou leur orientation
    bool includeHidden = true;    // pièces masquées comprises
};

// Masse volumique (g/cm³, 0 si inconnue) et libellé du matériau d'une pièce.
using DensityFn = std::function<double(int partIndex, std::string& label)>;

std::vector<BomLine> buildBom(const std::vector<Part>& parts, const DensityFn& density, const BomOptions& opt = {});

// Nomenclature par sous-ensemble (indentée, comme SolidWorks) : à chaque niveau, les pièces (regroupées comme
// buildBom) puis les sous-ensembles (Part::assembly), chacun suivi de son contenu. Deux sous-ensembles de même nom au
// numéro près (« Roue (1) », « Roue (2) ») et de même contenu ne font qu'une ligne, de quantité 2 (si
// groupIdentical). Masse d'un sous-ensemble : celle de son contenu, inconnue si une pièce l'est.
std::vector<BomLine> buildIndentedBom(const std::vector<Part>& parts, const DensityFn& density, const BomOptions& opt = {});

// Totaux : nombre de pièces, masse des lignes connues (kg), lignes de masse inconnue (lignes de sous-ensemble non
// comptées ; quantités multipliées par celles des sous-ensembles qui les contiennent).
struct BomTotals {
    int pieces = 0;
    double mass = 0;
    int unknownMass = 0;
};
BomTotals bomTotals(const std::vector<BomLine>& lines);

// Texte CSV (UTF-8 avec BOM pour Excel) : séparateur « sep », virgule décimale si decimalComma ; en-têtes fournis
// (traduits par l'appelant) : Repère, Désignation, Quantité, Matériau, Masse unitaire (kg), Masse totale (kg),
// Encombrement (mm), Pièces.
std::string bomCsv(const std::vector<BomLine>& lines, const std::vector<std::string>& headers, char sep, bool decimalComma);

// Tableau pour le plan : lignes du cadre (calque NOMENCLATURE) et textes, coin inférieur droit en (right, bottom),
// hauteur de texte « textHeight » mm. Colonnes : repère, quantité, désignation, matériau, masse unitaire (kg) ;
// « headers » donne leurs 5 titres. Comme ISO 7573 au-dessus d'un cartouche : en-tête en bas, repères vers le haut.
struct TableText {
    double x = 0, y = 0;     // point d'insertion (bas gauche du texte)
    double height = 3.5;
    std::string text;
};
// headerTop (bêta 0.16, feuille de nomenclature) : en-tête en haut, repères de haut en bas.
void bomTable(const std::vector<BomLine>& lines, const std::vector<std::string>& headers, double right, double bottom,
              double textHeight, Drawing& frame, std::vector<TableText>& texts, bool headerTop = false);

} // namespace cao::geom
