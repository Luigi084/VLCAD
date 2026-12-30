#pragma once
#include <optional>
#include <string>
#include <vector>
#include <QWidget>
#include <QImage>

#include <AIS_InteractiveContext.hxx>
#include <AIS_Shape.hxx>
#include <PrsDim_Dimension.hxx>
#include <TopoDS_Face.hxx>
#include <SelectMgr_EntityOwner.hxx>
#include <TopoDS_Shape.hxx>
#include <V3d_View.hxx>
#include <V3d_Viewer.hxx>
#include <gp_Pnt.hxx>
#include <gp_Dir.hxx>
#include <TopoDS_Edge.hxx>
#include <functional>
#include <AIS_Manipulator.hxx>
#include <AIS_TextLabel.hxx>
#include <Graphic3d_ClipPlane.hxx>
#include <Graphic3d_ShaderProgram.hxx>
#include <gp_Pln.hxx>

#include "geom/Document.h"
#include "geom/Measure.h"

namespace cao::ui {

// Vue 3D OpenCASCADE intégrée dans un widget Qt (Windows : WNT_Window, Linux : X11 / XWayland).
// Navigation par défaut (style SolidWorks) : molette = zoom, bouton milieu = rotation,
// Maj + bouton milieu = panoramique, clic gauche = sélection.
class OcctViewport : public QWidget {
    Q_OBJECT
public:
    enum class StdView { Front, Top, Right, Iso, Back, Bottom, Left };
    // Style d'affichage des pièces (comme SolidWorks) : ombré avec ou sans arêtes, lignes cachées supprimées
    // ou visibles en pointillés, filaire (toutes les arêtes).
    enum class DisplayStyle { ShadedEdges, Shaded, HiddenRemoved, HiddenVisible, Wireframe };
    // Ce que sélectionne un clic gauche.
    enum class PickMode {
        Part,      // pièce entière
        Face,      // une face (esquisse sur face, contour DXF, trou)
        Measure,   // sommets, arêtes et faces, jusqu'à deux éléments (mesure)
        Points     // distance entre deux points : sommets ou points cliqués sur faces et arêtes
    };

    // Point choisi en mode « distance entre 2 points ».
    struct PointPick {
        gp_Pnt point;          // coordonnées réelles (mm)
        std::string kind;      // « sommet », « point sur une arête », « point sur une face »
        int part = -1;
    };

    // Élément choisi en mode mesure.
    struct Picked {
        TopoDS_Shape shape;   // sommet, arête ou face
        int part = -1;        // index de la pièce
        gp_Pnt point;         // point cliqué
    };

    explicit OcctViewport(QWidget* parent = nullptr);

    // surfaces : matières d'un maillage importé, une par face (vide : aucune)
    int addShape(const TopoDS_Shape& shape, const std::vector<geom::Surface>& surfaces = {});   // renvoie l'index de la forme affichée
    void setParts(const std::vector<geom::Part>& parts);   // réaffiche tout le document (mêmes index)
    void setShapeColor(int index, int rgb);   // 0xRRGGBB, -1 : couleur par défaut
    // Couleur et aspect (finish : -1 standard, sinon geom::MaterialFinish) : aspect du matériau de la pièce.
    void setShapeLook(int index, int rgb, int finish);
    void setShapeVisible(int index, bool on);
    void clear();
    void select(int index);                    // -1 pour tout désélectionner
    void selectMany(const std::vector<int>& indices);   // plusieurs pièces en surbrillance (sélection de l'arbre)
    void setStdView(StdView view);
    void setDisplayStyle(DisplayStyle style);
    DisplayStyle displayStyle() const { return m_style; }
    // Analyse des surfaces (alpha 0.36), affichage seulement : zébrures (reflets d'un environnement rayé : bandes
    // continues = surfaces tangentes, cassées = arête vive) ou carte de courbure (couleur selon le plus petit rayon
    // local, échelle en bas à droite).
    enum class SurfaceAnalysis { None, Zebra, Curvature };
    void setSurfaceAnalysis(SurfaceAnalysis analysis);
    SurfaceAnalysis surfaceAnalysis() const { return m_analysis; }
    int curvatureMeshFaces() const { return m_curvatureMeshFaces; }   // faces sans surface exacte (STL) : courbure inconnue
    // Interférences (alpha 0.37) : volumes communs affichés en rouge, pièces en transparence. Liste vide : retrait.
    // Retirés d'eux-mêmes (signal interferencesCleared) dès que les pièces changent.
    void setInterferences(const std::vector<TopoDS_Shape>& volumes);
    void focusInterference(int index);   // volume mis en avant et cadré ; -1 : tous, vue ajustée
    bool hasInterferences() const { return !m_interferenceAis.empty(); }
    void setPerspective(bool on);              // faux : projection parallèle (isométrique / orthogonale)
    bool perspective() const { return m_perspective; }
    // Fond : dégradé vertical (haut → bas) ou couleur unie (couleur du haut). Couleurs 0xRRGGBB.
    void setBackground(int topRgb, int bottomRgb, bool gradient);

