// Assemblage de fichiers (bêta 0.9) : .vlasm -> .vlpart (+ .step), chemins relatifs / absolus / dossier, fichiers
// introuvables gardés, exemplaires modifiés, fichiers inchangés non réécrits.
#include <QtTest>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QThread>

#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>

#include "geom/Feature.h"
#include "geom/ShapeIO.h"
#include "geom/Document.h"
#include "project/FileAssembly.h"

using namespace cao;
using namespace cao::project;

namespace {

double volume(const TopoDS_Shape& s) {
    GProp_GProps g;
    BRepGProp::VolumeProperties(s, g);
    return g.Mass();
}

gp_Pnt minCorner(const TopoDS_Shape& s) {
    Bnd_Box b;
    BRepBndLib::Add(s, b);
    double x0, y0, z0, x1, y1, z1;
    b.Get(x0, y0, z0, x1, y1, z1);
    return {x0, y0, z0};
}

gp_Trsf shift(double x, double y, double z) {
    gp_Trsf t;
    t.SetTranslation(gp_Vec(x, y, z));
    return t;
}

// Pièce paramétrique : boîte sx × sy × sz, déplacée de (x, y, z) par une fonction « Déplacement » finale.
geom::Part boxPart(const std::string& name, double sx, double sy, double sz, double x, double y, double z) {
    geom::Part p;
    p.name = name;
    geom::Feature b;
    b.kind = geom::FeatureKind::Box;
    b.name = "Boîte";
    b.sx = sx;
    b.sy = sy;
    b.sz = sz;
    p.history.push_back(b);
    if (x || y || z) geom::appendRigidMove(p.history, shift(x, y, z), "Déplacement");
    geom::rebuildPart(p.history, p.shape);
    return p;
}

// Pièce sans historique (importée), placée par son emplacement : les exemplaires partagent la géométrie.
geom::Part importedPart(const std::string& name, const TopoDS_Shape& s, double x, double y, double z, const std::string& product = {}) {
    geom::Part p;
    p.name = name;
    p.product = product;
    p.shape = s.Moved(TopLoc_Location(shift(x, y, z)));
    return p;
}

// Machine : Plaque (paramétrique) et Vis M6 × 2 dans Bras, Socle à la racine ; une contrainte dans Bras.
ProjectData machine() {
    const TopoDS_Shape vis = BRepPrimAPI_MakeCylinder(3, 20).Shape();
    ProjectData d;
    d.parts.push_back(boxPart("Plaque", 100, 50, 10, 0, 0, 20));
    d.parts.push_back(importedPart("Vis M6 (1)", vis, 10, 10, 30, "Vis M6"));
    d.parts.push_back(importedPart("Vis M6 (2)", vis, 90, 40, 30, "Vis M6"));
    d.parts.push_back(boxPart("Socle", 200, 200, 20, 0, 0, 0));
    d.parts[0].assembly = d.parts[1].assembly = d.parts[2].assembly = {"Bras"};
    for (size_t i = 0; i < d.parts.size(); ++i) d.parts[i].id = static_cast<unsigned>(i + 1);
    d.parts[2].color = 0xFF8800;
    d.parts[3].fixed = true;
    geom::Mate m;
    m.type = geom::MateType::Coincident;
    m.name = "Coïncidence 1";
    m.a.part = 1;
    m.a.face.center = gp_Pnt(50, 25, 30);
    m.a.face.area = 5000;
    m.a.face.dir = gp_Dir(0, 0, 1);
    m.b.part = 2;
    m.b.face.center = gp_Pnt(10, 10, 30);
    m.b.face.area = 28.27;
    m.b.face.dir = gp_Dir(0, 0, -1);
    d.mates.push_back(m);
    geom::NamedValue v;
    v.name = "jeu";
    v.expr = "0.2";
    v.value = 0.2;
    d.variables.push_back(v);
    return d;
}

QJsonObject readJson(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

void comparePlacement(const ProjectData& a, const ProjectData& b) {
    QCOMPARE(a.parts.size(), b.parts.size());
    for (size_t i = 0; i < a.parts.size(); ++i) {
        QCOMPARE(QString::fromStdString(b.parts[i].name), QString::fromStdString(a.parts[i].name));
        QCOMPARE(b.parts[i].assembly, a.parts[i].assembly);
        QVERIFY2(std::abs(volume(b.parts[i].shape) - volume(a.parts[i].shape)) < 1e-6, a.parts[i].name.c_str());
        QVERIFY2(minCorner(b.parts[i].shape).Distance(minCorner(a.parts[i].shape)) < 1e-6, a.parts[i].name.c_str());
    }
}

} // namespace

class TestFileAssembly : public QObject {
    Q_OBJECT
private slots:
    void writesFilesAndReadsBack() {
        QTemporaryDir tmp;
        const QString dir = tmp.path() + "/projet";
        QDir().mkpath(dir);
        ProjectData d = machine();
        FileLinks links;
        AssemblyReport rep;
        QVERIFY(saveFileAssembly(dir + "/Machine.vlasm", d, links, rep, "test").ok);
        // Un fichier par pièce-type (les deux vis partagent le leur), un STEP à côté, un .vlasm par sous-ensemble.
        QStringList files = QDir(dir).entryList(QDir::Files, QDir::Name);
        QCOMPARE(files, QStringList({"Bras.vlasm", "Machine.vlasm", "Plaque.step", "Plaque.vlpart", "Socle.step", "Socle.vlpart",
                                     "Vis M6.step", "Vis M6.vlpart"}));
        QCOMPARE(rep.written.size(), 8);
        for (const geom::Part& p : d.parts) QVERIFY(!p.file.empty() && !p.fileSig.empty());
        QCOMPARE(d.parts[1].file, d.parts[2].file);
        // .vlasm : chemins relatifs et absolus, positions, contrainte dans Bras désignée par les composants.
        const QJsonObject top = readJson(dir + "/Machine.vlasm");
        QCOMPARE(top.value("format").toString(), QString("VLCAD-assembly"));
        const QJsonArray comps = top.value("components").toArray();
        QCOMPARE(comps.size(), 2);
        QCOMPARE(comps[0].toObject().value("type").toString(), QString("assembly"));
        QCOMPARE(comps[0].toObject().value("file").toString(), QString("Bras.vlasm"));
        QCOMPARE(comps[0].toObject().value("absolute").toString(), dir + "/Bras.vlasm");
        QCOMPARE(comps[1].toObject().value("file").toString(), QString("Socle.vlpart"));
        QVERIFY(comps[1].toObject().value("fixed").toBool());
        const QJsonObject bras = readJson(dir + "/Bras.vlasm");
        const QJsonArray bc = bras.value("components").toArray();
        QCOMPARE(bc.size(), 3);
        QCOMPARE(bc[1].toObject().value("name").toString(), QString("Vis M6 (1)"));
        QCOMPARE(bc[2].toObject().value("file").toString(), QString("Vis M6.vlpart"));
        QCOMPARE(bc[2].toObject().value("color").toString(), QString("#ff8800"));
        const QJsonArray pl = bc[2].toObject().value("placement").toArray();
        QCOMPARE(pl.size(), 12);
        QCOMPARE(pl[3].toDouble(), 90.0);
        QCOMPARE(pl[11].toDouble(), 30.0);
        QCOMPARE(bras.value("mates").toArray().size(), 1);
        const QJsonArray inBras{QJsonValue(0)}, inTop{QJsonValue(0), QJsonValue(1)};
        QCOMPARE(bras.value("mates").toArray()[0].toObject().value("a").toObject().value("component").toArray(), inBras);
        QCOMPARE(top.value("mates").toArray()[0].toObject().value("b").toObject().value("component").toArray(), inTop);
        // Fichier pièce : la pièce sans sa position (la Plaque est à l'origine, sa fonction Déplacement est partie).
        const QJsonObject plaque = readJson(dir + "/Plaque.vlpart");
        QCOMPARE(plaque.value("kind").toString(), QString("part"));
        QCOMPARE(plaque.value("parts").toArray()[0].toObject().value("history").toArray().size(), 1);
        ProjectData pf;
        QVERIFY(loadPartFile(dir + "/Plaque.vlpart", pf).ok);
        QVERIFY(minCorner(pf.parts[0].shape).Distance(gp_Pnt(0, 0, 0)) < 1e-6);
        QCOMPARE(pf.variables.size(), size_t(1));   // cotes nommées : la pièce reste lisible seule
        std::vector<geom::NamedShape> step;   // STEP à côté : même pièce, à l'origine, à son nom
        QVERIFY(geom::readStepParts((dir + "/Plaque.step").toStdString(), step).ok);
        QCOMPARE(step.size(), size_t(1));
        QCOMPARE(QString::fromStdString(step[0].name), QString("Plaque"));
        QVERIFY(std::abs(volume(step[0].shape) - 100 * 50 * 10) < 1e-6);
        QVERIFY(minCorner(step[0].shape).Distance(gp_Pnt(0, 0, 0)) < 1e-6);

        // Relecture : mêmes pièces, mêmes positions, mêmes sous-ensembles, contrainte, cotes nommées.
        ProjectData back;
        FileLinks l2;
        AssemblyReport r2;
        QVERIFY(loadFileAssembly(dir + "/Machine.vlasm", back, l2, r2).ok);
        comparePlacement(d, back);
        QCOMPARE(QString::fromStdString(back.parts[1].product), QString("Vis M6"));
        QVERIFY(back.parts[1].shape.IsPartner(back.parts[2].shape));   // exemplaires : géométrie partagée
        QCOMPARE(back.parts[2].color, 0xFF8800);
        QVERIFY(back.parts[3].fixed);
        QCOMPARE(back.mates.size(), size_t(1));
        QCOMPARE(back.mates[0].a.part, back.parts[0].id);
        QCOMPARE(back.mates[0].b.part, back.parts[1].id);
        QCOMPARE(back.variables.size(), size_t(1));
        QCOMPARE(l2.groupFiles.at({"Bras"}), dir + "/Bras.vlasm");
        QVERIFY(r2.missing.isEmpty() && r2.relocated.isEmpty());
        QCOMPARE(back.parts[0].history.size(), size_t(2));   // boîte + « Position dans l'assemblage »

        // Réenregistrement sans modification : aucun fichier réécrit, même après le maillage d'affichage des pièces.
        for (const auto& p : back.parts) BRepMesh_IncrementalMesh(p.shape, 0.5);
        AssemblyReport r3;
        QVERIFY(saveFileAssembly(dir + "/Machine.vlasm", back, l2, r3, "test").ok);
        QVERIFY2(r3.written.isEmpty(), qPrintable(r3.written.join(", ")));
        QCOMPARE(r3.unchanged, 5);   // 3 pièces + 2 assemblages
        // Pièce déplacée dans l'assemblage : seul le .vlasm qui la contient change, pas son fichier.
        geom::appendRigidMove(back.parts[0].history, shift(5, 0, 0), "Déplacement");
        back.parts[0].shape = geom::rigidMoved(back.parts[0].shape, shift(5, 0, 0));
        AssemblyReport r4;
        QVERIFY(saveFileAssembly(dir + "/Machine.vlasm", back, l2, r4, "test").ok);
        QCOMPARE(r4.written, QStringList({dir + "/Bras.vlasm"}));
    }

