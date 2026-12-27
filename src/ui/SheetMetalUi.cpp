// Tôlerie (bêta 0.12) : tôle à partir de l'esquisse (plaque et rabats pliés), modification, développé en DXF.
#include "MainWindow.h"
#include "ExprSpinBox.h"
#include "OcctViewport.h"
#include "RecentDirs.h"
#include "SketchCanvas.h"
#include "core/I18n.h"
#include "geom/Dxf.h"
#include "geom/Feature.h"
#include "geom/Profile.h"
#include "geom/SheetMetal.h"
#include "geom/Text.h"

#include <cmath>
#include <functional>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QStatusBar>
#include <QTableWidget>
#include <QVBoxLayout>

namespace cao::ui {

namespace {

// Table des facteurs K par matériau (bêta 0.16), gardée dans les réglages ; par défaut, celle de la géométrie.
std::vector<geom::KFactorRow> loadKTable() {
    const QJsonArray a = QJsonDocument::fromJson(QSettings().value(QStringLiteral("sheetmetal/kTable")).toByteArray()).array();
    std::vector<geom::KFactorRow> t;
    for (const QJsonValue& v : a) {
        const QJsonObject o = v.toObject();
        const QJsonArray k = o.value(QStringLiteral("k")).toArray();
        geom::KFactorRow r;
        r.name = o.value(QStringLiteral("name")).toString().toStdString();
        bool good = !r.name.empty() && k.size() == 3;
        for (int i = 0; good && i < 3; ++i) {
            r.k[i] = k[i].toDouble(-1);
            good = r.k[i] > 0 && r.k[i] <= 1;
        }
        if (good) t.push_back(r);
    }
    return t.empty() ? geom::defaultKTable() : t;
}

void saveKTable(const std::vector<geom::KFactorRow>& t) {
    QJsonArray a;
    for (const geom::KFactorRow& r : t)
        a.append(QJsonObject{{QStringLiteral("name"), QString::fromStdString(r.name)}, {QStringLiteral("k"), QJsonArray{r.k[0], r.k[1], r.k[2]}}});
    QSettings().setValue(QStringLiteral("sheetmetal/kTable"), QJsonDocument(a).toJson(QJsonDocument::Compact));
}

// Édition de la table : une ligne par famille de matériaux ou par matériau précis.
bool editKTable(QWidget* parent, std::vector<geom::KFactorRow>& table) {
    QDialog dlg(parent);
    dlg.setWindowTitle(vt("Facteurs K par matériau"));
    auto* lay = new QVBoxLayout(&dlg);
    auto* help = new QLabel(vt("Une ligne par famille de la bibliothèque (Aciers, Aluminiums…) ou par matériau précis (« Inox 304 » : "
                               "prioritaire sur sa famille). Trois facteurs K selon le rapport rayon intérieur / épaisseur. Valeurs "
                               "par défaut : pliage en l'air, à ajuster d'après les essais de votre presse."), &dlg);
    help->setWordWrap(true);
    lay->addWidget(help);
    auto* tab = new QTableWidget(int(table.size()), 4, &dlg);
    tab->setHorizontalHeaderLabels({vt("Matériau ou famille"), vt("R ≤ t"), vt("t < R ≤ 3 t"), vt("R > 3 t")});
    tab->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    auto spin = [&dlg](double v) {
        auto* b = new QDoubleSpinBox(&dlg);
        b->setRange(0.01, 1);
        b->setDecimals(3);
        b->setSingleStep(0.01);
        b->setValue(v);
        return b;
    };
    auto setRow = [&](int r, const geom::KFactorRow& row) {
        tab->setItem(r, 0, new QTableWidgetItem(QString::fromStdString(row.name)));
        for (int c = 0; c < 3; ++c) tab->setCellWidget(r, c + 1, spin(row.k[c]));
    };
    for (size_t r = 0; r < table.size(); ++r) setRow(int(r), table[r]);
    lay->addWidget(tab, 1);
    auto* row = new QHBoxLayout;
    auto* add = new QPushButton(vt("Ajouter"), &dlg);
    auto* del = new QPushButton(vt("Supprimer"), &dlg);
    auto* defaults = new QPushButton(vt("Valeurs par défaut"), &dlg);
    row->addWidget(add);
    row->addWidget(del);
    row->addWidget(defaults);
    row->addStretch(1);
    lay->addLayout(row);
    QObject::connect(add, &QPushButton::clicked, &dlg, [&] {
        const int r = tab->rowCount();
        tab->insertRow(r);
        setRow(r, geom::KFactorRow{vt("Nouveau matériau").toStdString(), {0.38, 0.43, 0.50}});
        tab->editItem(tab->item(r, 0));
    });
    QObject::connect(del, &QPushButton::clicked, &dlg, [&] {
        if (tab->currentRow() >= 0) tab->removeRow(tab->currentRow());
    });
    QObject::connect(defaults, &QPushButton::clicked, &dlg, [&] {
        const std::vector<geom::KFactorRow> d = geom::defaultKTable();
        tab->setRowCount(int(d.size()));
        for (size_t r = 0; r < d.size(); ++r) setRow(int(r), d[r]);
    });
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    QObject::connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    lay->addWidget(box);
    dlg.resize(640, 360);
    if (dlg.exec() != QDialog::Accepted) return false;
    std::vector<geom::KFactorRow> out;
    for (int r = 0; r < tab->rowCount(); ++r) {
        geom::KFactorRow k;
        k.name = tab->item(r, 0) ? tab->item(r, 0)->text().trimmed().toStdString() : std::string();
        if (k.name.empty()) continue;
        for (int c = 0; c < 3; ++c) k.k[c] = static_cast<QDoubleSpinBox*>(tab->cellWidget(r, c + 1))->value();
        out.push_back(k);
    }
    if (out.empty()) out = geom::defaultKTable();
    table = out;
    saveKTable(table);
    return true;
}
constexpr double kPi = 3.14159265358979323846;
QString loc(double v, int decimals = 2) {
    QString s = QLocale().toString(v, 'f', decimals);
    if (s.contains(QLocale().decimalPoint())) {
        while (s.endsWith(QLatin1Char('0'))) s.chop(1);
        if (s.endsWith(QLocale().decimalPoint())) s.chop(1);
    }
    return s;
}

void addArc(QPainterPath& path, geom::Vec2 c, double r, double a0, double a1) {
    double sweep = a1 - a0;
    while (sweep <= 0) sweep += 360;
    while (sweep > 360) sweep -= 360;
    const QRectF rect(c.x - r, c.y - r, 2 * r, 2 * r);
    path.arcMoveTo(rect, -a0);
    path.arcTo(rect, -a0, -sweep);
}

// Chemin d'une entité (repère de l'esquisse, y vers le haut : le dessin est retourné par la transformation).
QPainterPath pathOf(const geom::Entity2D& e) {
    QPainterPath path;
    switch (e.kind) {
    case geom::EntityKind::Line:
        path.moveTo(e.a.x, e.a.y);
        path.lineTo(e.b.x, e.b.y);
        break;
    case geom::EntityKind::Circle: addArc(path, e.center, e.radius, 0, 360); break;
    case geom::EntityKind::Arc: addArc(path, e.center, e.radius, e.startDeg, e.endDeg); break;
    default: {
        const size_t n = e.points.size();
        if (n == 0) break;
        path.moveTo(e.points[0].x, e.points[0].y);
        const size_t segs = e.closed ? n : n - 1;
        for (size_t i = 0; i < segs; ++i) {
            const geom::Vec2 p = e.points[i], q = e.points[(i + 1) % n];
            const double b = i < e.bulges.size() ? e.bulges[i] : 0.0;
            const double cx = q.x - p.x, cy = q.y - p.y, chord = std::hypot(cx, cy);
            if (std::abs(b) < 1e-12 || chord < 1e-12) {
                path.lineTo(q.x, q.y);
                continue;
            }
            const double theta = 4 * std::atan(b);
            const double off = chord / 2 / std::tan(theta / 2);
            const geom::Vec2 c{(p.x + q.x) / 2 - cy / chord * off, (p.y + q.y) / 2 + cx / chord * off};
            const double r = std::hypot(p.x - c.x, p.y - c.y);
            const double a0 = std::atan2(p.y - c.y, p.x - c.x) * 180 / kPi;
            path.arcTo(QRectF(c.x - r, c.y - r, 2 * r, 2 * r), -a0, -theta * 180 / kPi);
        }
        if (e.closed) path.closeSubpath();
        break;
    }
    }
    return path;
}

// Aperçu du développé : plaque et rabats dépliés, lignes de pliage, numéros des côtés (cliquer un côté ajoute ou
// retire son rabat).
class SheetPreview : public QWidget {
public:
    explicit SheetPreview(QWidget* parent) : QWidget(parent) {
        setMinimumSize(340, 300);
        setMouseTracking(true);
        setCursor(Qt::PointingHandCursor);
    }
    std::vector<geom::SheetEdge> edges;
    geom::FlatPattern flat;
    std::vector<bool> flanged;
    std::function<void(int)> onClick;

protected:
    QTransform toScreen() const {
        geom::Bounds2D b = flat.bounds;
        for (const geom::SheetEdge& e : edges) {   // place pour les numéros des côtés
            b.xmin = std::min({b.xmin, e.a.x, e.b.x});
            b.xmax = std::max({b.xmax, e.a.x, e.b.x});
            b.ymin = std::min({b.ymin, e.a.y, e.b.y});
            b.ymax = std::max({b.ymax, e.a.y, e.b.y});
        }
        const double w = std::max(1e-6, b.xmax - b.xmin), h = std::max(1e-6, b.ymax - b.ymin);
        const double margin = 26;
        const double k = std::min((width() - 2 * margin) / w, (height() - 2 * margin) / h);
        const double cx = (b.xmin + b.xmax) / 2, cy = (b.ymin + b.ymax) / 2;
        return QTransform(k, 0, 0, -k, width() / 2.0 - cx * k, height() / 2.0 + cy * k);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), QColor(250, 250, 250));
        if (!flat.bounds.valid) return;
        const QTransform t = toScreen();
        QPen outline(QColor(30, 30, 30), 1.6);
        outline.setCosmetic(true);
        QPen bend(QColor(0, 110, 220), 1.2, Qt::DashDotLine);
        bend.setCosmetic(true);
        for (const geom::Entity2D& e : flat.drawing.entities) {
            p.setPen(e.layer == geom::kBendLayer ? bend : outline);
            p.drawPath(t.map(pathOf(e)));
        }
        // Côtés : numéro à l'extérieur, côté avec rabat en bleu (trait du bord de la plaque).
        QFont f = font();
        f.setBold(true);
        p.setFont(f);
        for (size_t i = 0; i < edges.size(); ++i) {
            const geom::SheetEdge& e = edges[i];
            const bool on = i < flanged.size() && flanged[i];
            QPen pen(on ? QColor(0, 110, 220) : (int(i) == m_hover ? QColor(230, 120, 0) : QColor(120, 120, 120)), on || int(i) == m_hover ? 3 : 1.5);
            pen.setCosmetic(true);
            p.setPen(pen);
            p.drawLine(t.map(QPointF(e.a.x, e.a.y)), t.map(QPointF(e.b.x, e.b.y)));
            const QPointF m = t.map(QPointF((e.a.x + e.b.x) / 2, (e.a.y + e.b.y) / 2));
            const QPointF o(e.out.x, -e.out.y);   // écran : y vers le bas
            // Numéro dans la plaque, juste à l'intérieur du bord (le rabat déplié est à l'extérieur).
            const QPointF at = m - o * 13;
            const QRectF box(at.x() - 10, at.y() - 9, 20, 18);
            p.setPen(Qt::NoPen);
            p.setBrush(on ? QColor(0, 110, 220) : QColor(90, 90, 90));
            p.drawEllipse(box);
            p.setPen(Qt::white);
            p.drawText(box, Qt::AlignCenter, QString::number(i + 1));
            p.setBrush(Qt::NoBrush);
        }
    }
    int edgeAt(const QPointF& pos) const {
        const QTransform t = toScreen();
        int best = -1;
        double bestD = 9;
        for (size_t i = 0; i < edges.size(); ++i) {
            const QPointF a = t.map(QPointF(edges[i].a.x, edges[i].a.y)), b = t.map(QPointF(edges[i].b.x, edges[i].b.y));
            const QPointF ab = b - a;
            const double l2 = QPointF::dotProduct(ab, ab);
            const double u = l2 > 0 ? std::clamp(QPointF::dotProduct(pos - a, ab) / l2, 0.0, 1.0) : 0.0;
            const QPointF q = a + ab * u;
            const double d = std::hypot(pos.x() - q.x(), pos.y() - q.y());
            if (d < bestD) {
                bestD = d;
                best = int(i);
            }
        }
        return best;
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        const int h = edgeAt(e->position());
        if (h != m_hover) {
            m_hover = h;
            update();
        }
    }
    void leaveEvent(QEvent*) override {
        m_hover = -1;
        update();
    }
    void mousePressEvent(QMouseEvent* e) override {
        const int i = edgeAt(e->position());
        if (i >= 0 && onClick) onClick(i);
    }

private:
    int m_hover = -1;
};