    // Vue en coupe : la matière située du côté de la normale du plan est masquée, la coupe est remplie (bouchage)
    // d'une couleur unie. Un seul plan ; affichage seulement, le document n'est pas modifié.
    void setSection(const gp_Pln& plane);
    void clearSection();
    bool hasSection() const { return !m_clip.IsNull(); }
    // Boîte des pièces visibles (repère du document) ; faux si rien n'est visible.
    bool visibleBounds(double& x0, double& y0, double& z0, double& x1, double& y1, double& z1) const;
    void fitAll();
    void replaceShape(int index, const TopoDS_Shape& shape);   // remplace une pièce affichée (même index)

    void setPickMode(PickMode mode);
    PickMode pickMode() const { return m_mode; }
    void setFaceSelection(bool on) { setPickMode(on ? PickMode::Face : PickMode::Part); }
    TopoDS_Face selectedFace() const { return m_pickedFace; }   // nulle si aucune face choisie

    // Ce qui était sous le curseur au dernier clic droit, quel que soit le mode de sélection :
    // pièce, face (retrouvée aussi en sélection de pièces) et point touché (repère du document).
    struct ContextPick {
        int part = -1;
        TopoDS_Face face;
        TopoDS_Edge edge;          // arête de cette face à moins de ~8 pixels du point cliqué (sinon nulle)
        gp_Pnt point;
        bool hasPoint = false;
    };
    // Infobulle de mesure au survol (mode Mesure) : longueur, diamètre, aire, courbure de l'élément sous le curseur.
    void setHoverMeasure(bool on) { m_hoverMeasure = on; if (!on) hideHoverInfo(); }
    const ContextPick& contextPick() const { return m_ctxPick; }
    // Oriente la vue pour regarder dans la direction -eyeDir (la face de normale eyeDir est vue de face).
    void lookAlong(const gp_Dir& eyeDir);
    gp_Dir eyeDirection() const;
    // Image de la vue telle qu'affichée (orientation, coupe, style), rendue à la taille demandée ; nulle si échec.
    QImage renderImage(int width, int height);
    QSize viewPixelSize() const;               // de la cible vers l'œil (repère du document)

    // Plans de référence XY / XZ / YZ et origine (trièdre), taille adaptée aux pièces.
    void setShowPlanes(bool on);
    bool showPlanes() const { return m_showPlanes; }
    // Choix du support d'une nouvelle esquisse : le prochain clic sur un plan de référence ou une face plane
    // émet sketchSupportPicked ; Échap ou clic droit annule. Plans affichés le temps du choix.
    void beginSketchSupportPick();
    void endSketchSupportPick();
    bool pickingSketchSupport() const { return m_supportPick; }
    int pickedIndex() const { return m_pickedIndex; }            // pièce à laquelle appartient la face choisie

