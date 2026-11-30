#pragma once
#include <string>
#include <TopoDS_Shape.hxx>

namespace cao::geom {

// Géométrie exacte (B-Rep) <-> octets, format binaire OpenCASCADE version 4 (lisible par OCCT 7.6 à 8.x).
// Le maillage d'affichage est inclus (réouverture sans remaillage) ; la géométrie partagée entre plusieurs
// instances reste partagée.
std::string shapeToBytes(const TopoDS_Shape& shape);
bool shapeFromBytes(const std::string& bytes, TopoDS_Shape& out, std::string* error = nullptr);

} // namespace cao::geom
