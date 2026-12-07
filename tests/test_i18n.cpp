// Langues de l'interface : catalogues JSON, traducteur, messages de la géométrie (%1, %2…).
#include "core/I18n.h"
#include "geom/Text.h"

#include <QCoreApplication>
#include <QFile>
#include <QtTest>

class TestI18n : public QObject {
    Q_OBJECT
private slots:
    void parseCatalogIgnoresNotes() {
        QString err;
        const auto map = cao::i18n::parseCatalog(R"({"@note": "x", "Pièce": "Part", "Vide": ""})", &err);
        QVERIFY(err.isEmpty());
        QCOMPARE(map.size(), 1);
        QCOMPARE(map.value(QStringLiteral("Pièce")), QStringLiteral("Part"));
        QVERIFY(cao::i18n::parseCatalog("[1, 2]", &err).isEmpty());
        QVERIFY(!err.isEmpty());
    }

    void translatorUsesVlcadContextOnly() {
        cao::i18n::CatalogTranslator tr({{QStringLiteral("Pièce"), QStringLiteral("Part")}});
        QCOMPARE(tr.translate("vlcad", "Pièce"), QStringLiteral("Part"));
        QVERIFY(tr.translate("QFileDialog", "Pièce").isEmpty());   // textes de Qt : autre traducteur
        QVERIFY(tr.translate("vlcad", "Inconnu").isEmpty());       // absent : texte français d'origine
        QCoreApplication::installTranslator(&tr);
        QCOMPARE(vt("Pièce"), QStringLiteral("Part"));
        QCOMPARE(vt("Inconnu"), QStringLiteral("Inconnu"));
        QCoreApplication::removeTranslator(&tr);
        QCOMPARE(vt("Pièce"), QStringLiteral("Pièce"));
    }

    void geometryMessages() {
        cao::geom::setTranslator({});
        QCOMPARE(QString::fromStdString(cao::geom::trf("« %1 » : %2", {"Bloc", "rien"})), QStringLiteral("« Bloc » : rien"));
        // %10 avant %1, numéro absent laissé tel quel, ordre libre dans la traduction.
        QCOMPARE(QString::fromStdString(cao::geom::trf("%1-%2-%3-%4-%5-%6-%7-%8-%9-%10", {"a", "b", "c", "d", "e", "f", "g", "h", "i", "j"})),
                 QStringLiteral("a-b-c-d-e-f-g-h-i-j"));
        QCOMPARE(QString::fromStdString(cao::geom::trf("%1 %3", {"x"})), QStringLiteral("x %3"));
        cao::geom::setTranslator([](const char* s) { return std::string(s) == "%1 sur %2" ? std::string("%2 on %1") : std::string(s); });
        QCOMPARE(QString::fromStdString(cao::geom::trf("%1 sur %2", {"A", "B"})), QStringLiteral("B on A"));
        cao::geom::setTranslator({});
    }

    void catalogsLoadAndKeepPlaceholders() {
        for (const QString& code : {QStringLiteral("en"), QStringLiteral("de"), QStringLiteral("es"), QStringLiteral("it")}) {
            QFile f(QStringLiteral(VLCAD_SOURCE_DIR "/src/resources/i18n/%1.json").arg(code));
            QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(code));
            QString err;
            const auto map = cao::i18n::parseCatalog(f.readAll(), &err);
            QVERIFY2(err.isEmpty(), qPrintable(code + QStringLiteral(" : ") + err));
            QVERIFY2(map.size() > 1500, qPrintable(code));
            static const QRegularExpression ph(QStringLiteral("%\\d+"));
            for (auto it = map.begin(); it != map.end(); ++it) {
                QStringList a, b;
                for (auto m = ph.globalMatch(it.key()); m.hasNext();) a << m.next().captured();
                for (auto m = ph.globalMatch(it.value()); m.hasNext();) b << m.next().captured();
                a.removeDuplicates(); b.removeDuplicates(); a.sort(); b.sort();
                QVERIFY2(a == b, qPrintable(code + QStringLiteral(" : ") + it.key()));
            }
        }
    }

    void languages() {
        QCOMPARE(cao::i18n::supportedLanguages().first(), QStringLiteral("fr"));
        QCOMPARE(cao::i18n::supportedLanguages().size(), 5);
        QCOMPARE(cao::i18n::nativeName(QStringLiteral("de")), QStringLiteral("Deutsch"));
        QVERIFY(cao::i18n::supportedLanguages().contains(cao::i18n::systemLanguage()));
    }
};

QTEST_GUILESS_MAIN(TestI18n)
#include "test_i18n.moc"
