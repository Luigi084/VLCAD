// Captures d'écran de la notice d'utilisation (bêta 0.16).
//
// « vlcad --no-splash --lang=fr --capture-notice=<dossier> » joue un scénario fixe (pièces de démonstration,
// esquisse, dialogues, tôle, assemblage, mise en plan, assistant IA…) et enregistre une image PNG par étape dans le
// dossier, puis quitte. Les images de la notice (docs/notice) se refont ainsi à chaque version, dans chaque langue,
// sur une machine ou dans la CI (écran virtuel Xvfb). Les dialogues modaux sont photographiés puis refermés sans
// rien appliquer.

#include "ui/MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDir>
#include <QDockWidget>
#include <QEventLoop>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QMenu>
#include <QMessageBox>
#include <QScreen>
#include <QSet>
#include <QTimer>
#include <QTreeWidget>

#include <BRepAdaptor_Surface.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gp_Ax2.hxx>

#include <functional>
#include <memory>

#include "ai/AiTools.h"
#include "core/I18n.h"
#include "geom/Assembly.h"
#include "geom/Feature.h"
#include "geom/Pattern.h"
#include "ui/AiPanel.h"
#include "ui/DrawingEditor.h"
#include "ui/OcctViewport.h"
#include "ui/Ribbon.h"
#include "ui/SketchCanvas.h"

namespace cao::ui {

namespace {

void pause(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

QJsonObject json(const char* text) { return QJsonDocument::fromJson(QByteArray(text)).object(); }

geom::Entity2D line(double x0, double y0, double x1, double y1, unsigned id) {
    geom::Entity2D e;
    e.a = {x0, y0};
    e.b = {x1, y1};
    e.id = id;
    return e;
}
geom::Entity2D circle(double x, double y, double r, unsigned id) {
    geom::Entity2D e;
    e.kind = geom::EntityKind::Circle;
    e.center = {x, y};
    e.radius = r;
    e.id = id;
    return e;
}

// Esquisse de démonstration : platine 120 × 80, alésage Ø 30, 4 trous Ø 8,5, cotes et relations.
geom::Drawing demoSketch() {
    geom::Drawing d;
    d.entities = {line(0, 0, 120, 0, 1), line(120, 0, 120, 80, 2), line(120, 80, 0, 80, 3), line(0, 80, 0, 0, 4),
                  circle(60, 40, 15, 5),   circle(15, 15, 4.25, 6),  circle(105, 15, 4.25, 7),
                  circle(105, 65, 4.25, 8), circle(15, 65, 4.25, 9)};
    using T = geom::ConstraintType;
    auto c = [](T t, unsigned e1, int p1 = -1, unsigned e2 = 0, int p2 = -1, double v = 0) {
        geom::SketchConstraint k;
        k.type = t;
        k.e1 = e1;
        k.p1 = p1;
        k.e2 = e2;
        k.p2 = p2;
        k.value = v;
        return k;
    };
    d.constraints = {c(T::Coincident, 1, 1, 2, 0), c(T::Coincident, 2, 1, 3, 0), c(T::Coincident, 3, 1, 4, 0),
                     c(T::Coincident, 4, 1, 1, 0), c(T::Horizontal, 1),          c(T::Horizontal, 3),
                     c(T::Vertical, 2),            c(T::Vertical, 4),            c(T::Length, 1, -1, 0, -1, 120),
                     c(T::Length, 2, -1, 0, -1, 80), c(T::Diameter, 5, -1, 0, -1, 30), c(T::Equal, 6, -1, 7),
                     c(T::Equal, 6, -1, 8),        c(T::Equal, 6, -1, 9),        c(T::Diameter, 6, -1, 0, -1, 8.5)};
    return d;
}

TopoDS_Face planeFace(const TopoDS_Shape& s, const gp_Dir& n, double level) {
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face f = TopoDS::Face(ex.Current());
        const geom::FaceRef r = geom::faceRef(f);
        if (r.type == 1 && r.dir.IsEqual(n, 1e-9) && std::abs(r.center.XYZ().Dot(n.XYZ()) - level) < 1e-6) return f;
    }
    return {};
}
TopoDS_Face cylFace(const TopoDS_Shape& s, double radius) {
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face f = TopoDS::Face(ex.Current());
        BRepAdaptor_Surface a(f);
        if (a.GetType() == GeomAbs_Cylinder && std::abs(a.Cylinder().Radius() - radius) < 1e-9) return f;
    }
    return {};
}

} // namespace

