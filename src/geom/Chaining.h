#pragma once
#include <vector>
#include "Entity2D.h"

namespace cao::geom {

// Tronçon de contour : segment de droite (p -> q) ou arc de cercle passant par p, m (milieu), q.
struct Piece {
    bool arc = false;
    Vec2 p, m, q;
};

struct Chain {
    std::vector<Piece> pieces;   // orientés bout à bout (q d'une pièce == p de la suivante)
    bool closed = false;
};

// Décompose le dessin en tronçons. Les cercles complets sont renvoyés à part.
std::vector<Piece> piecesFromDrawing(const Drawing& d, std::vector<Entity2D>& circles);

// Assemble les tronçons en chaînes en tolérant un écart tol (mm) entre extrémités.
std::vector<Chain> chainPieces(std::vector<Piece> pieces, double tol);

} // namespace cao::geom
