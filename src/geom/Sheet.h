#pragma once
// Feuille de dessin (bêta 0.7) : format ISO 216 (A4 à A0), bord, cadre et repères de centrage (ISO 5457), échelle
// normalisée (ISO 5455), cartouche (ISO 7200) avec symbole de projection européenne (ISO 5456-2).
//
// Le plan reste en unités du modèle (mm vrais) : la feuille est dessinée autour, agrandie de 1 / échelle. Un DXF se
// mesure donc en vraie grandeur ; l'export PDF ramène le tout au papier (voir print/DrawingPdf.h).
#include <string>
#include <vector>
#include "Dxf.h"
#include "Entity2D.h"

namespace cao::geom {

struct PaperFormat {
    const char* name;       // « A4 », « A3 »…
    double width, height;   // mm, orientation comprise
};

// 0 : A4 vertical, 1 : A4 horizontal, 2 : A3, 3 : A2, 4 : A1, 5 : A0 (horizontaux).
int paperCount();
const PaperFormat& paperFormat(int i);

// Échelles ISO 5455, de la plus grande à la plus petite : 10:1, 5:1, 2:1, 1:1, 1:2, 1:5, 1:10, 1:20, 1:50, 1:100.
const std::vector<double>& standardScales();
std::string scaleText(double scale);   // « 1:2 », « 2:1 », « 1:1 »

// Contenu du cartouche ; les libellés sont traduits par l'appelant.
struct TitleBlock {
    std::string title, drawingNumber, author, company, material, date, mass, sheet = "1/1";
    std::string lTitle = "Titre", lNumber = "N\xC2\xB0 de plan", lAuthor = "Dessin\xC3\xA9 par", lCompany = "Soci\xC3\xA9t\xC3\xA9",
                lMaterial = "Mat\xC3\xA9riau", lDate = "Date", lScale = "\xC3\x89" "chelle", lFormat = "Format", lMass = "Masse",
                lSheet = "Feuille";
};

constexpr double kTitleBlockWidth = 180;    // ISO 7200 : 180 mm au plus
constexpr double kTitleBlockHeight = 30;
constexpr double kFrameLeft = 20, kFrameMargin = 10;   // ISO 5457 : 20 mm à gauche (reliure), 10 mm ailleurs
constexpr const char* kFrameLayer = "CADRE";          // bord, cadre, contour du cartouche (trait fort)
constexpr const char* kTitleLayer = "CARTOUCHE";      // cases et textes du cartouche (trait fin)

// Feuille posée : format, échelle (mm papier par mm du modèle), coin bas gauche du papier en unités du modèle.
struct SheetPlacement {
    int paper = 2;
    double scale = 1;
    double x0 = 0, y0 = 0;
    double toModel(double paperMm) const { return paperMm / scale; }
    Vec2 at(double px, double py) const { return {x0 + px / scale, y0 + py / scale}; }
};

// Bornes du dessin et de ses textes (largeur des textes estimée à 0,7 × hauteur par caractère).
Bounds2D drawingBounds(const Drawing& d, const std::vector<DxfText>& texts);

// Place un dessin de bornes b (unités du modèle) sur le format « paper » à l'échelle « scale » : dans le cadre, à
// 5 mm au moins de lui, sans recouvrir le cartouche ni le bloc réservé au-dessus de lui (nomenclature :
// reservedW × reservedH mm papier, aligné à droite). Centré au-dessus du cartouche, sinon à sa gauche. Faux s'il ne
// tient pas.
bool placeOnSheet(const Bounds2D& b, int paper, double scale, double reservedW, double reservedH, SheetPlacement& out);

// Bord de la feuille (trait fin), cadre et repères de centrage (trait fort), cartouche, en unités du modèle.
void drawSheet(const SheetPlacement& s, const TitleBlock& tb, Drawing& d, std::vector<DxfText>& texts);

// Coin haut droit du cartouche (unités du modèle) : la nomenclature se pose au-dessus.
Vec2 titleBlockTopRight(const SheetPlacement& s);

} // namespace cao::geom
