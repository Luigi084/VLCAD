#include <QApplication>
#include <QElapsedTimer>
#include <QFont>
#include <QPainter>
#include <QScreen>
#include <QSplashScreen>
#include <QTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QImageReader>
#include <QSslSocket>
#include <QStandardPaths>
#include <QTextStream>

#include <clocale>
#include <cstring>
#include <memory>
#include <string>

#include <BOPAlgo_Options.hxx>
#include <BRepGProp.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <GProp_GProps.hxx>

#include "core/Version.h"
#include "geom/ShapeIO.h"
#include "ui/MainWindow.h"
#include "core/I18n.h"
#include "geom/Text.h"
#include "ui/QtBaseTranslator.h"

// VLCAD est une application 64 bits uniquement (une version 32 bits serait limitée à 4 Go de mémoire).
static_assert(sizeof(void*) == 8, "VLCAD doit être compilé en 64 bits (x64).");

namespace {

// Image de l'écran d'accueil : le logo, avec la version en cours écrite en bas
// (VLCAD_VERSION_LABEL, généré par CMake : mis à jour automatiquement à chaque version).
QPixmap splashPixmap() {
    const QImage logo(QStringLiteral(":/images/splash.png"));
    if (logo.isNull()) return {};
    const int band = logo.height() / 6;   // bande blanche sous le logo pour la version
    QPixmap pix(logo.width(), logo.height() + band);
    pix.fill(QColor(254, 254, 254));
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.drawImage(0, 0, logo);
    QFont f(QStringLiteral("Segoe UI"));
    f.setStyleHint(QFont::SansSerif);
    f.setPixelSize(qMax(10, band / 2));
    p.setFont(f);
    p.setPen(QColor(70, 78, 90));
    p.drawText(QRect(0, logo.height() - band / 6, pix.width(), band), Qt::AlignCenter,
               QStringLiteral("Version %1").arg(QStringLiteral(VLCAD_VERSION_LABEL)));
    p.setPen(QColor(200, 204, 210));   // fin liseré pour détacher l'image d'un fond clair
    p.drawRect(0, 0, pix.width() - 1, pix.height() - 1);
    return pix;
}

bool hasArg(int argc, char* argv[], const char* a) {
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], a) == 0) return true;
    return false;
}

// Auto-test d'une installation (utilisé par package_windows.bat avant de fabriquer l'installateur) :
// bibliothèques Qt et OpenCASCADE chargées, plugin d'affichage présent, calcul et STEP fonctionnels.
// Code de sortie 0 si tout va bien ; le détail est écrit dans le fichier passé après --selftest (facultatif).
int selfTest(int argc, char* argv[]) {
    QString report;
    int code = 0;
    auto line = [&report](const QString& s) { report += s + QLatin1Char('\n'); };
    line(QStringLiteral("VLCAD %1 (%2)").arg(QStringLiteral(VLCAD_VERSION_LABEL), QStringLiteral(VLCAD_VERSION_STRING)));

    QString reportPath;
    for (int i = 1; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], "--selftest") == 0 && argv[i + 1][0] != '-') reportPath = QString::fromLocal8Bit(argv[i + 1]);

#ifdef _WIN32
    // Plugin d'affichage : vérifié AVANT de créer l'application (sinon Qt ouvre une boîte d'erreur bloquante).
    const QString exeDir = QFileInfo(QString::fromLocal8Bit(argv[0])).absolutePath();
    if (!QFile::exists(exeDir + QStringLiteral("/platforms/qwindows.dll"))) {
        line(QStringLiteral("ERREUR : platforms/qwindows.dll absent à côté de vlcad.exe"));
        code = 2;
    }
#endif
    if (code == 0) {
        QApplication app(argc, argv);
        std::setlocale(LC_NUMERIC, "C");
        line(QStringLiteral("Plateforme Qt : %1").arg(QGuiApplication::platformName()));
        try {
            GProp_GProps g;
            BRepGProp::VolumeProperties(BRepPrimAPI_MakeBox(10, 20, 30).Shape(), g);
            if (std::abs(g.Mass() - 6000.0) > 1e-6) { line(QStringLiteral("ERREUR : calcul de volume incorrect")); code = 3; }
            else line(QStringLiteral("OpenCASCADE : calcul OK"));
            const QString tmp = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(QStringLiteral("vlcad-selftest.step"));
            std::vector<cao::geom::NamedShape> parts = {{"Test", BRepPrimAPI_MakeBox(10, 20, 30).Shape()}}, back;
            const auto w = cao::geom::writeStepParts(tmp.toStdString(), parts);
            const auto r = w.ok ? cao::geom::readStepParts(tmp.toStdString(), back) : w;
            QFile::remove(tmp);
            if (!r.ok || back.size() != 1) { line(QStringLiteral("ERREUR : STEP : %1").arg(QString::fromStdString(r.message))); code = 4; }
            else line(QStringLiteral("STEP : écriture et lecture OK"));
        } catch (...) {
            line(QStringLiteral("ERREUR : exception OpenCASCADE"));
            code = 3;
        }
        line(QStringLiteral("Architecture : %1 bits").arg(sizeof(void*) * 8));
        // TLS : https / wss des assistants IA (Claude, ChatGPT, IA personnalisée). Sans lui, aucune connexion chiffrée.
        if (QSslSocket::supportsSsl()) {
            line(QStringLiteral("TLS (https) : OK (%1, %2)").arg(QSslSocket::activeBackend(), QSslSocket::sslLibraryVersionString()));
        } else {
            line(QStringLiteral("ERREUR : TLS (https) indisponible : module tls de Qt absent (modules disponibles : %1)")
                     .arg(QSslSocket::availableBackends().join(QStringLiteral(", "))));
            code = 5;
        }
        line(splashPixmap().isNull() ? QStringLiteral("Écran d'accueil : image introuvable")
                                     : QStringLiteral("Écran d'accueil : OK"));
        const auto formats = QImageReader::supportedImageFormats();
        line(QStringLiteral("Images (logo du devis) : PNG %1, JPEG %2")
                 .arg(formats.contains("png") ? QStringLiteral("oui") : QStringLiteral("NON"),
                      formats.contains("jpg") ? QStringLiteral("oui") : QStringLiteral("non (plugin imageformats\\qjpeg.dll absent ou incomplet)")));
    }
    line(code == 0 ? QStringLiteral("RESULTAT : OK") : QStringLiteral("RESULTAT : ECHEC (code %1)").arg(code));
    if (!reportPath.isEmpty()) {
        QFile f(reportPath);
        if (f.open(QIODevice::WriteOnly | QIODevice::Text)) f.write(report.toUtf8());
    }
    return code;
}

} // namespace