ExprSpinBox* mmBox(QWidget* parent, double lo, double hi) {
    auto* s = new ExprSpinBox(parent);
    s->setRange(lo, hi);
    s->setDecimals(3);
    s->setSuffix(QStringLiteral(" mm"));
    return s;
}

geom::SheetFlange flangeFor(const geom::SheetEdge& e) {
    geom::SheetFlange f;
    if (e.id != 0) f.edgeId = e.id;
    else f.edgeIndex = e.index;
    return f;
}
} // namespace

bool MainWindow::askSheetMetal(const QString& title, geom::Feature& f) {
    std::vector<geom::SheetEdge> edges;
    if (const geom::IoResult r = geom::sheetEdges(f.sketch, edges); !r.ok) {
        showError(title, QString::fromStdString(r.message));
        return false;
    }
    geom::SheetMetalSpec w = f.sheet;
    // Rabats des côtés qui existent encore (dans l'ordre des côtés).
    std::vector<int> rowFlange(edges.size(), -1);
    for (size_t k = 0; k < w.flanges.size(); ++k) {
        const int i = geom::findSheetEdge(edges, w.flanges[k]);
        if (i >= 0 && rowFlange[size_t(i)] < 0) rowFlange[size_t(i)] = int(k);
    }
    // Côté choisi par un clic droit sur son arête : rabat proposé (angle, longueur et sens par défaut).
    if (m_sheetPreselect >= 0 && m_sheetPreselect < int(edges.size()) && rowFlange[size_t(m_sheetPreselect)] < 0) {
        w.flanges.push_back(flangeFor(edges[size_t(m_sheetPreselect)]));
        rowFlange[size_t(m_sheetPreselect)] = int(w.flanges.size()) - 1;
    }

    QDialog dlg(this);
    dlg.setWindowTitle(title);
    auto* top = new QHBoxLayout(&dlg);
    auto* preview = new SheetPreview(&dlg);
    preview->edges = edges;
    auto* left = new QVBoxLayout;
    left->addWidget(preview, 1);
    auto* hint = new QLabel(vt("Développé (vu de dessus de l'esquisse). Cliquez un côté pour ajouter ou retirer son rabat."), &dlg);
    hint->setWordWrap(true);
    left->addWidget(hint);
    top->addLayout(left, 1);
    auto* right = new QVBoxLayout;
    top->addLayout(right, 1);
    auto* form = new QFormLayout;
    right->addLayout(form);
    auto* thickness = mmBox(&dlg, 0.05, 100);
    thickness->setValue(w.thickness);
    form->addRow(vt("Épaisseur"), thickness);
    auto* radius = mmBox(&dlg, 0, 500);
    radius->setValue(w.radius);
    form->addRow(vt("Rayon intérieur de pliage"), radius);
    // Facteur K : DIN 6935, table du matériau (bêta 0.16) ou imposé.
    auto* kMode = new QComboBox(&dlg);
    kMode->addItems({vt("automatique (DIN 6935)"), vt("selon le matériau"), vt("imposé")});
    kMode->setCurrentIndex(w.kByMaterial ? 1 : w.kFactor > 0 ? 2 : 0);
    auto* kBox = new QDoubleSpinBox(&dlg);
    kBox->setRange(0.01, 1);
    kBox->setDecimals(3);
    kBox->setSingleStep(0.01);
    kBox->setValue(w.kFactor > 0 ? w.kFactor : geom::sheetK(w));
    std::vector<geom::KFactorRow> kTable = loadKTable();
    if (w.kByMaterial && geom::matchKRow(kTable, w.kMaterial) < 0)   // valeurs de la pièce, absentes de la table d'ici
        kTable.push_back(geom::KFactorRow{w.kMaterial, {w.kTable[0], w.kTable[1], w.kTable[2]}});
    auto* kMat = new QComboBox(&dlg);
    kMat->setToolTip(vt("Ligne de la table des facteurs K ; proposée d'après le matériau de la pièce."));
    auto fillKMat = [&](const std::string& pick) {
        const QSignalBlocker b(kMat);
        kMat->clear();
        for (const geom::KFactorRow& r : kTable)
            kMat->addItem(QStringLiteral("%1 (%2 / %3 / %4)").arg(QString::fromStdString(r.name), loc(r.k[0], 2), loc(r.k[1], 2), loc(r.k[2], 2)));
        kMat->setCurrentIndex(std::max(0, geom::matchKRow(kTable, pick)));
    };
    {
        std::string pick = w.kMaterial;
        if (!w.kByMaterial && currentPart() >= 0) pick = m_doc.part(currentPart()).material;
        fillKMat(pick);
    }
    auto* kTableBtn = new QPushButton(vt("Table…"), &dlg);
    kTableBtn->setToolTip(vt("Facteurs K par matériau (R ≤ t, t < R ≤ 3 t, R > 3 t)"));
    auto* kRow = new QHBoxLayout;
    kRow->addWidget(kMode);
    kRow->addWidget(kBox);
    kRow->addWidget(kMat, 1);
    kRow->addWidget(kTableBtn);
    form->addRow(vt("Facteur K"), kRow);
    auto* lengthRef = new QComboBox(&dlg);
    lengthRef->addItems({vt("droite après le pli"), vt("jusqu'à l'arête vive extérieure"), vt("jusqu'à l'arête vive intérieure")});
    lengthRef->setCurrentIndex(static_cast<int>(w.lengthRef));
    lengthRef->setToolTip(vt("Ce que mesure la longueur d'un rabat. Arête vive : intersection des faces prolongées (cote d'un plan "
                             "sans les rayons) ; au-delà de 90°, mesure jusqu'à la tangente au pli."));
    form->addRow(vt("Longueur des rabats"), lengthRef);
    auto* reverse = new QCheckBox(vt("Épaisseur de l'autre côté du plan d'esquisse"), &dlg);
    reverse->setChecked(w.reverse);
    form->addRow(QString(), reverse);

    // Dégagements (bêta 0.14).
    auto* bendRelief = new QComboBox(&dlg);
    bendRelief->addItems({vt("Aucun"), vt("Rectangulaire"), vt("Oblong (fond rond)")});
    bendRelief->setCurrentIndex(static_cast<int>(w.bendRelief));
    bendRelief->setToolTip(vt("Entaille dans la plaque au bout d'un rabat en retrait, pour que le pli ne déchire pas la tôle."));
    auto autoBox = [&](double v, double hi) {
        auto* b = mmBox(&dlg, 0, hi);
        b->setSpecialValueText(vt("auto"));
        b->setValue(v);
        return b;
    };
    auto* reliefW = autoBox(w.reliefWidth, 1000);
    reliefW->setToolTip(vt("Largeur de l'entaille ; « auto » : l'épaisseur."));
    auto* reliefD = autoBox(w.reliefDepth, 1000);
    reliefD->setToolTip(vt("Profondeur de l'entaille depuis le bord ; « auto » : rayon de pliage + épaisseur."));
    auto* bendRow = new QHBoxLayout;
    bendRow->addWidget(bendRelief, 1);
    bendRow->addWidget(new QLabel(vt("l."), &dlg));
    bendRow->addWidget(reliefW);
    bendRow->addWidget(new QLabel(vt("p."), &dlg));
    bendRow->addWidget(reliefD);
    form->addRow(vt("Dégagement de pliage"), bendRow);
    auto* cornerRelief = new QComboBox(&dlg);
    cornerRelief->addItems({vt("Aucun"), vt("Rond"), vt("Carré")});
    cornerRelief->setCurrentIndex(static_cast<int>(w.cornerRelief));
    cornerRelief->setToolTip(vt("Trou dans la plaque au sommet où deux rabats se rejoignent ; les rabats commencent à son bord."));
    auto* cornerSize = autoBox(w.cornerSize, 1000);
    cornerSize->setToolTip(vt("Ø du trou ou côté du carré ; « auto » : 2 × (rayon de pliage + épaisseur)."));
    auto* cornerRow = new QHBoxLayout;
    cornerRow->addWidget(cornerRelief, 1);
    cornerRow->addWidget(cornerSize);
    form->addRow(vt("Dégagement d'angle"), cornerRow);

    auto* table = new QTableWidget(int(edges.size()), 8, &dlg);
    table->setHorizontalHeaderLabels({vt("Rabat"), vt("Angle"), vt("Longueur droite"), vt("Rayon"), vt("Sens"), vt("Retrait début"), vt("Retrait fin"),
                                      vt("Rabats suivants")});
    table->verticalHeader()->setVisible(false);
    table->setSelectionMode(QAbstractItemView::NoSelection);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    std::vector<QCheckBox*> on;
    std::vector<QDoubleSpinBox*> angle;
    std::vector<ExprSpinBox*> length;
    std::vector<QDoubleSpinBox*> bendR;
    std::vector<QComboBox*> dir;
    std::vector<ExprSpinBox*> offA, offB;
    std::vector<QPushButton*> nextBtn;
    std::vector<std::vector<geom::SheetFlange::Next>> nexts(edges.size());   // rabats sur le rabat (bêta 0.15)
    std::function<void()> refreshLater;
    // Texte du bouton : « aucun », ou les plis en résumé (90° × 10, 45° × 8).
    auto nextText = [](const std::vector<geom::SheetFlange::Next>& v) {
        if (v.empty()) return vt("aucun…");
        QStringList parts;
        for (const auto& n : v) parts << QStringLiteral("%1° × %2%3").arg(QLocale().toString(n.angle, 'g', 4), QLocale().toString(n.length, 'g', 6),
                                                                         n.down ? QStringLiteral(" Z") : QString());
        return parts.join(QStringLiteral(", "));
    };
    for (size_t i = 0; i < edges.size(); ++i) {
        const geom::SheetFlange g = rowFlange[i] >= 0 ? w.flanges[size_t(rowFlange[i])] : geom::SheetFlange{};
        auto* c = new QCheckBox(vt("Côté %1 (%2 mm)").arg(i + 1).arg(loc(edges[i].length)), table);
        c->setChecked(rowFlange[i] >= 0);
        auto* a = new QDoubleSpinBox(table);
        a->setRange(1, 180);
        a->setDecimals(2);
        a->setSuffix(QStringLiteral("°"));
        a->setValue(g.angle);
        auto* l = mmBox(table, 0, 100000);
        l->setValue(g.length);
        auto* rr = new QDoubleSpinBox(table);   // rayon propre au pli ; au minimum : celui de la tôle
        rr->setRange(-1, 500);
        rr->setDecimals(3);
        rr->setSingleStep(0.5);
        rr->setSuffix(QStringLiteral(" mm"));
        rr->setSpecialValueText(vt("tôle"));
        rr->setValue(g.radius >= 0 ? g.radius : -1);
        rr->setToolTip(vt("Rayon intérieur de ce pli ; « tôle » : celui de la tôle. 0 avec 180° : ourlet écrasé."));
        auto* d = new QComboBox(table);
        d->addItems({vt("Vers le haut"), vt("Vers le bas")});
        d->setCurrentIndex(g.down ? 1 : 0);
        table->setCellWidget(int(i), 0, c);
        table->setCellWidget(int(i), 1, a);
        table->setCellWidget(int(i), 2, l);
        table->setCellWidget(int(i), 3, rr);
        table->setCellWidget(int(i), 4, d);
        // Rabat sur une partie du côté (bêta 0.14) : retraits depuis le début et la fin de la ligne d'esquisse.
        auto* oa = mmBox(table, 0, edges[i].length);
        oa->setValue(g.offsetStart);
        oa->setToolTip(vt("Partie du côté laissée à plat, depuis le début de la ligne d'esquisse."));
        auto* ob = mmBox(table, 0, edges[i].length);
        ob->setValue(g.offsetEnd);
        ob->setToolTip(vt("Partie du côté laissée à plat, depuis la fin de la ligne d'esquisse."));
        table->setCellWidget(int(i), 5, oa);
        table->setCellWidget(int(i), 6, ob);
        nexts[i] = g.next;
        auto* nb = new QPushButton(nextText(g.next), table);
        nb->setToolTip(vt("Rabats pliés au bout de ce rabat, l'un après l'autre : retour en U ou en C, marche en Z, profil en chapeau…"));
        table->setCellWidget(int(i), 7, nb);
        nextBtn.push_back(nb);
        connect(nb, &QPushButton::clicked, &dlg, [&, i, nb] {
            // Petit dialogue : un pli par ligne (angle, longueur droite, rayon, sens).
            QDialog nd(&dlg);
            nd.setWindowTitle(vt("Rabats sur le rabat — côté %1").arg(i + 1));
            auto* lay = new QVBoxLayout(&nd);
            auto* help = new QLabel(vt("Chaque rabat se plie au bout de la paroi précédente. « Même sens » : vers la face du "
                                       "dessus de la tôle (profil en U ou en C) ; « sens inverse » : vers l'autre face (marche en Z)."), &nd);
            help->setWordWrap(true);
            lay->addWidget(help);
            auto* t = new QTableWidget(0, 4, &nd);
            t->setHorizontalHeaderLabels({vt("Angle"), vt("Longueur droite"), vt("Rayon"), vt("Sens")});
            t->verticalHeader()->setVisible(true);
            t->setSelectionBehavior(QAbstractItemView::SelectRows);
            auto addRow = [&](const geom::SheetFlange::Next& n) {
                const int row = t->rowCount();
                t->insertRow(row);
                auto* a2 = new QDoubleSpinBox(t);
                a2->setRange(1, 180);
                a2->setDecimals(2);
                a2->setSuffix(QStringLiteral("°"));
                a2->setValue(n.angle);
                auto* l2 = mmBox(t, 0, 100000);
                l2->setValue(n.length);
                auto* r2 = mmBox(t, -1, 1000);
                r2->setSpecialValueText(vt("tôle"));
                r2->setValue(n.radius >= 0 ? n.radius : -1);
                auto* d2 = new QComboBox(t);
                d2->addItems({vt("Même sens (U, C)"), vt("Sens inverse (Z)")});
                d2->setCurrentIndex(n.down ? 1 : 0);
                t->setCellWidget(row, 0, a2);
                t->setCellWidget(row, 1, l2);
                t->setCellWidget(row, 2, r2);
                t->setCellWidget(row, 3, d2);
            };
            for (const auto& n : nexts[i]) addRow(n);
            for (int c = 0; c < 4; ++c) t->setColumnWidth(c, c == 3 ? 170 : 120);
            t->setMinimumWidth(580);
            lay->addWidget(t, 1);
            auto* row = new QHBoxLayout;
            auto* add = new QPushButton(vt("Ajouter"), &nd);
            auto* del = new QPushButton(vt("Supprimer"), &nd);
            row->addWidget(add);
            row->addWidget(del);
            row->addStretch(1);
            lay->addLayout(row);
            connect(add, &QPushButton::clicked, &nd, [&] {
                geom::SheetFlange::Next n;
                n.length = 10;
                addRow(n);
            });
            connect(del, &QPushButton::clicked, &nd, [&] {
                const int r0 = t->currentRow() >= 0 ? t->currentRow() : t->rowCount() - 1;
                if (r0 >= 0) t->removeRow(r0);
            });
            auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &nd);
            connect(bb, &QDialogButtonBox::accepted, &nd, &QDialog::accept);
            connect(bb, &QDialogButtonBox::rejected, &nd, &QDialog::reject);
            lay->addWidget(bb);
            if (nd.exec() != QDialog::Accepted) return;
            std::vector<geom::SheetFlange::Next> v;
            for (int k = 0; k < t->rowCount(); ++k) {
                geom::SheetFlange::Next n;
                n.angle = static_cast<QDoubleSpinBox*>(t->cellWidget(k, 0))->value();
                n.length = static_cast<QDoubleSpinBox*>(t->cellWidget(k, 1))->value();
                const double rv = static_cast<QDoubleSpinBox*>(t->cellWidget(k, 2))->value();
                n.radius = rv >= 0 ? rv : -1;
                n.down = static_cast<QComboBox*>(t->cellWidget(k, 3))->currentIndex() == 1;
                v.push_back(n);
            }
            nexts[i] = v;
            nb->setText(nextText(v));
            if (!on[i]->isChecked() && !v.empty()) on[i]->setChecked(true);
            if (refreshLater) refreshLater();
        });
        offA.push_back(oa);
        offB.push_back(ob);
        bendR.push_back(rr);
        on.push_back(c);
        angle.push_back(a);
        length.push_back(l);
        dir.push_back(d);
    }
    table->resizeColumnsToContents();
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->setMinimumWidth(820);
    right->addWidget(table, 1);
    auto* info = new QLabel(&dlg);
    info->setWordWrap(true);
    info->setTextFormat(Qt::RichText);
    right->addWidget(info);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    right->addWidget(buttons);

    auto read = [&] {
        w.thickness = thickness->value();
        w.radius = radius->value();
        w.kFactor = kMode->currentIndex() == 2 ? kBox->value() : -1;
        w.kByMaterial = kMode->currentIndex() == 1 && kMat->currentIndex() >= 0 && kMat->currentIndex() < int(kTable.size());
        if (w.kByMaterial) {
            const geom::KFactorRow& r = kTable[size_t(kMat->currentIndex())];
            w.kMaterial = r.name;
            for (int i = 0; i < 3; ++i) w.kTable[i] = r.k[i];
        }
        w.lengthRef = static_cast<geom::FlangeLength>(lengthRef->currentIndex());
        w.reverse = reverse->isChecked();
        w.bendRelief = static_cast<geom::BendRelief>(bendRelief->currentIndex());
        w.reliefWidth = reliefW->value();
        w.reliefDepth = reliefD->value();
        w.cornerRelief = static_cast<geom::CornerRelief>(cornerRelief->currentIndex());
        w.cornerSize = cornerSize->value();
        reliefW->setEnabled(w.bendRelief != geom::BendRelief::None);
        reliefD->setEnabled(w.bendRelief != geom::BendRelief::None);
        cornerSize->setEnabled(w.cornerRelief != geom::CornerRelief::None);
        w.flanges.clear();
        for (size_t i = 0; i < edges.size(); ++i) {
            angle[i]->setEnabled(on[i]->isChecked());
            length[i]->setEnabled(on[i]->isChecked());
            dir[i]->setEnabled(on[i]->isChecked());
            bendR[i]->setEnabled(on[i]->isChecked());
            offA[i]->setEnabled(on[i]->isChecked());
            offB[i]->setEnabled(on[i]->isChecked());
            nextBtn[i]->setEnabled(on[i]->isChecked());
            if (!on[i]->isChecked()) continue;
            geom::SheetFlange g = flangeFor(edges[i]);
            g.angle = angle[i]->value();
            g.length = length[i]->value();
            g.down = dir[i]->currentIndex() == 1;
            g.radius = bendR[i]->value() >= 0 ? bendR[i]->value() : -1;
            g.offsetStart = offA[i]->value();
            g.offsetEnd = offB[i]->value();
            g.next = nexts[i];
            w.flanges.push_back(g);
        }
    };
    auto refresh = [&] {
        read();
        kBox->setVisible(kMode->currentIndex() != 1);
        kBox->setEnabled(kMode->currentIndex() == 2);
        kMat->setVisible(kMode->currentIndex() == 1);
        kTableBtn->setVisible(kMode->currentIndex() == 1);
        if (kMode->currentIndex() == 0) {
            const QSignalBlocker b(kBox);
            kBox->setValue(geom::dinKFactor(w.radius, w.thickness));
        }
        preview->flanged.assign(edges.size(), false);
        for (size_t i = 0; i < edges.size(); ++i) preview->flanged[i] = on[i]->isChecked();
        geom::FlatPattern fp;
        const geom::IoResult r = geom::flatPattern(f.sketch, w, fp, QLocale().decimalPoint() == QLatin1Char(','));
        QString text;
        if (r.ok) {
            preview->flat = fp;
            text = vt("Développé : %1 × %2 mm, %3 pli(s), facteur K %4.")
                       .arg(loc(fp.bounds.xmax - fp.bounds.xmin), loc(fp.bounds.ymax - fp.bounds.ymin))
                       .arg(fp.bends)
                       .arg(loc(geom::sheetK(w), 3));
            if (fp.overlap)
                text += QStringLiteral("<br><span style='color:#c62828'>") +
                        vt("Des rabats dépliés se chevauchent (coin rentrant ou angle aigu) : la pièce ne se découpe pas d'une seule tôle.") +
                        QStringLiteral("</span>");
        } else {
            text = QStringLiteral("<span style='color:#c62828'>") + QString::fromStdString(r.message).toHtmlEscaped() + QStringLiteral("</span>");
        }
        info->setText(text);
        buttons->button(QDialogButtonBox::Ok)->setEnabled(r.ok);
        preview->update();
    };
    refreshLater = refresh;
    preview->onClick = [&](int i) { on[size_t(i)]->toggle(); };
    for (size_t i = 0; i < edges.size(); ++i) {
        connect(on[i], &QCheckBox::toggled, &dlg, refresh);
        connect(angle[i], &QDoubleSpinBox::valueChanged, &dlg, refresh);
        connect(length[i], &QDoubleSpinBox::valueChanged, &dlg, refresh);
        connect(dir[i], &QComboBox::currentIndexChanged, &dlg, refresh);
        connect(offA[i], &QDoubleSpinBox::valueChanged, &dlg, refresh);
        connect(offB[i], &QDoubleSpinBox::valueChanged, &dlg, refresh);
        connect(bendR[i], &QDoubleSpinBox::valueChanged, &dlg, [&, i](double v) {
            if (v < 0 && v > -1) {   // en dessous de 0 : directement « tôle »
                const QSignalBlocker b(bendR[i]);
                bendR[i]->setValue(-1);
            }
            refresh();
        });
    }
    connect(thickness, &QDoubleSpinBox::valueChanged, &dlg, refresh);
    connect(radius, &QDoubleSpinBox::valueChanged, &dlg, refresh);
    connect(kBox, &QDoubleSpinBox::valueChanged, &dlg, refresh);
    connect(kMode, &QComboBox::currentIndexChanged, &dlg, refresh);
    connect(kMat, &QComboBox::currentIndexChanged, &dlg, refresh);
    connect(lengthRef, &QComboBox::currentIndexChanged, &dlg, refresh);
    connect(kTableBtn, &QPushButton::clicked, &dlg, [&] {
        const std::string cur = kMat->currentIndex() >= 0 && kMat->currentIndex() < int(kTable.size()) ? kTable[size_t(kMat->currentIndex())].name : std::string();
        if (!editKTable(&dlg, kTable)) return;
        fillKMat(cur);
        refresh();
    });
    connect(reverse, &QCheckBox::toggled, &dlg, refresh);
    connect(bendRelief, &QComboBox::currentIndexChanged, &dlg, refresh);
    connect(cornerRelief, &QComboBox::currentIndexChanged, &dlg, refresh);
    for (ExprSpinBox* b : {reliefW, reliefD, cornerSize}) connect(b, &QDoubleSpinBox::valueChanged, &dlg, refresh);
    refresh();
    dlg.resize(1280, 580);
    if (dlg.exec() != QDialog::Accepted) return false;
    read();
    f.sheet = w;
    return true;
}