    // Plans de référence du document : carrés ambrés avec leur nom, cliquables pour une esquisse (support d'esquisse)
    // ou pour construire un autre plan. Les plans masqués ne sont pas affichés.
    void setRefPlanes(const std::vector<geom::RefPlane>& planes);
    // Axes (traits mixtes ambrés) et points (étoiles) de référence, avec leur nom.
    void setRefAxesPoints(const std::vector<geom::RefAxis>& axes, const std::vector<geom::RefPoint>& points);
    // Désignation des références d'une construction (plan de référence) : une étape par clic. Point : sommet, ou
    // point cliqué sur une arête / une face ; Edge : arête ; Plane : face plane, plan Face / Dessus / Droite ou plan de
    // référence. AxisSource : arête droite ou circulaire, face de révolution ou axe de référence ; Face : face
    // quelconque. Un axe de référence vaut une arête droite, un point de référence vaut un point.
    // Échap ou clic droit : abandon. Les plans sont affichés et cliquables le temps de la désignation.
    enum class RefKind { Point, Edge, Plane, AxisSource, Face, Element };   // Element : face, arête ou sommet d'une pièce
    struct RefPick {
        RefKind kind = RefKind::Point;
        gp_Pnt point;              // point cliqué (sommet exact pour un sommet)
        TopoDS_Edge edge;          // arête (Edge, AxisSource) ; pour un axe de référence : un segment de l'axe
        TopoDS_Face face;          // face (Face, AxisSource sur une face de révolution)
        TopoDS_Shape element;      // Element : face, arête ou sommet choisi
        geom::Frame3 plane;        // plan (kind == Plane), normale vers l'extérieur pour une face de pièce
        QString label;             // « plan Dessus », « Plan 1 » ; vide pour un élément de pièce
        int part = -1;             // pièce de l'élément, -1 pour un plan
    };
    void beginRefPick(const std::vector<RefKind>& steps);
    void endRefPick();
    bool isRefPicking() const { return !m_refSteps.empty(); }
    const std::vector<Picked>& measureSelection() const { return m_measureSel; }
    const std::vector<PointPick>& pointPicks() const { return m_points; }
    void clearPointPicks();
    void clearMeasureSelection();

    // Vue éclatée : chaque pièce s'écarte du centre de l'ensemble proportionnellement à sa position
    // (les alignements sont conservés). 0 = assemblé. Affichage seulement : le document n'est pas modifié.
    void setExplodeFactor(double f);
    double explodeFactor() const { return m_explode; }

    // Esquisse affichée dans la vue 3D (arêtes bleues, non sélectionnables). Forme nulle : rien.
    void setSketchOverlay(const TopoDS_Shape& edges);

    // Cotes (annotations) : une cote provisoire suit la mesure en cours, « conserver » la fige.
    void showAnnotation(const geom::MeasureAnnotation& a);
    bool keepAnnotation();                     // faux s'il n'y a pas de cote provisoire
    void clearAnnotations();
    int annotationCount() const { return static_cast<int>(m_dims.size()); }

    // Déplacement à la souris : flèches X / Y / Z (trièdre) sur la pièce ; on attrape une flèche et on glisse,
    // la pièce suit l'axe. La course est ajustée par le « snap » fourni (accroches, pas d'arrondi) ; Maj enfoncée :
    // course libre. Échap annule le glisser en cours puis quitte le mode ; clic droit quitte le mode.
    using MoveSnapFn = std::function<double(double raw, double mmPerPixel, bool free, QString* label)>;
    void beginDragMove(int part);
    void endDragMove();
    bool isDragMoving() const { return m_dragMovePart >= 0; }
    int dragMovePart() const { return m_dragMovePart; }
    void setDragMoveSnap(MoveSnapFn fn) { m_moveSnap = std::move(fn); }
    void setDragMoveInfo(const QString& text);   // texte affiché en haut à gauche de la vue (vide : rien)

    // Glisser en respectant les contraintes d'assemblage (bêta 0.14) : on saisit une pièce au clic gauche et on
    // glisse ; le point saisi suit le curseur dans le plan de l'écran qui le contient. La vue ne fait que signaler
    // (mateDragMoved, mateDragReleased) ; la fenêtre résout et montre l'aperçu par setPreviewMoves. Échap pendant le
    // glisser : annule ce glisser ; Échap ou clic droit sinon : quitte le mode.
    void beginMateDrag();
    void endMateDrag();
    bool isMateDragging() const { return m_mateDrag; }
    // Aperçu : pièces affichées déplacées (sans toucher au document) ; les autres reprennent leur place.
    void setPreviewMoves(const std::vector<std::pair<int, gp_Trsf>>& moves);
    void clearPreviewMoves() { setPreviewMoves({}); }

