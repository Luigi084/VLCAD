#include <QtTest>
#include "core/UpdateInfo.h"
#include "core/Version.h"

using namespace cao::core;

namespace {
const char* kSample = "{\n  \"tag_name\": \"v0.0.14\", \"name\": \"VLCAD alpha 0.14\", \"draft\": false, \"prerelease\": false,\n  \"html_url\": \"https://github.com/Luigi084/VLCAD/releases/tag/v0.0.14\",\n  \"body\": \"### Mises à jour automatiques\\n- vérification au démarrage\",\n  \"assets\": [\n    {\"name\": \"VLCAD-alpha-0.14-portable.zip\", \"size\": 10, \"browser_download_url\": \"https://x/zip\"},\n    {\"name\": \"VLCAD-alpha-0.14-x86_64.AppImage\", \"size\": 47185920, \"browser_download_url\": \"https://x/appimage\"},\n    {\"name\": \"VLCAD-Setup-alpha-0.14.exe\", \"size\": 41943040, \"browser_download_url\": \"https://x/setup\"},\n    {\"name\": \"VLCAD-0.0.14-macos-universal.dmg\", \"size\": 99614720, \"browser_download_url\": \"https://x/dmg\"}\n  ]\n}";
}

class TestUpdate : public QObject {
    Q_OBJECT
private slots:
    void versions();
    void releaseForEachPlatform();
    void invalidReplies();
    void currentVersionIsParsable();
};

void TestUpdate::versions() {
    QCOMPARE(parseVersion(QStringLiteral("v0.0.14")).toString(), QStringLiteral("0.0.14"));
    QCOMPARE(parseVersion(QStringLiteral("0.1.2-alpha")).toString(), QStringLiteral("0.1.2"));
    QCOMPARE(parseVersion(QStringLiteral("V1.20.3")).toString(), QStringLiteral("1.20.3"));
    QVERIFY(!parseVersion(QStringLiteral("alpha 0.14")).valid());
    QVERIFY(!parseVersion(QStringLiteral("v0.14")).valid());
    QVERIFY(!parseVersion(QString()).valid());
    // Comparaison numérique, pas alphabétique : 0.0.10 > 0.0.9
    QVERIFY(isNewer(parseVersion(QStringLiteral("v0.0.10")), parseVersion(QStringLiteral("0.0.9"))));
    QVERIFY(isNewer(parseVersion(QStringLiteral("v0.1.0")), parseVersion(QStringLiteral("0.0.99"))));
    // Passage en bêta (décembre 2026) : la bêta 0.1 est proposée aux alpha installées, puis 0.1.1 et 0.2.0 suivent.
    QVERIFY(isNewer(parseVersion(QStringLiteral("v0.1.0")), parseVersion(QStringLiteral("0.0.36"))));
    QVERIFY(isNewer(parseVersion(QStringLiteral("v0.1.1")), parseVersion(QStringLiteral("0.1.0"))));
    QVERIFY(isNewer(parseVersion(QStringLiteral("v0.2.0")), parseVersion(QStringLiteral("0.1.1"))));
    QVERIFY(!isNewer(parseVersion(QStringLiteral("v0.0.13")), parseVersion(QStringLiteral("0.0.13"))));
    QVERIFY(!isNewer(parseVersion(QStringLiteral("v0.0.12")), parseVersion(QStringLiteral("0.0.13"))));
    QVERIFY(!isNewer(parseVersion(QStringLiteral("n'importe quoi")), parseVersion(QStringLiteral("0.0.1"))));
}