void MainWindow::sheetMetalCommand() {
    if (m_featEdit.part >= 0) {   // esquisse d'une fonction existante : on recalcule la pièce
        applyFeatureSketchEdit();
        return;
    }
    if (!m_sketching) {
        QMessageBox::information(this, vt("Tôle"),
            vt("Dessinez le contour de la plaque dans une esquisse (plan ou face plane), trous compris, puis lancez « Tôle » : "
               "vous choisissez l'épaisseur, le rayon de pliage et les côtés à plier."));
        return;
    }
    geom::Feature feature;
    feature.kind = geom::FeatureKind::SheetMetal;
    feature.op = geom::FeatureOp::NewBody;
    feature.sketch = m_canvas->drawing();
    feature.frame = m_sketchFrame;
    feature.sketchLabel = m_sketchLabel.toStdString();
    feature.sheet = m_lastSheet;
    feature.sheet.flanges.clear();
    TopoDS_Shape solid;
    for (;;) {   // en cas d'échec, le dialogue revient avec les valeurs saisies
        if (!askSheetMetal(vt("Tôle"), feature)) return;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const geom::IoResult r = geom::featureSolid(feature, TopoDS_Shape(), solid);
        QApplication::restoreOverrideCursor();
        if (r.ok) break;
        showError(vt("Tôle"), QString::fromStdString(r.message));
    }
    m_lastSheet = feature.sheet;
    applySketchSolid(solid, 0, vt("Tôle"), std::move(feature));
}

