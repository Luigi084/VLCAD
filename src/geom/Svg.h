#pragma once
#include <string>
#include "Entity2D.h"
#include "IoResult.h"

namespace cao::geom {

// Import SVG -> esquisse 2D (logos, découpes...). Sans dépendance Qt.
// Pris en charge : path (toutes commandes, absolues/relatives, arcs), rect (coins arrondis), circle, ellipse,
// line, polyline, polygon, g, use, svg imbriqués, transform (matrix, translate, scale, rotate, skewX/Y),
// viewBox et unités (mm, cm, in, pt, pc, px à 96 ppp). Ignorés : text (à convertir en tracés), image,
// defs/clipPath/mask/symbol non référencés, éléments masqués (display:none, visibility:hidden).
// Les courbes de Bézier et arcs elliptiques deviennent des polylignes de segments et d'arcs (tolérance en mm) ;
// les cercles non déformés restent des cercles exacts. Y est inversé (vers le haut, comme en CAO).

struct SvgOptions {
    double targetWidth = 0;     // largeur voulue en mm (hauteur proportionnelle) ; 0 = taille du fichier
    bool center = true;         // centre le dessin sur l'origine ; sinon coin bas-gauche en (0,0)
    double tolerance = 0.01;    // écart maximal courbe / polyligne, en mm (dans la taille finale)
    std::string layer = "0";
    bool fitArcs = true;        // reconstruit des arcs (polylignes à bulges) : moins de faces, courbes lisses
};

struct SvgInfo {
    double width = 0, height = 0;   // taille du dessin importé (mm), après mise à l'échelle
    double naturalWidth = 0;        // largeur du dessin à la taille du fichier (mm)
    double naturalHeight = 0;
    int shapes = 0;                 // éléments graphiques importés
    int contours = 0;               // contours produits (polylignes + cercles)
    int closedContours = 0;
    int skippedText = 0;
    int skippedImages = 0;
};

IoResult readSvgString(const std::string& svgText, const SvgOptions& options, Drawing& out, SvgInfo* info = nullptr);

} // namespace cao::geom
