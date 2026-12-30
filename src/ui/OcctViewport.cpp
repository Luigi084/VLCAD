#include "OcctViewport.h"
#include "core/I18n.h"
#include "geom/Text.h"

#include <QApplication>

#include <cmath>
#include <cstddef>

#include <QMouseEvent>
#include <algorithm>
#include <QKeyEvent>
#include <gp_Ax3.hxx>
#include <TCollection_ExtendedString.hxx>
#include <Geom_Plane.hxx>
#include <Geom_Axis2Placement.hxx>
#include <AIS_ColoredShape.hxx>
#include <AIS_Trihedron.hxx>
#include <AIS_TextLabel.hxx>
#include "geom/EdgeFeatures.h"
#include "geom/Materials.h"
#include "geom/RefGeometry.h"
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <Prs3d_PointAspect.hxx>
#include <Geom_Curve.hxx>
#include <TopoDS_Compound.hxx>
#include <BRep_Builder.hxx>
#include <Aspect_TypeOfDisplayText.hxx>
#include <Aspect_TypeOfTriedronPosition.hxx>
#include <Graphic3d_TransformPers.hxx>
#include <Graphic3d_Vec2.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <Prs3d_DatumParts.hxx>
#include <Graphic3d_HorizontalTextAlignment.hxx>
#include <Graphic3d_VerticalTextAlignment.hxx>
#include <Font_FontAspect.hxx>
#include <QWheelEvent>
#include <QTimer>
#include <QToolTip>
#include <QDateTime>

#include <Aspect_DisplayConnection.hxx>
#include <Aspect_GradientFillMethod.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Vertex.hxx>
#include <Bnd_Box.hxx>
#include <Font_NameOfFont.hxx>
#include <Graphic3d_AspectText3d.hxx>
#include <Graphic3d_GraphicDriver.hxx>
#include <Graphic3d_ZLayerId.hxx>
#include <OpenGl_GraphicDriver.hxx>
#include <Prs3d_ArrowAspect.hxx>
#include <Prs3d_DimensionAspect.hxx>
#include <Prs3d_Drawer.hxx>
#include <Prs3d_LineAspect.hxx>
#include <Prs3d_IsoAspect.hxx>
#include <Prs3d_TypeOfHLR.hxx>
#include <Graphic3d_Camera.hxx>
#include <AIS_ColorScale.hxx>
#include <AIS_Triangulation.hxx>
#include <Graphic3d_ShaderObject.hxx>
#include <Poly_Triangulation.hxx>
#include <TColStd_HArray1OfInteger.hxx>
#include <TColStd_SequenceOfExtendedString.hxx>
#include "geom/Curvature.h"
#include <Image_PixMap.hxx>
#include <V3d_ImageDumpOptions.hxx>
#include <cstring>
#include <Graphic3d_MaterialAspect.hxx>
#include <Graphic3d_AspectFillArea3d.hxx>
#include <Prs3d_ShadingAspect.hxx>
#include <Prs3d_TextAspect.hxx>
#include <PrsDim_AngleDimension.hxx>
#include <PrsDim_DiameterDimension.hxx>
#include <PrsDim_LengthDimension.hxx>
#include <Quantity_Color.hxx>
#include <SelectMgr_EntityOwner.hxx>
#include <StdSelect_BRepOwner.hxx>
#include <BRep_Tool.hxx>
#include <TopoDS_Edge.hxx>
#include <StdSelect_ViewerSelector3d.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopoDS.hxx>
#include <gp_Circ.hxx>
#include <gp_Pln.hxx>
#if defined(_WIN32)
#include <WNT_Window.hxx>
#elif defined(__APPLE__)
#include <Cocoa_Window.hxx>
#else
#include <Xw_Window.hxx>
#endif

namespace cao::ui {

OcctViewport::OcctViewport(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_PaintOnScreen);
    setAttribute(Qt::WA_NoSystemBackground);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(200, 200);
}

bool OcctViewport::initViewer() {
    if (m_ready) return true;
    try {
        Handle(Aspect_DisplayConnection) display = new Aspect_DisplayConnection();
        Handle(OpenGl_GraphicDriver) driver = new OpenGl_GraphicDriver(display);
        m_viewer = new V3d_Viewer(driver);
        m_viewer->SetDefaultLights();
        m_viewer->SetLightOn();

        m_ctx = new AIS_InteractiveContext(m_viewer);
        m_ctx->SetDisplayMode(AIS_Shaded, false);
        m_ctx->DefaultDrawer()->SetFaceBoundaryDraw(true);
        // Filaire et lignes cachées : arêtes seulement (pas d'isoparamétriques), lignes cachées calculées sur
        // maillage (rapide sur un assemblage complet), en gris pointillé quand elles sont affichées.
        m_ctx->DefaultDrawer()->UIsoAspect()->SetNumber(0);
        m_ctx->DefaultDrawer()->VIsoAspect()->SetNumber(0);
        m_ctx->DefaultDrawer()->SetTypeOfHLR(Prs3d_TOH_PolyAlgo);
        m_ctx->DefaultDrawer()->SetHiddenLineAspect(
            new Prs3d_LineAspect(Quantity_Color(0.55, 0.57, 0.60, Quantity_TOC_RGB), Aspect_TOL_DASH, 1.0));
        m_ctx->SetPixelTolerance(4);   // arêtes et sommets plus faciles à attraper

        m_view = m_viewer->CreateView();
#if defined(_WIN32)
        Handle(WNT_Window) window = new WNT_Window(reinterpret_cast<Aspect_Handle>(winId()));
#elif defined(__APPLE__)
        // macOS : winId() est la NSView native du widget ; OpenCASCADE y attache son contexte OpenGL.
        Handle(Cocoa_Window) window = new Cocoa_Window(reinterpret_cast<NSView*>(winId()));
#else
        // Linux : fenêtre X11 (sous Wayland, VLCAD force la plateforme Qt "xcb", voir main.cpp).
        Handle(Xw_Window) window = new Xw_Window(display, static_cast<Aspect_Drawable>(winId()));
#endif
        m_view->SetWindow(window);
        if (!window->IsMapped()) window->Map();
        m_view->SetBgGradientColors(Quantity_Color(0.36, 0.42, 0.52, Quantity_TOC_RGB),
                                    Quantity_Color(0.10, 0.10, 0.12, Quantity_TOC_RGB),
                                    Aspect_GFM_VER);
        m_view->SetProj(V3d_XposYnegZpos);
        m_view->MustBeResized();
        // Repère X (rouge), Y (vert), Z (bleu) en bas à gauche : il suit la rotation de la vue, pas le zoom.
        {
            Handle(AIS_Trihedron) corner = new AIS_Trihedron(new Geom_Axis2Placement(gp::XOY()));
            corner->SetSize(42);
            corner->SetDatumPartColor(Prs3d_DatumParts_XAxis, Quantity_Color(0.90, 0.25, 0.22, Quantity_TOC_sRGB));
            corner->SetDatumPartColor(Prs3d_DatumParts_YAxis, Quantity_Color(0.25, 0.75, 0.30, Quantity_TOC_sRGB));
            corner->SetDatumPartColor(Prs3d_DatumParts_ZAxis, Quantity_Color(0.25, 0.50, 0.95, Quantity_TOC_sRGB));
            corner->SetArrowColor(Prs3d_DatumParts_XAxis, Quantity_Color(0.90, 0.25, 0.22, Quantity_TOC_sRGB));
            corner->SetArrowColor(Prs3d_DatumParts_YAxis, Quantity_Color(0.25, 0.75, 0.30, Quantity_TOC_sRGB));
            corner->SetArrowColor(Prs3d_DatumParts_ZAxis, Quantity_Color(0.25, 0.50, 0.95, Quantity_TOC_sRGB));
            corner->SetTextColor(Quantity_Color(0.92, 0.93, 0.95, Quantity_TOC_sRGB));
            corner->SetTransformPersistence(new Graphic3d_TransformPers(Graphic3d_TMF_TriedronPers, Aspect_TOTP_LEFT_LOWER,
                                                                        Graphic3d_Vec2i(62, 62)));
            m_ctx->Display(corner, false);
            m_ctx->Deactivate(corner);
            m_cornerAxes = corner;
        }
        m_ready = true;
        // Réglages demandés avant l'affichage (fond, style, perspective mémorisés) : appliqués maintenant.
        applyBackground();
        if (m_style != DisplayStyle::ShadedEdges) setDisplayStyle(m_style);
        if (m_perspective) setPerspective(true);
        return true;
    } catch (const Standard_Failure& e) {
        emit errorOccurred(vt("Impossible d'initialiser l'affichage 3D : %1")
                               .arg(QString::fromUtf8(e.GetMessageString())));
        return false;
    }
}

// Tolérance d'un clic, en pixels physiques : la main bouge un peu pendant le clic. Avant l'alpha 0.32 : 4 pixels
// physiques, soit 2 pixels réels sur un écran à 200 % ; le clic devenait un « glisser » (ni sélection, ni barre
// d'outils contextuelle, « je la vois parfois »).
int OcctViewport::clickSlop() const {
    return int(std::lround(std::max(8, QApplication::startDragDistance()) * devicePixelRatioF()));
}

QPoint OcctViewport::toPixels(const QPointF& p) const {
    const qreal r = devicePixelRatioF();
    return QPoint(qRound(p.x() * r), qRound(p.y() * r));
}

int OcctViewport::indexOf(const Handle(AIS_InteractiveObject)& obj) const {
    if (obj.IsNull()) return -1;
    for (size_t i = 0; i < m_shapes.size(); ++i)
        if (m_shapes[i].get() == obj.get()) return static_cast<int>(i);
    return -1;
}

void OcctViewport::activateModes(const Handle(AIS_Shape)& ais) {
    m_ctx->Deactivate(ais);
    if (m_edgePickPart >= 0) {   // choix d'arêtes : seule la pièce concernée, arêtes et faces
        if (m_edgePickPart < static_cast<int>(m_shapes.size()) && m_shapes[static_cast<size_t>(m_edgePickPart)] == ais) {
            if (!m_pickFaces) m_ctx->Activate(ais, AIS_Shape::SelectionMode(TopAbs_EDGE));
            m_ctx->Activate(ais, AIS_Shape::SelectionMode(TopAbs_FACE));
        }
        return;
    }
    switch (m_mode) {
    case PickMode::Part: m_ctx->Activate(ais, 0); break;
    case PickMode::Face: m_ctx->Activate(ais, AIS_Shape::SelectionMode(TopAbs_FACE)); break;
    case PickMode::Measure:
    case PickMode::Points:
        m_ctx->Activate(ais, AIS_Shape::SelectionMode(TopAbs_VERTEX));
        m_ctx->Activate(ais, AIS_Shape::SelectionMode(TopAbs_EDGE));
        m_ctx->Activate(ais, AIS_Shape::SelectionMode(TopAbs_FACE));
        break;
    }
}

void OcctViewport::displayShape(const Handle(AIS_Shape)& ais, bool visible) {
    if (visible) {
        // Afficher avec un mode de sélection (0) : avec -1, OpenCASCADE n'enregistre pas l'objet
        // auprès du sélecteur et il ne peut plus jamais être cliqué, même après Activate().
        m_ctx->Display(ais, shapeDisplayMode(), 0, false);
        activateModes(ais);
    } else {
        m_ctx->Erase(ais, false);
    }
}

// Une matière par face : objet dont chaque face a sa couleur et sa transparence.
Handle(AIS_Shape) OcctViewport::makeAis(const TopoDS_Shape& shape, const std::vector<geom::Surface>& surfaces) const {
    size_t faces = 0;
    if (!surfaces.empty())
        for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) ++faces;
    if (faces > 0 && faces == surfaces.size()) return new AIS_ColoredShape(shape);
    return new AIS_Shape(shape);
}

void OcctViewport::styleSurfaces(const Handle(AIS_Shape)& ais, int rgb, int finish) {
    const Handle(AIS_ColoredShape) colored = Handle(AIS_ColoredShape)::DownCast(ais);
    if (colored.IsNull()) return;
    colored->ClearCustomAspects();
    // Matériau de la bibliothèque, analyses et lignes cachées : aspect commun à toute la pièce.
    if (finish >= 0 || m_analysis != SurfaceAnalysis::None || !m_interferenceAis.empty() || m_style == DisplayStyle::HiddenRemoved) return;
    const int index = indexOf(ais);
    if (index < 0) return;
    const std::vector<geom::Surface>& surfaces = m_surfaces[static_cast<size_t>(index)];
    if (rgb < 0) ais->SetMaterial(Graphic3d_NameOfMaterial_Plastified);   // le laiton par défaut éblouit sur les teintes claires
    size_t i = 0;
    for (TopExp_Explorer ex(ais->Shape(), TopAbs_FACE); ex.More() && i < surfaces.size(); ex.Next(), ++i) {
        const geom::Surface& s = surfaces[i];
        if (rgb < 0) colored->SetCustomColor(ex.Current(), Quantity_Color(double(s.color[0]), double(s.color[1]), double(s.color[2]), Quantity_TOC_RGB));
        if (s.color[3] < 1) colored->SetCustomTransparency(ex.Current(), 1.0 - double(s.color[3]));
    }
}

int OcctViewport::addShape(const TopoDS_Shape& shape, const std::vector<geom::Surface>& surfaces) {
    if (!initViewer()) return -1;
    Handle(AIS_Shape) ais = makeAis(shape, surfaces);
    m_surfaces.push_back(surfaces);
    m_shapes.push_back(ais);
    m_visible.push_back(true);
    m_colors.push_back(-1);
    m_finish.push_back(-1);
    dropInterferences();
    styleShape(ais, -1, -1);
    displayShape(ais, true);
    m_centersValid = false;
    if (m_analysis == SurfaceAnalysis::Curvature) updateCurvatureMap();
    if (m_explode > 1e-9) applyExplode();
    if (m_showPlanes) updatePlanes();
    if (!m_refPlanes.empty()) updateRefPlanes();
    m_ctx->UpdateCurrentViewer();
    return static_cast<int>(m_shapes.size()) - 1;
}

void OcctViewport::setParts(const std::vector<geom::Part>& parts) {
    if (!initViewer()) return;
    // Même nombre de pièces (annuler / rétablir, recalcul) : le déplacement à la souris reste actif sur la même pièce.
    const int keepMove = parts.size() == m_shapes.size() ? m_dragMovePart : -1;
    MoveSnapFn keepSnap = m_moveSnap;
    endDragMove();
    cancelEdgePickFromView();
    clearCtrlEdges();
    for (const auto& s : m_shapes) m_ctx->Remove(s, false);
    m_shapes.clear();
    m_visible.clear();
    m_colors.clear();
    m_finish.clear();
    m_surfaces.clear();
    dropInterferences();
    m_measureSel.clear();
    m_pickedFace = TopoDS_Face();
    m_pickedIndex = -1;
    for (const auto& p : parts) {
        Handle(AIS_Shape) ais = makeAis(p.shape, p.surfaces);
        m_surfaces.push_back(p.surfaces);
        m_shapes.push_back(ais);
        m_visible.push_back(p.visible);
        m_colors.push_back(p.color);
        const geom::IndustrialMaterial* mat = geom::findMaterial(p.material);
        m_finish.push_back(mat ? static_cast<int>(mat->finish) : -1);
        styleShape(ais, p.color, m_finish.back());
        displayShape(ais, p.visible);
    }
    m_centersValid = false;
    if (m_analysis == SurfaceAnalysis::Curvature) updateCurvatureMap();
    if (m_explode > 1e-9) applyExplode();
    if (m_showPlanes) updatePlanes();
    updateRefPlanes();
    if (keepMove >= 0 && m_explode <= 1e-9) {
        m_dragMovePart = keepMove;
        m_moveSnap = std::move(keepSnap);
        attachManipulator();
    }
    m_ctx->UpdateCurrentViewer();
}

