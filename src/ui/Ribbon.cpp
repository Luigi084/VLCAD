#include "Ribbon.h"
#include <QScrollArea>
#include <algorithm>
#include <QFontMetrics>

#include <QAction>
#include <QFile>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QStackedWidget>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace cao::ui {
namespace {
bool g_dark = true;
} // namespace

void setRibbonIconTheme(bool dark) { g_dark = dark; }

QIcon ribbonIcon(const QString& name) {
    const QString base = QStringLiteral(":/icons/ribbon/%1/%2").arg(g_dark ? QStringLiteral("dark") : QStringLiteral("light"), name);
    QIcon icon;
    if (QFile::exists(base + QStringLiteral(".png"))) icon.addFile(base + QStringLiteral(".png"), QSize(32, 32));
    if (QFile::exists(base + QStringLiteral("@2x.png"))) icon.addFile(base + QStringLiteral("@2x.png"), QSize(64, 64));
    return icon;
}

RibbonGroup::RibbonGroup(const QString& title, QWidget* parent) : QWidget(parent) {
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(4, 2, 4, 0);
    v->setSpacing(0);
    m_row = new QHBoxLayout;
    m_row->setSpacing(2);
    m_row->setContentsMargins(0, 0, 0, 0);
    v->addLayout(m_row, 1);
    auto* label = new QLabel(title, this);
    label->setAlignment(Qt::AlignHCenter);
    label->setObjectName(QStringLiteral("ribbonGroupTitle"));
    v->addWidget(label);
}

QToolButton* RibbonGroup::addLarge(QAction* action) {
    auto* b = new QToolButton(this);
    b->setDefaultAction(action);
    b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    b->setIconSize(QSize(32, 32));
    b->setAutoRaise(true);
    // Largeur calculée sur le libellé (texte en gras compris) : la feuille de style ajoute bordure et marge
    // que la taille conseillée de QToolButton ne prévoit pas, d'où des libellés tronqués sinon.
    QFont bold = b->font();
    bold.setBold(true);
    b->setMinimumWidth(std::max(56, QFontMetrics(bold).horizontalAdvance(action->iconText()) + 16));
    b->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    b->setObjectName(QStringLiteral("ribbonLarge"));
    m_row->addWidget(b);
    m_smallGrid = nullptr;   // les petits boutons suivants commencent une nouvelle colonne
    return b;
}

void RibbonGroup::placeSmall(QWidget* w) {
    if (!m_smallGrid || m_smallCount == 3) {
        auto* holder = new QWidget(this);
        m_smallGrid = new QGridLayout(holder);
        m_smallGrid->setContentsMargins(0, 0, 0, 0);
        m_smallGrid->setVerticalSpacing(0);
        m_row->addWidget(holder);
        m_smallCount = 0;
    }
    m_smallGrid->addWidget(w, m_smallCount++, 0, Qt::AlignLeft | Qt::AlignVCenter);
}

void RibbonGroup::addIconGrid(const std::vector<QAction*>& actions, int rows) {
    auto* holder = new QWidget(this);
    auto* grid = new QGridLayout(holder);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(1);
    grid->setVerticalSpacing(0);
    for (size_t i = 0; i < actions.size(); ++i) {
        auto* b = new QToolButton(holder);
        b->setDefaultAction(actions[i]);
        b->setToolButtonStyle(Qt::ToolButtonIconOnly);
        b->setIconSize(QSize(18, 18));
        b->setFixedSize(25, 23);   // même hauteur que les petits boutons à texte : 3 rangées + titre du groupe
        b->setAutoRaise(true);
        b->setObjectName(QStringLiteral("ribbonSmall"));
        grid->addWidget(b, int(i) % rows, int(i) / rows);
    }
    m_row->addWidget(holder);
    m_smallGrid = nullptr;
}

QToolButton* RibbonGroup::addSmall(QAction* action) {
    auto* b = new QToolButton(this);
    b->setDefaultAction(action);
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    b->setIconSize(QSize(16, 16));
    b->setAutoRaise(true);
    b->setObjectName(QStringLiteral("ribbonSmall"));
    placeSmall(b);
    return b;
}

void RibbonGroup::addSmallWidget(QWidget* w) {
    w->setParent(this);
    placeSmall(w);
}

void RibbonGroup::addTallWidget(QWidget* w) {
    w->setParent(this);
    m_row->addWidget(w, 0, Qt::AlignVCenter);
    m_smallGrid = nullptr;
}

Ribbon::Ribbon(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("ribbon"));
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    m_tabs = new QTabBar(this);
    m_tabs->setObjectName(QStringLiteral("ribbonTabs"));
    m_tabs->setDrawBase(false);
    m_tabs->setExpanding(false);
    m_pages = new QStackedWidget(this);
    m_pages->setObjectName(QStringLiteral("ribbonPages"));
    m_pages->setFixedHeight(94);
    // Le ruban ne doit pas imposer sa largeur à la fenêtre : sur un petit écran, chaque onglet défile horizontalement.
    m_pages->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    v->addWidget(m_tabs);
    v->addWidget(m_pages);
    connect(m_tabs, &QTabBar::currentChanged, m_pages, &QStackedWidget::setCurrentIndex);
}

int Ribbon::addTab(const QString& title) {
    auto* scroll = new QScrollArea(m_pages);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->viewport()->setAutoFillBackground(false);
    auto* page = new QWidget;
    page->setObjectName(QStringLiteral("ribbonPage"));
    auto* row = new QHBoxLayout(page);
    row->setContentsMargins(4, 2, 4, 2);
    row->setSpacing(0);
    row->addStretch(1);
    scroll->setWidget(page);
    m_pages->addWidget(scroll);
    m_rows.push_back(row);
    return m_tabs->addTab(title);
}

RibbonGroup* Ribbon::addGroup(int tab, const QString& title) {
    QHBoxLayout* row = m_rows.at(static_cast<size_t>(tab));
    auto* g = new RibbonGroup(title, row->parentWidget());
    const int at = row->count() - 1;   // avant le ressort final
    if (at > 0) {
        auto* sep = new QFrame(row->parentWidget());
        sep->setFrameShape(QFrame::VLine);
        sep->setObjectName(QStringLiteral("ribbonSeparator"));
        row->insertWidget(at, sep);
    }
    row->insertWidget(row->count() - 1, g);
    return g;
}

void Ribbon::setCurrentTab(int tab) { m_tabs->setCurrentIndex(tab); }
int Ribbon::currentTab() const { return m_tabs->currentIndex(); }

void Ribbon::refreshIcons() {
    for (QToolButton* b : findChildren<QToolButton*>()) {
        QAction* a = b->defaultAction();
        if (!a) continue;
        const QString name = a->property("ribbonIcon").toString();
        if (!name.isEmpty()) a->setIcon(ribbonIcon(name));
    }
}

} // namespace cao::ui
