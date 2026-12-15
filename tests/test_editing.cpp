// Tests de l'alpha 0.01 : STEP éclaté en pièces, modification de trous, mesures, historique du document.
#include <QtTest>

#include <clocale>
#include <cstdio>
#include <cmath>
#include <functional>
#include <set>
#include <string>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_NurbsConvert.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRep_Builder.hxx>
#include <GProp_GProps.hxx>
#include <ShapeUpgrade_ShapeDivideClosed.hxx>
#include <TCollection_ExtendedString.hxx>
#include <TDataStd_Name.hxx>
#include <TDocStd_Document.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <STEPCAFControl_Reader.hxx>
#include <STEPCAFControl_Writer.hxx>
#include <TDF_LabelSequence.hxx>
#include <TCollection_AsciiString.hxx>
#include <XCAFApp_Application.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>
#include <gp_Trsf.hxx>

#include "geom/Document.h"
#include "geom/Hole.h"
#include "geom/Measure.h"
#include "geom/ShapeIO.h"
#include "geom/ShapeProps.h"
#include "geom/NumFormat.h"
#include "geom/SketchEdit.h"
#include "geom/SketchModel.h"

using namespace cao::geom;

namespace {

constexpr double kPi = 3.14159265358979323846;

double volumeOf(const TopoDS_Shape& s) {
    GProp_GProps p;
    BRepGProp::VolumeProperties(s, p);
    return p.Mass();
}

// Plaque 100 x 50 x 10 percée d'un trou débouchant Ø10 en (30, 25).
TopoDS_Shape drilledPlate(double holeDiameter = 10.0) {
    const TopoDS_Shape plate = BRepPrimAPI_MakeBox(100, 50, 10).Shape();
    const TopoDS_Shape drill = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(30, 25, -5), gp::DZ()), holeDiameter / 2, 20).Shape();
    return BRepAlgoAPI_Cut(plate, drill).Shape();
}

// Première face cylindrique trouvée dont l'axe passe par (x, y).
TopoDS_Face cylinderFaceAt(const TopoDS_Shape& s, double x, double y) {
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face f = TopoDS::Face(ex.Current());
        const MeasureResult m = measureOne(f);
        if (m.title != "Face cylindrique") continue;
        if (m.annotation.center.Distance(gp_Pnt(x, y, m.annotation.center.Z())) < 1e-6) return f;
    }
    return {};
}

// Face plane dont le centre a la coordonnée « at » sur l'axe donné (0 = X, 1 = Y, 2 = Z).
TopoDS_Face planarFaceAt(const TopoDS_Shape& s, double at, int axis) {
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face f = TopoDS::Face(ex.Current());
        if (measureOne(f).title != "Face plane") continue;
        GProp_GProps p;
        BRepGProp::SurfaceProperties(f, p);
        const gp_Pnt c = p.CentreOfMass();
        const double coord = axis == 0 ? c.X() : axis == 1 ? c.Y() : c.Z();
        if (std::abs(coord - at) < 1e-6) return f;
    }
    return {};
}

} // namespace

class TestEditing : public QObject {
    Q_OBJECT
private slots:
    void numbersIgnoreSystemLocale();
    void splitSolidsGivesOneEntryPerSolid();
    void stepPartsKeepNamesAndPositions();
    void stepAssemblyIsExplodedWithLocations();
    void stepAssemblyTreeRoundTrip();
    void holeIsRecognised();
    void throughHoleCanBeEnlargedAndReduced();
    void holeSplitInTwoFacesIsHandledAsOne();
    void blindHoleKeepsItsDepth();
    void blindHoleWithDrillPoint();
    void holeInMultiSolidPartOnlyChangesItsSolid();
    void shaftIsNotAHole();
    void measuresOnSingleElements();
    void measuresBetweenTwoElements();
    void measureBetweenTwoPoints();
    void curvatureOfFreeformSurface();
    void documentUndoRedo();
    void sameGeometryIgnoresDirection();
    void boundingBoxIsExact();
};