// Couleur unie sur un matériau satiné (le matériau par défaut, laiton, impose sa propre teinte).
void OcctViewport::styleShape(const Handle(AIS_Shape)& ais, int rgb, int finish) {
    styleShapeLook(ais, rgb, finish);
    // Zébrures : programme GLSL sur les faces ; carte de courbure : faces de la pièce invisibles (la carte colorée
    // est affichée à leur place), arêtes et sélection inchangées.
    if (!ais->Attributes()->HasOwnShadingAspect()) ais->Attributes()->SetupOwnShadingAspect(m_ctx->DefaultDrawer());
    ais->Attributes()->ShadingAspect()->Aspect()->SetShaderProgram(
        m_analysis == SurfaceAnalysis::Zebra ? zebraProgram() : Handle(Graphic3d_ShaderProgram)());
    if (m_analysis == SurfaceAnalysis::Curvature) ais->SetTransparency(1.0);
    else if (!m_interferenceAis.empty()) ais->SetTransparency(0.8);   // interférences : volumes rouges visibles au travers
    else if (const double opacity = finish < 0 || m_style == DisplayStyle::HiddenRemoved ? 1.0 : geom::finishOpacity(geom::MaterialFinish(finish)); opacity < 1)
        ais->SetTransparency(1.0 - opacity);   // verre, plastiques transparents
    else if (ais->IsTransparent()) ais->UnsetTransparency();
    styleSurfaces(ais, rgb, finish);
}

void OcctViewport::setInterferences(const std::vector<TopoDS_Shape>& volumes) {
    if (!m_ready) return;
    for (const auto& v : m_interferenceAis) m_ctx->Remove(v, Standard_False);
    m_interferenceAis.clear();
    for (const TopoDS_Shape& v : volumes) {
        Handle(AIS_Shape) ais = new AIS_Shape(v);
        ais->SetMaterial(Graphic3d_NameOfMaterial_Plastified);
        ais->SetColor(Quantity_Color(0.90, 0.08, 0.08, Quantity_TOC_sRGB));
        // Faces confondues avec celles des pièces : rouge tiré vers l'observateur, sans moiré.
        ais->Attributes()->ShadingAspect()->Aspect()->SetPolygonOffsets(Aspect_POM_Fill, 1.0f, -8.0f);
        m_ctx->Display(ais, AIS_Shaded, -1, Standard_False);   // pas sélectionnable : les clics restent pour les pièces
        m_interferenceAis.push_back(ais);
    }
    for (size_t i = 0; i < m_shapes.size(); ++i) {
        styleShape(m_shapes[i], m_colors[i], m_finish[i]);
        if (m_ctx->IsDisplayed(m_shapes[i])) m_ctx->Redisplay(m_shapes[i], Standard_False);
    }
    m_ctx->UpdateCurrentViewer();
}

void OcctViewport::focusInterference(int index) {
    if (!m_ready || m_interferenceAis.empty()) return;
    for (size_t k = 0; k < m_interferenceAis.size(); ++k) {
        const bool on = index < 0 || int(k) == index;
        m_interferenceAis[k]->SetColor(on ? Quantity_Color(0.90, 0.08, 0.08, Quantity_TOC_sRGB)
                                          : Quantity_Color(0.95, 0.65, 0.55, Quantity_TOC_sRGB));
        m_interferenceAis[k]->SetTransparency(on ? 0.0 : 0.6);
        m_ctx->Redisplay(m_interferenceAis[k], Standard_False);
    }
    if (index < 0 || index >= int(m_interferenceAis.size())) {
        fitAll();
        return;
    }
    Bnd_Box box;
    BRepBndLib::Add(m_interferenceAis[size_t(index)]->Shape(), box);
    if (!box.IsVoid()) {
        // Petit volume : cadrage élargi pour garder les pièces autour en vue.
        double x0, y0, z0, x1, y1, z1;
        box.Get(x0, y0, z0, x1, y1, z1);
        box.Enlarge(std::max({x1 - x0, y1 - y0, z1 - z0, 5.0}) * 1.5);
        m_view->FitAll(box, 0.05);
    }
    m_ctx->UpdateCurrentViewer();
}

void OcctViewport::dropInterferences() {
    if (m_interferenceAis.empty()) return;
    for (const auto& v : m_interferenceAis) m_ctx->Remove(v, Standard_False);
    m_interferenceAis.clear();
    for (size_t i = 0; i < m_shapes.size(); ++i) styleShape(m_shapes[i], m_colors[i], m_finish[i]);
    emit interferencesCleared();
}

Handle(Graphic3d_ShaderProgram) OcctViewport::zebraProgram() {
    if (!m_zebraProgram.IsNull()) return m_zebraProgram;
    // Reflet d'un environnement à bandes horizontales (latitude du rayon réfléchi), anticrénelé ; GLSL 1.10 à 1.50
    // (macros d'OpenCASCADE pour les entrées / sorties, en-tête choisi par OpenCASCADE selon le contexte).
    static const char* vs =
        "THE_SHADER_OUT vec3 vNormalView;\n"
        "THE_SHADER_OUT vec4 vPosView;\n"
        "THE_SHADER_OUT vec4 vPosWorld;\n"
        "void main()\n"
        "{\n"
        "  vPosWorld = occModelWorldMatrix * occVertex;\n"
        "  vPosView = occWorldViewMatrix * vPosWorld;\n"
        "  vNormalView = (occWorldViewMatrix * occModelWorldMatrix * vec4(occNormal, 0.0)).xyz;\n"
        "  gl_Position = occProjectionMatrix * vPosView;\n"
        "}\n";
    static const char* fs =
        "THE_SHADER_IN vec3 vNormalView;\n"
        "THE_SHADER_IN vec4 vPosView;\n"
        "THE_SHADER_IN vec4 vPosWorld;\n"
        "void main()\n"
        "{\n"
        "#if defined(THE_MAX_CLIP_PLANES) && (THE_MAX_CLIP_PLANES > 0)\n"
        "  for (int i = 0; i < THE_MAX_CLIP_PLANES; ++i)\n"
        "  {\n"
        "    if (i >= occClipPlaneCount) break;\n"
        "    vec4 eq = occClipPlaneEquations[i];\n"
        "    if (dot(eq.xyz, vPosWorld.xyz / vPosWorld.w) + eq.w < 0.0) discard;\n"
        "  }\n"
        "#endif\n"
        "  vec3 n = normalize(vNormalView);\n"
        "  if (!gl_FrontFacing) n = -n;\n"
        "  vec3 v = occProjectionMatrix[3][3] > 0.5 ? vec3(0.0, 0.0, 1.0) : normalize(-vPosView.xyz);\n"
        "  vec3 r = reflect(-v, n);\n"
        "  float a = asin(clamp(r.y, -1.0, 1.0)) * 12.0 / 3.14159265;\n"
        "  float d = abs(fract(a) - 0.5) - 0.25;\n"
        "  float s = clamp(0.5 + d / max(fwidth(a), 1.0e-4), 0.0, 1.0);\n"
        "  float shade = 0.78 + 0.22 * abs(n.z);\n"
        "  occSetFragColor(vec4(mix(vec3(0.06), vec3(0.97), s) * shade, 1.0));\n"
        "}\n";
    m_zebraProgram = new Graphic3d_ShaderProgram();
    m_zebraProgram->SetId("vlcad_zebra");
    m_zebraProgram->SetNbLightsMax(0);
    m_zebraProgram->SetNbClipPlanesMax(8);
    m_zebraProgram->AttachShader(Graphic3d_ShaderObject::CreateFromSource(Graphic3d_TOS_VERTEX, vs));
    m_zebraProgram->AttachShader(Graphic3d_ShaderObject::CreateFromSource(Graphic3d_TOS_FRAGMENT, fs));
    return m_zebraProgram;
}

void OcctViewport::setSurfaceAnalysis(SurfaceAnalysis analysis) {
    m_analysis = analysis;
    if (!m_ready) return;
    for (size_t i = 0; i < m_shapes.size(); ++i) {
        styleShape(m_shapes[i], m_colors[i], m_finish[i]);
        if (m_ctx->IsDisplayed(m_shapes[i])) m_ctx->Redisplay(m_shapes[i], Standard_False);
    }
    updateCurvatureMap();
    m_ctx->UpdateCurrentViewer();
}

void OcctViewport::updateCurvatureMap() {
    for (const auto& c : m_curvatureAis)
        if (!c.IsNull()) m_ctx->Remove(c, Standard_False);
    m_curvatureAis.clear();
    if (!m_colorScale.IsNull()) {
        m_ctx->Remove(m_colorScale, Standard_False);
        m_colorScale.Nullify();
    }
    m_curvatureMeshFaces = 0;
    if (!m_ready || m_analysis != SurfaceAnalysis::Curvature) return;
    m_curvatureAis.resize(m_shapes.size());
    for (size_t i = 0; i < m_shapes.size(); ++i) {
        if (!m_visible[i]) continue;
        geom::CurvatureMesh mesh;
        if (!geom::curvatureMesh(m_shapes[i]->Shape(), mesh).ok) continue;
        m_curvatureMeshFaces += mesh.meshFaces;
        Handle(Poly_Triangulation) tri = new Poly_Triangulation(static_cast<int>(mesh.nodes.size()),
                                                                static_cast<int>(mesh.triangles.size()), Standard_False);
        Handle(TColStd_HArray1OfInteger) colors = new TColStd_HArray1OfInteger(1, static_cast<int>(mesh.nodes.size()));
        for (size_t k = 0; k < mesh.nodes.size(); ++k) {
            tri->SetNode(static_cast<int>(k) + 1, mesh.nodes[k]);
            Quantity_Color c(0.55, 0.55, 0.57, Quantity_TOC_sRGB);   // courbure inconnue (face maillée) : gris
            if (mesh.curvature[k] >= 0)
                AIS_ColorScale::FindColor(geom::curvatureScale(mesh.curvature[k]), 0.0, geom::kCurvatureScaleMax, 256, c);
            // AIS_Triangulation : 0xAABBGGRR
            const auto byte = [](double v) { return static_cast<int>(std::lround(std::clamp(v, 0.0, 1.0) * 255.0)); };
            colors->SetValue(static_cast<int>(k) + 1, byte(c.Red()) | (byte(c.Green()) << 8) | (byte(c.Blue()) << 16) | (0xFF << 24));
        }
        for (size_t t = 0; t < mesh.triangles.size(); ++t)
            tri->SetTriangle(static_cast<int>(t) + 1, Poly_Triangle(mesh.triangles[t][0] + 1, mesh.triangles[t][1] + 1, mesh.triangles[t][2] + 1));
        // Sans normales et sans éclairage : couleurs franches, celles de l'échelle ; les arêtes de la pièce, tracées
        // par-dessus, gardent la lecture des formes.
        Handle(AIS_Triangulation) map = new AIS_Triangulation(tri);
        map->SetColors(colors);
        map->Attributes()->SetupOwnShadingAspect(m_ctx->DefaultDrawer());
        map->Attributes()->ShadingAspect()->Aspect()->SetShadingModel(Graphic3d_TypeOfShadingModel_Unlit);
        if (m_shapes[i]->HasTransformation()) map->SetLocalTransformation(m_shapes[i]->LocalTransformation());
        m_ctx->Display(map, 0, -1, Standard_False);   // mode 0 (seul dessiné par AIS_Triangulation), pas sélectionnable
        m_curvatureAis[i] = map;
    }
    if (std::none_of(m_curvatureAis.begin(), m_curvatureAis.end(), [](const auto& c) { return !c.IsNull(); })) return;
    // Échelle : rayon local, logarithmique, de R ≥ 1000 mm (bleu) à R ≤ 1 mm (rouge).
    Handle(AIS_ColorScale) scale = new AIS_ColorScale();
    scale->SetRange(0.0, geom::kCurvatureScaleMax);
    scale->SetNumberOfIntervals(6);
    scale->SetSmoothTransition(Standard_True);
    scale->SetLabelType(Aspect_TOCSD_USER);
    TColStd_SequenceOfExtendedString labels;
    for (const char* l : {"≥ 1000", "316", "100", "32", "10", "3.2", "≤ 1"}) labels.Append(TCollection_ExtendedString(l, Standard_True));
    scale->SetLabels(labels);
    scale->SetTitle(TCollection_ExtendedString(vt("Rayon local (mm)").toUtf8().constData(), Standard_True));
    scale->SetSize(28, 210);
    scale->SetTextHeight(13);
    {
        Handle(Prs3d_TextAspect) text = new Prs3d_TextAspect();
        text->SetColor(Quantity_NOC_WHITE);
        text->Aspect()->SetFont(Font_NOF_SANS_SERIF);
        scale->Attributes()->SetTextAspect(text);
    }
    scale->SetTransformPersistence(new Graphic3d_TransformPers(Graphic3d_TMF_2d, Aspect_TOTP_RIGHT_LOWER, Graphic3d_Vec2i(150, 20)));
    scale->SetZLayer(Graphic3d_ZLayerId_TopOSD);
    m_ctx->Display(scale, 0, -1, Standard_False);
    m_colorScale = scale;
}

void OcctViewport::styleShapeLook(const Handle(AIS_Shape)& ais, int rgb, int finish) {
    const bool hlr = m_style == DisplayStyle::HiddenRemoved;
    if (hlr) {
        // Lignes cachées supprimées, valable sur tout l'assemblage : faces pleines unies (non éclairées) qui masquent
        // par la profondeur les arêtes situées derrière elles, quelle que soit la pièce ; arêtes sombres par-dessus.
        // (Le calcul de lignes cachées d'OpenCASCADE travaille pièce par pièce et laisserait voir une pièce à travers
        // une autre.)
        ais->SetMaterial(Graphic3d_NameOfMaterial_Plastified);
        ais->SetColor(Quantity_Color(0.93, 0.94, 0.95, Quantity_TOC_sRGB));
        ais->Attributes()->ShadingAspect()->Aspect()->SetShadingModel(Graphic3d_TypeOfShadingModel_Unlit);
        ais->Attributes()->SetFaceBoundaryDraw(true);
        ais->Attributes()->SetFaceBoundaryAspect(new Prs3d_LineAspect(Quantity_Color(0.11, 0.13, 0.16, Quantity_TOC_sRGB), Aspect_TOL_SOLID, 1.4));
        return;
    }
    if (ais->Attributes()->HasOwnShadingAspect())
        ais->Attributes()->ShadingAspect()->Aspect()->SetShadingModel(Graphic3d_TypeOfShadingModel_DEFAULT);
    ais->Attributes()->UnsetOwnFaceBoundaryDraw();       // suit le style général (avec ou sans arêtes)
    if (ais->Attributes()->HasOwnFaceBoundaryAspect()) {  // arêtes par défaut (celles du contexte)
        const Handle(Graphic3d_AspectLine3d)& d = m_ctx->DefaultDrawer()->FaceBoundaryAspect()->Aspect();
        ais->Attributes()->SetFaceBoundaryAspect(new Prs3d_LineAspect(d->Color(), d->Type(), d->Width()));
    }
    if (rgb < 0) {
        ais->UnsetColor();
        ais->SetMaterial(Graphic3d_NameOfMaterial_Brass);
        return;
    }
    // Aspect selon le matériau de la pièce : métal brillant, plastique satiné, bois et élastomère mats.
    Graphic3d_NameOfMaterial m = Graphic3d_NameOfMaterial_Satin;
    switch (finish) {
    case static_cast<int>(geom::MaterialFinish::Metal): m = Graphic3d_NameOfMaterial_Metalized; break;
    case static_cast<int>(geom::MaterialFinish::Glass):
    case static_cast<int>(geom::MaterialFinish::ClearPlastic):
    case static_cast<int>(geom::MaterialFinish::Translucent):
    case static_cast<int>(geom::MaterialFinish::Plastic): m = Graphic3d_NameOfMaterial_Plastified; break;
    case static_cast<int>(geom::MaterialFinish::Wood):
    case static_cast<int>(geom::MaterialFinish::Rubber): m = Graphic3d_NameOfMaterial_Plastered; break;
    default: break;
    }
    ais->SetMaterial(m);
    ais->SetColor(Quantity_Color(((rgb >> 16) & 0xFF) / 255.0, ((rgb >> 8) & 0xFF) / 255.0, (rgb & 0xFF) / 255.0, Quantity_TOC_sRGB));
}

