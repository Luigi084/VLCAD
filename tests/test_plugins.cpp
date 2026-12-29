// Plugins : catalogue, installation vérifiée, lancement et lecture du maillage rendu.
#include <QCryptographicHash>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "core/Plugins.h"
#include "geom/MeshFile.h"

using namespace cao;

namespace {

const QString kTrusted = QStringLiteral("https://github.com/Luigi084/VLCAD/releases/download/");

QByteArray catalog(const QByteArray& id, const QByteArray& version, const QByteArray& url, const QByteArray& program, const QByteArray& api = "1") {
    return R"({"plugins":[{"id":")" + id + R"(","version":")" + version + R"(","api":)" + api +
           R"(,"name":{"fr":"Essai","en":"Test"},"description":{"en":"d"},"extensions":["XYZ","../a"],"files":{"linux-x64":{"url":")" + url +
           R"(","size":)" + QByteArray::number(program.size()) + R"(,"sha256":")" +
           QCryptographicHash::hash(program, QCryptographicHash::Sha256).toHex() + R"("}}}]})";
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