void TestEditing::splitSolidsGivesOneEntryPerSolid() {
    BRep_Builder b;
    TopoDS_Compound c;
    b.MakeCompound(c);
    for (int i = 0; i < 3; ++i) b.Add(c, BRepPrimAPI_MakeBox(gp_Pnt(i * 20, 0, 0), 10, 10, 10).Shape());
    const auto parts = splitSolids(c, "Bloc");
    QCOMPARE(int(parts.size()), 3);
    QCOMPARE(QString::fromStdString(parts[0].name), QStringLiteral("Bloc - corps 1"));
    for (const auto& p : parts) QVERIFY(std::abs(volumeOf(p.shape) - 1000.0) < 1e-6);

    const auto single = splitSolids(BRepPrimAPI_MakeBox(5, 5, 5).Shape(), "Seul");
    QCOMPARE(int(single.size()), 1);
    QCOMPARE(QString::fromStdString(single[0].name), QStringLiteral("Seul"));
}

void TestEditing::stepPartsKeepNamesAndPositions() {
    QTemporaryDir dir;
    const std::string path = (dir.path() + "/pieces.step").toStdString();
    std::vector<NamedShape> in = {
        {"Plaque usinée", BRepPrimAPI_MakeBox(100, 50, 10).Shape()},
        {"Axe", BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(200, 0, 0), gp::DZ()), 5, 40).Shape()},
        {"Axe", BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(300, 0, 0), gp::DZ()), 5, 40).Shape()},
    };
    const IoResult w = writeStepParts(path, in);
    QVERIFY2(w.ok, w.message.c_str());
    std::vector<NamedShape> out;
    const IoResult r = readStepParts(path, out);
    QVERIFY2(r.ok, r.message.c_str());
    QCOMPARE(int(out.size()), 3);
    QCOMPARE(QString::fromStdString(out[0].name), QStringLiteral("Plaque usinée"));   // accents conservés
    QCOMPARE(QString::fromStdString(out[1].name), QStringLiteral("Axe (1)"));
    QCOMPARE(QString::fromStdString(out[2].name), QStringLiteral("Axe (2)"));
    QVERIFY(std::abs(volumeOf(out[0].shape) - 50000.0) < 1e-3);
    GProp_GProps p;
    BRepGProp::VolumeProperties(out[2].shape, p);
    QVERIFY(std::abs(p.CentreOfMass().X() - 300.0) < 1e-6);
}

void TestEditing::stepAssemblyIsExplodedWithLocations() {
    // Assemblage : une plaque + la même vis placée deux fois (instances avec positions).
    QTemporaryDir dir;
    const std::string path = (dir.path() + "/assemblage.step").toStdString();
    {
        Handle(XCAFApp_Application) app = XCAFApp_Application::GetApplication();
        Handle(TDocStd_Document) doc;
        app->NewDocument("MDTV-XCAF", doc);
        Handle(XCAFDoc_ShapeTool) st = XCAFDoc_DocumentTool::ShapeTool(doc->Main());
        const TDF_Label asmLabel = st->NewShape();
        TDataStd_Name::Set(asmLabel, "Ensemble");
        const TDF_Label plate = st->AddShape(BRepPrimAPI_MakeBox(100, 50, 10).Shape(), false);
        TDataStd_Name::Set(plate, "Platine");
        const TDF_Label screw = st->AddShape(BRepPrimAPI_MakeCylinder(3, 20).Shape(), false);
        TDataStd_Name::Set(screw, "Vis M6");
        st->AddComponent(asmLabel, plate, TopLoc_Location());
        gp_Trsf t1, t2;
        t1.SetTranslation(gp_Vec(20, 25, 10));
        t2.SetTranslation(gp_Vec(80, 25, 10));
        st->AddComponent(asmLabel, screw, TopLoc_Location(t1));
        st->AddComponent(asmLabel, screw, TopLoc_Location(t2));
        st->UpdateAssemblies();
        STEPCAFControl_Writer w;
        QVERIFY(w.Transfer(doc, STEPControl_AsIs));
        QVERIFY(w.Write(path.c_str()) == IFSelect_RetDone);
        app->Close(doc);
    }
    std::vector<NamedShape> parts;
    const IoResult r = readStepParts(path, parts);
    QVERIFY2(r.ok, r.message.c_str());
    QCOMPARE(int(parts.size()), 3);
    QStringList names;
    for (const auto& p : parts) names << QString::fromStdString(p.name);
    QVERIFY2(names.contains("Platine"), qPrintable(names.join(", ")));
    QVERIFY2(names.contains("Vis M6 (1)") && names.contains("Vis M6 (2)"), qPrintable(names.join(", ")));
    // Les deux vis sont à leurs positions respectives.
    QList<double> xs;
    for (const auto& p : parts) {
        if (!QString::fromStdString(p.name).startsWith("Vis")) continue;
        GProp_GProps g;
        BRepGProp::VolumeProperties(p.shape, g);
        xs << g.CentreOfMass().X();
        QVERIFY(std::abs(g.CentreOfMass().Z() - 20.0) < 1e-6);
    }
    std::sort(xs.begin(), xs.end());
    QCOMPARE(xs.size(), 2);
    QVERIFY(std::abs(xs[0] - 20.0) < 1e-6 && std::abs(xs[1] - 80.0) < 1e-6);
}

