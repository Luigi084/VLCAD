#pragma once
// Éditeur de mise en plan (bêta 0.11) : feuilles du plan enregistré dans le projet, vues standard, coupes, détails,
// cotes manuelles accrochées aux pièces, export PDF / DXF. Fenêtre séparée de la fenêtre principale ; chaque
// modification passe par le document (Ctrl+Z commun avec la 3D).
#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <QIcon>
#include <QPointF>
#include <QWidget>
#include "geom/Bom.h"
#include "geom/Document.h"
#include "geom/DrawingModel.h"

class QAction;
class QLabel;
class QTabBar;
class QToolBar;

namespace cao::ui {

struct DrawingHost {
    std::function<std::vector<geom::BomLine>()> bom;                   // nomenclature de toutes les pièces
    std::function<std::vector<std::string>()> bomHeaders;
    std::function<geom::TitleBlock()> titleDefaults;                   // cartouche prérempli (titre, n°, auteur…)
    std::function<std::string(const std::vector<std::string>&)> mass;   // masse des pièces nommées (vide : toutes), « 1,25 kg »
    std::function<std::vector<std::string>()> selectedParts;           // pièces sélectionnées dans l'arbre
    std::function<void()> changed;                                      // document modifié ici
    std::function<void()> undo, redo;
    std::function<QIcon(const QString&)> icon;
};

class SheetCanvas;

class DrawingEditor : public QWidget {
    Q_OBJECT
public:
    DrawingEditor(geom::Document& doc, DrawingHost host, QWidget* parent = nullptr);
    ~DrawingEditor() override;

    // Pièces ou plan modifiés ailleurs (annulation, pièce modifiée…) : vues recalculées si besoin.
    void documentChanged();
    // Nouveau projet ouvert : cache vidé, première feuille.
    void resetForNewDocument();
    // Ouvre la fenêtre ; crée une première feuille (3 vues) si le plan est vide.
    void showEditor();

    // Tests et assistant : état courant.
    int sheetIndex() const { return m_sheet; }
    const geom::ComposedSheet& composed() const { return m_result; }
    bool busy() const { return m_busy; }

protected:
    void showEvent(QShowEvent* e) override;
    void closeEvent(QCloseEvent* e) override;

private:
    friend class SheetCanvas;
    enum class Mode {
        Select, DimH, DimV, DimAligned, DimDiameter, DimRadius, CutH, CutV, Detail,
        // bêta 0.12
        DimAngle, DimChamfer, NoteBalloon, NoteSurface, NoteText, ViewProjected, ViewAux, CutPath, CutHalf, ViewFlat, NoteGdt, NoteDatum, NoteWeld,
        // bêta 0.15
        DimParallel, CutOblique,
        // bêta 0.16
        DimEdgePoint
    };

    // Modèle courant (copie de travail pendant un glisser).
    const geom::DrawingModel& model() const { return m_live ? *m_live : m_doc.drawing(); }
    void edit(const std::function<void(geom::DrawingModel&)>& f, const QString& what);
    void recompose();
    void apply(geom::ComposedSheet r, const geom::DSheet& composedSheet, unsigned long long rev, int sheet);
    std::vector<geom::DrawPart> drawParts() const;
    geom::ComposeOptions composeOptions() const;
    geom::DSheet preparedSheet(int i) const;   // libellés traduits, n° de feuille, masse
    void rebuildTabs();
    void setMode(Mode m);
    void updateStatus();
    void addSheet();
    void addBomSheet();   // bêta 0.16
    void deleteSheet();
    void sheetProperties();
    void viewProperties(int view);
    void editDimText(int dim);   // texte et tolérance
    void editNote(int note);
    bool noteDialog(geom::DNote& n);
    geom::DNote m_lastGdt, m_lastWeld;   // derniers réglages, repris pour la suivante   // propriétés d'une annotation, modifiées sur place ; faux si annulé
    void finishCutPath(bool flip = false);
    void addStandardView();
    void deleteSelection();
    void exportDrawing(bool pdf);
    void fit();

    // Souris (appelées par le canevas).
    QPointF toScreen(double x, double y) const;
    QPointF toPaper(const QPointF& s) const;
    void paintCanvas(QPainter& p);
    void mousePress(QMouseEvent* e);
    void mouseMove(QMouseEvent* e);
    void mouseRelease(QMouseEvent* e);
    void mouseDouble(QMouseEvent* e);
    void wheel(QWheelEvent* e);
    void contextMenu(const QPoint& at);
    int snapAt(const QPointF& screen, int view = -1, bool circles = false, bool edges = false) const;
    int viewAt(const QPointF& paper) const;
    int dimAt(const QPointF& paper) const;
    int noteAt(const QPointF& paper) const;
    void keyPress(QKeyEvent* e);
    QPointF dimLabelPos(int dim) const;   // cote en l'air : où l'afficher

    geom::Document& m_doc;
    DrawingHost m_host;
    QToolBar* m_bar = nullptr;
    QTabBar* m_tabs = nullptr;
    SheetCanvas* m_canvas = nullptr;
    QLabel* m_status = nullptr;
    std::vector<std::pair<Mode, QAction*>> m_modeActions;

    int m_sheet = 0;
    std::shared_ptr<geom::DrawingCache> m_cache;
    geom::ComposedSheet m_result;
    geom::DSheet m_resultSheet;
    bool m_haveResult = false;
    bool m_busy = false, m_again = false;
    std::shared_ptr<std::atomic_bool> m_cancel;
    std::optional<geom::DrawingModel> m_live;

    Mode m_mode = Mode::Select;
    std::vector<geom::DSnap> m_picks;
    bool m_haveDetailCenter = false;
    QPointF m_detailCenter;   // papier
    int m_detailView = -1;
    int m_selView = -1, m_selDim = -1, m_selNote = -1;
    std::vector<QPointF> m_cutPath;   // coupe brisée en cours (mm papier)
    int m_cutView = -1;
    bool m_cutMainH = true;
    int m_hoverSnap = -1, m_hoverView = -1;
    enum class Drag { None, View, Dim, Note, Pan, Bom } m_drag = Drag::None;
    QPointF m_bomStart;   // coin bas droit de la nomenclature au début du glissé
    QPointF m_dragStart, m_dragScreen;
    bool m_dragMoved = false;
    double m_zoom = 2;          // pixels par mm papier
    QPointF m_pan{20, 20};
    bool m_userView = false;   // zoom ou panoramique choisis : plus d'ajustement automatique
};

} // namespace cao::ui
