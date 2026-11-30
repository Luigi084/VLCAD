#pragma once
#include <QObject>
#include <QPointer>
#include <functional>
#include "core/UpdateInfo.h"

class QNetworkAccessManager;
class QWidget;

namespace cao::ui {

// Vérification et installation des mises à jour (GitHub Releases du dépôt public).
// Windows : télécharge l'installateur et le lance (Windows demande l'autorisation), puis VLCAD se ferme.
// Linux (AppImage) : télécharge la nouvelle AppImage à côté de l'ancienne, la rend exécutable, supprime
// l'ancienne et lance la nouvelle. Autre cas (compilation locale) : ouvre la page de téléchargement.
// Adresse de vérification remplaçable par la variable d'environnement VLCAD_UPDATE_URL (tests).
class Updater : public QObject {
    Q_OBJECT
public:
    // beforeQuit : appelé avant de fermer VLCAD pour installer (proposer d'enregistrer) ; faux = annuler.
    Updater(QWidget* window, std::function<bool()> beforeQuit);

    // silent : vérification automatique au démarrage (aucun message si à jour ou hors ligne).
    void check(bool silent);
    static bool autoCheckEnabled();
    static void setAutoCheckEnabled(bool on);
    // Vérification automatique à chaque lancement : fenêtre seulement si une version plus récente existe
    // et n'a pas été sautée (case « Sauter cette version »).
    void checkAtStartup();

private:
    void onRelease(const QByteArray& data, bool silent);
    void install(const core::ReleaseInfo& r);
    void finishDownload(const core::ReleaseInfo& r, const QString& file);

    QPointer<QWidget> m_window;
    std::function<bool()> m_beforeQuit;
    QNetworkAccessManager* m_net = nullptr;
    bool m_busy = false;
};

} // namespace cao::ui