void MainWindow::runNoticeCapture(const QString& dir) {
    QDir().mkpath(dir);
    const bool fr = i18n::currentLanguage() == QLatin1String("fr");
    int failures = 0;
    QStringList made;

    auto save = [&](const QString& name, const QImage& img) {
        const QString path = QDir(dir).filePath(name + QStringLiteral(".png"));
        if (img.isNull() || !img.save(path)) {
            ++failures;
            log(QStringLiteral("notice : capture « %1 » impossible").arg(name));
            return;
        }
        made << name;
    };
    auto grab = [](const QRect& r) {
        QScreen* s = QGuiApplication::primaryScreen();
        return s ? s->grabWindow(0, r.x(), r.y(), r.width(), r.height()).toImage() : QImage();
    };
    auto rectOf = [](const QWidget* w) { return QRect(w->mapToGlobal(QPoint(0, 0)), w->size()); };
    auto shotWidget = [&](const QString& name, QWidget* w, int wait = 700) {
        pause(wait);
        if (w && w->isVisible()) save(name, grab(rectOf(w)));
        else ++failures;
    };
    auto shotWindow = [&](const QString& name, int wait = 900) { shotWidget(name, this, wait); };
    // Dialogue ouvert par open() : photographié quand il est affiché, puis refermé sans rien appliquer. Modal :
    // open() ne rend la main qu'à sa fermeture ; non modal (coque, répétition…) : le dialogue nouveau est cherché
    // parmi les fenêtres. prepare (facultatif) le règle avant la photo ; withWindow : la fenêtre principale autour.
    auto shotModal = [&](const QString& name, const std::function<void()>& open, const std::function<void(QWidget*)>& prepare = {},
                         bool withWindow = false) {
        QSet<QWidget*> before;
        for (QWidget* w : QApplication::topLevelWidgets())
            if (w->isVisible()) before.insert(w);
        auto find = [before]() -> QWidget* {
            if (QWidget* m = QApplication::activeModalWidget()) return m;
            if (QWidget* m = QApplication::activePopupWidget()) return m;
            for (QWidget* w : QApplication::topLevelWidgets())
                if (w->isVisible() && !before.contains(w) && qobject_cast<QDialog*>(w)) return w;
            return nullptr;
        };
        auto done = std::make_shared<bool>(false);
        auto seen = std::make_shared<int>(0);
        auto* timer = new QTimer(this);
        timer->setInterval(100);
        connect(timer, &QTimer::timeout, this, [=, this, &save, &grab, &rectOf]() {
            if (*done) return;
            QWidget* m = find();
            if (!m || !m->isVisible()) return;
            if (++*seen == 2 && prepare) prepare(m);
            if (*seen < 8) return;   // 0,8 s : rendu terminé
            *done = true;
            timer->stop();
            const QRect r = withWindow ? rectOf(this).united(rectOf(m)) : rectOf(m);
            save(name, grab(r));
            if (auto* d = qobject_cast<QDialog*>(m)) d->reject();
            else m->close();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        });
        timer->start();
        open();
        // Dialogue non modal (open() a rendu la main tout de suite) : on attend la photo, 15 s au plus.
        for (int k = 0; k < 150 && !*done; ++k) pause(100);
        timer->stop();
        timer->deleteLater();
        if (!*done) {
            *done = true;
            ++failures;
            log(QStringLiteral("notice : aucun dialogue pour « %1 »").arg(name));
        }
        pause(300);
    };
    auto tab = [&](int i) {
        m_ribbon->setCurrentTab(i);
        pause(200);
    };
    auto fit = [&] {
        if (QAction* a = iconAction(QStringLiteral("ajuster"))) a->trigger();
    };

    // Fenêtre de taille fixe, même rendu d'une machine à l'autre.
    showNormal();
    move(0, 0);
    resize(1440, 900);
    for (QDockWidget* d : findChildren<QDockWidget*>())   // journal réduit : plus de place pour la vue
        if (d->windowTitle() == vt("Commandes")) resizeDocks({d}, {90}, Qt::Vertical);
    pause(1500);

    // 1. Fenêtre au démarrage, puis chaque onglet du ruban.
    shotWindow(QStringLiteral("fenetre"));
    static const char* tabs[] = {"accueil", "esquisse", "fonctions", "edition-directe", "evaluer", "assemblage", "mise-en-plan", "devis"};
    for (int i = 0; i < 8; ++i) {
        tab(i);
        shotWidget(QStringLiteral("ruban-") + QLatin1String(tabs[i]), m_ribbon, 300);
    }
    tab(0);

    // 2. Esquisse cotée, puis le dialogue d'extrusion (refermé).
    startSketch(geom::SketchPlane::XY);
    m_canvas->loadSketch(demoSketch());
    if (m_dimsCheck) m_dimsCheck->setChecked(true);
    pause(400);
    m_canvas->fitView();
    shotWindow(QStringLiteral("esquisse"));
    shotModal(QStringLiteral("extrusion"), [this] { finishSketch(); });

    geom::Feature noticeSheet;
    TopoDS_Shape noticeSheetShape;
    // 3. Dialogue de tôle sur la même esquisse (contour seul) : 3 rabats, dégagement d'angle rond.
    {
        geom::Feature f;
        f.kind = geom::FeatureKind::SheetMetal;
        f.op = geom::FeatureOp::NewBody;
        f.sketch.entities = {line(0, 0, 120, 0, 1), line(120, 0, 120, 80, 2), line(120, 80, 0, 80, 3), line(0, 80, 0, 0, 4)};
        f.frame = geom::frameOf(geom::SketchPlane::XY);
        f.sheet.thickness = 2;
        f.sheet.radius = 2;
        for (unsigned id : {1u, 2u, 3u}) {
            geom::SheetFlange g;
            g.edgeId = id;
            g.angle = 90;
            g.length = 25;
            f.sheet.flanges.push_back(g);
        }
        f.sheet.flanges[0].next = {geom::SheetFlange::Next{}};   // bêta 0.15 : retour de 10 mm (profil en C)
        f.sheet.flanges[2].offsetStart = 15;
        f.sheet.flanges[2].offsetEnd = 15;
        f.sheet.cornerRelief = geom::CornerRelief::Round;
        f.sheet.kByMaterial = true;   // bêta 0.16 : facteur K selon le matériau (table des aciers)
        f.sheet.kMaterial = "Aciers";
        f.sheet.kTable[0] = 0.38;
        f.sheet.kTable[1] = 0.43;
        f.sheet.kTable[2] = 0.50;
        shotModal(QStringLiteral("tole-dialogue"), [&] { askSheetMetal(vt("Tôle"), f); });

        // Pièce de tôle de démonstration (montrée plus loin).
        TopoDS_Shape solid;
        if (geom::featureSolid(f, TopoDS_Shape(), solid).ok) {
            noticeSheet = f;
            noticeSheetShape = solid;
        }
    }
    setSketching(false);
    m_canvas->newSketch();   // plus d'esquisse dessinée dans la vue 3D
    m_hasSketch = false;
    updateSketchOverlay();
    pause(300);

    // 4. Pièce de démonstration construite par les outils de l'assistant (fonctions dans l'arbre).
    ai::AiTools tools(m_doc);
    tools.beginRequest();
    const QString name = fr ? QStringLiteral("Platine") : QStringLiteral("Base plate");
    const QString extr = QStringLiteral(R"({"plane":"Dessus","name":"%1","operation":"new","profiles":[
        {"type":"rectangle","x":0,"y":0,"width":120,"height":80},{"type":"circle","center":[60,40],"diameter":30},
        {"type":"circle","center":[15,15],"diameter":8.5},{"type":"circle","center":[105,15],"diameter":8.5},
        {"type":"circle","center":[105,65],"diameter":8.5},{"type":"circle","center":[15,65],"diameter":8.5}],
        "end":{"type":"blind","distance":12}})").arg(name);
    tools.run(QStringLiteral("create_extrusion"), QJsonDocument::fromJson(extr.toUtf8()).object());
    tools.run(QStringLiteral("set_material"), json(R"({"part":1,"material":"EN AW-5754"})"));
    syncFromDocument();
    rebuildTree(0);
    showProps(0);
    fit();
    shotWindow(QStringLiteral("piece"));

    // 5. Dialogues de fonctions.
    {
        geom::Feature h;
        h.kind = geom::FeatureKind::Hole;
        h.op = geom::FeatureOp::Cut;
        h.sketch.entities = {circle(15, 15, 1, 1), circle(105, 15, 1, 2)};
        h.frame = geom::frameOf(geom::SketchPlane::XY);
        h.hole = m_lastHole;
        shotModal(QStringLiteral("percage"), [&] { askHole(vt("Perçage"), h, 2); });
    }
    {
        const TopoDS_Shape shaft = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, 0), gp::DZ()), 5, 40).Shape();
        const TopoDS_Face face = cylFace(shaft, 5);
        geom::Feature t;
        if (geom::threadFeatureOn(shaft, face, false, t).ok)
            shotModal(QStringLiteral("filetage"), [&] { askThread(vt("Filetage"), t, &shaft, &face); });
    }
    shotModal(QStringLiteral("coque"), [this] { shellDialog(0); });
    shotModal(QStringLiteral("repetition"), [this] { patternDialog(0, geom::FeatureKind::LinearPattern); });
    shotModal(QStringLiteral("materiau"), [this] { materialDialog(0); });
    shotModal(QStringLiteral("masse"), [this] { massDialog(); });
    shotModal(QStringLiteral("cotes-nommees"), [this] { namedDimensionsDialog(); });

    // 6. Vue en coupe (dialogue non modal sur la fenêtre).
    sectionDialog();
    pause(800);
    if (m_sectionDlg) {
        save(QStringLiteral("coupe"), grab(rectOf(this).united(rectOf(m_sectionDlg))));
        m_sectionDlg->close();   // détruit : vue entière rétablie (destruction différée forcée, le scénario tourne
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);   // hors de la boucle principale)
    }
    pause(300);

    // 7. Devis et assistant IA.
    shotModal(QStringLiteral("devis"), [this] { openQuote(); });
    showAssistant();
    shotWindow(QStringLiteral("assistant-ia"), 1200);
    if (m_aiDock) m_aiDock->hide();
    shotModal(QStringLiteral("ia-reglages"), [this] { aiSettingsDialog(this); });

    // 8. Mise en plan faite par les outils de l'assistant, ouverte dans l'éditeur.
    for (const char* call : {
             R"({"name":"create_drawing_sheet","args":{"title":{"author":"L. Laplace","number":"PL-001"}}})",
             R"({"name":"add_drawing_dimension","args":{"view":2,"kind":"horizontal","points":[[0,0,12],[120,0,12]],"tolerance":{"type":"symmetric","value":0.1}}})",
             R"({"name":"add_drawing_dimension","args":{"view":2,"kind":"vertical","points":[[120,0,12],[120,80,12]]}})",
             R"({"name":"add_drawing_dimension","args":{"view":2,"kind":"diameter","points":[[60,40,12]],"tolerance":{"type":"fit","fit":"H7"}}})",
             R"({"name":"add_drawing_dimension","args":{"view":2,"kind":"diameter","points":[[15,15,12]],"text":"4 × <>"}})",
             R"({"name":"add_drawing_dimension","args":{"view":1,"kind":"parallel","points":[[60,0,0],[60,0,12]]}})",
             R"({"name":"edit_drawing","args":{"item":"sheet","paper":"A3"}})",
             R"({"name":"add_drawing_view","args":{"kind":"section","parent":2,"orientation":"horizontal","through":[60,40,12]}})",
             R"({"name":"add_drawing_view","args":{"kind":"section","parent":2,"angle":35,"through":[60,40,12]}})",
             R"({"name":"add_drawing_annotation","args":{"kind":"datum","view":1,"point":[60,0,0]}})",
             R"({"name":"add_drawing_annotation","args":{"kind":"gdt","view":2,"point":[105,65,12],"symbol":"position","text":"0,1","diameter":true,"datums":"A"}})",
             R"({"name":"add_drawing_annotation","args":{"kind":"surface","view":1,"point":[120,0,12],"text":"Ra 1,6"}})"}) {
        const QJsonObject o = QJsonDocument::fromJson(QByteArray(call)).object();
        tools.run(o.value("name").toString(), o.value("args").toObject());
    }
    syncFromDocument();
    openDrawingEditor();
    pause(2500);
    if (QWidget* ed = m_drawingEditor) {
        ed->move(0, 0);
        ed->resize(1440, 900);
        shotWidget(QStringLiteral("mise-en-plan"), ed, 1000);
        ed->close();
    }
    pause(300);

    // 9. Tôle : la pièce seule.
    if (!noticeSheetShape.IsNull()) {
        m_doc.checkpoint();
        while (m_doc.count() > 0) m_doc.remove(0);
        m_doc.setDrawing({});
        const int i = m_doc.add(fr ? "Capot" : "Cover", noticeSheetShape);
        m_doc.setHistory(i, {noticeSheet});
        m_doc.setMaterial(i, "Acier S235JR");
        syncFromDocument();
        rebuildTree(i);
        fit();
        shotWindow(QStringLiteral("tole"));
    }

    // 10. Assemblage : plaque fixe, axe dans son alésage, cube posé ; contraintes, degrés de liberté.
    {
        m_doc.checkpoint();
        while (m_doc.count() > 0) m_doc.remove(0);
        const TopoDS_Shape plate = BRepAlgoAPI_Cut(BRepPrimAPI_MakeBox(gp_Pnt(0, 0, 0), 80, 60, 10).Shape(),
                                                   BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(60, 30, -1), gp::DZ()), 5, 12).Shape()).Shape();
        m_doc.add(fr ? "Plaque" : "Plate", plate);
        m_doc.add(fr ? "Axe" : "Pin", BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(60, 30, -15), gp::DZ()), 5, 50).Shape());
        m_doc.add(fr ? "Cube" : "Block", BRepPrimAPI_MakeBox(gp_Pnt(10, 10, 10), 20, 20, 20).Shape());
        m_doc.setFixed(0, true);
        std::vector<geom::Mate> m(2);
        m[0].type = geom::MateType::Concentric;
        m[0].a = {m_doc.part(0).id, geom::faceRef(cylFace(plate, 5))};
        m[0].b = {m_doc.part(1).id, geom::faceRef(cylFace(m_doc.part(1).shape, 5))};
        m[0].name = vt("Concentricité").toStdString() + " 1";
        m[1].type = geom::MateType::Coincident;
        m[1].a = {m_doc.part(0).id, geom::faceRef(planeFace(plate, gp::DZ(), 10))};
        m[1].b = {m_doc.part(2).id, geom::faceRef(planeFace(m_doc.part(2).shape, -gp::DZ(), -10))};
        m[1].name = vt("Coïncidence").toStdString() + " 1";
        m_doc.setMates(m);
        syncFromDocument();
        rebuildTree(1);
        tab(5);
        fit();
        shotWindow(QStringLiteral("assemblage"));
        shotModal(QStringLiteral("contrainte"), [this] { editMate(1); });
        // Bêta 0.15 : aperçu d'une nouvelle contrainte (cube affleurant le bord de la plaque), puis répétition.
        {
            std::vector<geom::Mate> all = m_doc.mates();
            geom::Mate flush;
            flush.type = geom::MateType::Coincident;
            flush.flip = true;
            flush.a = {m_doc.part(0).id, geom::faceRef(planeFace(plate, -gp::DY(), 0))};
            flush.b = {m_doc.part(2).id, geom::faceRef(planeFace(m_doc.part(2).shape, -gp::DY(), -10))};
            flush.name = vt("Coïncidence").toStdString() + " 2";
            all.push_back(flush);
            shotModal(QStringLiteral("contrainte-apercu"), [this, all] { previewMate(all, vt("Coïncidence"), QString()); }, {}, true);
        }
        m_tree->clearSelection();
        if (QTreeWidgetItem* it = partItem(2)) it->setSelected(true);
        shotModal(QStringLiteral("repetition-composants"), [this] { componentPatternDialog(false); }, {}, true);
        // Bêta 0.16 : la répétition est paramétrique (groupe dans l'arbre, copies en italique qui suivent le cube).
        {
            geom::ComponentPattern cp;
            cp.sources = {m_doc.part(2).id};
            cp.dx = 0;
            cp.dy = 1;
            cp.axisLabel = vt("axe Y de l'origine").toStdString();
            cp.step = 25;
            cp.count = 2;
            m_doc.addPattern(cp);
            bool all = false;
            m_doc.takeFollowed(all);
            syncFromDocument();
            rebuildTree(2);
            fit();
            shotWindow(QStringLiteral("repetition-parametrique"));
        }
        shotModal(QStringLiteral("nomenclature"), [this] { bomDialog(); });
        shotModal(QStringLiteral("interferences"), [this] { interferenceDialog(); });
        tab(0);
    }

    // 11. Bêta 0.16 : engrenage entre deux roues sur leurs axes, puis feuille de nomenclature seule.
    {
        auto cyl = [](double x, double r, double h) {
            return BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(x, 0, 0), gp::DZ()), r, h).Shape();
        };
        m_doc.checkpoint();
        m_doc.setPatterns({});
        m_doc.setMates({});
        while (m_doc.count() > 0) m_doc.remove(0);
        TopoDS_Shape frame = BRepAlgoAPI_Fuse(BRepPrimAPI_MakeBox(gp_Pnt(-30, -30, -10), 100, 60, 10).Shape(), cyl(0, 5, 10)).Shape();
        frame = BRepAlgoAPI_Fuse(frame, cyl(30, 4, 10)).Shape();
        m_doc.add(fr ? "Bâti" : "Frame", frame);
        m_doc.add(fr ? "Roue A" : "Wheel A", cyl(0, 20, 5));
        m_doc.add(fr ? "Roue B" : "Wheel B", cyl(30, 10, 5));
        m_doc.setFixed(0, true);
        auto mate = [&](geom::MateType t, int a, const TopoDS_Face& fa, int b, const TopoDS_Face& fb, const QString& n, double v = 0) {
            geom::Mate m;
            m.type = t;
            m.a = {m_doc.part(a).id, geom::faceRef(fa)};
            m.b = {m_doc.part(b).id, geom::faceRef(fb)};
            m.value = v;
            m.name = n.toStdString();
            return m;
        };
        m_doc.setMates({mate(geom::MateType::Concentric, 0, cylFace(frame, 5), 1, cylFace(m_doc.part(1).shape, 20), vt("Concentricité") + " 1"),
                        mate(geom::MateType::Concentric, 0, cylFace(frame, 4), 2, cylFace(m_doc.part(2).shape, 10), vt("Concentricité") + " 2"),
                        mate(geom::MateType::Gear, 1, cylFace(m_doc.part(1).shape, 20), 2, cylFace(m_doc.part(2).shape, 10), vt("Engrenage") + " 1", 2)});
        m_doc.setColor(1, 0xD98C26);
        m_doc.setColor(2, 0x408CD9);
        syncFromDocument();
        rebuildTree(1);
        tab(5);
        fit();
        shotModal(QStringLiteral("engrenage"), [this] { editMate(2); }, {}, true);
        m_doc.setDrawing({});
        tools.run(QStringLiteral("create_drawing_sheet"),
                  QJsonDocument::fromJson(QStringLiteral(R"({"bom_sheet":true,"title":{"title":"%1","author":"L. Laplace","number":"ENS-001"}})")
                                              .arg(fr ? QStringLiteral("Réducteur") : QStringLiteral("Gear unit")).toUtf8()).object());
        syncFromDocument();
        openDrawingEditor();
        pause(2500);
        if (QWidget* ed = m_drawingEditor) {
            ed->move(0, 0);
            ed->resize(1440, 900);
            shotWidget(QStringLiteral("feuille-nomenclature"), ed, 1000);
            ed->close();
        }
        pause(300);
        tab(0);
    }

    // Fin : document laissé vide (rien à enregistrer), liste des images dans le journal.
    m_doc.checkpoint();
    while (m_doc.count() > 0) m_doc.remove(0);
    m_doc.setPatterns({});
    m_doc.setMates({});
    m_doc.setDrawing({});
    syncFromDocument();
    markSaved();
    log(QStringLiteral("notice : %1 image(s) dans %2, %3 échec(s)").arg(made.size()).arg(dir).arg(failures));
    std::printf("notice: %d image(s), %d failure(s)\n", int(made.size()), failures);
    QCoreApplication::exit(failures == 0 ? 0 : 1);
}

} // namespace cao::ui