    // Choix d'arêtes (congé, chanfrein) sur une pièce : clic sur une arête = ajouter / retirer, clic sur une face =
    // toutes ses arêtes (ou les retirer si elles y sont déjà). Échap : abandon. Les autres pièces ne réagissent pas.
    void beginEdgePick(int part, const std::vector<TopoDS_Edge>& initial = {});
    void endEdgePick();
    bool isEdgePicking() const { return m_edgePickPart >= 0; }
    const std::vector<TopoDS_Edge>& pickedEdges() const { return m_pickedEdges; }
    // Choix de faces (coque) sur une pièce, même mécanisme : clic sur une face = ajouter / retirer, Échap : abandon.
    // Mêmes signaux que le choix d'arêtes (edgePickChanged donne alors le nombre de faces).
    void beginFacePick(int part, const std::vector<TopoDS_Face>& initial = {});
    bool isFacePicking() const { return m_edgePickPart >= 0 && m_pickFaces; }
    const std::vector<TopoDS_Face>& pickedFaces() const { return m_pickedFaces; }
    // Arêtes ajoutées par Ctrl+clic hors dialogue (même pièce), proposées ensuite par la barre d'outils contextuelle.
    const std::vector<TopoDS_Edge>& ctrlEdges() const { return m_ctrlEdges; }
    int ctrlEdgePart() const { return m_ctrlEdgePart; }
    void clearCtrlEdges();

signals:
    void edgePickChanged(int count);   // nombre d'arêtes choisies
    void ctrlEdgesChanged(int count);  // sélection d'arêtes au Ctrl+clic
    void edgePickCancelled();          // Échap, ou pièces rechargées (annuler, ouverture…)
    void dragMoveAxisGrabbed(int part, const gp_Dir& dir);       // une flèche vient d'être attrapée
    void dragMoveFinished(int part, const gp_Dir& dir, double t);  // flèche relâchée après une course t (mm)
    void dragMovePartClicked(int part);                            // clic sur une autre pièce pendant le mode
    void dragMoveStopped();   // le mode s'arrête, pour quelque raison que ce soit (peut reprendre aussitôt : recalcul)
    void dragMoveEnded();                                          // le mode est quitté (Échap, clic droit)
    void mateDragMoved(int part, const gp_Pnt& grab, const gp_Pnt& target);      // pièce tenue, curseur déplacé
    void mateDragReleased(int part, const gp_Pnt& grab, const gp_Pnt& target);   // pièce lâchée
    void mateDragCancelled();   // Échap pendant le glisser : l'aperçu est retiré
    void mateDragEnded();       // le mode est quitté
    void shapePicked(int index);               // -1 si le clic ne touche aucune forme
    void contextMenuRequested(const QPoint& globalPos);   // clic droit sans glisser
    // Clic gauche simple (sans glisser) sur une pièce en sélection de pièces / faces : contextPick() est à jour
    // (pièce, face, arête proche) ; sert à la barre d'outils contextuelle.
    void faceClicked(const QPoint& globalPos);
    void interferencesCleared();   // pièces modifiées : volumes d'interférence retirés (à recalculer)
    // plane : 0 XY, 1 XZ, 2 YZ, 100 + k pour le plan de référence k, -1 face de pièce
    void sketchSupportPicked(int plane, int part, const TopoDS_Face& face);
    void refPickProgress(int done, int total);                 // un élément de plus est désigné
    void refPickRejected(const QString& why);                  // élément cliqué qui ne convient pas à l'étape
    void refPickFinished(const std::vector<cao::ui::OcctViewport::RefPick>& picks);
    void refPickCancelled();
    void sketchSupportPickCancelled();
    void measureSelectionChanged();
    void pointPicksChanged();
    void errorOccurred(const QString& message);

protected:
    QPaintEngine* paintEngine() const override { return nullptr; }
    void showEvent(QShowEvent*) override;
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void leaveEvent(QEvent*) override;

private:
    bool initViewer();
    QPoint toPixels(const QPointF& p) const;
    int clickSlop() const;   // tolérance de mouvement d'un clic (pixels physiques)
    int indexOf(const Handle(AIS_InteractiveObject)& obj) const;
    void activateModes(const Handle(AIS_Shape)& ais);
    void displayShape(const Handle(AIS_Shape)& ais, bool visible);
    void handleMeasureClick();
    void pickDetected();                       // sélectionne l'élément détecté (pièce ou face), émet shapePicked
    void computeContextPick();
    void computeContextFace();
    void findContextEdge();
    void updateHoverInfo(const QPoint& globalPos);
    void hideHoverInfo();
    bool m_hoverMeasure = true;
    Handle(SelectMgr_EntityOwner) m_hoverOwner;
    QString m_hoverText;
    bool m_hoverLocal = false;        // valeur qui dépend du point (courbure) : recalculée en suivant la souris
    qint64 m_hoverLastMs = 0;
    void updatePlanes();
    void updateRefPlanes();
    double planeHalfSize(gp_Pnt* center = nullptr) const;   // demi-côté des plans affichés, centre des pièces visibles
    // Plans affichés et cliquables : choix du support d'esquisse, ou étape « plan » d'une désignation (aux étapes
    // point / arête, ils gêneraient le clic sur la pièce).
    bool planesPickable() const {
        return m_supportPick || (m_refPicks.size() < m_refSteps.size() && m_refSteps[m_refPicks.size()] == RefKind::Plane);
    }
    void handleRefPickClick();
    double modelSize() const;
    Handle(PrsDim_Dimension) makeDimension(const geom::MeasureAnnotation& a) const;