namespace {
// Lit un STEP avec XCAF et le décrit : « Machine{Bras{Plaque,Vis M6=Vis M6 (1),…},Socle} » (=nom d'exemplaire s'il
// diffère de la pièce-type), et compte les pièces-types de géométrie (formes simples distinctes).
QString stepTree(const std::string& path, int* prototypes = nullptr) {
    Handle(XCAFApp_Application) app = XCAFApp_Application::GetApplication();
    Handle(TDocStd_Document) doc;
    app->NewDocument("MDTV-XCAF", doc);
    STEPCAFControl_Reader r;
    r.SetNameMode(true);
    if (r.ReadFile(path.c_str()) != IFSelect_RetDone || !r.Transfer(doc)) return QStringLiteral("illisible");
    Handle(XCAFDoc_ShapeTool) st = XCAFDoc_DocumentTool::ShapeTool(doc->Main());
    auto name = [](const TDF_Label& l) {
        Handle(TDataStd_Name) n;
        return l.FindAttribute(TDataStd_Name::GetID(), n) ? QString::fromStdString(TCollection_AsciiString(n->Get(), '?').ToCString())
                                                          : QString();
    };
    std::set<int> simple;
    std::function<QString(const TDF_Label&, const TDF_Label&)> walk = [&](const TDF_Label& inst, const TDF_Label& ref) {
        QString s = name(ref);
        const QString in = inst.IsNull() ? QString() : name(inst);
        if (!in.isEmpty() && in != s && !in.startsWith("=>")) s += "=" + in;
        if (!st->IsAssembly(ref)) {
            simple.insert(ref.Tag());
            return s;
        }
        TDF_LabelSequence c;
        st->GetComponents(ref, c);
        QStringList kids;
        for (int i = 1; i <= c.Length(); ++i) {
            TDF_Label r2;
            st->GetReferredShape(c.Value(i), r2);
            kids << walk(c.Value(i), r2);
        }
        return s + "{" + kids.join(",") + "}";
    };
    TDF_LabelSequence roots;
    st->GetFreeShapes(roots);
    QStringList out;
    for (int i = 1; i <= roots.Length(); ++i) out << walk(TDF_Label(), roots.Value(i));
    app->Close(doc);
    if (prototypes) *prototypes = static_cast<int>(simple.size());
    return out.join(";");
}

QString describe(const std::vector<NamedShape>& parts) {
    QStringList l;
    for (const auto& p : parts) {
        QString path;
        for (const auto& a : p.assembly) path += QString::fromStdString(a) + "/";
        GProp_GProps g;
        BRepGProp::VolumeProperties(p.shape, g);
        l << QStringLiteral("%1%2<%3>@%4,%5,%6").arg(path, QString::fromStdString(p.name), QString::fromStdString(p.product))
                 .arg(std::round(g.CentreOfMass().X())).arg(std::round(g.CentreOfMass().Y())).arg(std::round(g.CentreOfMass().Z()));
    }
    return l.join(" | ");
}
} // namespace

