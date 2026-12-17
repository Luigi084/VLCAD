#pragma once
// Plan en PDF vectoriel (bêta 0.7) : une page au format de la feuille, à l'échelle du cartouche, prête à imprimer
// à 100 %. Épaisseurs ISO 128 : trait fort 0,5 mm (contours, cadre 0,7 mm), trait fin 0,25 mm (cotes, axes, filets,
// arêtes cachées, cases du cartouche) ; arêtes cachées en traits interrompus, axes en traits mixtes ; tout en noir.
#include <string>
#include <vector>
#include "geom/Dxf.h"
#include "geom/Entity2D.h"
#include "geom/IoResult.h"
#include "geom/Sheet.h"

class QPainter;
class QPaintDevice;
class QTransform;

namespace cao::print {

// Dessin d'un plan avec un QPainter (PDF, écran) : toDevice = unités du plan -> appareil ; toModel = unités du plan par
// mm papier (épaisseurs ISO à taille papier) ; metrics : appareil des mesures de police (bêta 0.11, éditeur de plan).
void paintDrawing(QPainter& p, const geom::Drawing& d, const std::vector<geom::DxfText>& texts, const QTransform& toDevice,
                  double toModel, QPaintDevice* metrics);

// Bêta 0.10 : plan de plusieurs feuilles, une page par feuille, chacune à son format.
struct DrawingPage {
    geom::Drawing drawing;
    std::vector<geom::DxfText> texts;
    geom::SheetPlacement sheet;
};
geom::IoResult writeDrawingPdf(const std::string& path, const std::vector<DrawingPage>& pages, const std::string& title);

// d et texts en unités du modèle ; s donne le format et la correspondance papier. title : titre du document PDF.
// Il faut une QGuiApplication (polices).
geom::IoResult writeDrawingPdf(const std::string& path, const geom::Drawing& d, const std::vector<geom::DxfText>& texts,
                               const geom::SheetPlacement& s, const std::string& title);

} // namespace cao::print
