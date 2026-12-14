#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <vector>
#include <TopoDS_Shape.hxx>
#include "Entity2D.h"
#include "IoResult.h"
#include "ShapeIO.h"

namespace cao::geom {

// Vues normalisées. Repère de chaque vue (x vers la droite, y vers le haut, observateur côté +z) :
//  Dessus  : x = X,  y = Y       Dessous : x = X,  y = -Y
//  Face    : x = X,  y = Z       Arrière : x = -X, y = Z
//  Gauche  : x = -Y, y = Z  (observateur à gauche, côté -X)
//  Droite  : x = Y,  y = Z  (observateur à droite, côté +X)
enum class ProjView { Top, Bottom, Front, Back, Left, Right };

enum class ProjLayout {
    Together,     // toutes les pièces dans une seule vue (masquage entre pièces)
    SideBySide,   // une vue par pièce, rangées côte à côte (un calque par pièce)
    ThreeViews,   // face + dessus + gauche, disposition européenne (ISO, 1er dièdre)
    SixViews      // les 6 côtés, disposition européenne : dessus sous la face, dessous au-dessus,
                  // gauche à droite, droite à gauche, arrière à l'extrême droite
};

struct ProjOptions {
    bool hiddenLines = false;    // arêtes cachées sur le calque « CACHE » (pointillés)
    bool tangentEdges = true;    // arêtes de raccordement (bords des congés)
    double gap = 0;              // espacement entre vues / pièces (0 : automatique)
    // Exacte : arêtes exactes d'OpenCASCADE (peut être très long sur certaines pièces complexes).
    // Rapide (exact = false) : calcul sur le maillage, puis droites, arcs et cercles reconstruits exactement
    // (les points du maillage sont sur les vraies arêtes) ; le reste devient des polylignes.
    bool exact = true;
};

// Place d'une vue sur le plan (bêta 0.6, cotation) : un point 3D P de la vue est dessiné en
// (P · X + dx, P · Y + dy), X et Y étant les axes de la vue (viewFrame : X = axe x, Y = normale × X).
struct ViewPlacement {
    ProjView view = ProjView::Front;
    int part = -1;          // pièce (indice dans la liste fournie) ; -1 : toutes les pièces de la vue
    double dx = 0, dy = 0;
    double xmin = 0, ymin = 0, xmax = 0, ymax = 0;   // emprise de la vue sur le plan
};

struct ProjReport {
    int visible = 0, hidden = 0;
    std::vector<std::string> skipped;   // pièces sans géométrie exacte (maillages STL) ignorées
    std::vector<ViewPlacement> placements;
};

constexpr const char* kHiddenLayer = "CACHE";
constexpr const char* kVisibleLayer = "CONTOUR";

// Suivi d'un calcul long : progression (appelée depuis les threads de calcul), annulation, nombre de threads.
struct ProjControl {
    std::function<void(int done, int total)> progress;
    const std::atomic_bool* cancel = nullptr;
    int threads = 0;   // 0 : tous les cœurs
};

// Projection d'une forme dans une vue (coordonnées de la vue, en mm, sans recentrage).
IoResult projectView(const TopoDS_Shape& shape, ProjView view, const ProjOptions& opt, Drawing& out,
                     const std::string& visibleLayer = kVisibleLayer, ProjReport* report = nullptr);

// Projection de plusieurs pièces selon la disposition demandée. Calcul en parallèle : une tâche par pièce
// et par vue ; chaque pièce n'est masquée que par les pièces qui la recouvrent à l'écran (résultat identique
// au calcul global, beaucoup plus rapide sur les assemblages).
IoResult projectParts(const std::vector<NamedShape>& parts, ProjView view, ProjLayout layout,
                      const ProjOptions& opt, Drawing& out, ProjReport* report = nullptr,
                      const ProjControl* control = nullptr);

// Nom de calque DXF R12 valide (A-Z, 0-9, _ et -, 31 caractères au plus).
std::string dxfLayerName(const std::string& name);

const char* viewName(ProjView view);

// Repère 3D de la vue (pour extruder une esquisse issue de la projection au bon endroit).
Frame3 viewFrame(ProjView view);

} // namespace cao::geom