void TestEditing::stepAssemblyTreeRoundTrip() {
    // Machine { Bras { Plaque, Vis M6 ×2 }, Roue ×2 { Jante }, Socle } : sous-ensembles, exemplaires de pièces et
    // d'un sous-ensemble ; positions cumulées (Bras monté à z = 20).
    QTemporaryDir dir;
    const std::string src = (dir.path() + "/machine.step").toStdString();
    {
        Handle(XCAFApp_Application) app = XCAFApp_Application::GetApplication();
        Handle(TDocStd_Document) doc;
        app->NewDocument("MDTV-XCAF", doc);
        Handle(XCAFDoc_ShapeTool) st = XCAFDoc_DocumentTool::ShapeTool(doc->Main());
        auto add = [&](const TopoDS_Shape& s, const char* n) {
            const TDF_Label l = st->AddShape(s, false);
            TDataStd_Name::Set(l, TCollection_ExtendedString(n, true));
            return l;
        };
        auto at = [](double x, double y, double z) {
            gp_Trsf t;
            t.SetTranslation(gp_Vec(x, y, z));
            return TopLoc_Location(t);
        };
        const TDF_Label plaque = add(BRepPrimAPI_MakeBox(100, 50, 10).Shape(), "Plaque");
        const TDF_Label vis = add(BRepPrimAPI_MakeCylinder(3, 20).Shape(), "Vis M6");
        const TDF_Label jante = add(BRepPrimAPI_MakeCylinder(30, 10).Shape(), "Jante");
        const TDF_Label socle = add(BRepPrimAPI_MakeBox(200, 200, 20).Shape(), "Socle");
        const TDF_Label bras = st->NewShape();
        TDataStd_Name::Set(bras, "Bras");
        st->AddComponent(bras, plaque, TopLoc_Location());
        st->AddComponent(bras, vis, at(10, 10, 10));
        st->AddComponent(bras, vis, at(90, 40, 10));
        const TDF_Label roue = st->NewShape();
        TDataStd_Name::Set(roue, "Roue");
        st->AddComponent(roue, jante, TopLoc_Location());
        const TDF_Label machine = st->NewShape();
        TDataStd_Name::Set(machine, "Machine");
        st->AddComponent(machine, bras, at(0, 0, 20));
        st->AddComponent(machine, roue, at(-40, 0, 0));
        st->AddComponent(machine, roue, at(240, 0, 0));
        st->AddComponent(machine, socle, TopLoc_Location());
        st->UpdateAssemblies();
        STEPCAFControl_Writer w;
        w.SetNameMode(true);
        QVERIFY(w.Transfer(doc, STEPControl_AsIs));
        QVERIFY(w.Write(src.c_str()) == IFSelect_RetDone);
        app->Close(doc);
    }
    std::vector<NamedShape> parts;
    QVERIFY(readStepParts(src, parts).ok);
    const QString expected = "Machine/Bras/Plaque<Plaque>@50,25,25 | Machine/Bras/Vis M6 (1)<Vis M6>@10,10,40 | "
                             "Machine/Bras/Vis M6 (2)<Vis M6>@90,40,40 | Machine/Roue (1)/Jante (1)<Jante>@-40,0,5 | "
                             "Machine/Roue (2)/Jante (2)<Jante>@240,0,5 | Machine/Socle<Socle>@100,100,10";
    QCOMPARE(describe(parts), expected);
    QVERIFY(parts[1].shape.IsPartner(parts[2].shape));   // exemplaires : géométrie partagée
    QVERIFY(parts[3].shape.IsPartner(parts[4].shape));

    // Export : même arbre, mêmes noms ; une seule géométrie par pièce-type (4 et non 6).
    const std::string out = (dir.path() + "/export.step").toStdString();
    QVERIFY(writeStepParts(out, parts).ok);
    int protos = 0;
    QCOMPARE(stepTree(out, &protos),
             QStringLiteral("Machine{Bras{Plaque,Vis M6=Vis M6 (1),Vis M6=Vis M6 (2)},Roue (1){Jante=Jante (1)},"
                            "Roue (2){Jante=Jante (2)},Socle}"));
    QCOMPARE(protos, 4);
    // Relecture de l'export : identique à la première lecture.
    std::vector<NamedShape> again;
    QVERIFY(readStepParts(out, again).ok);
    QCOMPARE(describe(again), expected);

    // Pièces à la racine, déplacées (exemplaire hors sous-ensemble) : formes simples à leur position, à leur nom.
    std::vector<NamedShape> mixed = parts;
    for (auto& p : mixed) p.assembly.erase(p.assembly.begin());   // « Machine » retiré
    mixed[5].assembly.clear();
    const std::string mix = (dir.path() + "/mixte.step").toStdString();
    QVERIFY(writeStepParts(mix, mixed).ok);
    QCOMPARE(stepTree(mix), QStringLiteral("Bras{Plaque,Vis M6=Vis M6 (1),Vis M6=Vis M6 (2)};Roue (1){Jante=Jante (1)};"
                                           "Roue (2){Jante=Jante (2)};Socle"));
    std::vector<NamedShape> back;
    QVERIFY(readStepParts(mix, back).ok);
    QCOMPARE(describe(back), QString(expected).replace("Machine/", ""));
}

