#pragma once
#include <QMainWindow>
#include <QPointer>
#include <QFrame>
#include <QString>
#include <QHash>
#include <gp_Dir.hxx>
#include <gp_Vec.hxx>
#include <gp_Pln.hxx>
#include <TopoDS_Edge.hxx>
#include <gp_Pnt.hxx>
#include <functional>
#include <optional>
#include <vector>
#include <QList>

#include "project/FileAssembly.h"
#include "core/CommandRegistry.h"
#include "core/Expression.h"
#include "geom/Measure.h"
#include "geom/Document.h"
#include "geom/Feature.h"
#include "geom/HoleWizard.h"
#include "geom/Bom.h"
#include "geom/MoveSnap.h"
#include "geom/Entity2D.h"
#include "geom/ShapeIO.h"
#include "quote/Tariffs.h"

#include <TopoDS_Face.hxx>

#include "ui/OcctViewport.h"

// Plan proposé pour une extrusion « jusqu'au plan » : texte de la liste, nom enregistré dans la fonction, repère.
struct UpToChoice {
    QString display;
    QString label;
    cao::geom::Frame3 frame;
    TopoDS_Shape face;   // non vide : face courbe (fin « jusqu'à une face »)
};

class QAction;
class QDockWidget;
class QCheckBox;
class QDoubleSpinBox;
class QActionGroup;
class QLabel;
class QStackedWidget;
class QToolBar;
class QLineEdit;
class QPlainTextEdit;
class QCloseEvent;
class QMenu;
class QProgressBar;
class QSlider;
class QVariantAnimation;
class QTreeWidget;
class QTreeWidgetItem;

namespace cao::ui {

class OcctViewport;
class Ribbon;
class SketchCanvas;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    // Fichiers passés au lancement (double-clic sur un .step, glisser sur l'icône) : ouverts comme avec Fichier > Ouvrir.
    void openPaths(const QStringList& paths);
    // Captures d'écran de la notice (bêta 0.15, --capture-notice=<dossier>) : scénario fixe, puis sortie.
    void runNoticeCapture(const QString& dir);

protected:
    void closeEvent(QCloseEvent* event) override;
    // Fichiers glissés sur la fenêtre depuis l'explorateur : ouverts comme avec Fichier > Ouvrir (bêta 0.18).
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void buildLayout();
    void buildMenus();
    void buildSketchToolbar();
    void buildRibbon();
    // Attache l'icône du ruban « name » à l'action (rafraîchie au changement de thème) et l'enregistre sous ce nom.
    QAction* setActionIcon(QAction* a, const QString& name);
    QAction* iconAction(const QString& name) const;
    void setSketching(bool on);
    void toggleSketch3D();
    // Nouvelle esquisse : sur la face plane sélectionnée, sinon clic sur un plan de référence ou une face.
    void chooseSketchSupport();
    void revolveSketch();
    // Applique le solide issu d'une esquisse : nouvelle pièce (mode 0), ajout (1) ou coupe (2) sur la pièce cible.
    bool applySketchSolid(const TopoDS_Shape& solid, int mode, const QString& opName, geom::Feature feature);