void OcctViewport::setShapeLook(int index, int rgb, int finish) {
    if (!m_ready || index < 0 || index >= static_cast<int>(m_shapes.size())) return;
    m_colors[static_cast<size_t>(index)] = rgb;
    m_finish[static_cast<size_t>(index)] = finish;
    const Handle(AIS_Shape)& ais = m_shapes[static_cast<size_t>(index)];
    styleShape(ais, rgb, finish);
    if (m_ctx->IsDisplayed(ais)) m_ctx->Redisplay(ais, Standard_False);
    m_ctx->UpdateCurrentViewer();
}

void OcctViewport::setShapeColor(int index, int rgb) {
    if (!m_ready || index < 0 || index >= static_cast<int>(m_shapes.size())) return;
    m_colors[static_cast<size_t>(index)] = rgb;
    const Handle(AIS_Shape)& ais = m_shapes[static_cast<size_t>(index)];
    styleShape(ais, rgb, m_finish[static_cast<size_t>(index)]);
    if (m_ctx->IsDisplayed(ais)) m_ctx->Redisplay(ais, Standard_False);
    m_ctx->UpdateCurrentViewer();
}

void OcctViewport::setShapeVisible(int index, bool on) {
    if (!m_ready || index < 0 || index >= static_cast<int>(m_shapes.size())) return;
    m_visible[static_cast<size_t>(index)] = on;
    displayShape(m_shapes[static_cast<size_t>(index)], on);
    if (m_analysis == SurfaceAnalysis::Curvature) updateCurvatureMap();
    if (!on) {
        // un élément masqué ne doit pas rester dans la sélection de mesure
        const size_t before = m_measureSel.size();
        std::erase_if(m_measureSel, [index](const Picked& p) { return p.part == index; });
        if (m_measureSel.size() != before) emit measureSelectionChanged();
    }
    m_ctx->UpdateCurrentViewer();
}

void OcctViewport::clear() {
    if (!m_ready) return;
    endDragMove();
    cancelEdgePickFromView();
    m_ctx->RemoveAll(false);
    m_curvatureAis.clear();
    if (!m_interferenceAis.empty()) {
        m_interferenceAis.clear();
        emit interferencesCleared();
    }
    m_colorScale.Nullify();
    m_shapes.clear();
    m_visible.clear();
    m_colors.clear();
    m_finish.clear();
    m_surfaces.clear();
    m_measureSel.clear();
    m_points.clear();
    m_pointMarkers.clear();
    m_ctrlEdges.clear();
    m_ctrlEdgePart = -1;
    m_edgeOverlay.Nullify();
    m_centersValid = false;
    m_dims.clear();
    m_tempDim.Nullify();
    m_overlay.Nullify();
    if (!m_cornerAxes.IsNull()) {   // repère d'angle : fait partie de la vue, pas du document
        m_ctx->Display(m_cornerAxes, false);
        m_ctx->Deactivate(m_cornerAxes);
    }
    m_refPlaneAis.clear();
    m_refPlaneLabels.clear();
    m_refAxisAis.clear();
    m_refPointAis.clear();
    m_refExtraLabels.clear();
    if (m_showPlanes || planesPickable()) updatePlanes();
    updateRefPlanes();
    m_ctx->UpdateCurrentViewer();
}

void OcctViewport::select(int index) {
    if (!m_ready || m_mode == PickMode::Measure || m_mode == PickMode::Points) return;
    if (m_mode == PickMode::Face && !m_pickedFace.IsNull() && index == m_pickedIndex) return;   // on garde la face choisie
    m_ctx->ClearSelected(false);
    if (index >= 0 && index < static_cast<int>(m_shapes.size()) && m_visible[static_cast<size_t>(index)])
        m_ctx->AddOrRemoveSelected(m_shapes[static_cast<size_t>(index)], false);
    m_ctx->UpdateCurrentViewer();
}

void OcctViewport::selectMany(const std::vector<int>& indices) {
    if (!m_ready || m_mode != PickMode::Part) return;
    m_ctx->ClearSelected(false);
    for (int index : indices)
        if (index >= 0 && index < static_cast<int>(m_shapes.size()) && m_visible[static_cast<size_t>(index)])
            m_ctx->AddOrRemoveSelected(m_shapes[static_cast<size_t>(index)], false);
    m_ctx->UpdateCurrentViewer();
}

void OcctViewport::setPickMode(PickMode mode) {
    m_mode = mode;
    m_pickedFace = TopoDS_Face();
    m_pickedIndex = -1;
    const bool hadMeasure = !m_measureSel.empty();
    m_measureSel.clear();
    const bool hadPoints = !m_points.empty();
    m_points.clear();
    if (!m_ready) return;
    clearCtrlEdges();
    showPointMarkers();
    m_ctx->ClearSelected(false);
    for (size_t i = 0; i < m_shapes.size(); ++i)
        if (m_visible[i]) activateModes(m_shapes[i]);
    if (m_tempDim && mode != PickMode::Measure && mode != PickMode::Points) {
        m_ctx->Remove(m_tempDim, false);
        m_tempDim.Nullify();
    }
    m_ctx->UpdateCurrentViewer();
    if (hadMeasure) emit measureSelectionChanged();
    if (hadPoints) emit pointPicksChanged();
}

void OcctViewport::clearPointPicks() {
    m_points.clear();
    if (m_ready) {
        showPointMarkers();
        if (m_tempDim) {
            m_ctx->Remove(m_tempDim, false);
            m_tempDim.Nullify();
        }
        m_ctx->UpdateCurrentViewer();
    }
    emit pointPicksChanged();
}

void OcctViewport::showPointMarkers() {
    for (const auto& m : m_pointMarkers) m_ctx->Remove(m, false);
    m_pointMarkers.clear();
    const Quantity_Color yellow(1.0, 0.85, 0.1, Quantity_TOC_RGB);
    for (size_t i = 0; i < m_points.size(); ++i) {
        Handle(AIS_Shape) s = new AIS_Shape(BRepBuilderAPI_MakeVertex(m_points[i].point).Vertex());
        s->Attributes()->SetPointAspect(new Prs3d_PointAspect(i == 0 ? Aspect_TOM_O_PLUS : Aspect_TOM_O_X, yellow, 3.0));
        s->SetColor(yellow);
        m_ctx->Display(s, AIS_WireFrame, -1, false);
        m_ctx->SetZLayer(s, Graphic3d_ZLayerId_Topmost);   // visible même derrière la pièce
        m_pointMarkers.push_back(s);
    }
}

// Point A puis point B : un sommet donne ses coordonnées exactes ; ailleurs, le point cliqué sur la face ou l'arête,
// attiré par un sommet de l'élément touché s'il est à moins de ~1,5 fois la tolérance de clic à l'écran.
// Clic dans le vide : on recommence ; 3e clic : nouvelle mesure.
void OcctViewport::handlePointsClick(const QPoint& pixel) {
    if (!m_ctx->HasDetected()) {
        clearPointPicks();
        return;
    }
    const Handle(StdSelect_BRepOwner) brep = Handle(StdSelect_BRepOwner)::DownCast(m_ctx->DetectedOwner());
    if (brep.IsNull() || !brep->HasShape()) return;
    const Handle(AIS_InteractiveObject) obj = m_ctx->DetectedInteractive();
    const gp_Trsf toWorld = obj->LocalTransformation();
    const TopoDS_Shape sub = brep->Shape();
    PointPick pk;
    pk.part = indexOf(obj);
    try {
        if (sub.ShapeType() == TopAbs_VERTEX) {
            pk.point = BRep_Tool::Pnt(TopoDS::Vertex(sub)).Transformed(toWorld);
            pk.kind = geom::tr("sommet");
        } else {
            if (m_ctx->MainSelector()->NbPicked() <= 0) return;
            pk.point = m_ctx->MainSelector()->PickedPoint(1);
            pk.kind = sub.ShapeType() == TopAbs_EDGE ? geom::tr("point sur une arête") : geom::tr("point sur une face");
            const double snap = 1.5 * clickSlop();
            double best = snap;
            for (TopExp_Explorer ex(sub, TopAbs_VERTEX); ex.More(); ex.Next()) {
                const gp_Pnt v = BRep_Tool::Pnt(TopoDS::Vertex(ex.Current())).Transformed(toWorld);
                Standard_Integer px = 0, py = 0;
                m_view->Convert(v.X(), v.Y(), v.Z(), px, py);
                const double d = std::hypot(double(px - pixel.x()), double(py - pixel.y()));
                if (d < best) {
                    best = d;
                    pk.point = v;
                    pk.kind = geom::tr("sommet");
                }
            }
        }
    } catch (const Standard_Failure&) {
        return;
    }
    if (m_points.size() >= 2) m_points.clear();
    m_points.push_back(pk);
    if (m_tempDim && m_points.size() == 1) {
        m_ctx->Remove(m_tempDim, false);
        m_tempDim.Nullify();
    }
    showPointMarkers();
    m_ctx->UpdateCurrentViewer();
    emit pointPicksChanged();
}

void OcctViewport::clearMeasureSelection() {
    m_measureSel.clear();
    if (m_ready) {
        m_ctx->ClearSelected(false);
        if (m_tempDim) {
            m_ctx->Remove(m_tempDim, false);
            m_tempDim.Nullify();
        }
        m_ctx->UpdateCurrentViewer();
    }
    emit measureSelectionChanged();
}

void OcctViewport::replaceShape(int index, const TopoDS_Shape& shape) {
    if (!m_ready || index < 0 || index >= static_cast<int>(m_shapes.size())) return;
    if (index == m_edgePickPart) cancelEdgePickFromView();   // arêtes de l'ancienne forme
    if (index == m_ctrlEdgePart) clearCtrlEdges();
    const bool manipHere = index == m_dragMovePart && !m_manip.IsNull();
    if (manipHere) {
        cancelMoveDrag();
        m_manip->Detach();
    }
    m_ctx->Remove(m_shapes[static_cast<size_t>(index)], false);
    dropInterferences();
    Handle(AIS_Shape) ais = makeAis(shape, m_surfaces[static_cast<size_t>(index)]);
    m_shapes[static_cast<size_t>(index)] = ais;
    styleShape(ais, m_colors[static_cast<size_t>(index)], m_finish[static_cast<size_t>(index)]);
    displayShape(ais, m_visible[static_cast<size_t>(index)]);
    if (manipHere) attachManipulator();
    m_pickedFace = TopoDS_Face();
    m_pickedIndex = -1;
    std::erase_if(m_measureSel, [index](const Picked& p) { return p.part == index; });
    m_centersValid = false;
    if (m_analysis == SurfaceAnalysis::Curvature) updateCurvatureMap();
    if (m_explode > 1e-9) applyExplode();
    m_ctx->UpdateCurrentViewer();
}

void OcctViewport::setStdView(StdView v) {
    if (!m_ready) return;
    switch (v) {
    case StdView::Front: m_view->SetProj(V3d_Yneg); break;
    case StdView::Top:   m_view->SetProj(V3d_Zpos); break;
    case StdView::Right: m_view->SetProj(V3d_Xpos); break;
    case StdView::Iso:   m_view->SetProj(V3d_XposYnegZpos); break;
    case StdView::Back:   m_view->SetProj(V3d_Ypos); break;
    case StdView::Bottom: m_view->SetProj(V3d_Zneg); break;
    case StdView::Left:   m_view->SetProj(V3d_Xneg); break;
    }
    fitAll();
}

void OcctViewport::fitAll() {
    if (!m_ready) return;
    // Cadrage sur les pièces seulement : les plans de référence sont retirés le temps du calcul.
    std::vector<Handle(AIS_InteractiveObject)> refs;
    for (int k = 0; k < 3; ++k)
        if (!m_planes[k].IsNull()) refs.push_back(m_planes[k]);
    if (!m_origin.IsNull()) refs.push_back(m_origin);
    bool anyPart = false;
    for (size_t i = 0; i < m_shapes.size(); ++i) anyPart = anyPart || m_visible[i];
    // Le repère d'angle et les noms des plans (taille en pixels) ne comptent jamais dans le cadrage.
    if (!m_cornerAxes.IsNull()) m_ctx->Erase(m_cornerAxes, false);
    for (int k = 0; k < 6; ++k)
        if (!m_planeLabels[k].IsNull()) m_ctx->Erase(m_planeLabels[k], false);
    for (const auto& l : m_refPlaneLabels)
        if (!l.IsNull()) m_ctx->Erase(l, false);
    for (const auto& l : m_refExtraLabels)
        if (!l.IsNull()) m_ctx->Erase(l, false);
    if (anyPart)
        for (const auto& r : refs) m_ctx->Erase(r, false);
    // Perspective : le cadrage d'OpenCASCADE se fait sur la sphère englobante, les coins proches de l'œil
    // débordent ; marge plus large.
    m_view->FitAll(m_perspective ? 0.2 : 0.05, false);
    if (anyPart)
        for (const auto& r : refs) {
            m_ctx->Display(r, false);
            if (!planesPickable() || r == m_origin) m_ctx->Deactivate(r);
        }
    for (const auto& v : {&m_refPlaneLabels, &m_refExtraLabels})
        for (const auto& l : *v)
            if (!l.IsNull()) {
                m_ctx->Display(l, false);
                m_ctx->Deactivate(l);
            }
    if (!m_cornerAxes.IsNull()) {
        m_ctx->Display(m_cornerAxes, false);
        m_ctx->Deactivate(m_cornerAxes);
    }
    updatePlaneLabelSides();
    m_view->ZFitAll();
    m_view->Redraw();
}

// ---------- Vue éclatée ----------

void OcctViewport::setExplodeFactor(double f) {
    m_explode = std::max(0.0, f);
    if (m_explode > 1e-9) endDragMove();
    if (!m_ready) return;
    applyExplode();
    m_ctx->UpdateCurrentViewer();
}

