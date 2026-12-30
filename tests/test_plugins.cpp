// Plugins : catalogue, installation vérifiée, lancement et lecture du maillage rendu.
#include <QCryptographicHash>
#include <QFile>
#include <QTemporaryDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

#include <cstring>
#include <cmath>

#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>

#include <BRepPrimAPI_MakeCylinder.hxx>
#include <TopLoc_Location.hxx>
#include <gp_Ax1.hxx>

#include "core/Plugins.h"
#include "geom/MeshExport.h"
#include "geom/MeshFacet.h"
#include "geom/MeshFile.h"
#include "geom/MeshIO.h"

using namespace cao;

namespace {

const QString kTrusted = QStringLiteral("https://github.com/Luigi084/VLCAD/releases/download/");

QByteArray catalog(const QByteArray& id, const QByteArray& version, const QByteArray& url, const QByteArray& program, const QByteArray& api = "1") {
    return R"({"plugins":[{"id":")" + id + R"(","version":")" + version + R"(","api":)" + api +
           R"(,"name":{"fr":"Essai","en":"Test"},"description":{"en":"d"},"extensions":["XYZ","../a"],"files":{"linux-x64":{"url":")" + url +
           R"(","size":)" + QByteArray::number(program.size()) + R"(,"sha256":")" +
           QCryptographicHash::hash(program, QCryptographicHash::Sha256).toHex() + R"("}}}]})";
}

QByteArray exportCatalog(const QByteArray& api, const QByteArray& program) {
    return R"({"plugins":[{"id":"sortie","version":"1.0.0","api":)" + api +
           R"(,"name":{"fr":"Sortie"},"exports":[{"extension":"GLB","name":{"fr":"Jeux"}},{"extension":"../x","name":{"fr":"x"}}],"files":{"linux-x64":{"url":"u","size":)" +
           QByteArray::number(program.size()) + R"(,"sha256":")" + QCryptographicHash::hash(program, QCryptographicHash::Sha256).toHex() + R"("}}}]})";
}

void u32(std::string& s, uint32_t v) { s.append(reinterpret_cast<const char*>(&v), 4); }
void text(std::string& s, const std::string& v) { u32(s, uint32_t(v.size())); s += v; }

std::string mesh(uint32_t lastIndex = 2) {
    std::string s = "VLMESH01";
    text(s, "avertissement");
    u32(s, 1); text(s, "capot"); u32(s, 2); text(s, "voiture"); text(s, "Exterior");
    u32(s, 3);
    for (double v : {0., 0., 0., 10., 0., 0., 0., 10., 0.}) s.append(reinterpret_cast<const char*>(&v), 8);
    u32(s, 1); u32(s, 0); u32(s, 1); u32(s, lastIndex);
    return s;
}

} // namespace

