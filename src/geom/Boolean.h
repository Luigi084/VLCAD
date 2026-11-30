#pragma once
#include <TopoDS_Shape.hxx>
#include "IoResult.h"

namespace cao::geom {

enum class BoolOp { Fuse, Cut };

// Union ou soustraction (base - tool). Les faces coplanaires du résultat sont refondues.
// Échoue avec un message clair si l'opération ne produit aucun solide.
IoResult combine(const TopoDS_Shape& base, const TopoDS_Shape& tool, BoolOp op, TopoDS_Shape& out);

} // namespace cao::geom
