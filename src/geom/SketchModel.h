#pragma once
#include <optional>
#include <string>
#include <vector>
#include "Entity2D.h"

namespace cao::geom {

enum class SnapKind { None, Endpoint, Midpoint, Center, Grid };

struct SnapResult {
    Vec2 point;
    SnapKind kind = SnapKind::None;
};

// Vrai si deux entités décrivent la même géométrie (à la tolérance près), sens de parcours ignoré.
bool sameGeometry(const Entity2D& a, const Entity2D& b, double tolerance = 1e-6);

// Distance d'un point à une entité (mm) : sert à la sélection à la souris.
double distanceToEntity(const Entity2D& e, const Vec2& p);

// Arc de cercle passant par s (départ), m (point intermédiaire) et e (arrivée). Vide si les points sont alignés.
std::optional<Entity2D> arcFromThreePoints(const Vec2& s, const Vec2& m, const Vec2& e);

// Quatre lignes formant un rectangle aligné sur les axes, de coins opposés a et b.
std::vector<Entity2D> rectangleLines(const Vec2& a, const Vec2& b, const std::string& layer = "CONTOUR");

// Contenu d'une esquisse avec historique d'annulation (instantanés).
class SketchModel {
public:
    const Drawing& drawing() const { return m_current; }

    void setDrawing(Drawing d);                          // remplace le contenu et efface l'historique
    void apply(Drawing d);                               // remplace le contenu (une étape d'annulation)
    void append(const std::vector<Entity2D>& entities);  // une seule étape d'annulation
    void removeAt(size_t index);
    void clear();

    bool canUndo() const { return !m_undo.empty(); }
    bool canRedo() const { return !m_redo.empty(); }
    bool undo();
    bool redo();

    int hitTest(const Vec2& p, double tolerance) const;                   // indice de l'entité la plus proche, -1 sinon
    std::optional<SnapResult> snap(const Vec2& p, double tolerance) const; // extrémités, centres, milieux

private:
    void checkpoint();

    Drawing m_current;
    std::vector<Drawing> m_undo, m_redo;
};

} // namespace cao::geom