    // Bêta 0.16 : répétition paramétrique dans le .vlasm principal (chemins de composants), version 3.
    void componentPatternInAssembly() {
        QTemporaryDir tmp;
        const QString dir = tmp.path() + "/rep";
        QDir().mkpath(dir);
        ProjectData d = machine();
        geom::Document doc;
        doc.setParts(d.parts);
        geom::ComponentPattern p;
        p.sources = {doc.part(3).id};   // Socle, à la racine
        p.dx = 0;
        p.dy = 1;
        p.step = 200;
        p.count = 2;
        p.axisLabel = "axe Y";
        QCOMPARE(doc.addPattern(p), 1);
        d.parts = doc.parts();
        d.patterns = doc.patterns();
        FileLinks links;
        AssemblyReport rep;
        QVERIFY(saveFileAssembly(dir + "/Machine.vlasm", d, links, rep, "test").ok);
        const QJsonObject top = readJson(dir + "/Machine.vlasm");
        QCOMPARE(top.value("version").toInt(), 3);
        QCOMPARE(top.value("patterns").toArray().size(), 1);
        ProjectData back;
        FileLinks l2;
        AssemblyReport r2;
        QVERIFY(loadFileAssembly(dir + "/Machine.vlasm", back, l2, r2).ok);
        QCOMPARE(back.parts.size(), size_t(5));
        QCOMPARE(back.patterns.size(), size_t(1));
        auto nameOf = [&back](unsigned id) {
            for (const geom::Part& q : back.parts)
                if (q.id == id) return q.name;
            return std::string();
        };
        QCOMPARE(nameOf(back.patterns[0].sources[0]), std::string("Socle"));
        QCOMPARE(nameOf(back.patterns[0].copies[0][0]), std::string("Socle (2)"));
        geom::Document again;
        again.setParts(back.parts);
        again.setPatterns(back.patterns);
        QCOMPARE(again.count(), 5);
        QVERIFY(minCorner(again.part(again.indexOfId(back.patterns[0].copies[0][0])).shape)
                    .Distance(minCorner(again.part(again.indexOfId(back.patterns[0].sources[0])).shape).Translated(gp_Vec(0, 200, 0))) < 1e-6);
    }