void OcctViewport::applyExplode() {
    if (!m_centersValid) {
        m_centers.assign(m_shapes.size(), gp_Pnt());
        Bnd_Box all;
        for (size_t i = 0; i < m_shapes.size(); ++i) {
            Bnd_Box b;
            BRepBndLib::Add(m_shapes[i]->Shape(), b);
            if (b.IsVoid()) continue;
            double x0, y0, z0, x1, y1, z1;
            b.Get(x0, y0, z0, x1, y1, z1);
            m_centers[i] = gp_Pnt((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
            if (m_visible[i]) all.Add(b);
        }
        if (!all.IsVoid()) {
            double x0, y0, z0, x1, y1, z1;
            all.Get(x0, y0, z0, x1, y1, z1);
            m_assemblyCenter = gp_Pnt((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
        }
        m_centersValid = true;
    }
    for (size_t i = 0; i < m_shapes.size(); ++i) {
        if (m_explode <= 1e-9) {
            if (m_shapes[i]->HasTransformation()) m_ctx->ResetLocation(m_shapes[i]);
            continue;
        }
        gp_Trsf t;
        t.SetTranslation(gp_Vec(m_assemblyCenter, m_centers[i]) * m_explode);
        m_ctx->SetLocation(m_shapes[i], TopLoc_Location(t));
    }
    for (size_t i = 0; i < m_curvatureAis.size() && i < m_shapes.size(); ++i) {   // la carte suit sa pièce
        if (m_curvatureAis[i].IsNull()) continue;
        if (m_shapes[i]->HasTransformation()) m_ctx->SetLocation(m_curvatureAis[i], TopLoc_Location(m_shapes[i]->LocalTransformation()));
        else m_ctx->ResetLocation(m_curvatureAis[i]);
    }
    if (m_tempDim && m_explode > 1e-9) {   // une cote provisoire ne correspond plus aux pièces déplacées
        m_ctx->Remove(m_tempDim, false);
        m_tempDim.Nullify();
    }
}

// ---------- Esquisse dans la vue 3D ----------

void OcctViewport::setSketchOverlay(const TopoDS_Shape& edges) {
    if (!m_ready && edges.IsNull()) return;   // rien à effacer, et la vue n'est pas encore affichée
    if (!initViewer()) return;
    if (m_overlay) {
        m_ctx->Remove(m_overlay, false);
        m_overlay.Nullify();
    }
    if (!edges.IsNull()) {
        m_overlay = new AIS_Shape(edges);
        m_overlay->SetColor(Quantity_Color(0.0078, 0.51, 0.92, Quantity_TOC_RGB));   // bleu VLCAD
        m_overlay->SetWidth(2.0);
        m_ctx->Display(m_overlay, AIS_WireFrame, -1, false);
        m_ctx->Deactivate(m_overlay);
        m_ctx->SetZLayer(m_overlay, Graphic3d_ZLayerId_Topmost);   // visible même sur une face de la pièce
    }
    m_ctx->UpdateCurrentViewer();
}

// ---------- Cotes ----------

double OcctViewport::modelSize() const {
    Bnd_Box box;
    for (size_t i = 0; i < m_shapes.size(); ++i)
        if (m_visible[i]) BRepBndLib::Add(m_shapes[i]->Shape(), box);
    if (box.IsVoid()) return 100.0;
    return std::max(1.0, std::sqrt(box.SquareExtent()));
}

Handle(PrsDim_Dimension) OcctViewport::makeDimension(const geom::MeasureAnnotation& a) const {
    using T = geom::MeasureAnnotation::Type;
    const double size = modelSize();
    Handle(PrsDim_Dimension) dim;
    try {
        if (a.type == T::Length) {
            if (a.p1.Distance(a.p2) < 1e-6) return dim;
            // plan de cote contenant les deux points, orienté le plus possible face à la caméra
            const gp_Vec d(a.p1, a.p2);
            Standard_Real vx, vy, vz;
            m_view->Proj(vx, vy, vz);
            gp_Vec n(vx, vy, vz);
            n -= d.Normalized() * n.Dot(d.Normalized());
            if (n.Magnitude() < 1e-6) {
                n = d.Crossed(gp_Vec(0, 0, 1));
                if (n.Magnitude() < 1e-6) n = d.Crossed(gp_Vec(1, 0, 0));
            }
            auto* len = new PrsDim_LengthDimension(a.p1, a.p2, gp_Pln(a.p1, gp_Dir(n)));
            len->SetFlyout(size * 0.04);
            dim = len;
        } else if (a.type == T::Diameter) {
            const gp_Vec radial(a.center, a.p1);
            const double r = radial.Magnitude();
            if (r < 1e-6) return dim;
            gp_Vec x = radial - gp_Vec(a.normal) * radial.Dot(gp_Vec(a.normal));
            if (x.Magnitude() < 1e-9) return dim;
            const gp_Circ circ(gp_Ax2(a.center, a.normal, gp_Dir(x)), r);
            auto* dia = new PrsDim_DiameterDimension(circ);
            dia->SetSpecialSymbol(QChar(0x00D8).unicode());
            dia->SetDisplaySpecialSymbol(PrsDim_DisplaySpecialSymbol_Before);
            dim = dia;
        } else if (a.type == T::Angle) {
            auto* ang = new PrsDim_AngleDimension(a.p1, a.center, a.p2);
            ang->SetFlyout(std::min(a.center.Distance(a.p1), a.center.Distance(a.p2)) * 0.6);
            dim = ang;
        }
    } catch (const Standard_Failure&) {
        return Handle(PrsDim_Dimension)();
    }
    if (dim.IsNull() || !dim->IsValid()) return Handle(PrsDim_Dimension)();

    Handle(Prs3d_DimensionAspect) asp = new Prs3d_DimensionAspect();
    const Quantity_Color yellow(1.0, 0.82, 0.15, Quantity_TOC_RGB);
    asp->MakeText3d(false);              // texte à l'écran, toujours lisible
    asp->MakeTextShaded(false);
    asp->MakeArrows3d(false);
    asp->TextAspect()->SetHeight(17.0);
    asp->TextAspect()->Aspect()->SetFont(Font_NOF_SANS_SERIF);   // Arial (Windows), DejaVu / Noto (Linux)
    asp->SetCommonColor(yellow);
    asp->ArrowAspect()->SetLength(size * 0.015);
    asp->SetValueStringFormat(a.type == T::Angle ? "%.2f" : "%.3f");
    dim->SetDimensionAspect(asp);
    return dim;
}

void OcctViewport::showAnnotation(const geom::MeasureAnnotation& a) {
    if (!m_ready) return;
    if (m_tempDim) {
        m_ctx->Remove(m_tempDim, false);
        m_tempDim.Nullify();
    }
    m_tempDim = makeDimension(a);
    if (m_tempDim) {
        m_ctx->Display(m_tempDim, false);
        m_ctx->SetZLayer(m_tempDim, Graphic3d_ZLayerId_Topmost);   // jamais cachée par la pièce
        m_ctx->Deactivate(m_tempDim);   // une cote ne se sélectionne pas
    }
    m_ctx->UpdateCurrentViewer();
}

bool OcctViewport::keepAnnotation() {
    if (!m_tempDim) return false;
    m_dims.push_back(m_tempDim);
    m_tempDim.Nullify();
    return true;
}

void OcctViewport::clearAnnotations() {
    if (!m_ready) return;
    for (const auto& d : m_dims) m_ctx->Remove(d, false);
    m_dims.clear();
    if (m_tempDim) m_ctx->Remove(m_tempDim, false);
    m_tempDim.Nullify();
    m_ctx->UpdateCurrentViewer();
}

// ---------- Événements ----------

void OcctViewport::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    initViewer();
    if (m_ready) {
        m_view->MustBeResized();
        // La fenêtre native peut recevoir sa taille définitive juste après l'affichage : nouvelle vérification.
        QTimer::singleShot(0, this, [this] { syncWindowSize(); if (m_ready) m_view->Redraw(); });
    }
}

void OcctViewport::paintEvent(QPaintEvent*) {
    if (!m_ready) return;
    syncWindowSize();
    m_view->Redraw();
}

void OcctViewport::resizeEvent(QResizeEvent*) {
    if (m_ready) m_view->MustBeResized();
}

void OcctViewport::mousePressEvent(QMouseEvent* e) {
    if (!m_ready) return;
    m_last = m_press = toPixels(e->position());
    m_dragged = false;
    // Déplacement à la souris : une flèche du trièdre est sous le curseur (activée au survol).
    if (e->button() == Qt::LeftButton && isDragMoving() && !m_manip.IsNull()) {
        m_ctx->MoveTo(m_press.x(), m_press.y(), m_view, false);
        if (m_manip->HasActiveMode() && m_manip->ActiveMode() == AIS_MM_Translation) {
            const gp_Ax2 pos = m_manip->Position();
            const int axis = m_manip->ActiveAxisIndex();
            m_moveDir = axis == 0 ? pos.XDirection() : axis == 1 ? pos.YDirection() : pos.Direction();
            m_manip->StartTransform(m_press.x(), m_press.y(), m_view);
            m_moveActive = true;
            m_moveT = 0;
            emit dragMoveAxisGrabbed(m_dragMovePart, m_moveDir);
            return;
        }
    }
    // Glisser en respectant les contraintes : la pièce sous le curseur est saisie au point cliqué.
    if (e->button() == Qt::LeftButton && m_mateDrag && !(e->modifiers() & Qt::AltModifier)) {
        m_ctx->MoveTo(m_press.x(), m_press.y(), m_view, false);
        const int part = m_ctx->HasDetected() ? indexOf(m_ctx->DetectedInteractive()) : -1;
        if (part >= 0 && m_ctx->MainSelector()->NbPicked() > 0) {
            m_mateDragPart = part;
            m_mateGrab = m_mateTarget = m_ctx->MainSelector()->PickedPoint(1);
            double vx, vy, vz;
            m_view->Proj(vx, vy, vz);
            m_mateNormal = gp_Dir(vx, vy, vz);
            setCursor(Qt::ClosedHandCursor);
            return;
        }
    }
    // Alt (Option sur Mac) + clic gauche glissé : rotation, pour les souris et trackpads sans bouton du milieu.
    if (e->button() == Qt::LeftButton && (e->modifiers() & Qt::AltModifier)) {
        m_altRotate = true;
        m_view->StartRotation(m_last.x(), m_last.y());
        return;
    }
    // Molette enfoncée : rotation ; avec Maj ou Ctrl (comme SolidWorks) : translation.
    if (e->button() == Qt::MiddleButton && !(e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier)))
        m_view->StartRotation(m_last.x(), m_last.y());
}

void OcctViewport::mouseMoveEvent(QMouseEvent* e) {
    if (!m_ready) return;
    const QPoint p = toPixels(e->position());
    if (m_mateDragPart >= 0 && (e->buttons() & Qt::LeftButton)) {
        gp_Pnt t;
        if (mateDragPoint(p, t)) {
            m_mateTarget = t;
            emit mateDragMoved(m_mateDragPart, m_mateGrab, t);
        }
        m_dragged = true;
        m_last = p;
        return;
    }
    if (m_moveActive && (e->buttons() & Qt::LeftButton)) {
        gp_Trsf raw;
        if (m_manip->ObjectTransformation(p.x(), p.y(), m_view, raw)) {
            const gp_XYZ v = raw.TranslationPart();
            const double t0 = v.X() * m_moveDir.X() + v.Y() * m_moveDir.Y() + v.Z() * m_moveDir.Z();
            const double mmPerPx = m_view->Convert(100) / 100.0;
            QString label;
            const double t = m_moveSnap ? m_moveSnap(t0, mmPerPx, (e->modifiers() & Qt::ShiftModifier) != 0, &label) : t0;
            m_moveT = t;
            gp_Trsf tr;
            tr.SetTranslation(gp_Vec(m_moveDir) * t);
            m_manip->Transform(tr);
            setDragMoveInfo(label);
            m_view->Redraw();
        }
        m_dragged = true;
        m_last = p;
        return;
    }
    if (m_altRotate && (e->buttons() & Qt::LeftButton)) {
        m_view->Rotation(p.x(), p.y());
        updatePlaneLabelSides();
        m_dragged = true;
        m_view->Redraw();
        m_last = p;
        return;
    }
    if (e->buttons() & Qt::MiddleButton) {
        if (e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier))
            m_view->Pan(p.x() - m_last.x(), m_last.y() - p.y());
        else {
            m_view->Rotation(p.x(), p.y());
            updatePlaneLabelSides();
        }
        m_dragged = true;
        m_view->Redraw();
    } else if ((e->buttons() & Qt::RightButton) && (m_dragged || (p - m_press).manhattanLength() > clickSlop())) {
        // Clic droit glissé : translation de la vue (un clic droit sans glisser ouvre le menu).
        m_view->Pan(p.x() - m_last.x(), m_last.y() - p.y());
        m_dragged = true;
        m_view->Redraw();
    } else if (e->buttons() == Qt::NoButton) {
        m_ctx->MoveTo(p.x(), p.y(), m_view, true);   // survol
        if (m_mode == PickMode::Measure && m_hoverMeasure && !isEdgePicking()) updateHoverInfo(e->globalPosition().toPoint());
    } else if ((p - m_press).manhattanLength() > clickSlop()) {
        m_dragged = true;
    }
    m_last = p;
}

void OcctViewport::handleMeasureClick() {
    if (!m_ctx->HasDetected()) {
        clearMeasureSelection();
        return;
    }
    const Handle(SelectMgr_EntityOwner) owner = m_ctx->DetectedOwner();
    const Handle(StdSelect_BRepOwner) brep = Handle(StdSelect_BRepOwner)::DownCast(owner);
    if (brep.IsNull() || !brep->HasShape()) return;
    Picked pk;
    pk.shape = brep->Shape();
    pk.part = indexOf(m_ctx->DetectedInteractive());
    pk.point = m_ctx->MainSelector()->NbPicked() > 0 ? m_ctx->MainSelector()->PickedPoint(1) : gp_Pnt();

    // Re-cliquer un élément déjà choisi le retire ; un 3e élément recommence une nouvelle mesure.
    for (size_t i = 0; i < m_measureSel.size(); ++i) {
        if (m_measureSel[i].shape.IsSame(pk.shape)) {
            m_ctx->AddOrRemoveSelected(owner, false);
            m_measureSel.erase(m_measureSel.begin() + static_cast<std::ptrdiff_t>(i));
            m_ctx->UpdateCurrentViewer();
            emit measureSelectionChanged();
            return;
        }
    }
    if (m_measureSel.size() >= 2) {
        m_ctx->ClearSelected(false);
        m_measureSel.clear();
    }
    m_ctx->AddOrRemoveSelected(owner, false);
    m_measureSel.push_back(pk);
    m_ctx->UpdateCurrentViewer();
    emit measureSelectionChanged();
}

void OcctViewport::mouseReleaseEvent(QMouseEvent* e) {
    if (!m_ready) return;
    if (m_altRotate && e->button() == Qt::LeftButton) {   // fin de la rotation Alt + clic gauche (pas un clic)
        m_altRotate = false;
        return;
    }
    if (m_mateDragPart >= 0 && e->button() == Qt::LeftButton) {
        const int part = m_mateDragPart;
        m_mateDragPart = -1;
        setCursor(Qt::OpenHandCursor);
        if (m_dragged && m_mateTarget.Distance(m_mateGrab) > 1e-9) emit mateDragReleased(part, m_mateGrab, m_mateTarget);
        else clearPreviewMoves();
        return;
    }
    if (m_moveActive && e->button() == Qt::LeftButton) {
        const double t = m_moveT;
        const gp_Dir d = m_moveDir;
        const int part = m_dragMovePart;
        cancelMoveDrag();               // l'affichage revient au départ ; le document applique la course
        setDragMoveInfo(QString());
        m_ctx->UpdateCurrentViewer();
        if (std::abs(t) > 1e-9) emit dragMoveFinished(part, d, t);
        return;
    }
    if (m_dragged) return;
    if (isEdgePicking()) {
        if (e->button() != Qt::LeftButton) return;
        const QPoint p = toPixels(e->position());
        m_ctx->MoveTo(p.x(), p.y(), m_view, false);
        if (!m_ctx->HasDetected() || indexOf(m_ctx->DetectedInteractive()) != m_edgePickPart) return;
        const Handle(StdSelect_BRepOwner) brep = Handle(StdSelect_BRepOwner)::DownCast(m_ctx->DetectedOwner());
        if (brep.IsNull() || !brep->HasShape()) return;
        const TopoDS_Shape s = brep->Shape();
        if (m_pickFaces) {
            if (s.ShapeType() != TopAbs_FACE) return;
            const auto it = std::find_if(m_pickedFaces.begin(), m_pickedFaces.end(), [&s](const TopoDS_Face& f) { return f.IsSame(s); });
            if (it != m_pickedFaces.end()) m_pickedFaces.erase(it);
            else m_pickedFaces.push_back(TopoDS::Face(s));
            updateEdgeOverlay();
            emit edgePickChanged(int(m_pickedFaces.size()));
            return;
        }
        auto indexOfEdge = [this](const TopoDS_Shape& e) {
            for (size_t i = 0; i < m_pickedEdges.size(); ++i)
                if (m_pickedEdges[i].IsSame(e)) return int(i);
            return -1;
        };
        if (s.ShapeType() == TopAbs_EDGE) {
            const int k = indexOfEdge(s);
            if (k >= 0) m_pickedEdges.erase(m_pickedEdges.begin() + k);
            else m_pickedEdges.push_back(TopoDS::Edge(s));
        } else if (s.ShapeType() == TopAbs_FACE) {
            const std::vector<TopoDS_Edge> fe = geom::faceEdges(s);
            bool all = !fe.empty();
            for (const auto& e : fe) all = all && indexOfEdge(e) >= 0;
            for (const auto& e : fe) {
                const int k = indexOfEdge(e);
                if (all && k >= 0) m_pickedEdges.erase(m_pickedEdges.begin() + k);
                else if (!all && k < 0) m_pickedEdges.push_back(e);
            }
        }
        updateEdgeOverlay();
        emit edgePickChanged(int(m_pickedEdges.size()));
        return;
    }
    if (isDragMoving()) {
        const QPoint p = toPixels(e->position());
        if (e->button() == Qt::RightButton) {
            endDragMove();
            emit dragMoveEnded();
            return;
        }
        if (e->button() == Qt::LeftButton) {
            m_ctx->MoveTo(p.x(), p.y(), m_view, false);
            if (m_ctx->HasDetected()) {
                const int part = indexOf(m_ctx->DetectedInteractive());
                if (part >= 0 && part != m_dragMovePart) emit dragMovePartClicked(part);
            }
        }
        return;
    }
    if (isRefPicking()) {
        if (e->button() == Qt::RightButton) {
            endRefPick();
            emit refPickCancelled();
            return;
        }
        if (e->button() != Qt::LeftButton) return;
        const QPoint p = toPixels(e->position());
        m_ctx->MoveTo(p.x(), p.y(), m_view, false);
        hideHoverInfo();
        handleRefPickClick();
        return;
    }
    if (m_supportPick) {
        if (e->button() == Qt::RightButton) {
            endSketchSupportPick();
            emit sketchSupportPickCancelled();
            return;
        }
        if (e->button() != Qt::LeftButton) return;
        const QPoint p = toPixels(e->position());
        m_ctx->MoveTo(p.x(), p.y(), m_view, false);
        if (!m_ctx->HasDetected()) return;
        const Handle(AIS_InteractiveObject) obj = m_ctx->DetectedInteractive();
        for (int k = 0; k < 3; ++k)
            if (!m_planes[k].IsNull() && obj.get() == m_planes[k].get()) {
                endSketchSupportPick();
                emit sketchSupportPicked(k, -1, TopoDS_Face());
                return;
            }
        for (size_t k = 0; k < m_refPlaneAis.size(); ++k)
            if (!m_refPlaneAis[k].IsNull() && obj.get() == m_refPlaneAis[k].get()) {
                endSketchSupportPick();
                emit sketchSupportPicked(100 + int(k), -1, TopoDS_Face());
                return;
            }
        const int part = indexOf(obj);
        if (part >= 0 && m_ctx->HasDetectedShape() && m_ctx->DetectedShape().ShapeType() == TopAbs_FACE) {
            const TopoDS_Face face = TopoDS::Face(m_ctx->DetectedShape());
            endSketchSupportPick();
            emit sketchSupportPicked(-1, part, face);
        }
        return;
    }
    if (e->button() == Qt::RightButton && m_mateDrag) {   // clic droit : quitte le glisser contraint
        endMateDrag();
        emit mateDragEnded();
        return;
    }
    if (e->button() == Qt::RightButton) {
        // Clic droit : l'élément sous le curseur est retenu (pièce + face), et en sélection de pièces ou de faces
        // il devient la sélection courante ; puis menu contextuel. En mode mesure, la mesure en cours est gardée.
        const QPoint p = toPixels(e->position());
        m_ctx->MoveTo(p.x(), p.y(), m_view, false);
        computeContextPick();
        if (m_mode != PickMode::Measure && m_mode != PickMode::Points) pickDetected();
        emit contextMenuRequested(e->globalPosition().toPoint());
        return;
    }
    if (e->button() != Qt::LeftButton) return;
    const QPoint p = toPixels(e->position());
    m_ctx->MoveTo(p.x(), p.y(), m_view, false);
    if (m_mode == PickMode::Measure) {
        hideHoverInfo();
        handleMeasureClick();
        return;
    }
    if (m_mode == PickMode::Points) {
        handlePointsClick(p);
        return;
    }
    // Ctrl+clic près d'une arête : l'arête est ajoutée (ou retirée) de la sélection d'arêtes, pour un congé ou un
    // chanfrein sur toutes en une fois ; la barre d'outils contextuelle les propose. Ailleurs, Ctrl+clic garde son rôle.
    if ((e->modifiers() & Qt::ControlModifier) && m_ctx->HasDetected()) {
        computeContextPick();
        if (m_ctxPick.part >= 0 && !m_ctxPick.edge.IsNull()) {
            toggleCtrlEdge(m_ctxPick.part, m_ctxPick.edge);
            m_ctx->UpdateCurrentViewer();
            emit ctrlEdgesChanged(int(m_ctrlEdges.size()));
            if (!m_ctxPick.face.IsNull()) emit faceClicked(e->globalPosition().toPoint());
            return;
        }
        // Arêtes déjà choisies sur cette pièce et Ctrl+clic à côté d'une arête : on garde le choix (pas de
        // sélection de pièce qui ferait disparaître la barre d'outils).
        if (!m_ctrlEdges.empty() && m_ctxPick.part == m_ctrlEdgePart) {
            if (!m_ctxPick.face.IsNull()) emit faceClicked(e->globalPosition().toPoint());
            return;
        }
    }
    pickDetected();
    // Clic simple sur une pièce : face et arête touchées, pour la barre d'outils contextuelle (sauf Ctrl / Maj :
    // ajout à la sélection). Un clic simple abandonne la sélection d'arêtes faite au Ctrl+clic.
    if (!(e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))) {
        if (!m_ctrlEdges.empty()) {
            clearCtrlEdges();
            m_ctx->UpdateCurrentViewer();
        }
        if (m_ctx->HasDetected()) {
            computeContextPick();
            if (m_ctxPick.part >= 0 && !m_ctxPick.face.IsNull()) emit faceClicked(e->globalPosition().toPoint());
        }
    }
}