void TestUpdate::releaseForEachPlatform() {
    ReleaseInfo w, l;
    QVERIFY(parseRelease(kSample, Platform::Windows, w));
    QCOMPARE(w.version.toString(), QStringLiteral("0.0.14"));
    QCOMPARE(w.title, QStringLiteral("VLCAD alpha 0.14"));
    QCOMPARE(w.assetName, QStringLiteral("VLCAD-Setup-alpha-0.14.exe"));
    QCOMPARE(w.assetUrl, QStringLiteral("https://x/setup"));
    QCOMPARE(w.assetSize, qint64(41943040));
    QVERIFY(w.notes.contains(QStringLiteral("Mises à jour")));
    QVERIFY(parseRelease(kSample, Platform::Linux, l));
    QCOMPARE(l.assetName, QStringLiteral("VLCAD-alpha-0.14-x86_64.AppImage"));
    QCOMPARE(l.assetSize, qint64(47185920));
    ReleaseInfo m;
    QVERIFY(parseRelease(kSample, Platform::MacOS, m));
    QCOMPARE(m.assetName, QStringLiteral("VLCAD-0.0.14-macos-universal.dmg"));
    QCOMPARE(m.assetUrl, QStringLiteral("https://x/dmg"));
    QCOMPARE(m.assetSize, qint64(99614720));
    // Bêta 0.13 : image disque d'une seule architecture (Mac Apple Silicon de GitHub indisponibles).
    const QByteArray intelOnly = R"({"tag_name":"v0.13.0","assets":[{"name":"VLCAD-0.13.0-macos-x86_64.dmg","size":5,"browser_download_url":"https://x/i"}]})";
    const QByteArray both = R"({"tag_name":"v0.13.0","assets":[{"name":"VLCAD-0.13.0-macos-x86_64.dmg","size":5,"browser_download_url":"https://x/i"},
        {"name":"VLCAD-0.13.0-macos-arm64.dmg","size":6,"browser_download_url":"https://x/a"}]})";
    ReleaseInfo mi;
    QVERIFY(parseRelease(intelOnly, Platform::MacOS, mi, nullptr, QStringLiteral("arm64")));   // Rosetta 2
    QCOMPARE(mi.assetUrl, QStringLiteral("https://x/i"));
    QVERIFY(parseRelease(both, Platform::MacOS, mi, nullptr, QStringLiteral("arm64")));        // la native d'abord
    QCOMPARE(mi.assetUrl, QStringLiteral("https://x/a"));
    QVERIFY(parseRelease(both, Platform::MacOS, mi, nullptr, QStringLiteral("x86_64")));
    QCOMPARE(mi.assetUrl, QStringLiteral("https://x/i"));
    QVERIFY(parseRelease(kSample, Platform::MacOS, mi, nullptr, QStringLiteral("x86_64")));    // l'universelle avant tout
    QCOMPARE(mi.assetName, QStringLiteral("VLCAD-0.0.14-macos-universal.dmg"));
    QCOMPARE(macDmgRank(QStringLiteral("VLCAD-0.13.0-macos-arm64.dmg"), QStringLiteral("x86_64")), 0);   // inutilisable sur Intel
    // Version publiée sans .dmg (compilation macOS en échec) : pas de fichier, la page de la version sera ouverte.
    ReleaseInfo none;
    QVERIFY(parseRelease(R"({"tag_name":"v0.0.20","assets":[{"name":"VLCAD-Setup-alpha-0.20.exe","size":1,"browser_download_url":"https://x/s"}]})",
                         Platform::MacOS, none));
    QVERIFY(none.assetUrl.isEmpty());
}

void TestUpdate::invalidReplies() {
    ReleaseInfo r;
    QString err;
    QVERIFY(!parseRelease("<html>rate limit</html>", Platform::Linux, r, &err));
    QVERIFY(!err.isEmpty());
    QVERIFY(!parseRelease(R"({"tag_name":"latest","assets":[]})", Platform::Linux, r, &err));
    QVERIFY(!parseRelease(R"({"tag_name":"v0.0.20","draft":true})", Platform::Linux, r, &err));
    // Version sans fichier pour la plateforme : lisible, mais sans téléchargement direct.
    QVERIFY(parseRelease(R"({"tag_name":"v0.0.20","assets":[]})", Platform::Windows, r, &err));
    QVERIFY(r.assetUrl.isEmpty());
}

void TestUpdate::currentVersionIsParsable() {
    // L'étiquette git attendue pour cette version doit être reconnue (sinon jamais de mise à jour).
    QVERIFY(parseVersion(QStringLiteral("v" VLCAD_VERSION_STRING)).valid());
}

QTEST_GUILESS_MAIN(TestUpdate)
#include "test_update.moc"