    bool m_ready = false;
    Handle(V3d_Viewer) m_viewer;
    Handle(V3d_View) m_view;
    Handle(AIS_InteractiveContext) m_ctx;
    std::vector<Handle(AIS_Shape)> m_shapes;
    std::vector<bool> m_visible;
    QPoint m_last;
    QPoint m_press;
    bool m_dragged = false;
    PickMode m_mode = PickMode::Part;
    int m_pickedIndex = -1;
    TopoDS_Face m_pickedFace;
    ContextPick m_ctxPick;
    bool m_showPlanes = false;
    bool m_supportPick = false;
    PickMode m_modeBeforePick = PickMode::Part;
    Handle(AIS_InteractiveObject) m_planes[3];
    // Nom de chaque côté des plans (Dessus, Dessous, Face, Arrière, Gauche, Droite), écrit dans le plan et affiché
    // seulement depuis son côté ; m_planeLabelSide : direction vers laquelle le nom est lisible.
    Handle(AIS_InteractiveObject) m_planeLabels[6];
    gp_Dir m_planeLabelSide[6];
    gp_Dir m_planeLabelRight[6];       // sens de lecture actuel (axe du plan le plus proche de la droite de l'écran)
    double m_planeHalf = 50;           // demi-côté des plans affichés (mm)
    void updatePlaneLabelSides();      // affiche le nom du côté vu par l'observateur
    Handle(AIS_InteractiveObject) m_origin;        // axes de l'origine en pointillés (comme SolidWorks)
    std::vector<geom::RefPlane> m_refPlanes;
    std::vector<Handle(AIS_InteractiveObject)> m_refPlaneAis;      // un par plan de référence (nul si masqué)
    std::vector<Handle(AIS_InteractiveObject)> m_refPlaneLabels;
    std::vector<geom::RefAxis> m_refAxes;
    std::vector<geom::RefPoint> m_refPoints;
    std::vector<Handle(AIS_InteractiveObject)> m_refAxisAis, m_refPointAis, m_refExtraLabels;
    void updateRefAxesPoints();
    void refreshRefActivation();   // axes cliquables aux étapes arête / axe, points aux étapes point
    std::vector<RefKind> m_refSteps;               // désignation en cours (vide : aucune)
    std::vector<RefPick> m_refPicks;
    PickMode m_modeBeforeRef = PickMode::Part;
    Handle(AIS_InteractiveObject) m_cornerAxes;    // repère X / Y / Z en bas à gauche de la vue
    std::vector<Picked> m_measureSel;
    Handle(PrsDim_Dimension) m_tempDim;
    std::vector<PointPick> m_points;                       // distance entre 2 points
    std::vector<Handle(AIS_InteractiveObject)> m_pointMarkers;
    void handlePointsClick(const QPoint& pixel);
    void showPointMarkers();
    Handle(AIS_Shape) m_overlay;
    double m_explode = 0;
    std::vector<gp_Pnt> m_centers;      // centre de chaque pièce (boîte englobante), calculé à la demande
    gp_Pnt m_assemblyCenter;
    bool m_centersValid = false;
    void applyExplode();
    std::vector<Handle(PrsDim_Dimension)> m_dims;