bool OcctViewport::toggleCtrlEdge(int part, const TopoDS_Edge& e) {
    if (part != m_ctrlEdgePart) {   // autre pièce : nouvelle sélection
        m_ctrlEdges.clear();
        m_ctrlEdgePart = part;
    }
    for (size_t i = 0; i < m_ctrlEdges.size(); ++i)
        if (m_ctrlEdges[i].IsSame(e)) {
            m_ctrlEdges.erase(m_ctrlEdges.begin() + long(i));
            if (m_ctrlEdges.empty()) m_ctrlEdgePart = -1;
            updateEdgeOverlay();
            return false;
        }
    m_ctrlEdges.push_back(e);
    updateEdgeOverlay();
    return true;
}

void OcctViewport::clearCtrlEdges() {
    const bool had = !m_ctrlEdges.empty();
    m_ctrlEdges.clear();
    m_ctrlEdgePart = -1;
    if (m_ready && m_edgePickPart < 0) updateEdgeOverlay();
    if (had) emit ctrlEdgesChanged(0);
}

void OcctViewport::pickDetected() {
    if (m_ctx->HasDetected())
        m_ctx->SelectDetected();
    else
        m_ctx->ClearSelected(false);
    m_ctx->UpdateCurrentViewer();
    int picked = -1;
    m_pickedFace = TopoDS_Face();
    m_ctx->InitSelected();
    if (m_ctx->MoreSelected()) {
        picked = indexOf(m_ctx->SelectedInteractive());
        if (m_mode == PickMode::Face) {
            const TopoDS_Shape sub = m_ctx->SelectedShape();
            if (!sub.IsNull() && sub.ShapeType() == TopAbs_FACE) m_pickedFace = TopoDS::Face(sub);
        }
    }
    m_pickedIndex = picked;
    emit shapePicked(picked);
}

void OcctViewport::computeContextPick() {
    computeContextFace();
    findContextEdge();
}

void OcctViewport::computeContextFace() {
    m_ctxPick = {};
    if (!m_ctx->HasDetected()) return;
    const Handle(AIS_InteractiveObject) obj = m_ctx->DetectedInteractive();
    const int idx = indexOf(obj);
    if (idx < 0) return;
    m_ctxPick.part = idx;
    const auto& sel = m_ctx->MainSelector();
    if (sel->NbPicked() > 0) {
        m_ctxPick.point = sel->PickedPoint(1);
        m_ctxPick.hasPoint = true;
    }
    try {
        if (m_ctx->HasDetectedShape()) {
            const TopoDS_Shape det = m_ctx->DetectedShape();
            if (!det.IsNull() && det.ShapeType() == TopAbs_FACE) {
                m_ctxPick.face = TopoDS::Face(det);
                return;
            }
        }
        // Sélection de pièces (ou arête / sommet en mesure) : face de la pièce la plus proche du point touché,
        // dans le repère de la pièce (la vue éclatée la déplace).
        const TopoDS_Shape& shape = m_shapes[size_t(idx)]->Shape();
        std::vector<TopoDS_Face> faces;
        for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) faces.push_back(TopoDS::Face(ex.Current()));
        if (faces.size() == 1) { m_ctxPick.face = faces.front(); return; }
        if (!m_ctxPick.hasPoint || faces.empty()) return;
        const gp_Pnt local = m_ctxPick.point.Transformed(obj->LocalTransformation().Inverted());
        const TopoDS_Vertex v = BRepBuilderAPI_MakeVertex(local);
        double best = 1e300;
        for (const TopoDS_Face& f : faces) {
            Bnd_Box b;
            BRepBndLib::Add(f, b);
            if (b.IsVoid()) continue;
            b.Enlarge(1e-3 + 1e-4 * std::sqrt(b.SquareExtent()));
            if (b.IsOut(local)) continue;
            BRepExtrema_DistShapeShape d(v, f);
            if (d.IsDone() && d.Value() < best) {
                best = d.Value();
                m_ctxPick.face = f;
            }
        }
    } catch (const Standard_Failure&) {
        m_ctxPick.face.Nullify();
    }
}

void OcctViewport::findContextEdge() {
    // Arête de la face touchée la plus proche du point cliqué, si elle est à moins de ~8 pixels à l'écran.
    if (m_ctxPick.part < 0 || m_ctxPick.face.IsNull() || !m_ctxPick.hasPoint) return;
    try {
        const Handle(AIS_InteractiveObject)& obj = m_shapes[size_t(m_ctxPick.part)];
        const gp_Pnt local = m_ctxPick.point.Transformed(obj->LocalTransformation().Inverted());
        const TopoDS_Vertex v = BRepBuilderAPI_MakeVertex(local);
        const double tol = m_view->Convert(8);   // 8 pixels en millimètres à l'échelle actuelle
        double best = tol;
        for (TopExp_Explorer ex(m_ctxPick.face, TopAbs_EDGE); ex.More(); ex.Next()) {
            const TopoDS_Edge e = TopoDS::Edge(ex.Current());
            if (BRep_Tool::Degenerated(e)) continue;
            BRepExtrema_DistShapeShape d(v, e);
            if (d.IsDone() && d.Value() < best) {
                best = d.Value();
                m_ctxPick.edge = e;
            }
        }
    } catch (const Standard_Failure&) {
        m_ctxPick.edge.Nullify();
    }
}

void OcctViewport::updateHoverInfo(const QPoint& globalPos) {
    if (!m_ctx->HasDetected()) {
        hideHoverInfo();
        return;
    }
    const Handle(SelectMgr_EntityOwner) owner = m_ctx->DetectedOwner();
    const Handle(StdSelect_BRepOwner) brep = Handle(StdSelect_BRepOwner)::DownCast(owner);
    // Pièces seulement (pas les plans Face / Dessus / Droite ni les plans de référence).
    if (brep.IsNull() || !brep->HasShape() || indexOf(m_ctx->DetectedInteractive()) < 0) {
        hideHoverInfo();
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool same = owner == m_hoverOwner;
    // Même élément : on ne recalcule que si la valeur dépend du point (courbure), au plus toutes les 80 ms.
    if (!same || (m_hoverLocal && now - m_hoverLastMs > 80)) {
        m_hoverLastMs = now;
        m_hoverOwner = owner;
        const std::optional<gp_Pnt> pt = m_ctx->MainSelector()->NbPicked() > 0
                                             ? std::optional<gp_Pnt>(m_ctx->MainSelector()->PickedPoint(1)) : std::nullopt;
        geom::MeasureResult r;
        try {
            r = geom::measureOne(brep->Shape(), pt);
        } catch (const Standard_Failure&) {
            hideHoverInfo();
            return;
        }
        QStringList lines{QStringLiteral("<b>%1</b>").arg(QString::fromStdString(r.title).toHtmlEscaped())};
        int shown = 0;
        m_hoverLocal = false;
        for (const geom::MeasureItem& it : r.items) {
            if (it.kind == geom::MeasureKind::Info || it.kind == geom::MeasureKind::Coordinate) continue;
            if (it.kind == geom::MeasureKind::Curvature) m_hoverLocal = true;
            lines << QStringLiteral("%1 : %2").arg(QString::fromStdString(it.label).toHtmlEscaped(),
                                                  QString::fromStdString(geom::formatValue(it)).toHtmlEscaped());
            if (++shown == 4) break;
        }
        m_hoverText = lines.join(QStringLiteral("<br>"));
    }
    QToolTip::showText(globalPos + QPoint(18, 18), m_hoverText, this, QRect(), 30000);
}

void OcctViewport::hideHoverInfo() {
    if (!m_hoverOwner.IsNull() || QToolTip::isVisible()) QToolTip::hideText();
    m_hoverOwner.Nullify();
    m_hoverLocal = false;
}

void OcctViewport::leaveEvent(QEvent* e) {
    QWidget::leaveEvent(e);
    hideHoverInfo();
}

void OcctViewport::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Escape && isEdgePicking()) {
        cancelEdgePickFromView();
        return;
    }
    if (e->key() == Qt::Key_Escape && isDragMoving()) {
        if (m_moveActive) {
            cancelMoveDrag();
            setDragMoveInfo(QString());
            m_ctx->UpdateCurrentViewer();
        } else {
            endDragMove();
            emit dragMoveEnded();
        }
        return;
    }
    if (e->key() == Qt::Key_Escape && m_mateDrag) {
        if (m_mateDragPart >= 0) {
            m_mateDragPart = -1;
            setCursor(Qt::OpenHandCursor);
            clearPreviewMoves();
            emit mateDragCancelled();
        } else {
            endMateDrag();
            emit mateDragEnded();
        }
        return;
    }
    if (e->key() == Qt::Key_Escape && isRefPicking()) {
        endRefPick();
        emit refPickCancelled();
        return;
    }
    if (e->key() == Qt::Key_Escape && !m_ctrlEdges.empty()) {
        clearCtrlEdges();
        m_ctx->UpdateCurrentViewer();
        return;
    }
    if (e->key() == Qt::Key_Escape && m_supportPick) {
        endSketchSupportPick();
        emit sketchSupportPickCancelled();
        return;
    }
    QWidget::keyPressEvent(e);
}