void TestEditing::holeIsRecognised() {
    const TopoDS_Shape part = drilledPlate();
    const TopoDS_Face f = cylinderFaceAt(part, 30, 25);
    QVERIFY(!f.IsNull());
    HoleInfo h;
    const IoResult r = analyseHole(part, f, h);
    QVERIFY2(r.ok, r.message.c_str());
    QVERIFY(std::abs(h.diameter - 10.0) < 1e-9);
    QVERIFY(std::abs(h.depth - 10.0) < 1e-6);
    QVERIFY(h.through());
}

void TestEditing::throughHoleCanBeEnlargedAndReduced() {
    const TopoDS_Shape part = drilledPlate();
    TopoDS_Shape bigger, smaller;
    IoResult r = resizeHole(part, cylinderFaceAt(part, 30, 25), 16.0, bigger);
    QVERIFY2(r.ok, r.message.c_str());
    QVERIFY(std::abs(volumeOf(bigger) - (50000.0 - kPi * 64.0 * 10.0)) < 1e-3);

    r = resizeHole(part, cylinderFaceAt(part, 30, 25), 6.0, smaller);
    QVERIFY2(r.ok, r.message.c_str());
    QVERIFY2(std::abs(volumeOf(smaller) - (50000.0 - kPi * 9.0 * 10.0)) < 1e-3,
             qPrintable(QString::number(volumeOf(smaller), 'f', 4)));

    // Le trou réduit est bien reconnu à son nouveau diamètre.
    HoleInfo h;
    QVERIFY(analyseHole(smaller, cylinderFaceAt(smaller, 30, 25), h).ok);
    QVERIFY(std::abs(h.diameter - 6.0) < 1e-9 && h.through());
}

void TestEditing::holeSplitInTwoFacesIsHandledAsOne() {
    // Beaucoup de STEP découpent un trou en deux demi-cylindres : il faut les traiter ensemble.
    ShapeUpgrade_ShapeDivideClosed div(drilledPlate());
    div.SetNbSplitPoints(1);
    div.Perform();
    const TopoDS_Shape part = div.Result();
    int cyl = 0;
    for (TopExp_Explorer ex(part, TopAbs_FACE); ex.More(); ex.Next())
        if (measureOne(ex.Current()).title == "Face cylindrique") ++cyl;
    QVERIFY2(cyl >= 2, "le trou aurait dû être découpé en plusieurs faces");
    HoleInfo h;
    QVERIFY(analyseHole(part, cylinderFaceAt(part, 30, 25), h).ok);
    QCOMPARE(int(h.faces.size()), cyl);
    TopoDS_Shape smaller;
    const IoResult r = resizeHole(part, cylinderFaceAt(part, 30, 25), 8.0, smaller);
    QVERIFY2(r.ok, r.message.c_str());
    QVERIFY(std::abs(volumeOf(smaller) - (50000.0 - kPi * 16.0 * 10.0)) < 1e-3);
}

void TestEditing::blindHoleKeepsItsDepth() {
    // Trou borgne Ø10, profondeur 6, depuis le dessus (fond plat).
    const TopoDS_Shape plate = BRepPrimAPI_MakeBox(100, 50, 10).Shape();
    const TopoDS_Shape drill = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(50, 25, 4), gp::DZ()), 5, 10).Shape();
    const TopoDS_Shape part = BRepAlgoAPI_Cut(plate, drill).Shape();
    HoleInfo h;
    QVERIFY(analyseHole(part, cylinderFaceAt(part, 50, 25), h).ok);
    QVERIFY(!h.through());
    QVERIFY(h.openStart != h.openEnd);
    QVERIFY(std::abs(h.depth - 6.0) < 1e-6);

    TopoDS_Shape out;
    IoResult r = resizeHole(part, cylinderFaceAt(part, 50, 25), 14.0, out);
    QVERIFY2(r.ok, r.message.c_str());
    QVERIFY(std::abs(volumeOf(out) - (50000.0 - kPi * 49.0 * 6.0)) < 1e-3);
    r = resizeHole(part, cylinderFaceAt(part, 50, 25), 6.0, out);
    QVERIFY2(r.ok, r.message.c_str());
    QVERIFY2(std::abs(volumeOf(out) - (50000.0 - kPi * 9.0 * 6.0)) < 1e-3,
             qPrintable(QString::number(volumeOf(out), 'f', 4)));
}