    // ---- Historique de construction (arbre des fonctions)
    QString nextFeatureName(int part, geom::FeatureKind kind, geom::FeatureOp op) const;
    // Recalcule la pièce avec cet historique ; en cas d'échec, rien ne change (message).
    bool applyHistory(int part, std::vector<geom::Feature> h, const QString& message);
    // Avant de modifier la fonction « feature » : les modifications directes figées qui la suivent ne peuvent
    // pas être rejouées ; l'utilisateur confirme leur suppression. Faux si annulé.
    bool dropFrozenAfter(int part, int feature, std::vector<geom::Feature>& h);
    void editFeature(int part, int feature);
    void editFeatureSketch(int part, int feature, bool path = false);
    void applyFeatureSketchEdit();
    void cancelFeatureEdit();
    void deleteFeature(int part, int feature);
    void showTreeMenu(const QPoint& pos);
    // Déplacement d'une pièce selon un axe, avec arrêt possible au contact des autres pièces.
    void movePartDialog(int part, const gp_Dir* faceNormal = nullptr);
    void applyPartMove(int part, const gp_Vec& v, const QString& message);
    void startDragMove(int part);
    void colorDialog(int part);
    // Matériau (bibliothèque industrielle) d'une pièce, avec option « objets identiques » ; aspect et masse suivent.
    void materialDialog(int part);
    // Masse de l'ensemble : pièces visibles, matériau, volume, masse, total et centre de gravité.
    void massDialog();
    // Masse volumique (g/cm³) du matériau de la pièce : bibliothèque, sinon tarifs du devis ; 0 si aucun.
    double partDensity(int part, QString* materialLabel = nullptr) const;
    // Congé (chamfer = false) ou chanfrein sur des arêtes choisies dans la vue ; initialFace : ses arêtes
    // sont pré-choisies (clic droit sur une face).
    // Vue en coupe (un plan : Face, Arrière, Dessus, Dessous, Gauche, Droite ou une face plane), translatable au curseur ; propriétés de la
    // section (aire, centre de gravité, moments quadratiques) par pièce et au total.
    // refPlane >= 0 : la coupe part du plan de référence de ce rang.
    void sectionDialog(const TopoDS_Face* face = nullptr, int refPlane = -1);
    void sectionPropsDialog();
    struct SectionState {
        int mode = 0;                  // 0 Face, 1 Arrière, 2 Dessus, 3 Dessous, 4 Gauche, 5 Droite, 6… face choisie / plans de référence
        gp_Pnt origin;                 // point de référence du plan
        gp_Dir hide = gp_Dir(0, -1, 0);   // côté masqué (vers l'observateur)
        gp_Dir measure = gp_Dir(0, 1, 0); // sens de la valeur affichée
        gp_Dir xdir = gp_Dir(1, 0, 0);    // axe u du plan (moments quadratiques)
        QString uName, vName;          // noms des axes u, v (X, Y, Z ou u, v)
        double d = 0;                  // position (mm) le long de « measure » depuis « origin »
        bool flip = false;             // côté masqué inversé
        QString planeLabel;            // nom du plan pour les modes 6 et suivants (face choisie, plans de référence)
    };
    SectionState m_section;
    gp_Pln sectionPlane() const;       // plan courant ; sa normale pointe vers la matière masquée
    QPointer<QDialog> m_sectionDlg;
    QPointer<QDialog> m_interferenceDlg;
    void interferenceDialog();   // alpha 0.37 (InterferenceDialog.cpp)
    // Contraintes d'assemblage (bêta 0.2, AssemblyUi.cpp)
    void mateCommand(geom::MateType type);
    void solveAssembly();
    void setPartFixed(int part, bool on);
    void editMate(int k);
    void deleteMate(int k);
    void mateMenu(int k, const QPoint& globalPos);
    void addMateTreeItems();
    // Glisser en respectant les contraintes (bêta 0.14).
    void setMateDrag(bool on);
    void mateDragStep();
    void mateDragRelease(int part, const gp_Pnt& grab, const gp_Pnt& target);
    QAction* m_mateDragAction = nullptr;
    int m_mdPart = -1;
    gp_Pnt m_mdGrab, m_mdTarget;
    bool m_mdPending = false;   // un calcul d'aperçu est demandé (les mouvements de souris se regroupent)
    QString mateLabel(const geom::Mate& m) const;
    bool applyMates(std::vector<geom::Mate> mates, const QString& title, const QString& okMessage);
    void componentPatternDialog(bool circular, int editIndex = -1);   // bêta 0.15, paramétrique en 0.16
    void addPatternTreeItems();                                      // bêta 0.16
    void patternMenu(int k, const QPoint& globalPos);
    void previewMate(std::vector<geom::Mate> mates, const QString& title, const QString& okMessage);   // bêta 0.15
    // Bêta 0.3 : après la modification ou le déplacement d'une pièce contrainte (part, -1 : n'importe laquelle),
    // l'assemblage est recalé dans la même étape d'annulation. Désactivable (onglet Assemblage).
    void autoSolveMates(int part);
    bool m_autoSolve = true;
    bool m_autoSolveSuspended = false;
    // Nomenclature (bêta 0.4, BomDialog.cpp)
    void bomDialog();
    std::vector<geom::BomLine> computeBom(const geom::BomOptions& opt, const std::vector<int>* only = nullptr) const;
    std::vector<geom::BomLine> computeIndentedBom(const geom::BomOptions& opt) const;
    std::vector<std::string> bomHeaders(bool forTable) const;
    // Perçages normalisés (bêta 0.2, HoleDialog.cpp)
    void holeCommand();
    bool askHole(const QString& title, geom::Feature& f, int positions);
    // Filetage / taraudage modélisé (bêta 0.5) sur la face cylindrique sélectionnée.
    void threadCommand();
    // part, face : création (« Partir de l'autre extrémité » possible) ; nuls pour modifier une fonction existante.
    bool askThread(const QString& title, geom::Feature& f, const TopoDS_Shape* part, const TopoDS_Face* face);
    geom::HoleSpec m_lastHole = geom::standardHole(geom::HoleType::Counterbore, "M6");
    // Tôlerie (bêta 0.12, SheetMetalUi.cpp) : en esquisse, le contour devient une tôle (plaque et rabats pliés).
    void sheetMetalCommand();
    bool askSheetMetal(const QString& title, geom::Feature& f);
    int sheetFeatureOf(int part) const;     // dernière fonction « Tôle » de la pièce, -1 sinon
    void exportFlatPattern(int part = -1);  // développé en DXF (pièce sélectionnée, ou la seule tôle du document)
    geom::SheetMetalSpec m_lastSheet;       // épaisseur, rayon et facteur K de la dernière tôle
    int m_sheetPreselect = -1;              // côté à plier proposé à l'ouverture du dialogue (clic droit sur une arête)
    void backgroundDialog();           // couleurs du fond de la vue 3D (dégradé haut / bas ou uni)
    void showOrientationMenu();        // touche Espace : choix de l'orientation de la vue
    // Barre d'outils contextuelle (comme SolidWorks) : au clic sur une face ou une arête, quelques icônes à côté du
    // curseur avec les fonctions possibles ; elle s'efface quand la souris s'en éloigne.
    void showMiniBar(const QPoint& globalPos);
    void hideMiniBar();
    QPointer<QFrame> m_miniBar;
    QPoint m_miniBarAnchor;
    QAction* m_miniBarAction = nullptr;
    // Commandes grisées quand elles ne s'appliquent pas (rien de sélectionné, document vide, presse-papiers vide).
    void updateActionStates();
    void showMovePanel(int part);
    void restartApplication();
    void edgeFeatureOnSelection(bool chamfer);
    // Coque, répétitions, symétrie (alpha 0.34, PatternDialogs.cpp). editIndex >= 0 : modification de la fonction
    // à cet indice de l'historique ; sinon nouvelle fonction ajoutée à la fin.
    void shellDialog(int part, int editIndex = -1);
    void patternDialog(int part, geom::FeatureKind kind, int editIndex = -1);
    int featurePart() const;   // pièce visée par une nouvelle fonction (sélection, sinon la seule pièce)
    // Cotes nommées (alpha 0.35, EquationDialogs.cpp).
    void namedDimensionsDialog();
    void linkDimensionsDialog(int part, int feature);
    void refreshVariables();   // recalcule m_varTable depuis le document et la donne aux champs de valeur
    // Balayage (alpha 0.35) : 1er appel, l'esquisse devient le chemin et une esquisse perpendiculaire s'ouvre au départ ;
    // 2e appel, l'esquisse est le profil.
    void sweepSketch();
    void edgeFeatureDialog(int part, bool chamfer, const TopoDS_Face* initialFace = nullptr, const TopoDS_Edge* initialEdge = nullptr,
                           const std::vector<TopoDS_Edge>& initialEdges = {});                     // couleur d'une pièce (et de ses pièces identiques)
    std::vector<int> identicalParts(int part) const; // autres pièces identiques à « part »
    void setPartColors(const std::vector<int>& parts, int rgb, const QString& message);       // déplacement à la souris (flèches + accroches)
    void dragMoveGrabbed(int part, const gp_Dir& dir);
    double dragMoveSnap(double raw, double mmPerPixel, bool free, QString* label);
    struct FeatureEdit { int part = -1; int feature = -1; bool path = false; };   // path : chemin d'un balayage
    FeatureEdit m_featEdit;                 // esquisse d'une fonction en cours de modification
    void setExploded(bool on, bool animate = true);
    void updateSketchOverlay();
    void startSketch(geom::SketchPlane plane);
    void startSketchOnRefPlane(int index);

