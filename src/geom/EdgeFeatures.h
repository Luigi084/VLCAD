#pragma once
#include <string>
#include <vector>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Shape.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include "IoResult.h"

namespace cao::geom {

// Congés et chanfreins sur arêtes (fonctions 3D).
//
// Dans l'historique, une arête est désignée par une signature (EdgeRef) retrouvée dans la pièce recalculée :
//  1. même milieu et même longueur : arête inchangée ;
//  2. sinon, parmi les arêtes de même type (droite, cercle…), de même direction (droite) ou de même axe (cercle)
//     et bordées par des faces planes de mêmes normales : la seule candidate, ou la plus proche si elle l'est
//     nettement (la suivante au moins 1,5 fois plus loin) — arête allongée, raccourcie ou déplacée par une
//     modification en amont (boîte élargie, épaisseur changée…) ;
//  3. sinon le recalcul s'arrête sur la fonction avec un message clair, au lieu d'arrondir une autre arête.

struct EdgeRef {
    gp_Pnt mid;          // point au milieu (paramètre médian) de l'arête
    double length = 0;   // longueur
    int type = 0;        // 0 : autre courbe, 1 : droite, 2 : cercle (ou arc)
    gp_Dir dir;          // droite : direction ; cercle : axe (signe sans importance)
    // Normales extérieures des faces planes qui bordent l'arête (au plus 2) ; une face courbe n'en donne pas.
    int planarFaces = 0;
    gp_Dir n1, n2;
    bool hasSignature = false;   // faux : référence d'un ancien projet (milieu + longueur seulement)
};

// Signature d'une arête de « shape » (faces voisines prises dans shape).
EdgeRef edgeRef(const TopoDS_Edge& e, const TopoDS_Shape& shape);
EdgeRef edgeRef(const TopoDS_Edge& e);   // sans faces voisines (milieu, longueur, type, direction)
// Retrouve chaque référence dans la forme (tolérance relative à la taille de la pièce). missing : nombre
// d'arêtes introuvables (0 si tout est retrouvé).
std::vector<TopoDS_Edge> findEdges(const TopoDS_Shape& shape, const std::vector<EdgeRef>& refs, int* missing = nullptr);

// Toutes les arêtes d'une face (sans doublon, arêtes de couture exclues).
std::vector<TopoDS_Edge> faceEdges(const TopoDS_Shape& face);

// Congé de rayon r / chanfrein de distance d sur les arêtes (pièces exactes : STEP, VLCAD ; pas les maillages).
IoResult filletEdges(const TopoDS_Shape& shape, const std::vector<TopoDS_Edge>& edges, double radius, TopoDS_Shape& out);
IoResult chamferEdges(const TopoDS_Shape& shape, const std::vector<TopoDS_Edge>& edges, double distance, TopoDS_Shape& out);

} // namespace cao::geom
