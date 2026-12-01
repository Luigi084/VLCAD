#pragma once
#include <vector>
#include <TopoDS_Shape.hxx>

namespace cao::geom {

// Couleurs des pièces : une couleur par « objet », la même pour toutes les occurrences d'un objet identique
// (vis répétées d'un assemblage STEP, pièces dupliquées, STL identiques…).
//
// Deux pièces sont identiques si elles partagent la même géométrie OpenCASCADE (instances STEP d'une même pièce,
// placées à des endroits différents), ou à défaut si elles ont la même topologie (faces, arêtes, sommets),
// la même surface et le même volume (écart relatif < 1e-6 ; maillages : même nombre de triangles et écart < 1e-4,
// les coordonnées en simple précision des STL / 3MF déplacés ou tournés variant de quelques 1e-5) : critères
// indépendants de la position et de l'orientation.

// Couleur RVB 0xRRGGBB ; kNoColor : couleur par défaut de VLCAD.
constexpr int kNoColor = -1;

struct ShapeSignature {
    const void* tshape = nullptr;   // géométrie partagée (sans placement)
    int faces = 0, edges = 0, vertices = 0;
    double area = 0, volume = 0;
    int triangles = 0;              // maillages (STL, OBJ, 3MF) : nombre de triangles, doit être égal
    bool mesh = false;              // uniquement des faces de maillage : tolérance 1e-4 (coordonnées en float)
};

ShapeSignature shapeSignature(const TopoDS_Shape& s);
// Signatures d'un ensemble de pièces : surface et volume ne sont calculés que pour les pièces qui ont la même
// topologie qu'une pièce de géométrie différente (sinon inutile : elles ne peuvent être identiques qu'entre instances).
std::vector<ShapeSignature> shapeSignatures(const std::vector<TopoDS_Shape>& shapes);
bool identical(const ShapeSignature& a, const ShapeSignature& b);

// Numéro de groupe par pièce : même numéro = pièces identiques (groupes numérotés dans l'ordre d'apparition).
std::vector<int> identicalGroups(const std::vector<ShapeSignature>& sigs);

// i-ème couleur de la palette (couleurs distinctes et lisibles sur fond sombre comme clair).
int paletteColor(int i);

// Couleurs automatiques : chaque pièce sans couleur prend celle d'une pièce identique déjà colorée,
// sinon une couleur de la palette pas encore utilisée dans le document (puis on recommence la palette).
// colors : couleur actuelle de chaque pièce (modifié). Retourne le nombre de pièces colorées.
// mayChange (facultatif) : seules les pièces marquées peuvent recevoir une couleur (les autres gardent la leur,
// y compris la couleur par défaut).
int autoColor(const std::vector<ShapeSignature>& sigs, std::vector<int>& colors, const std::vector<bool>* mayChange = nullptr);

} // namespace cao::geom