    void movedFolderAndAbsolutePaths() {
        QTemporaryDir tmp;
        const QString a = tmp.path() + "/A", lib = tmp.path() + "/bibliotheque";
        QDir().mkpath(a);
        QDir().mkpath(lib);
        // Pièce de bibliothèque hors du dossier de l'assemblage : chemin relatif « ../bibliotheque/Axe.vlpart ».
        ProjectData axe;
        axe.parts.push_back(boxPart("Axe", 10, 10, 80, 0, 0, 0));
        QVERIFY(savePartFile(lib + "/Axe.vlpart", axe, "test").ok);
        QVERIFY(QFileInfo::exists(lib + "/Axe.step"));
        ProjectData d = machine();
        d.parts.push_back(axe.parts[0]);
        geom::appendRigidMove(d.parts.back().history, shift(0, 100, 0), "Déplacement");
        geom::rebuildPart(d.parts.back().history, d.parts.back().shape);
        d.parts.back().id = 9;
        FileLinks links;
        AssemblyReport rep;
        QVERIFY(saveFileAssembly(a + "/Machine.vlasm", d, links, rep, "test").ok);
        QVERIFY(!QFileInfo::exists(a + "/Axe.vlpart"));   // reste dans la bibliothèque
        const QJsonArray comps = readJson(a + "/Machine.vlasm").value("components").toArray();
        QCOMPARE(comps[2].toObject().value("file").toString(), QString("../bibliotheque/Axe.vlpart"));

        // Dossier de projet et bibliothèque déplacés ensemble : relatif.
        const QString moved = tmp.path() + "/ailleurs";
        QDir().mkpath(moved);
        QVERIFY(QDir().rename(a, moved + "/A"));
        QVERIFY(QDir().rename(lib, moved + "/bibliotheque"));
        ProjectData r1;
        FileLinks l1;
        AssemblyReport rp1;
        QVERIFY(loadFileAssembly(moved + "/A/Machine.vlasm", r1, l1, rp1).ok);
        QCOMPARE(r1.parts.size(), size_t(5));
        QVERIFY(rp1.relocated.isEmpty() && rp1.missing.isEmpty());
        QCOMPARE(QString::fromStdString(r1.parts[4].file), moved + "/bibliotheque/Axe.vlpart");
        QVERIFY(minCorner(r1.parts[4].shape).Distance(gp_Pnt(0, 100, 0)) < 1e-6);

        // Assemblage seul copié ailleurs, bibliothèque restée en place : chemin absolu.
        QVERIFY(QDir().rename(moved + "/bibliotheque", lib));
        ProjectData r2;
        FileLinks l2;
        AssemblyReport rp2;
        QVERIFY(loadFileAssembly(moved + "/A/Machine.vlasm", r2, l2, rp2).ok);
        QCOMPARE(QString::fromStdString(r2.parts[4].file), lib + "/Axe.vlpart");
        QCOMPARE(rp2.relocated.size(), 1);
        QVERIFY(rp2.relocated[0].contains("Axe.vlpart"));

        // Ni relatif ni absolu, mais un fichier du même nom dans le dossier de l'assemblage.
        QVERIFY(QFile::rename(lib + "/Axe.vlpart", moved + "/A/Axe.vlpart"));
        ProjectData r3;
        FileLinks l3;
        AssemblyReport rp3;
        QVERIFY(loadFileAssembly(moved + "/A/Machine.vlasm", r3, l3, rp3).ok);
        QCOMPARE(QString::fromStdString(r3.parts[4].file), moved + "/A/Axe.vlpart");
        // Le réenregistrement corrige les chemins des assemblages (dossier déplacé : chemins absolus de Bras aussi)
        // et refait le STEP resté dans la bibliothèque ; les fichiers des pièces ne sont pas réécrits.
        AssemblyReport rs;
        QVERIFY(saveFileAssembly(moved + "/A/Machine.vlasm", r3, l3, rs, "test").ok);
        QCOMPARE(rs.written, QStringList({moved + "/A/Axe.step", moved + "/A/Bras.vlasm", moved + "/A/Machine.vlasm"}));
        QCOMPARE(readJson(moved + "/A/Machine.vlasm").value("components").toArray()[2].toObject().value("file").toString(), QString("Axe.vlpart"));
    }

