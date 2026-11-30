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

// Écrit un DXF ASCII (format R12, très largement compatible : AutoCAD, ZWCAD, LibreCAD...).
IoResult writeDxf(const std::string& path, const Drawing& drawing);

// Lit un DXF ASCII : LINE, CIRCLE, ARC, LWPOLYLINE, POLYLINE (2D). Le reste est signalé dans le rapport.
IoResult readDxf(const std::string& path, Drawing& out, DxfReport& report);

} // namespace cao::geom
