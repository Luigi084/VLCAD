#pragma once
#include <QDialog>
#include "core/Plugins.h"

class QLabel;
class QNetworkAccessManager;
class QVBoxLayout;

namespace cao::ui {

// Outils > Plugins : catalogue du dépôt et plugins installés ; installer, mettre à jour, supprimer.
// Adresse du catalogue remplaçable par la variable d'environnement VLCAD_PLUGIN_URL (essais).
class PluginDialog : public QDialog {
    Q_OBJECT
public:
    explicit PluginDialog(QWidget* parent);

private:
    void loadCatalog();
    void rebuild();
    void download(const core::PluginInfo& p);

    core::PluginStore m_store;
    QList<core::PluginInfo> m_catalog;
    QNetworkAccessManager* m_net = nullptr;
    QVBoxLayout* m_rows = nullptr;
    QLabel* m_status = nullptr;
    bool m_busy = false;
};

} // namespace cao::ui