// ---------- Choix d'arêtes (congé, chanfrein) ----------

void OcctViewport::beginEdgePick(int part, const std::vector<TopoDS_Edge>& initial) {
    if (!m_ready || part < 0 || part >= static_cast<int>(m_shapes.size())) return;
    if (m_mateDrag) {   // un autre mode commence : le glisser contraint s'arrête
        endMateDrag();
        emit mateDragEnded();
    }
    endDragMove();
    if (m_supportPick) endSketchSupportPick();
    m_ctx->ClearSelected(false);
    m_ctrlEdges.clear();
    m_ctrlEdgePart = -1;
    m_edgePickPart = part;
    m_pickedEdges = initial;
    for (size_t i = 0; i < m_shapes.size(); ++i)
        if (m_visible[i]) activateModes(m_shapes[i]);
    updateEdgeOverlay();
    setFocus();
    m_ctx->UpdateCurrentViewer();
}

void OcctViewport::beginFacePick(int part, const std::vector<TopoDS_Face>& initial) {
    beginEdgePick(part);
    if (m_edgePickPart != part) return;
    m_pickFaces = true;
    m_pickedFaces = initial;
    for (size_t i = 0; i < m_shapes.size(); ++i)
        if (m_visible[i]) activateModes(m_shapes[i]);
    updateEdgeOverlay();
    m_ctx->UpdateCurrentViewer();
}

void OcctViewport::endEdgePick() {
    if (m_edgePickPart < 0) return;
    m_edgePickPart = -1;
    m_pickedEdges.clear();
    m_pickFaces = false;
    m_pickedFaces.clear();
    if (!m_ready) return;
    updateEdgeOverlay();
    for (size_t i = 0; i < m_shapes.size(); ++i)
        if (m_visible[i]) activateModes(m_shapes[i]);
    m_ctx->UpdateCurrentViewer();
}

void OcctViewport::cancelEdgePickFromView() {
    if (m_edgePickPart < 0) return;
    endEdgePick();
    emit edgePickCancelled();
}

void OcctViewport::updateEdgeOverlay() {
    if (!m_edgeOverlay.IsNull()) {
        m_ctx->Remove(m_edgeOverlay, false);
        m_edgeOverlay.Nullify();
    }
    const bool dialog = m_edgePickPart >= 0;
    const std::vector<TopoDS_Edge>& edges = dialog ? m_pickedEdges : m_ctrlEdges;
    const int part = dialog ? m_edgePickPart : m_ctrlEdgePart;
    const bool faces = dialog && m_pickFaces;
    if ((faces ? m_pickedFaces.empty() : edges.empty()) || part < 0 || part >= static_cast<int>(m_shapes.size())) return;
    BRep_Builder b;
    TopoDS_Compound c;
    b.MakeCompound(c);
    if (faces)
        for (const auto& f : m_pickedFaces) b.Add(c, f);
    else
        for (const auto& e : edges) b.Add(c, e);
    TopoDS_Shape shown = c;
    // La pièce peut être déplacée à l'affichage (vue éclatée) : même placement pour la surbrillance.
    const Handle(AIS_Shape)& ais = m_shapes[static_cast<size_t>(part)];
    if (ais->HasTransformation()) shown = c.Moved(TopLoc_Location(ais->LocalTransformation()));
    m_edgeOverlay = new AIS_Shape(shown);
    m_edgeOverlay->SetColor(Quantity_Color(1.0, 0.55, 0.0, Quantity_TOC_sRGB));   // orange vif
    m_edgeOverlay->SetWidth(4.0);
    if (faces) {
        // Faces : même calque que la pièce, avancées en profondeur (pas de rayures), cachées par ce qui est devant.
        m_edgeOverlay->SetTransparency(0.35);
        m_edgeOverlay->Attributes()->ShadingAspect()->Aspect()->SetPolygonOffsets(Aspect_POM_Fill, -2.0f, -2.0f);
    }
    m_ctx->Display(m_edgeOverlay, faces ? AIS_Shaded : AIS_WireFrame, -1, false);
    m_ctx->Deactivate(m_edgeOverlay);
    if (!faces) m_ctx->SetZLayer(m_edgeOverlay, Graphic3d_ZLayerId_Topmost);
}

// ---------- Déplacement à la souris ----------

void OcctViewport::attachManipulator() {
    if (m_dragMovePart < 0 || m_dragMovePart >= static_cast<int>(m_shapes.size())) return;
    const Handle(AIS_Shape)& ais = m_shapes[static_cast<size_t>(m_dragMovePart)];
    if (m_manip.IsNull()) {
        m_manip = new AIS_Manipulator();
        m_manip->SetPart(AIS_MM_Rotation, Standard_False);
        m_manip->SetPart(AIS_MM_Scaling, Standard_False);
        m_manip->SetPart(AIS_MM_TranslationPlane, Standard_False);
        m_manip->SetModeActivationOnDetection(Standard_True);
    }
    // Trièdre au centre de la pièce, axes du document, taille fixe à l'écran (en pixels, quel que soit le zoom).
    Bnd_Box b;
    BRepBndLib::Add(ais->Shape(), b);
    gp_Pnt c(0, 0, 0);
    if (!b.IsVoid()) c = gp_Pnt((b.CornerMin().XYZ() + b.CornerMax().XYZ()) * 0.5);
    const double size = 110.0 * devicePixelRatioF();
    AIS_Manipulator::OptionsForAttach opt;
    opt.SetAdjustPosition(Standard_False);
    opt.SetAdjustSize(Standard_False);
    opt.SetEnableModes(Standard_True);
    m_manip->Attach(ais, opt);
    m_manip->SetPosition(gp_Ax2(c, gp::DZ(), gp::DX()));
    m_manip->SetZoomPersistence(Standard_True);
    m_manip->SetSize(static_cast<Standard_ShortReal>(size));
    m_manip->EnableMode(AIS_MM_Translation);
    m_ctx->Redisplay(m_manip, Standard_False);
}

void OcctViewport::beginDragMove(int part) {
    if (!m_ready || part < 0 || part >= static_cast<int>(m_shapes.size())) return;
    if (m_dragMovePart >= 0) endDragMove();
    if (m_supportPick) endSketchSupportPick();
    m_dragMovePart = part;
    attachManipulator();
    setFocus();
    m_ctx->UpdateCurrentViewer();
}

void OcctViewport::cancelMoveDrag() {
    if (m_moveActive && !m_manip.IsNull()) m_manip->StopTransform(Standard_False);
    m_moveActive = false;
    m_moveT = 0;
}

void OcctViewport::endDragMove() {
    if (m_dragMovePart < 0) return;
    cancelMoveDrag();
    if (!m_manip.IsNull()) {
        if (m_manip->IsAttached()) m_manip->Detach();
        m_manip.Nullify();
    }
    m_dragMovePart = -1;
    m_moveSnap = nullptr;
    setDragMoveInfo(QString());
    if (m_ready) m_ctx->UpdateCurrentViewer();
    emit dragMoveStopped();
}

void OcctViewport::setDragMoveInfo(const QString& text) {
    if (!m_ready) return;
    if (text.isEmpty()) {
        if (!m_moveLabel.IsNull()) m_ctx->Erase(m_moveLabel, Standard_False);
        return;
    }
    if (m_moveLabel.IsNull()) {
        m_moveLabel = new AIS_TextLabel();
        m_moveLabel->SetPosition(gp_Pnt(0, 0, 0));
        m_moveLabel->SetHeight(17);
        m_moveLabel->SetFont("Arial");
        m_moveLabel->SetColor(Quantity_NOC_WHITE);
        m_moveLabel->SetTransformPersistence(new Graphic3d_TransformPers(Graphic3d_TMF_2d, Aspect_TOTP_LEFT_UPPER, Graphic3d_Vec2i(16, 28)));
        m_moveLabel->SetZLayer(Graphic3d_ZLayerId_TopOSD);
        m_moveLabel->Attributes()->TextAspect()->Aspect()->SetDisplayType(Aspect_TODT_SUBTITLE);
        m_moveLabel->Attributes()->TextAspect()->Aspect()->SetColorSubTitle(Quantity_Color(0.12, 0.14, 0.18, Quantity_TOC_RGB));
    }
    m_moveLabel->SetText(TCollection_ExtendedString(text.toUtf8().constData(), Standard_True));
    if (m_ctx->IsDisplayed(m_moveLabel)) m_ctx->Redisplay(m_moveLabel, Standard_False);
    else {
        m_ctx->Display(m_moveLabel, Standard_False);
        m_ctx->Deactivate(m_moveLabel);
    }
}

// ---------- Plans de référence et origine ----------

void OcctViewport::updatePlanes() {
    if (!m_ready) return;
    const bool show = m_showPlanes || planesPickable();
    for (int k = 0; k < 3; ++k) {
        if (!m_planes[k].IsNull()) m_ctx->Remove(m_planes[k], false);
        m_planes[k].Nullify();
    }
    for (int k = 0; k < 6; ++k) {
        if (!m_planeLabels[k].IsNull()) m_ctx->Remove(m_planeLabels[k], false);
        m_planeLabels[k].Nullify();
    }
    if (!m_origin.IsNull()) m_ctx->Remove(m_origin, false);
    m_origin.Nullify();
    if (!show) {
        m_ctx->UpdateCurrentViewer();
        return;
    }
    const double half = planeHalfSize();
    struct Def { gp_Dir n, x; Quantity_Color c; };
    const Def defs[3] = {
        {gp::DZ(), gp::DX(), Quantity_Color(0.25, 0.55, 0.95, Quantity_TOC_RGB)},           // Dessus / Dessous
        {gp::DY().Reversed(), gp::DX(), Quantity_Color(0.30, 0.75, 0.40, Quantity_TOC_RGB)}, // Face / Arrière
        {gp::DX(), gp::DY(), Quantity_Color(0.90, 0.40, 0.35, Quantity_TOC_RGB)},           // Gauche / Droite
    };
    for (int k = 0; k < 3; ++k) {
        const gp_Ax3 ax(gp::Origin(), defs[k].n, defs[k].x);
        // Carré plein transparent (forme simple : taille et sélection maîtrisées).
        const TopoDS_Face sq = BRepBuilderAPI_MakeFace(gp_Pln(ax), -half, half, -half, half).Face();
        Handle(AIS_Shape) pl = new AIS_Shape(sq);
        pl->SetColor(defs[k].c);
        pl->SetTransparency(planesPickable() ? 0.55 : 0.88);
        // Repoussé en profondeur : une face de pièce posée sur le plan reste nette (pas de rayures).
        pl->Attributes()->ShadingAspect()->Aspect()->SetPolygonOffsets(Aspect_POM_Fill, 4.0f, 4.0f);
        pl->Attributes()->SetFaceBoundaryDraw(true);
        pl->Attributes()->SetFaceBoundaryAspect(new Prs3d_LineAspect(defs[k].c, Aspect_TOL_SOLID, 1.0));
        m_ctx->Display(pl, AIS_Shaded, 0, false);
        if (!planesPickable()) m_ctx->Deactivate(pl);
        m_planes[k] = pl;
    }
    // Noms des vues écrits DANS chaque plan, de chaque côté (comme SolidWorks, demande de Vincent) : « Face » se lit
    // depuis l'avant, « Arrière » depuis l'arrière… Chaque nom n'est affiché que depuis son côté (sinon il paraîtrait
    // à l'envers à travers le plan transparent). Texte blanc de taille fixe à l'écran, dans le coin haut gauche vu de ce côté.
    struct Side { const char* name; gp_Dir eye, right; };
    const Side sides[6] = {
        {VT_NOOP("Dessus"), gp::DZ(), gp::DX()},              {VT_NOOP("Dessous"), gp_Dir(0, 0, -1), gp::DX()},
        {VT_NOOP("Face"), gp_Dir(0, -1, 0), gp::DX()},        {VT_NOOP("Arrière"), gp::DY(), gp_Dir(-1, 0, 0)},
        {VT_NOOP("Gauche"), gp_Dir(-1, 0, 0), gp_Dir(0, -1, 0)}, {VT_NOOP("Droite"), gp::DX(), gp::DY()},
    };
    m_planeHalf = half;
    for (int k = 0; k < 6; ++k) {
        const gp_Vec right(sides[k].right), up = gp_Vec(sides[k].eye) ^ gp_Vec(sides[k].right);
        Handle(AIS_TextLabel) label = new AIS_TextLabel();
        label->SetText(TCollection_ExtendedString(vt(sides[k].name).toUtf8().constData(), Standard_True));
        const gp_Pnt at = gp::Origin().Translated(right * (-half * 0.94) + up * (half * 0.94));
        label->SetPosition(at);
        label->SetOrientation3D(gp_Ax2(at, sides[k].eye, sides[k].right));
        m_planeLabelRight[k] = sides[k].right;   // réorienté selon la caméra par updatePlaneLabelSides()
        label->SetZoomable(Standard_False);      // taille fixe à l'écran : lisible à tous les zooms
        label->SetHeight(18);
        label->SetHJustification(Graphic3d_HTA_LEFT);
        label->SetVJustification(Graphic3d_VTA_TOP);
        label->SetFontAspect(Font_FA_Bold);
        label->SetColor(Quantity_Color(1.0, 1.0, 1.0, Quantity_TOC_sRGB));
        m_planeLabels[k] = label;
        m_planeLabelSide[k] = sides[k].eye;
    }
    updatePlaneLabelSides();
    // Origine : les trois axes (intersections des plans) en pointillés, comme SolidWorks.
    {
        BRep_Builder bb;
        TopoDS_Compound axes;
        bb.MakeCompound(axes);
        const double L = half * 1.05;
        for (const gp_Dir& d : {gp::DX(), gp::DY(), gp::DZ()})
            bb.Add(axes, BRepBuilderAPI_MakeEdge(gp::Origin().Translated(gp_Vec(d) * -L), gp::Origin().Translated(gp_Vec(d) * L)).Edge());
        Handle(AIS_Shape) ax = new AIS_Shape(axes);
        ax->SetColor(Quantity_Color(0.12, 0.13, 0.15, Quantity_TOC_sRGB));
        ax->Attributes()->SetWireAspect(new Prs3d_LineAspect(Quantity_Color(0.12, 0.13, 0.15, Quantity_TOC_sRGB), Aspect_TOL_DASH, 1.2));
        m_ctx->Display(ax, AIS_WireFrame, -1, false);
        m_ctx->Deactivate(ax);
        m_origin = ax;
    }
    m_ctx->UpdateCurrentViewer();
}