int main(int argc, char* argv[]) {
    if (hasArg(argc, argv, "--selftest")) return selfTest(argc, argv);

#if !defined(_WIN32) && !defined(__APPLE__)
    // La vue 3D OpenCASCADE utilise une fenetre X11 : sous Wayland (Fedora KDE),
    // on passe par XWayland, sauf si l'utilisateur a impose une plateforme. (macOS : Cocoa natif.)
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "xcb");
#endif
    QApplication app(argc, argv);
    // Qt applique la langue du système aux fonctions C (setlocale) sous Linux : en français, printf/strtod
    // utiliseraient la virgule décimale. VLCAD et OpenCASCADE travaillent avec le point.
    std::setlocale(LC_NUMERIC, "C");
    QApplication::setApplicationName(QStringLiteral("VLCAD"));
    QApplication::setOrganizationName(QStringLiteral("VLCAD"));
    // Langue de l'interface : réglage (VLCAD ou installateur Windows), sinon langue du système ; --lang=xx pour essayer.
    QString lang = cao::i18n::chosenLanguage();
    for (const QString& a : QCoreApplication::arguments())
        if (a.startsWith(QLatin1String("--lang="))) lang = a.mid(7).toLower();
    if (!cao::i18n::install(lang)) cao::i18n::install(QStringLiteral("fr"));
    static cao::ui::QtBaseTranslator qtBase(cao::i18n::currentLanguage());
    QApplication::installTranslator(&qtBase);
    cao::geom::setTranslator([](const char* fr) { return vt(fr).toStdString(); });
    QApplication::setApplicationVersion(QStringLiteral(VLCAD_VERSION_STRING));
    QApplication::setStyle(QStringLiteral("Fusion"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/vlcad.png")));

    // Maillage d'affichage en parallèle sur tous les cœurs.
    BRepMesh_IncrementalMesh::SetParallelDefault(true);
    BOPAlgo_Options::SetParallelMode(true);   // operations booleennes en parallele

    // Écran d'accueil (sans bordure, au moins 2 secondes) pendant que la fenêtre principale se prépare.
    // --no-splash le désactive (développement, scripts).
    std::unique_ptr<QSplashScreen> splash;
    QElapsedTimer shown;
    if (!hasArg(argc, argv, "--no-splash")) {
        QPixmap pix = splashPixmap();
        if (!pix.isNull()) {
            // Taille d'affichage : ~860 px logiques (60 % de l'écran au plus), image nette sur les écrans haute densité.
            const QScreen* screen = QGuiApplication::primaryScreen();
            const int avail = screen ? screen->availableGeometry().width() : 1280;
            const qreal target = qMin(860.0, avail * 0.6);
            pix.setDevicePixelRatio(qMax<qreal>(1.0, pix.width() / target));
            splash = std::make_unique<QSplashScreen>(pix, Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint);
            splash->show();
            shown.start();
            app.processEvents();
        }
    }

    // Fichiers à ouvrir passés en arguments (double-clic sur un .step associé à VLCAD, glisser sur l'icône).
    QStringList files;
    const QStringList args = QCoreApplication::arguments();
    for (int i = 1; i < args.size(); ++i)
        if (!args[i].startsWith(QLatin1Char('-'))) files << args[i];

    cao::ui::MainWindow w;
    for (const QString& a : args)   // captures d'écran de la notice : scénario fixe puis sortie
        if (a.startsWith(QLatin1String("--capture-notice="))) {
            const QString dir = a.mid(17);
            w.show();
            QTimer::singleShot(500, &w, [&w, dir] { w.runNoticeCapture(dir); });
            return app.exec();
        }
    if (splash) {
        const int remaining = qMax<qint64>(0, 2000 - shown.elapsed());
        QTimer::singleShot(remaining, &w, [&w, &splash, files] {
            w.show();
            splash->finish(&w);
            w.openPaths(files);
        });
    } else {
        w.show();
        w.openPaths(files);
    }
    return app.exec();
}