    void missingFileIsKeptAndLocated() {
        QTemporaryDir tmp;
        const QString dir = tmp.path();
        ProjectData d = machine();
        FileLinks links;
        AssemblyReport rep;
        QVERIFY(saveFileAssembly(dir + "/Machine.vlasm", d, links, rep, "test").ok);
        QVERIFY(QFile::rename(dir + "/Vis M6.vlpart", dir + "/rangement.vlpart"));
        // Introuvable, sans recherche : les deux vis manquent, leur référence est gardée et réécrite.
        ProjectData r1;
        FileLinks l1;
        AssemblyReport rp1;
        QVERIFY(loadFileAssembly(dir + "/Machine.vlasm", r1, l1, rp1).ok);
        QCOMPARE(r1.parts.size(), size_t(2));
        QCOMPARE(rp1.missing.size(), 1);   // un fichier introuvable, deux exemplaires
        QCOMPARE(l1.missing.size(), size_t(2));
        // Contrainte sur une vis manquante (bêta 0.11) : gardée en attente, pas écartée.
        QCOMPARE(r1.mates.size(), size_t(0));
        QCOMPARE(r1.matesDropped, 0);
        QCOMPARE(rp1.matesPending, 1);
        QCOMPARE(l1.pendingMates.size(), size_t(1));
        QCOMPARE(l1.pendingMates[0].a.part, r1.parts[0].id);   // Plaque
        QCOMPARE(l1.pendingMates[0].b.missing, 0);             // Vis M6 (1), introuvable
        AssemblyReport rs;
        QVERIFY(saveFileAssembly(dir + "/Machine.vlasm", r1, l1, rs, "test").ok);
        const QJsonArray mm = readJson(dir + "/Machine.vlasm").value("mates").toArray();
        QCOMPARE(mm.size(), 1);   // réécrite, chemins de ce nouvel enregistrement
        QCOMPARE(mm[0].toObject().value("b").toObject().value("component").toArray(), QJsonArray({0, 1}));
        const QJsonArray bc = readJson(dir + "/Bras.vlasm").value("components").toArray();
        QCOMPARE(bc.size(), 3);   // Plaque + les deux vis manquantes, telles quelles
        QCOMPARE(bc[1].toObject().value("file").toString(), QString("Vis M6.vlpart"));
        // Avec recherche : le fichier choisi par l'utilisateur est pris.
        int asked = 0;
        ProjectData r2;
        FileLinks l2;
        AssemblyReport rp2;
        QVERIFY(loadFileAssembly(dir + "/Machine.vlasm", r2, l2, rp2, [&](const QString& p) {
            ++asked;
            return p.endsWith("Vis M6.vlpart") ? dir + "/rangement.vlpart" : QString();
        }).ok);
        QCOMPARE(asked, 1);   // une question par fichier, pas par exemplaire
        QCOMPARE(r2.parts.size(), size_t(4));
        QCOMPARE(r2.mates.size(), size_t(1));   // la contrainte revient avec la vis
        QCOMPARE(r2.mates[0].b.part, r2.parts[1].id);
        QVERIFY(l2.pendingMates.empty());
        QCOMPARE(rp2.relocated.size(), 1);
        QVERIFY(l2.missing.empty());
        QVERIFY(r2.parts[1].shape.IsPartner(r2.parts[2].shape));
        // Composant retrouvé plus tard (« Rechercher… » dans l'arbre) : la pièce à sa place, dans son sous-ensemble.
        QCOMPARE(rp1.missing.size(), 1);
        QCOMPARE(componentLabel(l1.missing[1]), QString("Vis M6 (2)"));
        ProjectData found;
        FileLinks lf;
        AssemblyReport rf;
        {   // Vis M6 (1) retrouvée depuis l'arbre : sa contrainte en attente redevient une contrainte.
            ProjectData f0;
            FileLinks l0;
            AssemblyReport r0;
            std::map<std::vector<int>, unsigned> bySub;
            QVERIFY(loadMissingComponent(l1.missing[0], dir + "/rangement.vlpart", f0, l0, r0, {}, &bySub).ok);
            QCOMPARE(bySub.size(), size_t(1));
            FileLinks copy = l1;
            std::vector<PendingMate> back = takePendingMates(copy, 0);
            QCOMPARE(back.size(), size_t(1));
            QVERIFY(copy.pendingMates.empty());
            back[0].b = {77, -1, {}};   // identifiant donné à la vis dans le document
            geom::Mate m;
            QVERIFY(pendingToMate(back[0], m));
            QCOMPARE(m.b.part, 77u);
            QCOMPARE(m.a.part, r1.parts[0].id);
            QVERIFY(m.type == geom::MateType::Coincident);
            QCOMPARE(QString::fromStdString(m.name), QString("Coïncidence 1"));
        }
        QVERIFY(loadMissingComponent(l1.missing[1], dir + "/rangement.vlpart", found, lf, rf).ok);
        QCOMPARE(found.parts.size(), size_t(1));
        QCOMPARE(found.parts[0].assembly, std::vector<std::string>({"Bras"}));
        QCOMPARE(QString::fromStdString(found.parts[0].name), QString("Vis M6 (2)"));
        QVERIFY(minCorner(found.parts[0].shape).Distance(gp_Pnt(87, 37, 30)) < 1e-6);
        QCOMPARE(QString::fromStdString(found.parts[0].file), dir + "/rangement.vlpart");
        // Un sous-ensemble introuvable : gardé aussi.
        QVERIFY(QFile::rename(dir + "/Bras.vlasm", dir + "/x.vlasm"));
        ProjectData r3;
        FileLinks l3;
        AssemblyReport rp3;
        QVERIFY(loadFileAssembly(dir + "/Machine.vlasm", r3, l3, rp3).ok);
        QCOMPARE(r3.parts.size(), size_t(1));
        AssemblyReport rs3;
        QVERIFY(saveFileAssembly(dir + "/Machine.vlasm", r3, l3, rs3, "test").ok);
        const QJsonArray tc = readJson(dir + "/Machine.vlasm").value("components").toArray();
        QCOMPARE(tc.size(), 2);
        QCOMPARE(tc[1].toObject().value("file").toString(), QString("Bras.vlasm"));
        QVERIFY(!QFileInfo::exists(dir + "/Bras.vlasm"));   // pas recréé vide
        // Sous-ensemble retrouvé : ses pièces sous son nom, son fichier retenu.
        QCOMPARE(l3.missing.size(), size_t(1));
        QCOMPARE(componentLabel(l3.missing[0]), QString("Bras"));
        ProjectData fb;
        FileLinks lb;
        AssemblyReport rb;
        QCOMPARE(l3.pendingMates.size(), size_t(1));   // les deux bouts dans Bras, introuvable
        QCOMPARE(l3.pendingMates[0].a.sub, std::vector<int>({0}));
        QCOMPARE(l3.pendingMates[0].b.sub, std::vector<int>({1}));
        std::map<std::vector<int>, unsigned> bySub;
        QVERIFY(loadMissingComponent(l3.missing[0], dir + "/x.vlasm", fb, lb, rb, [&](const QString&) { return dir + "/rangement.vlpart"; }, &bySub).ok);
        QCOMPARE(fb.parts.size(), size_t(3));
        {
            std::vector<PendingMate> back = takePendingMates(l3, 0);
            QCOMPARE(back.size(), size_t(1));
            for (MateEnd* e : {&back[0].a, &back[0].b}) *e = {bySub.at(e->sub), -1, {}};
            geom::Mate m;
            QVERIFY(pendingToMate(back[0], m));
            QCOMPARE(m.a.part, fb.parts[0].id);   // Plaque
            QCOMPARE(QString::fromStdString(fb.parts[m.b.part - 1].name), QString("Vis M6 (1)"));
        }
        for (const auto& p : fb.parts) QCOMPARE(p.assembly, std::vector<std::string>({"Bras"}));
        QCOMPARE(lb.groupFiles.at({"Bras"}), dir + "/x.vlasm");
        QCOMPARE(fb.mates.size(), size_t(0));   // la contrainte sur la vis manquante a été écartée (et signalée) plus haut
    }