    // Plans de référence (comme SolidWorks) : désignés dans la vue (plan ou face, points, arête), puis réglés.
    // Méthodes de construction de la géométrie de référence (plans, puis axes et points depuis l'alpha 0.30).
    enum class RefPlaneMethod {
        Offset, ThreePoints, Mid, NormalToEdge, Angled, NormalToAxis,
        AxisTwoPoints, AxisOfElement, AxisTwoPlanes,
        PointAt, PointCenterEdge, PointCenterFace
    };
    void addRefAxis(const geom::RefAxis& axis, const QString& definition);
    void addRefPoint(const gp_Pnt& p, const QString& definition);
    void pointCoordinatesDialog();
    void refAxisPointMenu(int role, int index, const QPoint& globalPos);   // role 12 : axe, 13 : point
    void deleteRefItem(int role, int index);
    // Plan incliné sans désignation : plan de départ (Dessus, Face, Droite, plan de référence) tourné autour d'un de
    // ses axes (axes de l'origine pour les trois plans principaux). baseRefPlane : plan de référence proposé d'abord.
    void angledPlaneDialog(int baseRefPlane = -1);
    void startRefPlane(RefPlaneMethod m);
    void finishRefPlane(RefPlaneMethod m, const std::vector<OcctViewport::RefPick>& picks);
    void addRefPlane(const geom::Frame3& frame, const QString& definition);
    void refPlaneMenu(int index, const QPoint& globalPos);
    void deleteRefPlane(int index);
    RefPlaneMethod m_refMethod = RefPlaneMethod::Offset;
    // Choix « jusqu'au plan » du dialogue d'extrusion : plans Face / Dessus / Droite, plans de référence et faces
    // planes de la pièce visée (une entrée par plan distinct).
    std::vector<UpToChoice> extrudePlaneChoices(int targetPart, const geom::Frame3& sketchFrame) const;
    void startSketchOnFace(bool importOutline);
    bool confirmReplaceSketch();
    void resumeSketch();
    void finishSketch();
    void importDxfIntoSketch();
    void importSvgIntoSketch();
    void exportSketchDxf();
    // Édition directe (pièces sans historique, STEP)
    void stretchDialog();
    void moveHoleDialog();
    void blendRadiusDialog();
    void showViewportMenu(const QPoint& globalPos);
    void applyPartEdit(int part, const TopoDS_Shape& result, const QString& message, const QString& featureName);
    // Projet natif .vlcad
    void newProject();
    void openProjectFile(const QString& path);
    bool saveProject();
    bool saveProjectAs();
    bool writeProject(const QString& path);
    bool maybeSave();                       // propose d'enregistrer ; faux si l'utilisateur annule
    bool isModified() const;
    void markSaved();
    void updateTitle();
    void addRecent(const QString& path);
    void rebuildRecentMenu();
    void registerCommands();
    void applyTheme(bool dark);
    void runCommand();
    void log(const QString& text);