void OcctViewport::updatePlaneLabelSides() {
    if (!m_ready) return;
    const gp_Vec eye(eyeDirection());
    Standard_Real ux, uy, uz;
    m_view->Up(ux, uy, uz);
    gp_Vec screenRight = gp_Vec(ux, uy, uz) ^ eye;   // droite de l'écran (œil vers −eye, haut = up)
    if (screenRight.SquareMagnitude() < 1e-12) screenRight = gp_Vec(1, 0, 0);
    for (int k = 0; k < 6; ++k) {
        const Handle(AIS_InteractiveObject)& l = m_planeLabels[k];
        if (l.IsNull()) continue;
        // Visible depuis son côté seulement ; vu presque par la tranche (< 3°), aucun des deux noms.
        const bool show = eye.Dot(gp_Vec(m_planeLabelSide[k])) > 0.05;
        if (show) {
            // Sens de lecture : l'axe du plan (±) le plus proche de la droite de l'écran, pour que le nom reste à
            // l'endroit quelle que soit la rotation, aligné sur les bords du plan, dans le coin haut gauche.
            const gp_Dir n = m_planeLabelSide[k];
            const gp_Dir a = std::abs(n.X()) > 0.5 ? gp::DY() : gp::DX();
            const gp_Dir b = gp_Dir(gp_Vec(n) ^ gp_Vec(a));
            gp_Dir best = a;
            double bestDot = -2;
            for (const gp_Dir& c : {a, a.Reversed(), b, b.Reversed()}) {
                const double d = gp_Vec(c).Dot(screenRight);
                if (d > bestDot) { bestDot = d; best = c; }
            }
            if (!best.IsEqual(m_planeLabelRight[k], 1e-6)) {
                m_planeLabelRight[k] = best;
                const gp_Vec up = gp_Vec(n) ^ gp_Vec(best);
                const gp_Pnt at = gp::Origin().Translated(gp_Vec(best) * (-m_planeHalf * 0.94) + up * (m_planeHalf * 0.94));
                Handle(AIS_TextLabel) tl = Handle(AIS_TextLabel)::DownCast(l);
                tl->SetPosition(at);
                tl->SetOrientation3D(gp_Ax2(at, n, best));
                // Masqué, le nom garde son ancien tracé : il doit être recalculé à son prochain affichage.
                if (m_ctx->IsDisplayed(l)) m_ctx->Redisplay(l, Standard_False);
                else l->SetToUpdate();
            }
        }
        if (show && !m_ctx->IsDisplayed(l)) {
            m_ctx->Display(l, false);
            m_ctx->Deactivate(l);
        } else if (!show && m_ctx->IsDisplayed(l)) {
            m_ctx->Erase(l, false);
        }
    }
}

void OcctViewport::setShowPlanes(bool on) {
    m_showPlanes = on;
    updatePlanes();
    // Document vide : la vue se cadre sur les plans (sinon ils restent minuscules au centre).
    bool anyPart = false;
    for (size_t i = 0; i < m_shapes.size(); ++i) anyPart = anyPart || m_visible[i];
    if (on && !anyPart && m_ready) fitAll();
}

void OcctViewport::beginSketchSupportPick() {
    if (!m_ready) return;
    m_modeBeforePick = m_mode;
    m_supportPick = true;
    // Faces des pièces cliquables le temps du choix, plans affichés et cliquables.
    m_mode = PickMode::Face;
    m_ctx->ClearSelected(false);
    for (size_t i = 0; i < m_shapes.size(); ++i)
        if (m_visible[i]) activateModes(m_shapes[i]);
    updatePlanes();
    updateRefPlanes();
    setFocusPolicy(Qt::StrongFocus);
    setFocus();
    setCursor(Qt::PointingHandCursor);
}

void OcctViewport::endSketchSupportPick() {
    if (!m_supportPick) return;
    m_supportPick = false;
    unsetCursor();
    m_mode = m_modeBeforePick;
    m_ctx->ClearDetected(false);
    for (size_t i = 0; i < m_shapes.size(); ++i)
        if (m_visible[i]) activateModes(m_shapes[i]);
    updatePlanes();
    updateRefPlanes();
}

// ---------- Plans de référence du document, désignation de références ----------

double OcctViewport::planeHalfSize(gp_Pnt* center) const {
    // Taille : un peu plus que les pièces visibles (origine comprise), 100 mm au moins.
    Bnd_Box box;
    for (size_t i = 0; i < m_shapes.size(); ++i)
        if (m_visible[i]) BRepBndLib::Add(m_shapes[i]->Shape(), box);
    double half = 50;   // document vide : plans de 100 mm
    if (center) *center = gp::Origin();
    if (!box.IsVoid()) {
        double x0, y0, z0, x1, y1, z1;
        box.Get(x0, y0, z0, x1, y1, z1);
        // Demi-côté : dépasse les pièces (les plans restent cliquables autour d'un modèle centré sur l'origine).
        half = std::max({half, std::abs(x0), std::abs(x1), std::abs(y0), std::abs(y1), std::abs(z0), std::abs(z1)}) * 1.15;
        if (center) *center = gp_Pnt(0.5 * (x0 + x1), 0.5 * (y0 + y1), 0.5 * (z0 + z1));
    }
    return half;
}

void OcctViewport::setRefPlanes(const std::vector<geom::RefPlane>& planes) {
    m_refPlanes = planes;
    updateRefPlanes();
}

void OcctViewport::updateRefPlanes() {
    if (!m_ready) return;
    for (const auto& a : m_refPlaneAis)
        if (!a.IsNull()) m_ctx->Remove(a, false);
    for (const auto& l : m_refPlaneLabels)
        if (!l.IsNull()) m_ctx->Remove(l, false);
    m_refPlaneAis.assign(m_refPlanes.size(), Handle(AIS_InteractiveObject)());
    m_refPlaneLabels.assign(m_refPlanes.size(), Handle(AIS_InteractiveObject)());
    gp_Pnt center;
    const double half = planeHalfSize(&center) * 0.8;
    const Quantity_Color amber(0.95, 0.72, 0.20, Quantity_TOC_RGB);
    for (size_t k = 0; k < m_refPlanes.size(); ++k) {
        const geom::RefPlane& rp = m_refPlanes[k];
        if (!rp.visible && !planesPickable()) continue;
        geom::Frame3 f = rp.frame;
        if (!geom::normalizeFrame(f)) continue;
        const gp_Dir n(f.nx, f.ny, f.nz), x(f.xx, f.xy, f.xz);
        // Carré centré sur la projection du centre des pièces : le plan reste près du modèle.
        const gp_Pnt o(f.ox, f.oy, f.oz);
        const gp_Pnt c = center.Translated(gp_Vec(n) * -gp_Vec(o, center).Dot(gp_Vec(n)));
        const gp_Ax3 ax(c, n, x);
        const TopoDS_Face sq = BRepBuilderAPI_MakeFace(gp_Pln(ax), -half, half, -half, half).Face();
        Handle(AIS_Shape) pl = new AIS_Shape(sq);
        pl->SetColor(amber);
        pl->SetTransparency(planesPickable() ? 0.55 : (rp.visible ? 0.85 : 0.93));
        pl->Attributes()->ShadingAspect()->Aspect()->SetPolygonOffsets(Aspect_POM_Fill, 4.0f, 4.0f);
        pl->Attributes()->SetFaceBoundaryDraw(true);
        pl->Attributes()->SetFaceBoundaryAspect(new Prs3d_LineAspect(amber, Aspect_TOL_SOLID, 1.0));
        m_ctx->Display(pl, AIS_Shaded, 0, false);
        if (!planesPickable()) m_ctx->Deactivate(pl);
        m_refPlaneAis[k] = pl;
        // Nom dans le coin du plan, face à l'écran (taille fixe).
        Handle(AIS_TextLabel) label = new AIS_TextLabel();
        label->SetText(TCollection_ExtendedString(rp.name.c_str(), Standard_True));
        const gp_Vec y = gp_Vec(n) ^ gp_Vec(x);
        // Coin −X −Y du plan (coin gauche en vue isométrique pour un plan horizontal), un peu en retrait.
        label->SetPosition(c.Translated(gp_Vec(x) * (-half * 0.9) + y * (-half * 0.9)));
        label->SetZoomable(Standard_False);
        label->SetHeight(15);
        label->SetFontAspect(Font_FA_Bold);
        label->SetColor(Quantity_Color(1.0, 0.86, 0.45, Quantity_TOC_sRGB));
        m_ctx->Display(label, false);
        m_ctx->Deactivate(label);
        m_refPlaneLabels[k] = label;
    }
    updateRefAxesPoints();
    m_ctx->UpdateCurrentViewer();
}

void OcctViewport::setRefAxesPoints(const std::vector<geom::RefAxis>& axes, const std::vector<geom::RefPoint>& points) {
    m_refAxes = axes;
    m_refPoints = points;
    if (!m_ready) return;
    updateRefAxesPoints();
    m_ctx->UpdateCurrentViewer();
}

void OcctViewport::updateRefAxesPoints() {
    for (const auto* v : {&m_refAxisAis, &m_refPointAis, &m_refExtraLabels})
        for (const auto& a : *v)
            if (!a.IsNull()) m_ctx->Remove(a, false);
    m_refAxisAis.assign(m_refAxes.size(), Handle(AIS_InteractiveObject)());
    m_refPointAis.assign(m_refPoints.size(), Handle(AIS_InteractiveObject)());
    m_refExtraLabels.clear();
    const bool picking = isRefPicking();
    gp_Pnt center;
    const double half = planeHalfSize(&center);
    const Quantity_Color amber(0.95, 0.72, 0.20, Quantity_TOC_RGB);
    auto addLabel = [&](const std::string& name, const gp_Pnt& at) {
        Handle(AIS_TextLabel) label = new AIS_TextLabel();
        label->SetText(TCollection_ExtendedString(name.c_str(), Standard_True));
        label->SetPosition(at);
        label->SetZoomable(Standard_False);
        label->SetHeight(14);
        label->SetFontAspect(Font_FA_Bold);
        label->SetColor(Quantity_Color(1.0, 0.86, 0.45, Quantity_TOC_sRGB));
        m_ctx->Display(label, false);
        m_ctx->Deactivate(label);
        m_refExtraLabels.push_back(label);
    };
    for (size_t k = 0; k < m_refAxes.size(); ++k) {
        const geom::RefAxis& a = m_refAxes[k];
        if (!a.visible && !picking) continue;
        // Segment centré au droit du modèle, un peu plus long que les plans.
        const TopoDS_Edge e = geom::axisEdge(a, half * 1.1, center);
        Handle(AIS_Shape) s = new AIS_Shape(e);
        s->SetColor(amber);
        s->SetWidth(2.0);
        s->Attributes()->SetWireAspect(new Prs3d_LineAspect(amber, Aspect_TOL_DOTDASH, 2.0));
        s->Attributes()->SetLineAspect(new Prs3d_LineAspect(amber, Aspect_TOL_DOTDASH, 2.0));
        m_ctx->Display(s, AIS_WireFrame, 0, false);
        m_refAxisAis[k] = s;
        double f, l;
        const Handle(Geom_Curve) c = BRep_Tool::Curve(e, f, l);
        addLabel(a.name, c->Value(l));
    }
    for (size_t k = 0; k < m_refPoints.size(); ++k) {
        const geom::RefPoint& p = m_refPoints[k];
        if (!p.visible && !picking) continue;
        const gp_Pnt at(p.x, p.y, p.z);
        Handle(AIS_Shape) s = new AIS_Shape(BRepBuilderAPI_MakeVertex(at).Vertex());
        s->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_STAR, amber, 2.5));
        s->SetColor(amber);
        m_ctx->Display(s, AIS_WireFrame, 0, false);
        m_refPointAis[k] = s;
        addLabel(p.name, at.Translated(gp_Vec(half * 0.03, half * 0.03, half * 0.03)));
    }
    refreshRefActivation();
}

void OcctViewport::refreshRefActivation() {
    const bool active = m_refPicks.size() < m_refSteps.size();
    const RefKind step = active ? m_refSteps[m_refPicks.size()] : RefKind::Plane;
    const bool axes = active && (step == RefKind::Edge || step == RefKind::AxisSource);
    const bool points = active && step == RefKind::Point;
    for (const auto& a : m_refAxisAis)
        if (!a.IsNull()) { if (axes) m_ctx->Activate(a, 0); else m_ctx->Deactivate(a); }
    for (const auto& p : m_refPointAis)
        if (!p.IsNull()) { if (points) m_ctx->Activate(p, 0); else m_ctx->Deactivate(p); }
}

void OcctViewport::beginRefPick(const std::vector<RefKind>& steps) {
    if (!m_ready || steps.empty()) return;
    if (m_mateDrag) {   // un autre mode commence : le glisser contraint s'arrête
        endMateDrag();
        emit mateDragEnded();
    }
    endDragMove();
    cancelEdgePickFromView();
    if (m_supportPick) endSketchSupportPick();
    if (isRefPicking()) endRefPick();
    m_modeBeforeRef = m_mode;
    m_refSteps = steps;
    m_refPicks.clear();
    // Sommets, arêtes et faces des pièces cliquables ; plans affichés et cliquables.
    m_mode = PickMode::Measure;
    m_measureSel.clear();
    m_ctx->ClearSelected(false);
    for (size_t i = 0; i < m_shapes.size(); ++i)
        if (m_visible[i]) activateModes(m_shapes[i]);
    updatePlanes();
    updateRefPlanes();
    setFocusPolicy(Qt::StrongFocus);
    setFocus();
    setCursor(Qt::CrossCursor);
}

void OcctViewport::beginMateDrag() {
    if (!m_ready) return;
    endDragMove();
    cancelEdgePickFromView();
    if (isRefPicking()) endRefPick();
    m_mateDrag = true;
    m_mateDragPart = -1;
    setFocusPolicy(Qt::StrongFocus);
    setFocus();
    setCursor(Qt::OpenHandCursor);
}

void OcctViewport::endMateDrag() {
    if (!m_mateDrag) return;
    m_mateDrag = false;
    m_mateDragPart = -1;
    clearPreviewMoves();
    unsetCursor();
}

bool OcctViewport::mateDragPoint(const QPoint& px, gp_Pnt& out) const {
    // Rayon du curseur coupé par le plan de l'écran passant par le point saisi.
    double x, y, z, vx, vy, vz;
    m_view->ConvertWithProj(px.x(), px.y(), x, y, z, vx, vy, vz);
    const gp_Vec v(vx, vy, vz), n(m_mateNormal);
    const double den = v.Dot(n);
    if (std::abs(den) < 1e-12) return false;
    const double t = gp_Vec(gp_Pnt(x, y, z), m_mateGrab).Dot(n) / den;
    out = gp_Pnt(x, y, z).Translated(v * t);
    return true;
}

void OcctViewport::setPreviewMoves(const std::vector<std::pair<int, gp_Trsf>>& moves) {
    if (!m_ready) return;
    std::vector<int> now;
    for (const auto& [i, t] : moves) {
        if (i < 0 || i >= int(m_shapes.size()) || m_shapes[size_t(i)].IsNull()) continue;
        m_ctx->SetLocation(m_shapes[size_t(i)], TopLoc_Location(t));
        now.push_back(i);
    }
    for (int i : m_previewed)
        if (std::find(now.begin(), now.end(), i) == now.end() && i < int(m_shapes.size()) && !m_shapes[size_t(i)].IsNull())
            m_ctx->ResetLocation(m_shapes[size_t(i)]);
    m_previewed = now;
    m_ctx->UpdateCurrentViewer();
}