class TestPlugins : public QObject {
    Q_OBJECT
private slots:
    void catalogRules() {
        QList<core::PluginInfo> l;
        const QByteArray good = kTrusted.toUtf8() + "plugins/x";
        QVERIFY(core::parsePluginCatalog(catalog("essai", "1.2.0", good, "abc"), QStringLiteral("linux-x64"), QStringLiteral("de"), l, kTrusted));
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].name, QStringLiteral("Test"));   // pas d'allemand : anglais
        QCOMPARE(l[0].extensions, QStringList{QStringLiteral("xyz")});
        QCOMPARE(l[0].size, qint64(3));
        QVERIFY(core::parsePluginCatalog(catalog("essai", "1.2.0", good, "abc"), QStringLiteral("macos"), QStringLiteral("fr"), l, kTrusted));
        QVERIFY(l[0].url.isEmpty());   // pas de fichier pour ce système
        for (const QByteArray bad : {QByteArray("https://ailleurs.example/x"), QByteArray("http://github.com/Luigi084/VLCAD/releases/download/x"), kTrusted.toUtf8() + "../x"}) {
            QVERIFY(core::parsePluginCatalog(catalog("essai", "1.2.0", bad, "abc"), QStringLiteral("linux-x64"), QStringLiteral("fr"), l, kTrusted));
            QVERIFY(l[0].url.isEmpty());
        }
        QVERIFY(core::parsePluginCatalog(catalog("../essai", "1.2.0", good, "abc"), QStringLiteral("linux-x64"), QStringLiteral("fr"), l, kTrusted));
        QVERIFY(l.isEmpty());
        QVERIFY(core::parsePluginCatalog(catalog("essai", "1.2.0", good, "abc", "2"), QStringLiteral("linux-x64"), QStringLiteral("fr"), l, kTrusted));
        QCOMPARE(l.size(), 1);
        QVERIFY(core::parsePluginCatalog(catalog("essai", "1.2.0", good, "abc", "3"), QStringLiteral("linux-x64"), QStringLiteral("fr"), l, kTrusted));
        QVERIFY(l.isEmpty());   // protocole plus récent que ce VLCAD
        QString err;
        QVERIFY(!core::parsePluginCatalog("<html>", QStringLiteral("linux-x64"), QStringLiteral("fr"), l, kTrusted, &err));
        QVERIFY(!err.isEmpty());
    }

    void installRunRemove() {
        QTemporaryDir dir;
        core::PluginStore store(dir.path() + QStringLiteral("/plugins"), QStringLiteral("fr"));
        const QString sample = dir.filePath(QStringLiteral("modèle.xyz"));
        QFile f(sample);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray::fromStdString(mesh()));
        f.close();
        const QByteArray program = "#!/bin/sh\n[ \"$1\" = import ] && [ \"$4\" = fr ] || exit 3\ngrep -q VLMESH01 \"$2\" || { echo 'pas bon' >&2; exit 1; }\ncp \"$2\" \"$3\"\n";
        QList<core::PluginInfo> l;
        QVERIFY(core::parsePluginCatalog(catalog("essai", "1.0.0", "u", program), QStringLiteral("linux-x64"), QStringLiteral("fr"), l, QString()));
        QString err;
        QVERIFY(!store.install(l[0], program + "x", &err));
        QVERIFY(!store.install(l[0], QByteArray(program).replace("cp", "rm"), &err));   // même taille, contenu modifié
        QVERIFY(store.installed().isEmpty());
        QVERIFY2(store.install(l[0], program, &err), qPrintable(err));
        QVERIFY(store.install(l[0], program, &err));   // réinstallation
        QCOMPARE(store.installed().size(), 1);
        const core::PluginInfo p = store.forExtension(QStringLiteral("XYZ"));
        QCOMPARE(p.id, QStringLiteral("essai"));
        QVERIFY(store.forExtension(QStringLiteral("abc")).id.isEmpty());
#if !defined(Q_OS_WIN)   // le programme d'essai est un script
        QByteArray out;
        QVERIFY2(store.convert(p, sample, out, &err), qPrintable(err));
        QCOMPARE(out.toStdString(), mesh());
        QVERIFY(!store.convert(p, QStringLiteral("/dev/null"), out, &err));
        QCOMPARE(err, QStringLiteral("pas bon"));
#endif
        QVERIFY(store.remove(QStringLiteral("essai"), &err));
        QVERIFY(store.installed().isEmpty());
    }

    void exportPlugin() {
        const QByteArray program = "#!/bin/sh\n[ \"$1\" = export ] && [ \"$4\" = fr ] || exit 3\ngrep -q REFUS \"$2\" && { echo 'refus' >&2; exit 1; }\ncp \"$2\" \"$3\"\n";
        QList<core::PluginInfo> l;
        QVERIFY(core::parsePluginCatalog(exportCatalog("1", program), QStringLiteral("linux-x64"), QStringLiteral("fr"), l, QString()));
        QVERIFY(l.isEmpty());   // l'export demande le protocole 2
        QVERIFY(core::parsePluginCatalog(exportCatalog("2", program), QStringLiteral("linux-x64"), QStringLiteral("fr"), l, QString()));
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].exports.size(), 1);
        QCOMPARE(l[0].exports[0].extension, QStringLiteral("glb"));
        QTemporaryDir dir;
        core::PluginStore store(dir.path() + QStringLiteral("/plugins"), QStringLiteral("fr"));
        QString err;
        QVERIFY2(store.install(l[0], program, &err), qPrintable(err));
        QCOMPARE(store.installed().size(), 1);
        QVERIFY(store.forExtension(QStringLiteral("glb")).id.isEmpty());   // n'ouvre pas les .glb