    void openFiles();
    void loadFile(const QString& path);
    void onLoaded(const QString& fileName, const std::vector<geom::NamedShape>& parts, const geom::IoResult& result);
    void addPart(const QString& name, const TopoDS_Shape& shape, bool undoable = true);
    void syncFromDocument();               // arbre + vue 3D reconstruits depuis le document
    void showAssistant();                  // panneau « Assistant IA » affiché, saisie prête
    class AiPanel* m_aiPanel = nullptr;
    QDockWidget* m_aiDock = nullptr;
    void rebuildTree(int current);
    // Arborescence d'assemblage (bêta 0.8) : élément de l'arbre de chaque pièce, sous-ensembles.
    std::vector<QTreeWidgetItem*> m_partItems;
    QTreeWidgetItem* partItem(int index) const;
    static bool isPartItem(const QTreeWidgetItem* item);
    void updateGroupChecks();
    void groupParts(const std::vector<int>& parts);                                      // « Regrouper en sous-ensemble… »
    void moveToGroup(const std::vector<int>& parts, const std::vector<std::string>& path);   // vide : racine
    void renameGroup(const std::vector<std::string>& path, const std::string& name);
    void dissolveGroup(const std::vector<std::string>& path);
    void newEmptyGroup(const std::vector<std::string>& parent);   // sous-ensemble vide (bêta 0.11)
    // Sous-ensembles vidés par un déplacement ou une suppression : gardés vides ; liste normalisée (sans ceux qui ont
    // des pièces ni ceux qu'un sous-ensemble vide plus profond désigne déjà). Sans point d'annulation.
    void keepEmptied(const std::vector<std::vector<std::string>>& sources);
    bool groupExists(const std::vector<std::string>& path) const;
    std::vector<int> partsInGroup(const std::vector<std::string>& path) const;
    bool dropOnTree(QTreeWidgetItem* target, bool onItem);   // glisser-déposer dans l'arbre
    void renameGroupLinks(const std::vector<std::string>& path, const std::function<void(std::vector<std::string>&)>& change);
    int currentPart() const;
    void undoAction();
    void redoAction();
    void onMeasureChanged();
    void onPointsChanged();
    // Affiche une mesure (panneau Propriétés, cote 3D, barre d'état, journal). single : élément mesuré seul
    // (complété s'il s'agit d'un trou), part : sa pièce (-1 si mesure entre deux éléments).
    void showMeasure(geom::MeasureResult r, const TopoDS_Shape& single, int part);
    void setPartVisible(int index, bool visible);
    void resizeHoleDialog(double presetDiameter = 0);
    bool selectedFace(TopoDS_Face& face, int& part) const;
    // Face imposée par le menu du clic droit pendant l'action choisie (prioritaire sur la sélection).
    TopoDS_Face m_ctxFace;
    int m_ctxFacePart = -1;
    void explodePart();
    void deletePart();
    // Sélection multiple (arbre, Ctrl+clic) et presse-papiers (Ctrl+C / Ctrl+V / Ctrl+A), pièces ou esquisse.
    std::vector<int> selectedParts() const;   // pièces sélectionnées (ordre de l'arbre) ; sinon la pièce courante
    void syncViewportSelection();
    void copyAction();
    void pasteAction();
    void selectAllAction();
    std::vector<geom::Part> m_partClip;       // pièces copiées
    geom::Drawing m_sketchClip;               // entités d'esquisse copiées
    int m_pasteCount = 0;                     // collages depuis la dernière copie (décalage croissant)
    void projectTo2D(bool toSketch);
    void openDrawingEditor();               // mise en plan éditable (bêta 0.11)
    void beginBusy(const QString& text);   // barre d'activité de la barre d'état (tâches en arrière-plan)
    void endBusy();
    void openQuote();
    void editTariffs();
    void exportAs(bool stl);
    bool askFacetTolerance(const std::vector<geom::NamedShape>& parts, double& tolerance);   // faux : annulé
    void exportImage();                    // image de la vue 3D (PNG / JPEG)
    void createBox();
    void createCylinder();
    void importDxfExtrude();
    void exportFaceDxf();
    void showProps(int index);
    void showError(const QString& title, const QString& text);
    void showPlugins();
    void rebuildPluginExportMenu();
    void translateTree();   // noms des pièces et sous-ensembles, par le plugin de traduction
    void exportWithPlugin(const QString& pluginId, const QString& extension);
    QMenu* m_pluginExportMenu = nullptr;
    // exprsIn / exprsOut : expressions liées à des cotes nommées, par case (vide : valeur fixe).
    bool askValues(const QString& title, const QStringList& labels, const QList<double>& defaults,
                   QList<double>& out, bool allowNegative = false, const QStringList& exprsIn = {}, QStringList* exprsOut = nullptr);