    void editedInstanceUpdatesFileAndOthers() {
        QTemporaryDir tmp;
        const QString dir = tmp.path();
        ProjectData d;
        d.parts.push_back(boxPart("Cale (1)", 40, 20, 5, 0, 0, 0));
        d.parts.push_back(boxPart("Cale (2)", 40, 20, 5, 100, 0, 0));
        d.parts.push_back(boxPart("Cale (3)", 40, 20, 5, 200, 0, 0));
        for (auto& p : d.parts) p.product = "Cale";
        for (size_t i = 0; i < 3; ++i) d.parts[i].id = static_cast<unsigned>(i + 1);
        FileLinks links;
        AssemblyReport rep;
        QVERIFY(saveFileAssembly(dir + "/Montage.vlasm", d, links, rep, "test").ok);
        QCOMPARE(QDir(dir).entryList({"*.vlpart"}), QStringList({"Cale.vlpart"}));
        // Un autre assemblage utilise aussi Cale.vlpart.
        ProjectData other;
        other.parts.push_back(d.parts[0]);
        FileLinks lo;
        AssemblyReport ro;
        QVERIFY(saveFileAssembly(dir + "/Autre.vlasm", other, lo, ro, "test").ok);
        QCOMPARE(ro.written, QStringList({dir + "/Autre.vlasm"}));

        // Cale (2) épaissie dans l'assemblage : son fichier est réécrit, les autres exemplaires suivent (à leur place).
        ProjectData e;
        FileLinks le;
        AssemblyReport re;
        QVERIFY(loadFileAssembly(dir + "/Montage.vlasm", e, le, re).ok);
        e.parts[1].history[0].sz = 8;
        geom::rebuildPart(e.parts[1].history, e.parts[1].shape);
        QThread::msleep(20);
        AssemblyReport rw;
        QVERIFY(saveFileAssembly(dir + "/Montage.vlasm", e, le, rw, "test").ok);
        QVERIFY(rw.written.contains(dir + "/Cale.vlpart"));
        QVERIFY(rw.written.contains(dir + "/Cale.step"));
        QCOMPARE(rw.updated, std::vector<int>({0, 2}));
        for (int i = 0; i < 3; ++i) {
            QVERIFY(std::abs(volume(e.parts[static_cast<size_t>(i)].shape) - 40 * 20 * 8) < 1e-6);
            QVERIFY(minCorner(e.parts[static_cast<size_t>(i)].shape).Distance(gp_Pnt(100.0 * i, 0, 0)) < 1e-6);
        }
        QVERIFY(rw.warnings.isEmpty());
        // L'autre assemblage voit la nouvelle cale à l'ouverture.
        ProjectData o2;
        FileLinks lo2;
        AssemblyReport ro2;
        QVERIFY(loadFileAssembly(dir + "/Autre.vlasm", o2, lo2, ro2).ok);
        QVERIFY(std::abs(volume(o2.parts[0].shape) - 40 * 20 * 8) < 1e-6);

        // Deux exemplaires modifiés différemment : le second part dans « Cale (2).vlpart », signalé.
        e.parts[0].history[0].sz = 10;
        geom::rebuildPart(e.parts[0].history, e.parts[0].shape);
        geom::Part& c3 = e.parts[2];
        c3.history[0].sz = 12;
        geom::rebuildPart(c3.history, c3.shape);
        AssemblyReport rc;
        QVERIFY(saveFileAssembly(dir + "/Montage.vlasm", e, le, rc, "test").ok);
        QCOMPARE(QString::fromStdString(e.parts[0].file), dir + "/Cale.vlpart");
        QCOMPARE(QString::fromStdString(e.parts[2].file), dir + "/Cale (2).vlpart");
        QCOMPARE(QString::fromStdString(e.parts[1].file), dir + "/Cale.vlpart");   // inchangée -> reprend la version 10 mm
        QVERIFY(std::abs(volume(e.parts[1].shape) - 40 * 20 * 10) < 1e-6);
        QCOMPARE(rc.warnings.size(), 1);
        QVERIFY(rc.warnings[0].contains("Cale (3)"));
        ProjectData e2;
        FileLinks le2;
        AssemblyReport re2;
        QVERIFY(loadFileAssembly(dir + "/Montage.vlasm", e2, le2, re2).ok);
        QVERIFY(std::abs(volume(e2.parts[2].shape) - 40 * 20 * 12) < 1e-6);
        QVERIFY(minCorner(e2.parts[2].shape).Distance(gp_Pnt(200, 0, 0)) < 1e-6);

        // Fichier modifié par ailleurs depuis l'ouverture, puis réécrit ici : signalé.
        ProjectData x;
        QVERIFY(loadPartFile(dir + "/Cale.vlpart", x).ok);
        QThread::msleep(1100);
        QVERIFY(savePartFile(dir + "/Cale.vlpart", x, "autre poste").ok);
        e2.parts[0].history[0].sx = 45;
        geom::rebuildPart(e2.parts[0].history, e2.parts[0].shape);
        AssemblyReport rx;
        QVERIFY(saveFileAssembly(dir + "/Montage.vlasm", e2, le2, rx, "test").ok);
        QCOMPARE(rx.warnings.size(), 1);
        QVERIFY(rx.warnings[0].contains("modifié par ailleurs"));
    }