    // Déplacement à la souris
    bool m_altRotate = false;      // rotation par Alt (Option) + clic gauche glissé
    int m_edgePickPart = -1;
    std::vector<TopoDS_Edge> m_pickedEdges;
    bool m_pickFaces = false;              // choix de faces au lieu d'arêtes
    std::vector<TopoDS_Face> m_pickedFaces;
    int m_ctrlEdgePart = -1;
    std::vector<TopoDS_Edge> m_ctrlEdges;
    bool toggleCtrlEdge(int part, const TopoDS_Edge& e);
    Handle(AIS_Shape) m_edgeOverlay;
    void updateEdgeOverlay();
    void cancelEdgePickFromView();
    std::vector<int> m_colors;      // couleur de chaque pièce (-1 : défaut)
    std::vector<int> m_finish;      // aspect de chaque pièce : -1 standard, sinon geom::MaterialFinish (métal, plastique…)
    std::vector<std::vector<geom::Surface>> m_surfaces;   // matières de chaque pièce, une par face
    Handle(AIS_Shape) makeAis(const TopoDS_Shape& shape, const std::vector<geom::Surface>& surfaces) const;
    void styleSurfaces(const Handle(AIS_Shape)& ais, int rgb, int finish);
    void styleShape(const Handle(AIS_Shape)& ais, int rgb, int finish);
    void styleShapeLook(const Handle(AIS_Shape)& ais, int rgb, int finish);
    void updateCurvatureMap();                      // carte de courbure des pièces visibles (ou retrait)
    Handle(Graphic3d_ShaderProgram) zebraProgram();
    SurfaceAnalysis m_analysis = SurfaceAnalysis::None;
    Handle(Graphic3d_ShaderProgram) m_zebraProgram;
    std::vector<Handle(AIS_InteractiveObject)> m_curvatureAis;   // une par pièce (nulle : masquée)
    Handle(AIS_InteractiveObject) m_colorScale;
    int m_curvatureMeshFaces = 0;
    std::vector<Handle(AIS_Shape)> m_interferenceAis;
    void dropInterferences();   // pièces changées : volumes retirés, signal émis
    Handle(AIS_Manipulator) m_manip;
    Handle(AIS_TextLabel) m_moveLabel;
    int m_dragMovePart = -1;
    bool m_mateDrag = false;        // mode « glisser en respectant les contraintes »
    int m_mateDragPart = -1;        // pièce tenue
    gp_Pnt m_mateGrab, m_mateTarget;
    gp_Dir m_mateNormal;            // normale du plan de glisser (direction de visée)
    std::vector<int> m_previewed;   // pièces affichées déplacées
    bool mateDragPoint(const QPoint& px, gp_Pnt& out) const;
    bool m_moveActive = false;      // une flèche est tenue
    gp_Dir m_moveDir;
    double m_moveT = 0;
    MoveSnapFn m_moveSnap;
    void attachManipulator();
    void cancelMoveDrag();

    DisplayStyle m_style = DisplayStyle::ShadedEdges;
    // Fond demandé avant l'initialisation de la vue (appliqué par initViewer) ; -1 : fond par défaut.
    int m_bgTop = -1, m_bgBottom = -1;
    bool m_bgGradient = true;
    void applyBackground();
    void syncWindowSize();             // la vue suit la taille réelle de la fenêtre (Windows : taille provisoire au démarrage)
    bool m_perspective = false;
    int shapeDisplayMode() const;              // AIS_Shaded ou AIS_WireFrame selon le style
    Handle(Graphic3d_ClipPlane) m_clip;
};

} // namespace cao::ui
