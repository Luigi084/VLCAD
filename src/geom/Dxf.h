#pragma once
#include <map>
#include <string>
#include "Entity2D.h"
#include "IoResult.h"

namespace cao::geom {

struct DxfReport {
    int imported = 0;
    std::map<std::string, int> skipped;   // type d'entité DXF non prise en charge -> nombre
};

// Texte d'un plan DXF (entité TEXT, bêta 0.4) : point d'insertion en bas à gauche, hauteur en mm.
struct DxfText {
    double x = 0, y = 0, height = 3.5;
    std::string text;              // UTF-8 ; les caractères non ASCII sont écrits en « barre oblique inverse U+XXXX » (lu par AutoCAD, ZWCAD, LibreCAD)
    std::string layer = "TEXTE";
    double rotation = 0;           // degrés (bêta 0.6 : cotes verticales)
    int halign = 0;                // 0 : (x, y) = début de la ligne de base ; 1 : milieu ; 2 : fin
};

// Écrit un DXF ASCII (format R12, très largement compatible : AutoCAD, ZWCAD, LibreCAD...).
IoResult writeDxf(const std::string& path, const Drawing& drawing, const std::vector<DxfText>& texts = {});
// Texte DXF d'une chaîne UTF-8 : ASCII tel quel, le reste en « barre oblique inverse U+XXXX ».
std::string dxfEscape(const std::string& utf8);

// Lit un DXF ASCII : LINE, CIRCLE, ARC, LWPOLYLINE, POLYLINE (2D). Le reste est signalé dans le rapport.
IoResult readDxf(const std::string& path, Drawing& out, DxfReport& report);

} // namespace cao::geom