void TestEditing::blindHoleWithDrillPoint() {
    // Trou borgne Ø10 profondeur cylindrique 6 + pointe de foret (cône de hauteur 3).
    const TopoDS_Shape plate = BRepPrimAPI_MakeBox(100, 50, 20).Shape();
    const TopoDS_Shape cyl = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(50, 25, 14), gp::DZ()), 5, 10).Shape();
    const TopoDS_Shape cone = BRepPrimAPI_MakeCone(gp_Ax2(gp_Pnt(50, 25, 11), gp::DZ()), 0.0, 5.0, 3.0).Shape();
    const TopoDS_Shape part = BRepAlgoAPI_Cut(plate, BRepAlgoAPI_Fuse(cyl, cone).Shape()).Shape();
    const double v0 = 100000.0, coneV = kPi * 25.0 * 3.0 / 3.0;
    QVERIFY(std::abs(volumeOf(part) - (v0 - kPi * 25.0 * 6.0 - coneV)) < 1e-3);
    HoleInfo h;
    QVERIFY(analyseHole(part, cylinderFaceAt(part, 50, 25), h).ok);
    QVERIFY2(!h.through(), "la pointe de foret ne doit pas être prise pour un débouché");
    QVERIFY(std::abs(h.depth - 6.0) < 1e-6);

    TopoDS_Shape out;
    // Agrandi : nouveau cylindre jusqu'au fond cylindrique, l'ancienne pointe reste sous le fond.
    IoResult r = resizeHole(part, cylinderFaceAt(part, 50, 25), 12.0, out);
    QVERIFY2(r.ok, r.message.c_str());
    QVERIFY(std::abs(volumeOf(out) - (v0 - kPi * 36.0 * 6.0 - coneV)) < 1e-3);
    // Réduit : rebouché (pointe comprise) puis repercé à fond plat.
    r = resizeHole(part, cylinderFaceAt(part, 50, 25), 6.0, out);
    QVERIFY2(r.ok, r.message.c_str());
    QVERIFY2(std::abs(volumeOf(out) - (v0 - kPi * 9.0 * 6.0)) < 1e-3,
             qPrintable(QString::number(volumeOf(out), 'f', 4)));
}

void TestEditing::holeInMultiSolidPartOnlyChangesItsSolid() {
    BRep_Builder b;
    TopoDS_Compound c;
    b.MakeCompound(c);
    b.Add(c, drilledPlate());
    b.Add(c, BRepPrimAPI_MakeBox(gp_Pnt(0, 0, 50), 10, 10, 10).Shape());
    TopoDS_Shape out;
    const IoResult r = resizeHole(c, cylinderFaceAt(c, 30, 25), 12.0, out);
    QVERIFY2(r.ok, r.message.c_str());
    QVERIFY(std::abs(volumeOf(out) - (50000.0 - kPi * 36.0 * 10.0 + 1000.0)) < 1e-3);
}

void TestEditing::shaftIsNotAHole() {
    const TopoDS_Shape shaft = BRepPrimAPI_MakeCylinder(10, 50).Shape();
    TopoDS_Face lateral;
    for (TopExp_Explorer ex(shaft, TopAbs_FACE); ex.More(); ex.Next())
        if (measureOne(ex.Current()).title == "Face cylindrique") lateral = TopoDS::Face(ex.Current());
    QVERIFY(!lateral.IsNull());
    HoleInfo h;
    const IoResult r = analyseHole(shaft, lateral, h);
    QVERIFY(!r.ok);
    QVERIFY(QString::fromStdString(r.message).contains("extérieur"));
}