    void subassemblyInstancesShareOneFile() {
        // Roue (1) et Roue (2) : même composition (jante, écrou), la seconde décalée de 280 mm : un seul Roue.vlasm,
        // placé deux fois ; noms et positions relus.
        QTemporaryDir tmp;
        const QString dir = tmp.path();
        ProjectData d;
        d.parts.push_back(boxPart("Jante (1)", 60, 60, 10, -40, 0, 0));
        d.parts.push_back(boxPart("Écrou (1)", 10, 10, 8, -15, 25, 10));
        d.parts.push_back(boxPart("Jante (2)", 60, 60, 10, 240, 0, 0));
        d.parts.push_back(boxPart("Écrou (2)", 10, 10, 8, 265, 25, 10));
        d.parts.push_back(boxPart("Socle", 300, 60, 5, 0, 0, -5));
        d.parts[0].product = d.parts[2].product = "Jante";
        d.parts[1].product = d.parts[3].product = "Écrou";
        d.parts[0].assembly = d.parts[1].assembly = {"Roue (1)"};
        d.parts[2].assembly = d.parts[3].assembly = {"Roue (2)"};
        for (size_t i = 0; i < d.parts.size(); ++i) d.parts[i].id = static_cast<unsigned>(i + 1);
        FileLinks links;
        AssemblyReport rep;
        QVERIFY(saveFileAssembly(dir + "/Chariot.vlasm", d, links, rep, "test").ok);
        QCOMPARE(QDir(dir).entryList({"*.vlasm"}, QDir::Files, QDir::Name), QStringList({"Chariot.vlasm", "Roue.vlasm"}));
        const QJsonArray comps = readJson(dir + "/Chariot.vlasm").value("components").toArray();
        QCOMPARE(comps.size(), 3);
        QCOMPARE(comps[0].toObject().value("name").toString(), QString("Roue (1)"));
        QCOMPARE(comps[1].toObject().value("name").toString(), QString("Roue (2)"));
        QCOMPARE(comps[1].toObject().value("file").toString(), QString("Roue.vlasm"));
        QVERIFY(!comps[0].toObject().contains("placement"));
        QCOMPARE(comps[1].toObject().value("placement").toArray()[3].toDouble(), 280.0);
        QCOMPARE(links.groupFiles.at({"Roue (2)"}), dir + "/Roue.vlasm");

        ProjectData back;
        FileLinks lb;
        AssemblyReport rb;
        QVERIFY(loadFileAssembly(dir + "/Chariot.vlasm", back, lb, rb).ok);
        QCOMPARE(back.parts.size(), size_t(5));
        QCOMPARE(back.parts[2].assembly, std::vector<std::string>({"Roue (2)"}));
        for (size_t i = 0; i < 5; ++i)
            QVERIFY2(minCorner(back.parts[i].shape).Distance(minCorner(d.parts[i].shape)) < 1e-6, d.parts[i].name.c_str());
        AssemblyReport r2;   // inchangé : rien réécrit
        QVERIFY(saveFileAssembly(dir + "/Chariot.vlasm", back, lb, r2, "test").ok);
        QVERIFY2(r2.written.isEmpty(), qPrintable(r2.written.join(", ")));

        // Roue (2) n'a plus la même composition (écrou sorti à la racine) : elle part dans son propre fichier.
        back.parts[3].assembly.clear();
        AssemblyReport r3;
        QVERIFY(saveFileAssembly(dir + "/Chariot.vlasm", back, lb, r3, "test").ok);
        QCOMPARE(r3.written, QStringList({dir + "/Roue (2).vlasm", dir + "/Chariot.vlasm"}));
        ProjectData b2;
        FileLinks l2;
        AssemblyReport rr;
        QVERIFY(loadFileAssembly(dir + "/Chariot.vlasm", b2, l2, rr).ok);
        QCOMPARE(b2.parts.size(), size_t(5));
        QVERIFY(minCorner(b2.parts[2].shape).Distance(gp_Pnt(240, 0, 0)) < 1e-6);
        QCOMPARE(b2.parts[2].assembly, std::vector<std::string>({"Roue (2)"}));
    }