#if !defined(Q_OS_WIN)
        const QString file = dir.filePath(QStringLiteral("pièce.glb"));
        const auto content = [&] { QFile f(file); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
        QVERIFY2(store.exportTo(l[0], "bon", file, &err), qPrintable(err));
        QCOMPARE(content(), QByteArray("bon"));
        QVERIFY(!store.exportTo(l[0], "REFUS", file, &err));
        QCOMPARE(err, QStringLiteral("refus"));
        QCOMPARE(content(), QByteArray("bon"));   // l'ancien fichier reste intact
#endif
    }

    void nameTranslation() {
        QList<core::PluginInfo> l;
        const QByteArray program = "#!/bin/sh\n[ \"$1\" = names ] || exit 3\nsed 's/^door$/Porte/' \"$2\" > \"$3\"\n";
        QJsonObject p{{"id", "names"}, {"version", "1.0.0"}, {"api", 2}, {"name", QJsonObject{{"fr", "Noms"}}}, {"names", true},
                      {"files", QJsonObject{{"linux-x64", QJsonObject{{"url", "https://example.org/names"}, {"size", program.size()},
                          {"sha256", QString::fromLatin1(QCryptographicHash::hash(program, QCryptographicHash::Sha256).toHex())}}}}}};
        QVERIFY(core::parsePluginCatalog(QJsonDocument(QJsonObject{{"plugins", QJsonArray{p}}}).toJson(), QStringLiteral("linux-x64"), QStringLiteral("fr"), l, QString()));
        QCOMPARE(l.size(), 1);
        QVERIFY(l[0].names);
        QTemporaryDir dir;
        core::PluginStore store(dir.path() + QStringLiteral("/plugins"), QStringLiteral("fr"));
        QVERIFY(store.forNames().id.isEmpty());
        QString err;
        QVERIFY2(store.install(l[0], program, &err), qPrintable(err));
        QCOMPARE(store.forNames().id, QStringLiteral("names"));
#if !defined(Q_OS_WIN)
        QStringList out;
        QVERIFY2(store.translateNames(l[0], {QStringLiteral("door"), QStringLiteral("a\nb"), QString(), QStringLiteral("é")}, out, &err), qPrintable(err));
        QCOMPARE(out, (QStringList{QStringLiteral("Porte"), QStringLiteral("a b"), QString(), QStringLiteral("é")}));
#endif
    }

    // Matières : une face par matière à l'ouverture, gardées jusqu'au fichier donné aux plugins d'export.
    void materials() {
        std::string s = "VLMESH03";
        const auto put = [](std::string& d, auto v) { char b[sizeof v]; std::memcpy(b, &v, sizeof v); d.append(b, sizeof v); };
        const auto text = [&](const std::string& t) { put(s, uint32_t(t.size())); s += t; };
        text("");
        put(s, uint32_t(2));
        text("Peinture"); for (float v : {0.5f, 0.f, 0.f, 1.f, 0.f, 0.5f, 1.f}) put(s, v);
        text("Verre"); for (float v : {0.1f, 0.1f, 0.1f, 0.25f, 0.f, 0.02f, 0.f}) put(s, v);
        put(s, uint32_t(1));
        text("porte"); put(s, uint32_t(0));
        put(s, uint32_t(4)); for (double v : {0., 0., 0., 10., 0., 0., 10., 10., 0., 0., 10., 0.}) put(s, v);
        put(s, uint32_t(2)); for (uint32_t v : {0u, 1u, 2u, 0u, 2u, 3u}) put(s, v);
        put(s, uint32_t(2)); for (uint32_t v : {0u, 1u, 1u, 1u}) put(s, v);
        std::vector<geom::NamedShape> parts;
        QVERIFY(geom::parseMeshFile(s, parts).ok);
        QCOMPARE(parts.size(), size_t(1));
        QCOMPARE(parts[0].surfaces.size(), size_t(2));
        QCOMPARE(parts[0].surfaces[1].name, std::string("Verre"));
        for (size_t n = 0; n < s.size(); ++n) QVERIFY(!geom::parseMeshFile(std::string_view(s).substr(0, n), parts).ok);
        QVERIFY(geom::parseMeshFile(s, parts).ok);

        const auto exported = [&](int color, const std::string& material) {
            std::string out;
            const bool ok = geom::buildMeshFile({{{parts[0].name, geom::copyForExport(parts[0].shape), {}, {}, parts[0].surfaces}, color, material}}, out).ok;
            return ok ? out : std::string();
        };
        const auto count = [](const std::string& out) { uint32_t n = 0; if (out.size() > 12) std::memcpy(&n, out.data() + 8, 4); return n; };
        std::string out = exported(-1, {});
        QCOMPARE(count(out), 2u);
        QVERIFY(out.find("Verre") != std::string::npos && out.find("Peinture") != std::string::npos);
        out = exported(0x00FF00, {});   // couleur donnée à la pièce : le verre reste du verre
        QVERIFY(count(out) == 2u && out.find("Verre") != std::string::npos);
        out = exported(-1, "Verre trempé");
        QVERIFY(count(out) == 1u && out.find("Verre trempé") != std::string::npos);
    }

    void meshExport() {
        const TopoDS_Shape c = BRepPrimAPI_MakeCylinder(10, 50).Shape();
        gp_Trsf t;
        t.SetTranslation(gp_Vec(100, 0, 0));
        std::vector<geom::NamedShape> imported;
        QVERIFY(geom::parseMeshFile(mesh(), imported).ok);
        std::string out;
        // Maillage importé : ses triangles survivent à la copie (régression : exports STL vides).
        const geom::ExportPart m{{"m", geom::copyForExport(imported[0].shape), {}, {}}, -1};
        const geom::IoResult r = geom::buildMeshFile({{{"a", c, {}, {}}, 0xFF0000}, {{"b", c.Moved(TopLoc_Location(t)), {}, {}}, -1}, m}, out);
        QVERIFY2(r.ok, r.message.c_str());
        QCOMPARE(out.substr(0, 8), std::string("VLMESH02"));
        uint32_t n = 0;
        std::memcpy(&n, out.data() + 8, 4);
        QCOMPARE(n, 2u);   // les deux cylindres partagent leur maillage
        QTemporaryDir dir;
        QVERIFY(geom::writeStl(dir.filePath(QStringLiteral("m.stl")).toStdString(), m.shape.shape).ok);
        QCOMPARE(QFileInfo(dir.filePath(QStringLiteral("m.stl"))).size(), qint64(84 + 50));
    }

    // STEP d'un maillage : vraies faces planes, solide s'il est fermé, exemplaires partagés.
    void meshStep() {
        geom::TriMesh box;
        for (int i = 0; i < 8; ++i) box.nodes.emplace_back(i & 1 ? 30 : 0, i & 2 ? 20 : 0, i & 4 ? 10 : 0);
        box.triangles = {{0, 2, 3}, {0, 3, 1}, {4, 5, 7}, {4, 7, 6}, {0, 1, 5}, {0, 5, 4},
                         {2, 6, 7}, {2, 7, 3}, {0, 4, 6}, {0, 6, 2}, {1, 3, 7}, {1, 7, 5}};
        const auto volume = [](const TopoDS_Shape& s) { GProp_GProps g; BRepGProp::VolumeProperties(s, g); return g.Mass(); };
        const auto text = [](const std::string& path) { QFile f(QString::fromStdString(path)); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
        QTemporaryDir dir;
        const std::string step = dir.filePath(QStringLiteral("m.step")).toStdString();
        const TopoDS_Shape mesh = geom::meshToShape(box);
        geom::TriMesh open = box, inside = box;
        open.triangles.pop_back();
        for (auto& t : inside.triangles) std::swap(t[1], t[2]);
        gp_Trsf move;
        move.SetTranslation(gp_Vec(100, 0, 0));
        const TopoDS_Shape exact = BRepPrimAPI_MakeCylinder(5, 10).Shape();
        const std::vector<std::string> in{"Voiture"};
        QVERIFY(geom::writeStepParts(step, {{"a", mesh, in, "caisse"}, {"b", mesh.Moved(TopLoc_Location(move)), in, "caisse"},
                                            {"ouverte", geom::meshToShape(open), in, {}}, {"retournée", geom::meshToShape(inside), in, {}},
                                            {"cylindre", exact, in, {}}, {"seule", mesh.Moved(TopLoc_Location(move)), {}, {}}}).ok);
        QVERIFY(!text(step).contains("PCURVE"));
        std::vector<geom::NamedShape> back;
        QVERIFY(geom::readStepParts(step, back).ok);
        QCOMPARE(back.size(), size_t(6));
        for (const geom::NamedShape& p : back) {
            int faces = 0;
            for (TopExp_Explorer ex(p.shape, TopAbs_FACE); ex.More(); ex.Next()) ++faces;
            QVERIFY(!geom::containsMesh(p.shape));
            QVERIFY(BRepCheck_Analyzer(p.shape).IsValid());
            if (p.name == "ouverte") { QCOMPARE(faces, 11); QVERIFY(p.shape.ShapeType() != TopAbs_SOLID); continue; }
            QCOMPARE(p.shape.ShapeType(), TopAbs_SOLID);
            if (p.name == "cylindre") { QVERIFY(std::abs(volume(p.shape) - 250 * M_PI) < 1e-3); continue; }
            QCOMPARE(faces, 12);
            QVERIFY(std::abs(volume(p.shape) - 6000) < 1e-3);
        }
        QVERIFY(back[0].shape.TShape() == back[1].shape.TShape());
        Bnd_Box b;
        for (const geom::NamedShape& p : back) if (p.name == "seule") BRepBndLib::Add(p.shape, b);
        QVERIFY(std::abs(b.CornerMin().X() - 100) < 1e-3);
        // Réglage d'OpenCASCADE rendu : une pièce exacte seule garde ses courbes.
        QVERIFY(geom::writeStepParts(step, {{"c", exact, {}, {}}}).ok);
        QVERIFY(text(step).contains("PCURVE"));

        // Réduction : une sphère fine perd des triangles et reste un solide fermé, à la tolérance près.
        geom::TriMesh ball;
        const int n = 120;
        for (int i = 0; i <= n; ++i)
            for (int j = 0; j < 2 * n; ++j) {
                const double u = M_PI * i / n, v = M_PI * j / n;
                const double r = i == 0 || i == n ? 0 : std::sin(u);
                ball.nodes.emplace_back(100 * r * std::cos(v), 100 * r * std::sin(v), i == 0 ? 100 : i == n ? -100 : 100 * std::cos(u));
            }
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < 2 * n; ++j) {
                const int a = i * 2 * n + j, c = i * 2 * n + (j + 1) % (2 * n);
                if (i > 0) ball.triangles.push_back({a, a + 2 * n, c});
                if (i < n - 1) ball.triangles.push_back({c, a + 2 * n, c + 2 * n});
            }
        std::vector<geom::NamedShape> sphere{{"boule", geom::meshToShape(ball), {}, {}}};
        const double tolerance = geom::facetTolerance(sphere);
        QVERIFY(tolerance > 0);
        const auto counts = geom::facetCounts(sphere, {0, tolerance});
        QCOMPARE(counts[0], ball.triangles.size());
        QVERIFY(counts[1] < counts[0] / 2 && counts[1] > 500);
        geom::facetMeshes(sphere, tolerance);
        QCOMPARE(sphere[0].shape.ShapeType(), TopAbs_SOLID);
        QVERIFY(std::abs(volume(sphere[0].shape) / (4 * M_PI / 3 * 1e6) - 1) < 0.005);
    }

    void meshFile() {
        std::vector<geom::NamedShape> parts;
        const std::string good = mesh();
        const geom::IoResult r = geom::parseMeshFile(good, parts);
        QVERIFY(r.ok);
        QCOMPARE(r.message, std::string("avertissement"));
        QCOMPARE(parts.size(), size_t(1));
        QCOMPARE(parts[0].name, std::string("capot"));
        QCOMPARE(parts[0].assembly, (std::vector<std::string>{"voiture", "Exterior"}));
        for (size_t n = 0; n < good.size(); ++n) QVERIFY(!geom::parseMeshFile(std::string_view(good).substr(0, n), parts).ok);
        QVERIFY(!geom::parseMeshFile(mesh(7), parts).ok);   // indice hors limites
    }
};

QTEST_GUILESS_MAIN(TestPlugins)
#include "test_plugins.moc"