int MainWindow::sheetFeatureOf(int part) const {
    if (part < 0 || part >= m_doc.count()) return -1;
    const auto& h = m_doc.part(part).history;
    for (int i = int(h.size()) - 1; i >= 0; --i)
        if (h[size_t(i)].kind == geom::FeatureKind::SheetMetal) return i;
    return -1;
}

void MainWindow::exportFlatPattern(int part) {
    if (part < 0) part = featurePart();
    if (sheetFeatureOf(part) < 0) {
        // Une seule pièce de tôle dans le document : c'est elle.
        int found = -1, count = 0;
        for (int i = 0; i < m_doc.count(); ++i)
            if (sheetFeatureOf(i) >= 0) {
                found = i;
                ++count;
            }
        if (count == 1) part = found;
    }
    const int fi = sheetFeatureOf(part);
    if (fi < 0) {
        QMessageBox::information(this, vt("Développé"),
            vt("Sélectionnez une pièce de tôle (faite avec « Tôle » dans l'esquisse) pour exporter son développé."));
        return;
    }
    geom::FlatPattern fp;
    std::vector<std::string> skipped;
    const geom::IoResult r = geom::partFlatPattern(m_doc.part(part).history, fi, fp, QLocale().decimalPoint() == QLatin1Char(','), &skipped);
    if (!r.ok) {
        showError(vt("Développé"), QString::fromStdString(r.message));
        return;
    }
    const QString name = QString::fromStdString(m_doc.part(part).name);
    QString path = QFileDialog::getSaveFileName(this, vt("Exporter le développé en DXF"),
                                                inLastDir(DirKind::Save, name + vt(" - développé") + QStringLiteral(".dxf")), vt("DXF (*.dxf)"));
    if (path.isEmpty()) return;
    rememberDir(DirKind::Save, path);
    if (!path.toLower().endsWith(QStringLiteral(".dxf"))) path += QStringLiteral(".dxf");
    if (const geom::IoResult wr = geom::writeDxf(path.toStdString(), fp.drawing, fp.texts); !wr.ok) {
        showError(vt("Développé"), QString::fromStdString(wr.message));
        return;
    }
    QStringList notes;
    if (!skipped.empty()) {
        QStringList names;
        for (const std::string& n : skipped) names << QStringLiteral("« %1 »").arg(QString::fromStdString(n));
        notes << vt("Non reprises dans le développé : %1. Seuls les perçages et enlèvements perpendiculaires à la plaque ou à "
                    "la paroi d'un rabat, traversant la tôle et tenant entièrement dans cette zone, y sont reportés.")
                     .arg(names.join(QStringLiteral(", ")));
    }
    if (fp.overlap) notes << vt("Des rabats dépliés se chevauchent : vérifiez le développé.");
    if (fp.pieces > 1) notes << vt("Le développé est en %1 morceaux séparés : une découpe coupe la tôle.").arg(fp.pieces);
    const QString msg = vt("Développé exporté : %1 × %2 mm, %3 pli(s) (calque PLIAGE) — %4")
                            .arg(loc(fp.bounds.xmax - fp.bounds.xmin), loc(fp.bounds.ymax - fp.bounds.ymin))
                            .arg(fp.bends)
                            .arg(path);
    statusBar()->showMessage(msg, 10000);
    log(msg);
    if (!notes.isEmpty()) QMessageBox::information(this, vt("Développé"), notes.join(QStringLiteral("\n\n")));
}

} // namespace cao::ui