    void packAndGoCopiesEverything() {
        // Assemblage avec une pièce de bibliothèque hors du dossier : la copie contient tout, sans rien remplacer.
        QTemporaryDir tmp;
        const QString a = tmp.path() + "/A", lib = tmp.path() + "/bibliotheque", out = tmp.path() + "/copie";
        QDir().mkpath(a);
        ProjectData axe;
        axe.parts.push_back(boxPart("Axe", 10, 10, 80, 0, 0, 0));
        QVERIFY(savePartFile(lib + "/Axe.vlpart", axe, "test").ok);
        ProjectData d = machine();
        d.parts.push_back(axe.parts[0]);
        d.parts.back().id = 9;
        FileLinks links;
        AssemblyReport rep;
        QVERIFY(saveFileAssembly(a + "/Machine.vlasm", d, links, rep, "test").ok);
        QDir().mkpath(out);
        QFile occupied(out + "/Plaque.vlpart");   // déjà là : pas remplacé
        QVERIFY(occupied.open(QIODevice::WriteOnly));
        occupied.write("autre");
        occupied.close();
        AssemblyReport rp;
        QString top;
        const std::vector<geom::Part> before = d.parts;
        QVERIFY(packAndGo(out, "Machine", d, links, rp, "test", &top).ok);
        QCOMPARE(top, out + "/Machine.vlasm");
        QCOMPARE(QDir(out).entryList({"*.vlpart"}, QDir::Files, QDir::Name),
                 QStringList({"Axe.vlpart", "Plaque (2).vlpart", "Plaque.vlpart", "Socle.vlpart", "Vis M6.vlpart"}));
        QFile o(out + "/Plaque.vlpart");
        QVERIFY(o.open(QIODevice::ReadOnly));
        QCOMPARE(o.readAll(), QByteArray("autre"));
        QVERIFY(QFileInfo::exists(out + "/Bras.vlasm") && QFileInfo::exists(out + "/Axe.step"));
        for (size_t i = 0; i < d.parts.size(); ++i) QCOMPARE(d.parts[i].file, before[i].file);   // document inchangé
        // La copie se suffit : bibliothèque et dossier d'origine supprimés, elle s'ouvre entière.
        QVERIFY(QDir(a).removeRecursively() && QDir(lib).removeRecursively());
        ProjectData c;
        FileLinks lc;
        AssemblyReport rc;
        QVERIFY(loadFileAssembly(top, c, lc, rc).ok);
        QCOMPARE(c.parts.size(), size_t(5));
        QVERIFY(rc.missing.isEmpty() && rc.relocated.isEmpty());
        for (const auto& p : c.parts) QVERIFY(QString::fromStdString(p.file).startsWith(out + "/"));
        QCOMPARE(c.mates.size(), size_t(1));
    }