void TestEditing::measuresOnSingleElements() {
    const TopoDS_Shape part = drilledPlate();
    // Arête droite de 100 mm (le long de X)
    bool sawLength = false, sawCircle = false;
    for (TopExp_Explorer ex(part, TopAbs_EDGE); ex.More(); ex.Next()) {
        const MeasureResult m = measureOne(ex.Current());
        if (m.title == "Arête droite" && std::abs(m.find(MeasureKind::Length)->value - 100.0) < 1e-9) sawLength = true;
        if (m.title == "Cercle") {
            QVERIFY(std::abs(m.find(MeasureKind::Diameter)->value - 10.0) < 1e-9);
            QCOMPARE(int(m.annotation.type), int(MeasureAnnotation::Type::Diameter));
            sawCircle = true;
        }
    }
    QVERIFY(sawLength && sawCircle);
    const MeasureResult hole = measureOne(cylinderFaceAt(part, 30, 25));
    QVERIFY(std::abs(hole.find(MeasureKind::Diameter)->value - 10.0) < 1e-9);
    const MeasureResult whole = measureOne(part);
    QVERIFY(std::abs(whole.find(MeasureKind::Volume)->value - (50000.0 - kPi * 25.0 * 10.0)) < 1e-3);
    QCOMPARE(QString::fromStdString(formatValue(*hole.find(MeasureKind::Diameter))), QStringLiteral("Ø 10.000 mm"));
}

void TestEditing::measureBetweenTwoPoints() {
    // Point A → point B : 3-4-12 donne 13 mm, soit 1,3 cm ; écarts en valeur absolue ; cote entre les deux points.
    const MeasureResult r = measurePoints(gp_Pnt(10, 20, 30), gp_Pnt(7, 16, 42), "sommet", "point sur une face");
    QCOMPARE(QString::fromStdString(r.title), QStringLiteral("Distance entre 2 points"));
    QVERIFY(std::abs(r.find(MeasureKind::Distance)->value - 13.0) < 1e-12);
    QStringList labels, values;
    for (const auto& it : r.items) {
        labels << QString::fromStdString(it.label);
        values << QString::fromStdString(formatValue(it));
    }
    QCOMPARE(labels, QStringList({"Distance", "Distance en cm", "ΔX", "ΔY", "ΔZ", "Point A (sommet)", "Point B (point sur une face)"}));
    QCOMPARE(values.mid(0, 5), QStringList({"13.000 mm", "1.3000 cm", "3.000 mm", "4.000 mm", "12.000 mm"}));
    QCOMPARE(int(r.annotation.type), int(MeasureAnnotation::Type::Length));
    QVERIFY(r.annotation.p1.Distance(gp_Pnt(10, 20, 30)) < 1e-12 && std::abs(r.annotation.value - 13.0) < 1e-12);
    // Même point : distance nulle, pas de cote.
    QCOMPARE(int(measurePoints(gp_Pnt(1, 1, 1), gp_Pnt(1, 1, 1)).annotation.type), int(MeasureAnnotation::Type::None));
}

void TestEditing::measuresBetweenTwoElements() {
    const TopoDS_Shape box = BRepPrimAPI_MakeBox(100, 50, 10).Shape();
    const TopoDS_Face bottom = planarFaceAt(box, 0.0, 2);
    const TopoDS_Face top = planarFaceAt(box, 10.0, 2);
    const TopoDS_Face side = planarFaceAt(box, 0.0, 0);
    QVERIFY(!bottom.IsNull() && !top.IsNull() && !side.IsNull());

    const MeasureResult par = measureTwo(bottom, top);
    QVERIFY(std::abs(par.find(MeasureKind::Distance)->value - 10.0) < 1e-9);
    bool parallel = false;
    for (const auto& i : par.items) if (i.text == "parallèles") parallel = true;
    QVERIFY(parallel);

    const MeasureResult perp = measureTwo(top, side);
    QVERIFY(std::abs(perp.find(MeasureKind::Angle)->value - 90.0) < 1e-9);

    // Entraxe entre deux trous
    const TopoDS_Shape plate = BRepAlgoAPI_Cut(drilledPlate(),
        BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(75, 25, -5), gp::DZ()), 4, 20).Shape()).Shape();
    const MeasureResult e = measureTwo(cylinderFaceAt(plate, 30, 25), cylinderFaceAt(plate, 75, 25));
    bool sawEntraxe = false;
    for (const auto& i : e.items)
        if (i.label.rfind("Entraxe", 0) == 0) { sawEntraxe = true; QVERIFY(std::abs(i.value - 45.0) < 1e-9); }
    QVERIFY(sawEntraxe);
    QCOMPARE(int(e.annotation.type), int(MeasureAnnotation::Type::Length));
}

