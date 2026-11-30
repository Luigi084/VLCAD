#pragma once
#include <vector>
#include <QPointF>
#include <QWidget>

#include "geom/Entity2D.h"
#include "geom/SketchModel.h"

namespace cao::ui {

// Zone de dessin 2D interactive (esquisse). Unité : mm, axe Y vers le haut.
// Souris : clic gauche = outil, molette = zoom, bouton milieu = panoramique, clic droit / Échap = terminer le tracé.
class SketchCanvas : public QWidget {
    Q_OBJECT
public:
    enum class Tool { Select, Line, Rectangle, Circle, Arc, Fillet, Chamfer };

    explicit SketchCanvas(QWidget* parent = nullptr);

    const geom::Drawing& drawing() const { return m_model.drawing(); }

    void newSketch();                              // vide l'esquisse
    void loadSketch(const geom::Drawing& d);       // remplace l'esquisse (ouverture d'un projet), sans historique
    const geom::Drawing& referenceDrawing() const { return m_refModel.drawing(); }
    void appendDrawing(const geom::Drawing& d);    // ajoute des entités (une étape d'annulation)
    void setTool(Tool tool);
    void setGridSnap(bool on) { m_gridSnap = on; }
    void setGridStep(double mm) { m_gridStep = mm > 1e-6 ? mm : 1.0; }
    void undo();
    void redo();
    void fitView();
    void setReference(const geom::Drawing& d);   // contour de référence (non modifiable, accrochable)
    void setShowDimensions(bool on) { m_showDims = on; update(); }
    const std::vector<int>& selection() const { return m_selection; }
    double filletRadius() const { return m_filletRadius; }
    // Modifie l'entité sélectionnée (longueur, angle, rayon…) ou l'angle entre deux lignes sélectionnées.
    void editSelection();
    void explodeSelectedPolylines();
    // Saisie numérique : "x;y" (point absolu), "longueur;angle", "largeur;hauteur", "rayon" selon l'outil.
    void enterValues(const QString& text);

signals:
    void status(const QString& text);
    void changed();

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void showEvent(QShowEvent*) override;

private:
    QPointF toScreen(const geom::Vec2& v) const;
    geom::Vec2 toWorld(const QPointF& p) const;
    void updateCursor(const QPointF& screenPos, Qt::KeyboardModifiers mods);
    void handleClick(const geom::Vec2& p);
    void cancelPending();
    void deleteSelected();
    void announceTool();
    void announceSelection();
    bool isSelected(int index) const;
    void drawDimensions(QPainter& p);

    void drawGrid(QPainter& p);
    void drawEntities(QPainter& p);
    void drawList(QPainter& p, const std::vector<geom::Entity2D>& list, const QColor& base, double width,
                  Qt::PenStyle style, bool selectable);
    void drawPreview(QPainter& p);
    void drawCursor(QPainter& p);
    void drawArcWorld(QPainter& p, const geom::Vec2& c, double r, double startDeg, double endDeg);
    void drawLabel(QPainter& p, const geom::Vec2& at, const QString& text);

    geom::SketchModel m_model;
    geom::SketchModel m_refModel;       // référence (ex. contour de la face sur laquelle on esquisse)
    Tool m_tool = Tool::Line;
    std::vector<geom::Vec2> m_pts;      // points déjà validés de l'outil en cours
    geom::Vec2 m_chainStart;
    int m_chainSegments = 0;

    double m_scale = 4.0;               // pixels par mm
    QPointF m_origin;                   // position écran de l'origine (0,0)
    bool m_viewInitialised = false;
    bool m_panning = false;
    QPointF m_panLast;

    geom::Vec2 m_raw;                   // curseur brut
    geom::Vec2 m_cursor;                // curseur après accrochage
    geom::SnapKind m_snapKind = geom::SnapKind::None;
    bool m_gridSnap = true;
    double m_gridStep = 1.0;
    int m_selected = -1;                // dernière entité sélectionnée
    std::vector<int> m_selection;       // toutes les entités sélectionnées (Ctrl / Maj + clic pour en ajouter)
    Qt::KeyboardModifiers m_clickMods;
    bool m_showDims = false;
    double m_filletRadius = 5.0;        // rayon de l'outil Congé (mm)
    double m_chamferDistance = 2.0;     // distance de l'outil Chanfrein (mm)
};

} // namespace cao::ui