    void emptySubassembliesAreKept() {
        // Bêta 0.11 : un sous-ensemble vide est un .vlasm sans composant, relu comme sous-ensemble vide.
        QTemporaryDir tmp;
        const QString dir = tmp.path();
        ProjectData d = machine();
        d.emptyGroups = {{"Réserve"}, {"Bras", "Carter"}};
        FileLinks links;
        AssemblyReport rep;
        QVERIFY(saveFileAssembly(dir + "/Machine.vlasm", d, links, rep, "test").ok);
        QVERIFY(QFileInfo::exists(dir + "/Réserve.vlasm"));
        QVERIFY(QFileInfo::exists(dir + "/Carter.vlasm"));
        QCOMPARE(readJson(dir + "/Carter.vlasm").value("components").toArray().size(), 0);
        QCOMPARE(readJson(dir + "/Bras.vlasm").value("components").toArray().size(), 4);   // Plaque, 2 vis, Carter
        ProjectData r;
        FileLinks l;
        AssemblyReport rr;
        QVERIFY(loadFileAssembly(dir + "/Machine.vlasm", r, l, rr).ok);
        QCOMPARE(r.parts.size(), size_t(4));
        QCOMPARE(r.mates.size(), size_t(1));   // chemins des pièces inchangés (le vide vient après elles)
        std::sort(r.emptyGroups.begin(), r.emptyGroups.end());
        QCOMPARE(r.emptyGroups, (std::vector<std::vector<std::string>>{{"Bras", "Carter"}, {"Réserve"}}));
        QCOMPARE(l.groupFiles.at({"Réserve"}), QDir::cleanPath(dir + "/Réserve.vlasm"));
        // Réenregistré sans changement : rien réécrit.
        AssemblyReport r2;
        QVERIFY(saveFileAssembly(dir + "/Machine.vlasm", r, l, r2, "test").ok);
        QCOMPARE(r2.written.size(), 0);
    }

    void unknownOrNewerFiles() {
        QTemporaryDir tmp;
        QFile f(tmp.path() + "/x.vlasm");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"({"format":"VLCAD-assembly","version":99,"components":[]})");
        f.close();
        ProjectData d;
        FileLinks l;
        AssemblyReport r;
        const ProjectResult res = loadFileAssembly(tmp.path() + "/x.vlasm", d, l, r);
        QVERIFY(!res.ok);
        QVERIFY(res.message.contains("plus récente"));
        QVERIFY(!loadFileAssembly(tmp.path() + "/absent.vlasm", d, l, r).ok);
        // Un .vlasm ne s'ouvre pas comme un projet .vlcad (et inversement).
        ProjectData p;
        QVERIFY(!loadProject(tmp.path() + "/x.vlasm", p).ok);
        // Plusieurs pièces dans un « fichier pièce » : refusé.
        ProjectData two = machine();
        QVERIFY(!savePartFile(tmp.path() + "/deux.vlpart", two, "test").ok);
    }
};

QTEST_GUILESS_MAIN(TestFileAssembly)
#include "test_fileassembly.moc"