void TestEditing::curvatureOfFreeformSurface() {
    // Face cylindrique R12 convertie en NURBS : la mesure doit retrouver un rayon de courbure de 12.
    const TopoDS_Shape cyl = BRepPrimAPI_MakeCylinder(12, 30).Shape();
    const TopoDS_Shape nurbs = BRepBuilderAPI_NurbsConvert(cyl).Shape();
    bool checked = false;
    for (TopExp_Explorer ex(nurbs, TopAbs_FACE); ex.More(); ex.Next()) {
        const MeasureResult m = measureOne(ex.Current(), gp_Pnt(12, 0, 15));
        if (m.title != "Surface gauche") continue;
        const MeasureItem* k = m.find(MeasureKind::Curvature);
        if (!k) continue;   // fonds plats convertis
        QVERIFY2(std::abs(k->value - 12.0) < 1e-3, qPrintable(QString::number(k->value)));
        checked = true;
    }
    QVERIFY(checked);
}

void TestEditing::documentUndoRedo() {
    Document d;
    d.add("A", BRepPrimAPI_MakeBox(10, 10, 10).Shape());
    d.checkpoint();
    d.replace(0, BRepPrimAPI_MakeBox(20, 10, 10).Shape());
    d.checkpoint();
    d.add("B", BRepPrimAPI_MakeBox(1, 1, 1).Shape());
    QCOMPARE(d.count(), 2);
    QVERIFY(d.undo());
    QCOMPARE(d.count(), 1);
    QVERIFY(std::abs(volumeOf(d.part(0).shape) - 2000.0) < 1e-9);
    QVERIFY(d.undo());
    QVERIFY(std::abs(volumeOf(d.part(0).shape) - 1000.0) < 1e-9);
    QVERIFY(!d.undo());
    QVERIFY(d.redo() && d.redo());
    QCOMPARE(d.count(), 2);
    QVERIFY(!d.redo());
}

void TestEditing::sameGeometryIgnoresDirection() {
    Entity2D a, b;
    a.a = {0, 0}; a.b = {10, 5};
    b.a = {10, 5}; b.b = {0, 0};
    QVERIFY(sameGeometry(a, b));
    b.b = {0, 0.1};
    QVERIFY(!sameGeometry(a, b));
    Entity2D c1, c2;
    c1.kind = c2.kind = EntityKind::Circle;
    c1.center = c2.center = {3, 4};
    c1.radius = 5; c2.radius = 5;
    QVERIFY(sameGeometry(c1, c2));
}

void TestEditing::boundingBoxIsExact() {
    const ShapeProps p = computeProps(drilledPlate());
    QVERIFY(p.hasBox);
    QVERIFY2(std::abs((p.xmax - p.xmin) - 100.0) < 1e-6, qPrintable(QString::number(p.xmax - p.xmin, 'f', 6)));
    QVERIFY(std::abs((p.zmax - p.zmin) - 10.0) < 1e-6);
}

// Les nombres affichés et écrits par VLCAD gardent le point décimal même si le système est en
// français (virgule) : bug vu sous Fedora en français (« Ø 10,000 mm »).
void TestEditing::numbersIgnoreSystemLocale() {
    const std::string before = std::setlocale(LC_NUMERIC, nullptr);
    const char* commaLocales[] = {"fr_FR.UTF-8", "fr_FR.utf8", "fr_FR", "de_DE.UTF-8", "de_DE.utf8", "French_France.1252"};
    const char* used = nullptr;
    for (const char* l : commaLocales)
        if (std::setlocale(LC_NUMERIC, l)) { used = l; break; }
    if (!used) QSKIP("Aucune langue à virgule décimale installée sur ce système.");
    char probe[32];
    std::snprintf(probe, sizeof probe, "%.1f", 1.5);
    const bool comma = std::string(probe) == "1,5";
    cao::geom::MeasureItem d;
    d.kind = cao::geom::MeasureKind::Diameter;
    d.value = 10.0;
    const QString diameter = QString::fromStdString(cao::geom::formatValue(d));
    const QString fixed = QString::fromStdString(cao::geom::fixedNumber(-2.5, 3));
    std::setlocale(LC_NUMERIC, before.c_str());
    QVERIFY2(comma, "la langue choisie devrait utiliser la virgule");
    QCOMPARE(diameter, QStringLiteral("Ø 10.000 mm"));
    QCOMPARE(fixed, QStringLiteral("-2.500"));
}

QTEST_GUILESS_MAIN(TestEditing)
#include "test_editing.moc"
