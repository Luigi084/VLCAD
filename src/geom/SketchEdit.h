#pragma once
#include <optional>
#include <string>
#include <vector>
#include "Entity2D.h"
#include "IoResult.h"

namespace cao::geom {

// Modification des entités d'une esquisse après coup. Lorsqu'une extrémité bouge, les entités qui y
// étaient raccordées suivent : extrémité de ligne et sommet de polyligne déplacés, arc recalculé en
// gardant son autre extrémité et son angle d'ouverture. Le contour reste ainsi fermé.

double lineLength(const Entity2D& line);
double lineAngleDeg(const Entity2D& line);           // direction départ -> arrivée, dans [0, 360)
double arcSweepDeg(const Entity2D& arc);             // ouverture anti-horaire, dans (0, 360]
Vec2 arcStart(const Entity2D& arc);
Vec2 arcEnd(const Entity2D& arc);

// Arc anti-horaire de p vers q d'ouverture sweepDeg (0 < sweep < 360).
std::optional<Entity2D> arcFromEndpointsSweep(const Vec2& p, const Vec2& q, double sweepDeg);

// Déplace le point « from » vers « to » pour toutes les entités raccordées (sauf celles exclues).
void moveConnected(Drawing& d, const Vec2& from, const Vec2& to, const std::vector<size_t>& exclude = {},
                   double tolerance = 1e-6);

enum class FixedEnd { Start, End };

IoResult setLineLength(Drawing& d, size_t i, double length, FixedEnd fixed = FixedEnd::Start);
IoResult setLineAngle(Drawing& d, size_t i, double angleDeg, FixedEnd fixed = FixedEnd::Start);
IoResult setLinePoints(Drawing& d, size_t i, const Vec2& a, const Vec2& b);
IoResult setCircle(Drawing& d, size_t i, const Vec2& center, double radius);
// Arc : centre, rayon et angles ; les entités raccordées aux anciennes extrémités suivent.
IoResult setArc(Drawing& d, size_t i, const Vec2& center, double radius, double startDeg, double endDeg);
// Arc : nouveau rayon en gardant les deux extrémités (le bombé change), côté et grand / petit arc conservés.
IoResult setArcRadiusKeepEnds(Drawing& d, size_t i, double radius);

// Angle intérieur (0 à 180°) entre deux lignes qui partagent une extrémité ; vide sinon.
std::optional<double> angleBetweenLines(const Drawing& d, size_t i, size_t j, Vec2* vertex = nullptr);
// Fixe l'angle entre deux lignes raccordées : la ligne j tourne autour du sommet commun.
IoResult setAngleBetweenLines(Drawing& d, size_t i, size_t j, double angleDeg);

// ---------- Congés et chanfreins entre deux lignes raccordées ----------
// Les deux lignes sont raccourcies jusqu'aux points de tangence et un arc tangent est inséré.
// arcIndex reçoit l'indice de l'arc créé. Échoue si le rayon est trop grand pour les lignes.
IoResult filletLines(Drawing& d, size_t i, size_t j, double radius, int* arcIndex = nullptr);
// Congé au coin le plus proche du point p (sommet commun à exactement deux lignes, à « tol » près).
IoResult filletAtCorner(Drawing& d, const Vec2& p, double tol, double radius, int* arcIndex = nullptr);
// Vrai si l'arc est un congé : chaque extrémité touche une ligne qui lui est tangente.
bool isFillet(const Drawing& d, size_t arc, size_t* lineA = nullptr, size_t* lineB = nullptr);
// Nouveau rayon d'un congé, tangence conservée (les lignes s'allongent ou raccourcissent).
// Rayon 0 : le congé est supprimé et le coin vif rétabli.
IoResult setFilletRadius(Drawing& d, size_t arc, double radius);
// Chanfrein symétrique : les deux lignes sont raccourcies de « distance » et reliées par une ligne.
IoResult chamferAtCorner(Drawing& d, const Vec2& p, double tol, double distance);

// Remplace une polyligne par des lignes et des arcs (bulges), pour pouvoir les modifier une à une.
IoResult explodePolyline(Drawing& d, size_t i);

// ---------- Symétrie d'esquisse (alpha 0.36) ----------
// Symétrique d'un point par rapport à la droite (a, b).
Vec2 reflectPoint(const Vec2& p, const Vec2& a, const Vec2& b);
// Copies symétriques des entités « selection » (indices) par rapport à la ligne « axis », qui devient une ligne de
// construction. Les copies des lignes, cercles et arcs restent liées aux originaux (contraintes « Symétrique »,
// « Égale » pour les rayons ; un point déjà sur l'axe y reste) : modifier l'original déplace la copie. Les entités
// posées sur l'axe ne sont pas copiées. Si l'esquisse ne se résout plus, d n'est pas modifié.
struct MirrorReport {
    std::vector<int> added;    // indices des copies
    int linked = 0;            // copies liées par des contraintes
    int onAxis = 0;            // entités sur l'axe, non copiées
    bool axisConverted = false;
};
IoResult mirrorEntities(Drawing& d, const std::vector<size_t>& selection, size_t axis, MirrorReport* report = nullptr);

// Cotes à afficher sur l'esquisse.
struct SketchDimLabel {
    enum class Kind { Length, Diameter, Radius, Angle } kind = Kind::Length;
    Vec2 anchor;               // position du texte
    std::string text;          // « 25.00 », « Ø 10.00 », « R 3.00 », « 90.0° »
    int entity = -1;           // entité concernée (première ligne pour un angle)
    // Angle : sommet, rayon d'affichage et angles de départ / d'arrivée de l'arc de cote (degrés)
    Vec2 vertex;
    double arcRadius = 0, fromDeg = 0, toDeg = 0;
    // Longueur : segment coté (pour un tracé éventuel)
    Vec2 p1, p2;
};
// Longueurs des lignes, Ø des cercles, rayons des arcs, angles entre deux lignes raccordées.
// textOffset : décalage du texte en mm (dépend du zoom).
std::vector<SketchDimLabel> sketchDimensions(const Drawing& d, double textOffset);

} // namespace cao::geom
