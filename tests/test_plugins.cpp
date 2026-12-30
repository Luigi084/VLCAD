// Plugins : catalogue, installation vérifiée, lancement et lecture du maillage rendu.
#include <QCryptographicHash>
#include <QFile>
#include <QTemporaryDir>
#include <QFileInfo>
#include <QtTest>

#include <cstring>

#include <BRepPrimAPI_MakeCylinder.hxx>
#include <TopLoc_Location.hxx>
#include <gp_Ax1.hxx>

#include "core/Plugins.h"
#include "geom/MeshExport.h"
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
        // STEP : maillages laissés de côté avec un avertissement, sans plantage.
        const std::string step = dir.filePath(QStringLiteral("m.step")).toStdString();
        QVERIFY(!geom::writeStepParts(step, {m.shape}).ok);
        const geom::IoResult w = geom::writeStepParts(step, {{"a", c, {}, {}}, m.shape});
        QVERIFY(w.ok && !w.message.empty());
        std::vector<geom::NamedShape> back;
        QVERIFY(geom::readStepParts(step, back).ok);
        QCOMPARE(back.size(), size_t(1));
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