    core::CommandRegistry m_commands;
    geom::Document m_doc;
    OcctViewport* m_viewport = nullptr;
    SketchCanvas* m_canvas = nullptr;
    QStackedWidget* m_stack = nullptr;
    Ribbon* m_ribbon = nullptr;
    int m_sketchTab = -1;
    QHash<QString, QAction*> m_iconActions;   // actions du ruban, par nom d'icône
    QList<QAction*> m_sketchTools;
    QCheckBox* m_gridCheck = nullptr;
    QDoubleSpinBox* m_gridStep = nullptr;
    QCheckBox* m_dimsCheck = nullptr;
    QAction* m_editSketchAction = nullptr;
    QAction* m_dimensionAction = nullptr;
    std::vector<QAction*> m_constraintActions;   // relations + supprimer + afficher (palette du ruban)
    QLineEdit* m_valueEdit = nullptr;
    QList<QAction*> m_sketchOnly;          // actions actives uniquement pendant une esquisse
    QList<QAction*> m_modelOnly;           // actions actives uniquement hors esquisse (vue 3D)
    QAction* m_resumeSketchAction = nullptr;
    bool m_sketching = false;
    bool m_hasSketch = false;
    int m_sketchCounter = 0;
    geom::Frame3 m_sketchFrame;            // repère 3D de l'esquisse en cours
    int m_sketchTarget = -1;               // pièce visée par un ajout / une coupe (-1 : aucune)
    bool m_sketchOnFace = false;
    bool m_sketchPlaced = true;            // l'esquisse a une position 3D réelle (pas une mise en plan multivue)
    QAction* m_mode3D = nullptr;
    QAction* m_explodeAction = nullptr;
    QPointer<QDialog> m_movePanel;   // déplacement par valeurs pendant le déplacement à la souris
    core::Variables m_varTable;    // valeurs des cotes nommées du document
    struct SweepPath {
        geom::Drawing drawing;
        geom::Frame3 frame;
        QString label;
        int target = -1;
        bool onFace = false;
    };
    std::optional<SweepPath> m_sweepPath;   // chemin choisi, en attente du profil
    QPointer<QDialog> m_edgeDlg;   // dialogue congé / chanfrein / coque / répétition / symétrie ouvert (non modal)
    // Désignation dans la vue demandée par un de ces dialogues (sinon : plan de référence).
    std::function<void(const std::vector<OcctViewport::RefPick>&)> m_refPickHandler;
    std::function<void()> m_refPickCancelHandler;
    // Déplacement à la souris
    geom::MoveSnapper m_moveSnapper;
    std::vector<int> m_moveObstacles;   // index des pièces obstacles (ordre de m_moveSnapper)
    gp_Dir m_moveDir;
    int m_moveSession = 0;
    QSlider* m_explodeSlider = nullptr;
    QVariantAnimation* m_explodeAnim = nullptr;
    QAction* m_modeSketch = nullptr;
    QString m_sketchLabel;
    QTreeWidget* m_tree = nullptr;
    bool m_treeSync = false;               // vrai pendant la reconstruction de l'arbre
    QAction* m_pickPart = nullptr;
    QAction* m_pickFace = nullptr;
    QAction* m_pickMeasure = nullptr;
    QAction* m_pickPoints = nullptr;
    QTreeWidget* m_props = nullptr;
    QLineEdit* m_input = nullptr;
    QPlainTextEdit* m_log = nullptr;
    QLabel* m_info = nullptr;
    bool m_dark = true;
    quote::Tariffs m_tariffs;
    class Updater* m_updater = nullptr;
    bool m_quitting = false;
    QString m_projectPath;                 // projet .vlcad ouvert / enregistré (vide : pas encore enregistré)
    class DrawingEditor* m_drawingEditor = nullptr;
    project::FileLinks m_links;            // assemblage de fichiers (.vlasm, bêta 0.9) : fichiers des sous-ensembles, manquants
    void insertComponent();                // « Insérer une pièce ou un sous-ensemble… »
    void packAndGo();                      // copie de l'assemblage et de tous ses fichiers dans un dossier
    project::ProjectData projectData() const;   // le document tel qu'il s'enregistre
    void relocateMissing(int k);           // composant introuvable : « Rechercher… »
    int mergeComponents(project::ProjectData& data, project::FileLinks& links, const std::vector<std::string>& prefix, int dropMissing,
                        const std::map<std::vector<int>, unsigned>* bySub = nullptr);
    void applySavedLinks(const project::ProjectData& data, const project::AssemblyReport& rep);
    QString locateMissing(const QString& path);   // fichier introuvable : l'utilisateur le cherche (fil de l'interface)
    void showAssemblyReport(const project::AssemblyReport& rep, bool reading);
    unsigned long long m_savedDocRev = 0;
    unsigned long long m_sketchRev = 0, m_savedSketchRev = 0;
    QMenu* m_recentMenu = nullptr;
    QString m_shownTitle;
    QProgressBar* m_busy = nullptr;
    int m_busyCount = 0;
};

} // namespace cao::ui