void OcctViewport::endRefPick() {
    if (!isRefPicking()) return;
    m_refSteps.clear();
    m_refPicks.clear();
    unsetCursor();
    m_mode = m_modeBeforeRef;
    m_ctx->ClearSelected(false);
    m_ctx->ClearDetected(false);
    for (size_t i = 0; i < m_shapes.size(); ++i)
        if (m_visible[i]) activateModes(m_shapes[i]);
    updatePlanes();
    updateRefPlanes();
}

void OcctViewport::handleRefPickClick() {
    if (!m_ctx->HasDetected()) return;
    const RefKind step = m_refSteps[m_refPicks.size()];
    const Handle(AIS_InteractiveObject) obj = m_ctx->DetectedInteractive();
    RefPick pk;
    pk.kind = step;
    pk.point = m_ctx->MainSelector()->NbPicked() > 0 ? m_ctx->MainSelector()->PickedPoint(1) : gp_Pnt();
    // Plan Face / Dessus / Droite ou plan de référence ?
    bool isPlane = false;
    static const char* stdNames[3] = {VT_NOOP("plan Dessus"), VT_NOOP("plan Face"), VT_NOOP("plan Droite")};
    static const geom::SketchPlane stdPlanes[3] = {geom::SketchPlane::XY, geom::SketchPlane::XZ, geom::SketchPlane::YZ};
    for (int k = 0; k < 3 && !isPlane; ++k)
        if (!m_planes[k].IsNull() && obj.get() == m_planes[k].get()) {
            isPlane = true;
            pk.plane = geom::frameOf(stdPlanes[k]);
            pk.label = vt(stdNames[k]);
        }
    for (size_t k = 0; k < m_refPlaneAis.size() && !isPlane; ++k)
        if (!m_refPlaneAis[k].IsNull() && obj.get() == m_refPlaneAis[k].get()) {
            isPlane = true;
            pk.plane = m_refPlanes[k].frame;
            geom::normalizeFrame(pk.plane);
            pk.label = QString::fromStdString(m_refPlanes[k].name);
        }
    // Axe ou point de référence ?
    bool isAxis = false, isPoint = false;
    for (size_t k = 0; k < m_refAxisAis.size() && !isPlane && !isAxis; ++k)
        if (!m_refAxisAis[k].IsNull() && obj.get() == m_refAxisAis[k].get()) {
            isAxis = true;
            gp_Pnt c;
            const double half = planeHalfSize(&c);
            pk.edge = geom::axisEdge(m_refAxes[k], half * 1.1, c);
            pk.label = QString::fromStdString(m_refAxes[k].name);
        }
    for (size_t k = 0; k < m_refPointAis.size() && !isPlane && !isAxis && !isPoint; ++k)
        if (!m_refPointAis[k].IsNull() && obj.get() == m_refPointAis[k].get()) {
            isPoint = true;
            pk.point = gp_Pnt(m_refPoints[k].x, m_refPoints[k].y, m_refPoints[k].z);
            pk.label = QString::fromStdString(m_refPoints[k].name);
        }
    if (isAxis || isPoint) {
        const bool fits = isAxis ? (step == RefKind::Edge || step == RefKind::AxisSource) : step == RefKind::Point;
        if (!fits) {
            emit refPickRejected(isAxis ? vt("Un axe ne convient pas à cette étape.") : vt("Un point ne convient pas à cette étape."));
            return;
        }
        m_ctx->AddOrRemoveSelected(obj, false);
        m_ctx->UpdateCurrentViewer();
        const bool planesBefore = planesPickable();
        m_refPicks.push_back(pk);
        if (m_refPicks.size() < m_refSteps.size() && planesPickable() != planesBefore) {
            updatePlanes();
            updateRefPlanes();
        }
        refreshRefActivation();
        emit refPickProgress(int(m_refPicks.size()), int(m_refSteps.size()));
        if (m_refPicks.size() == m_refSteps.size()) {
            const std::vector<RefPick> picks = m_refPicks;
            endRefPick();
            emit refPickFinished(picks);
        }
        return;
    }
    TopoDS_Shape sub;
    if (!isPlane) {
        pk.part = indexOf(obj);
        const Handle(StdSelect_BRepOwner) brep = Handle(StdSelect_BRepOwner)::DownCast(m_ctx->DetectedOwner());
        if (pk.part < 0 || brep.IsNull() || !brep->HasShape()) return;
        sub = brep->Shape();
    }
    switch (step) {
    case RefKind::Point:
        if (!sub.IsNull() && sub.ShapeType() == TopAbs_VERTEX) pk.point = BRep_Tool::Pnt(TopoDS::Vertex(sub));
        break;
    case RefKind::Edge:
        if (sub.IsNull() || sub.ShapeType() != TopAbs_EDGE || BRep_Tool::Degenerated(TopoDS::Edge(sub))) {
            emit refPickRejected(vt("Cliquez une arête d'une pièce."));
            return;
        }
        pk.edge = TopoDS::Edge(sub);
        break;
    case RefKind::AxisSource: {
        geom::RefAxis probe;
        if (!sub.IsNull() && sub.ShapeType() == TopAbs_EDGE && geom::axisOfEdge(TopoDS::Edge(sub), probe).ok) {
            pk.edge = TopoDS::Edge(sub);
        } else if (!sub.IsNull() && sub.ShapeType() == TopAbs_FACE && geom::axisOfFace(TopoDS::Face(sub), probe).ok) {
            pk.face = TopoDS::Face(sub);
        } else {
            emit refPickRejected(vt("Cliquez une arête droite ou circulaire, une face cylindrique / conique, ou un axe."));
            return;
        }
        break;
    }
    case RefKind::Face:
        if (sub.IsNull() || sub.ShapeType() != TopAbs_FACE) {
            emit refPickRejected(vt("Cliquez une face d'une pièce."));
            return;
        }
        pk.face = TopoDS::Face(sub);
        break;
    case RefKind::Element:
        if (sub.IsNull() || (sub.ShapeType() != TopAbs_FACE && sub.ShapeType() != TopAbs_EDGE && sub.ShapeType() != TopAbs_VERTEX) ||
            (sub.ShapeType() == TopAbs_EDGE && BRep_Tool::Degenerated(TopoDS::Edge(sub)))) {
            emit refPickRejected(vt("Cliquez une face, une arête ou un sommet d'une pièce."));
            return;
        }
        pk.element = sub;
        if (sub.ShapeType() == TopAbs_FACE) pk.face = TopoDS::Face(sub);
        if (sub.ShapeType() == TopAbs_EDGE) pk.edge = TopoDS::Edge(sub);
        if (sub.ShapeType() == TopAbs_VERTEX) pk.point = BRep_Tool::Pnt(TopoDS::Vertex(sub));
        break;
    case RefKind::Plane:
        if (!isPlane) {
            if (sub.ShapeType() != TopAbs_FACE || !geom::planeOfFace(TopoDS::Face(sub), pk.plane)) {
                emit refPickRejected(vt("Cliquez une face plane, ou un plan (Face, Dessus, Droite, plan de référence)."));
                return;
            }
        }
        break;
    }
    // Élément retenu : surligné jusqu'à la fin de la désignation.
    if (isPlane) m_ctx->AddOrRemoveSelected(obj, false);
    else m_ctx->AddOrRemoveSelected(m_ctx->DetectedOwner(), false);
    m_ctx->UpdateCurrentViewer();
    const bool planesBefore = planesPickable();
    m_refPicks.push_back(pk);
    if (m_refPicks.size() < m_refSteps.size() && planesPickable() != planesBefore) {
        updatePlanes();      // étape suivante d'un autre genre : plans affichés ou retirés
        updateRefPlanes();
    }
    refreshRefActivation();
    emit refPickProgress(int(m_refPicks.size()), int(m_refSteps.size()));
    if (m_refPicks.size() == m_refSteps.size()) {
        const std::vector<RefPick> picks = m_refPicks;
        endRefPick();
        emit refPickFinished(picks);
    }
}

// ---------- Affichage : styles, projection, fond ----------

int OcctViewport::shapeDisplayMode() const {
    return (m_style == DisplayStyle::HiddenVisible || m_style == DisplayStyle::Wireframe) ? AIS_WireFrame : AIS_Shaded;
}

void OcctViewport::setDisplayStyle(DisplayStyle style) {
    m_style = style;
    if (!m_ready) return;
    const Handle(Prs3d_Drawer)& dr = m_ctx->DefaultDrawer();
    dr->SetFaceBoundaryDraw(style == DisplayStyle::ShadedEdges);
    if (style == DisplayStyle::HiddenVisible) dr->EnableDrawHiddenLine();
    else dr->DisableDrawHiddenLine();
    // Lignes cachées apparentes : la vue calcule les lignes cachées (mode « calculé », pièce par pièce) et les
    // trace en pointillés. Lignes cachées supprimées : faces unies masquantes (voir styleShape).
    m_view->SetComputedMode(style == DisplayStyle::HiddenVisible);
    for (size_t i = 0; i < m_shapes.size(); ++i) {
        const Handle(AIS_Shape)& ais = m_shapes[i];
        styleShape(ais, m_colors[i], m_finish[i]);
        if (m_ctx->IsDisplayed(ais)) {
            m_ctx->SetDisplayMode(ais, shapeDisplayMode(), Standard_False);   // le contexte suit le mode affiché
            m_ctx->Redisplay(ais, Standard_False);
        } else {
            ais->SetDisplayMode(shapeDisplayMode());
        }
    }
    m_ctx->UpdateCurrentViewer();
}

void OcctViewport::setPerspective(bool on) {
    m_perspective = on;
    if (!m_ready) return;
    m_view->Camera()->SetProjectionType(on ? Graphic3d_Camera::Projection_Perspective
                                           : Graphic3d_Camera::Projection_Orthographic);
    if (on) m_view->Camera()->SetFOVy(30.0);   // perspective modérée (45° par défaut : déformation forte)
    fitAll();   // la perspective change l'échelle apparente : on recadre
}

void OcctViewport::setBackground(int top, int bottom, bool gradient) {
    m_bgTop = top;
    m_bgBottom = bottom;
    m_bgGradient = gradient;
    // Pas d'initialisation ici : la vue ne doit être créée qu'une fois affichée à sa vraie taille (sinon, sous Windows,
    // elle restait dessinée en 200 × 200 dans un coin jusqu'au premier redimensionnement de la fenêtre).
    if (!m_ready) return;
    applyBackground();
    m_view->Redraw();
}

void OcctViewport::applyBackground() {
    if (!m_ready || m_bgTop < 0) return;
    auto col = [](int rgb) {
        return Quantity_Color(((rgb >> 16) & 0xFF) / 255.0, ((rgb >> 8) & 0xFF) / 255.0, (rgb & 0xFF) / 255.0, Quantity_TOC_sRGB);
    };
    if (m_bgGradient) {
        m_view->SetBgGradientColors(col(m_bgTop), col(m_bgBottom), Aspect_GFM_VER, Standard_False);
    } else {
        m_view->SetBgGradientStyle(Aspect_GFM_NONE, Standard_False);
        m_view->SetBackgroundColor(col(m_bgTop));
    }
}

void OcctViewport::syncWindowSize() {
    if (!m_ready || m_view->Window().IsNull()) return;
    Standard_Integer w = 0, h = 0;
    m_view->Window()->Size(w, h);
    const QSize px = viewPixelSize();
    if (w != px.width() || h != px.height()) m_view->MustBeResized();
}

// ---------- Vue en coupe ----------

bool OcctViewport::visibleBounds(double& x0, double& y0, double& z0, double& x1, double& y1, double& z1) const {
    Bnd_Box box;
    for (size_t i = 0; i < m_shapes.size(); ++i)
        if (m_visible[i]) BRepBndLib::Add(m_shapes[i]->Shape(), box);
    if (box.IsVoid()) return false;
    box.Get(x0, y0, z0, x1, y1, z1);
    return true;
}

void OcctViewport::setSection(const gp_Pln& plane) {
    if (!initViewer()) return;
    // OpenCASCADE garde la matière du côté où l'équation du plan est positive : plan retourné pour masquer
    // le côté de la normale (on regarde la coupe en suivant la normale vers soi).
    gp_Pln keep = plane;
    keep.SetAxis(plane.Axis().Reversed());
    if (m_clip.IsNull()) {
        m_clip = new Graphic3d_ClipPlane(keep);
        m_clip->SetCapping(Standard_True);
        m_clip->SetUseObjectMaterial(Standard_False);
        m_clip->SetUseObjectTexture(Standard_False);
        m_clip->SetUseObjectShader(Standard_False);
        // Bleu de coupe (comme SolidWorks), sans éclairage : la normale du bouchage s'éloigne de l'observateur
        // (côté conservé), une surface éclairée paraîtrait noire.
        m_clip->SetCappingColor(Quantity_Color(0.23, 0.56, 0.95, Quantity_TOC_sRGB));
        m_clip->CappingAspect()->SetShadingModel(Graphic3d_TypeOfShadingModel_Unlit);
        m_view->AddClipPlane(m_clip);
    } else {
        m_clip->SetEquation(keep);
    }
    m_view->Redraw();
}

void OcctViewport::clearSection() {
    if (m_clip.IsNull()) return;
    m_view->RemoveClipPlane(m_clip);
    m_clip.Nullify();
    m_view->Redraw();
}

gp_Dir OcctViewport::eyeDirection() const {
    if (!m_ready) return gp_Dir(1, -1, 1);
    Standard_Real x, y, z;
    m_view->Proj(x, y, z);
    if (x * x + y * y + z * z < 1e-18) return gp_Dir(1, -1, 1);
    return gp_Dir(x, y, z);
}

QSize OcctViewport::viewPixelSize() const {
    const qreal r = devicePixelRatioF();
    return QSize(qRound(width() * r), qRound(height() * r));
}

QImage OcctViewport::renderImage(int w, int h) {
    if (!m_ready || w <= 0 || h <= 0) return QImage();
    Image_PixMap pix;
    V3d_ImageDumpOptions opt;
    opt.Width = w;
    opt.Height = h;
    opt.BufferType = Graphic3d_BT_RGBA;
    opt.ToAdjustAspect = Standard_True;
    if (!m_view->ToPixMap(pix, opt) || pix.IsEmpty()) return QImage();
    QImage img(int(pix.SizeX()), int(pix.SizeY()), QImage::Format_RGBA8888);
    const size_t rowBytes = std::min<size_t>(size_t(img.bytesPerLine()), pix.SizeX() * 4);
    for (size_t y = 0; y < pix.SizeY(); ++y)   // Row(0) : ligne du haut, quel que soit le sens de stockage
        std::memcpy(img.scanLine(int(y)), pix.Row(y), rowBytes);
    m_view->Redraw();
    return img.convertToFormat(QImage::Format_RGB32);   // fond opaque (JPEG)
}

void OcctViewport::lookAlong(const gp_Dir& eyeDir) {
    if (!m_ready) return;
    m_view->SetProj(eyeDir.X(), eyeDir.Y(), eyeDir.Z());
    fitAll();
}

void OcctViewport::wheelEvent(QWheelEvent* e) {
    if (!m_ready) return;
    const QPoint p = toPixels(e->position());
    const int delta = e->angleDelta().y() / 2;
    m_view->StartZoomAtPoint(p.x(), p.y());
    m_view->ZoomAtPoint(p.x(), p.y(), p.x() + delta, p.y());
    m_view->Redraw();
}

} // namespace cao::ui
