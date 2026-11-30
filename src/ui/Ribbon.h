#pragma once
#include <QIcon>
#include <QString>
#include <QWidget>
#include <vector>

class QAction;
class QBoxLayout;
class QGridLayout;
class QHBoxLayout;
class QStackedWidget;
class QTabBar;
class QToolButton;

namespace cao::ui {

// Icône du ruban : PNG 32 px + 64 px (écrans haute densité), variante du thème (sombre / clair).
// Les fichiers sont produits par tools/icons/make_icons.py.
QIcon ribbonIcon(const QString& name);
void setRibbonIconTheme(bool dark);

class RibbonGroup : public QWidget {
public:
    RibbonGroup(const QString& title, QWidget* parent);
    // Grand bouton : icône 32 px et libellé dessous (actions principales).
    QToolButton* addLarge(QAction* action);
    // Petit bouton : icône 16 px et libellé à droite, empilés par 3.
    QToolButton* addSmall(QAction* action);
    // Boutons sans texte (icône 18 px, info-bulle), en grille de « rows » lignes : palettes compactes
    // (relations d'esquisse…).
    void addIconGrid(const std::vector<QAction*>& actions, int rows = 3);
    // Widget libre (case à cocher, champ…), empilé comme un petit bouton.
    void addSmallWidget(QWidget* w);
    // Widget occupant toute la hauteur (zone de saisie…).
    void addTallWidget(QWidget* w);

private:
    void placeSmall(QWidget* w);
    QHBoxLayout* m_row = nullptr;
    QGridLayout* m_smallGrid = nullptr;
    int m_smallCount = 0;
};

// Ruban à onglets façon SolidWorks / ZW3D : onglets en haut, groupes nommés de boutons dessous.
class Ribbon : public QWidget {
    Q_OBJECT
public:
    explicit Ribbon(QWidget* parent = nullptr);
    int addTab(const QString& title);
    RibbonGroup* addGroup(int tab, const QString& title);
    void setCurrentTab(int tab);
    int currentTab() const;
    // Rafraîchit toutes les icônes (changement de thème).
    void refreshIcons();

private:
    QTabBar* m_tabs = nullptr;
    QStackedWidget* m_pages = nullptr;
    std::vector<QHBoxLayout*> m_rows;
};

} // namespace cao::ui
