// Assistant de perçage (bêta 0.2) : trous simples, taraudés, lamés et fraisés aux dimensions normalisées, placés
// aux centres des cercles d'une esquisse sur une face.
#include "MainWindow.h"
#include "ExprSpinBox.h"
#include "OcctViewport.h"
#include "SketchCanvas.h"
#include "core/I18n.h"
#include "geom/Feature.h"
#include "geom/HoleWizard.h"
#include "geom/Thread.h"

#include <cmath>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QStatusBar>

namespace cao::ui {

namespace {
ExprSpinBox* spin(QWidget* parent, double lo, double hi, const QString& suffix, int decimals = 3) {
    auto* s = new ExprSpinBox(parent);
    s->setRange(lo, hi);
    s->setDecimals(decimals);
    s->setSuffix(suffix);
    return s;
}
} // namespace

bool MainWindow::askHole(const QString& title, geom::Feature& f, int positions) {
    geom::HoleSpec spec = f.hole;
    QDialog dlg(this);
    dlg.setWindowTitle(title);
    auto* form = new QFormLayout(&dlg);
    auto* where = new QLabel(vt("%1 trou(s), aux centres des cercles de l'esquisse.").arg(positions), &dlg);
    form->addRow(where);
    auto* type = new QComboBox(&dlg);
    type->addItems({vt("Trou simple (passage ou Ø libre)"), vt("Taraudé (filetage métrique ISO)"),
                    vt("Lamé pour vis CHC (ISO 4762)"), vt("Fraisé pour vis FHC (ISO 10642)")});
    form->addRow(vt("Type"), type);
    auto* size = new QComboBox(&dlg);
    form->addRow(vt("Taille"), size);
    auto* fit = new QComboBox(&dlg);
    fit->addItems({vt("Fine (ISO 273)"), vt("Moyenne (ISO 273)")});
    form->addRow(vt("Série de passage"), fit);
    auto* diameter = spin(&dlg, 0.1, 1000, QStringLiteral(" mm"));
    form->addRow(vt("Ø de perçage"), diameter);
    auto* end = new QComboBox(&dlg);
    end->addItems({vt("Débouchant (à travers tout)"), vt("Borgne")});
    form->addRow(vt("Fin"), end);
    auto* depth = spin(&dlg, 0.01, 10000, QStringLiteral(" mm"));
    form->addRow(vt("Profondeur (partie cylindrique)"), depth);
    auto* tip = spin(&dlg, 0, 179, QStringLiteral(" °"), 1);
    tip->setSpecialValueText(vt("fond plat"));
    form->addRow(vt("Angle de pointe"), tip);
    auto* cbD = spin(&dlg, 0.1, 1000, QStringLiteral(" mm"));
    form->addRow(vt("Ø du lamage"), cbD);
    auto* cbH = spin(&dlg, 0.01, 1000, QStringLiteral(" mm"));
    form->addRow(vt("Profondeur du lamage"), cbH);
    auto* ckD = spin(&dlg, 0.1, 1000, QStringLiteral(" mm"));
    form->addRow(vt("Ø de la fraisure"), ckD);
    auto* ckA = spin(&dlg, 60, 179, QStringLiteral(" °"), 1);
    form->addRow(vt("Angle de la fraisure"), ckA);
    auto* pitchStd = new QComboBox(&dlg);   // bêta 0.5 : pas normalisés de la taille (ISO 261 / 262)
    form->addRow(vt("Pas normalisé"), pitchStd);
    auto* pitch = spin(&dlg, 0.05, 10, QStringLiteral(" mm"));
    form->addRow(vt("Pas"), pitch);
    auto* thread = spin(&dlg, 0.01, 10000, QStringLiteral(" mm"));
    form->addRow(vt("Longueur filetée"), thread);
    auto* modeled = new QCheckBox(vt("Filet modélisé (hélice réelle, calcul de quelques secondes)"), &dlg);
    form->addRow(modeled);
    auto* left = new QCheckBox(vt("Filet à gauche"), &dlg);
    form->addRow(left);
    auto* reverse = new QCheckBox(vt("Inverser le sens de perçage"), &dlg);
    reverse->setChecked(f.reverse);
    form->addRow(reverse);
    auto* note = new QLabel(&dlg);
    note->setWordWrap(true);
    note->setFixedWidth(440);
    form->addRow(note);

    bool loading = false;
    auto fillSizes = [&](int t) {
        loading = true;
        const QString keep = size->currentData().toString();
        size->clear();
        if (t == int(geom::HoleType::Simple)) size->addItem(vt("Ø libre"), QString());
        for (const geom::MetricSize& m : geom::metricSizes()) size->addItem(QString::fromLatin1(m.name), QString::fromLatin1(m.name));
        const int k = size->findData(keep);
        size->setCurrentIndex(k >= 0 ? k : size->findData(QStringLiteral("M6")));
        loading = false;
    };
    // Pas normalisés de la taille choisie ; sélectionne le pas p s'il y figure.
    auto fillPitches = [&](const QString& sizeName, double p) {
        pitchStd->clear();
        const geom::MetricSize* m = geom::metricSize(sizeName.toStdString());
        if (!m) return;
        for (const geom::ThreadSize& t : geom::threadSizes()) {
            if (std::abs(t.d - m->d) > 1e-9) continue;
            pitchStd->addItem(vt("%1 × %2 (%3)").arg(QString::fromLatin1(m->name), QLocale().toString(t.pitch),
                                                    t.coarse ? vt("pas gros") : vt("pas fin")), t.pitch);
            if (std::abs(t.pitch - p) < 1e-9) pitchStd->setCurrentIndex(pitchStd->count() - 1);
        }
        pitchStd->addItem(vt("Autre pas"), 0.0);
        if (pitchStd->currentData().toDouble() == 0.0 || std::abs(pitchStd->currentData().toDouble() - p) > 1e-9)
            pitchStd->setCurrentIndex(pitchStd->count() - 1);
    };
    auto show = [&](const geom::HoleSpec& s) {
        loading = true;
        type->setCurrentIndex(int(s.type));
        const int k = size->findData(QString::fromStdString(s.size));
        size->setCurrentIndex(k >= 0 ? k : 0);
        fit->setCurrentIndex(int(s.fit));
        diameter->setValue(s.diameter);
        end->setCurrentIndex(s.through ? 0 : 1);
        depth->setValue(s.depth);
        tip->setValue(s.tipAngle);
        cbD->setValue(s.cboreDiameter);
        cbH->setValue(s.cboreDepth);
        ckD->setValue(s.cskDiameter);
        ckA->setValue(s.cskAngle);
        pitch->setValue(s.threadPitch);
        thread->setValue(s.threadDepth);
        fillPitches(QString::fromStdString(s.size), s.threadPitch);
        modeled->setChecked(s.threadModeled);
        left->setChecked(s.threadLeftHand);
        loading = false;
    };
    auto layoutRows = [&] {
        const auto t = geom::HoleType(type->currentIndex());
        const bool sized = !size->currentData().toString().isEmpty();
        const bool blind = end->currentIndex() == 1;
        form->setRowVisible(fit, sized && t != geom::HoleType::Tapped);
        form->setRowVisible(depth, blind);
        form->setRowVisible(tip, blind);
        form->setRowVisible(cbD, t == geom::HoleType::Counterbore);
        form->setRowVisible(cbH, t == geom::HoleType::Counterbore);
        form->setRowVisible(ckD, t == geom::HoleType::Countersink);
        form->setRowVisible(ckA, t == geom::HoleType::Countersink);
        form->setRowVisible(pitch, t == geom::HoleType::Tapped);
        form->setRowVisible(pitchStd, t == geom::HoleType::Tapped && pitchStd->count() > 0);
        form->setRowVisible(modeled, t == geom::HoleType::Tapped);
        form->setRowVisible(left, t == geom::HoleType::Tapped && modeled->isChecked());
        form->setRowVisible(thread, t == geom::HoleType::Tapped && blind);
        QString n;
        switch (t) {
        case geom::HoleType::Simple:
            n = sized ? vt("Passage ISO 273 pour la vis choisie.") : vt("Diamètre libre.");
            break;
        case geom::HoleType::Tapped:
            n = modeled->isChecked()
                    ? vt("Perçage au Ø de taraudage usuel (≈ d − pas, ISO 2306) ; le filet est modélisé au profil de base ISO 68-1 "
                         "(hélice réelle, arrêt net en fond de filet). Profondeur 2·d et longueur filetée 1,5·d proposées.")
                    : vt("Perçage au Ø de taraudage usuel (≈ d − pas, ISO 2306) ; le filetage n'est pas modélisé (repère cosmétique "
                         "dans le nom de la fonction). Profondeur 2·d et longueur filetée 1,5·d proposées.");
            break;
        case geom::HoleType::Counterbore:
            n = vt("Passage ISO 273, lamage DIN 974-1 rangée 1 ; profondeur = hauteur de tête k max d'ISO 4762 (tête affleurante).");
            break;
        case geom::HoleType::Countersink:
            n = vt("Passage ISO 273 ; fraisure à 90° au diamètre de tête théorique maximal d'ISO 10642 (tête affleurante).");
            break;
        }
        note->setText(n + QLatin1Char(' ') + vt("Toutes les valeurs restent modifiables."));
        note->setFixedHeight(note->heightForWidth(440));   // texte sur plusieurs lignes : hauteur réelle avant l'ajustement
        dlg.adjustSize();
    };
    auto restandard = [&] {
        if (loading) return;
        geom::HoleSpec s = geom::standardHole(geom::HoleType(type->currentIndex()), size->currentData().toString().toStdString(),
                                              geom::HoleFit(fit->currentIndex()));
        s.threadModeled = modeled->isChecked();   // choix conservés d'une taille à l'autre
        s.threadLeftHand = left->isChecked();
        show(s);
        layoutRows();
    };
    fillSizes(int(spec.type));
    show(spec);
    layoutRows();
    QObject::connect(type, &QComboBox::currentIndexChanged, &dlg, [&](int t) {
        if (loading) return;
        fillSizes(t);
        restandard();
    });
    QObject::connect(size, &QComboBox::currentIndexChanged, &dlg, [&] { restandard(); });
    QObject::connect(fit, &QComboBox::currentIndexChanged, &dlg, [&] { restandard(); });
    QObject::connect(end, &QComboBox::currentIndexChanged, &dlg, [&] {
        if (!loading) layoutRows();
    });
    QObject::connect(modeled, &QCheckBox::toggled, &dlg, [&] {
        if (!loading) layoutRows();
    });
    // Pas saisi à la main : la liste suit (« Autre pas » s'il n'est pas normalisé).
    QObject::connect(pitch, &QDoubleSpinBox::valueChanged, &dlg, [&](double p) {
        if (loading || pitchStd->count() == 0) return;
        loading = true;
        int k = pitchStd->count() - 1;
        for (int i = 0; i + 1 < pitchStd->count(); ++i)
            if (std::abs(pitchStd->itemData(i).toDouble() - p) < 1e-9) k = i;
        pitchStd->setCurrentIndex(k);
        loading = false;
    });
    // Pas normalisé : pas et foret de taraudage (table pour le pas gros, d − P pour un pas fin).
    QObject::connect(pitchStd, &QComboBox::currentIndexChanged, &dlg, [&] {
        if (loading) return;
        const double p = pitchStd->currentData().toDouble();
        const geom::MetricSize* m = geom::metricSize(size->currentData().toString().toStdString());
        if (p <= 0 || !m) return;
        loading = true;
        pitch->setValue(p);
        diameter->setValue(std::abs(p - m->pitch) < 1e-9 ? m->tapDrill : m->d - p);
        loading = false;
    });

    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(bb);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, [&] {
        geom::HoleSpec s;
        s.type = geom::HoleType(type->currentIndex());
        s.size = size->currentData().toString().toStdString();
        s.fit = geom::HoleFit(fit->currentIndex());
        s.diameter = diameter->value();
        s.through = end->currentIndex() == 0;
        s.depth = depth->value();
        s.tipAngle = tip->value();
        s.cboreDiameter = cbD->value();
        s.cboreDepth = cbH->value();
        s.cskDiameter = ckD->value();
        s.cskAngle = ckA->value();
        s.threadPitch = pitch->value();
        s.threadDepth = thread->value();
        s.threadModeled = s.type == geom::HoleType::Tapped && modeled->isChecked();
        s.threadLeftHand = s.threadModeled && left->isChecked();
        const geom::IoResult r = geom::validateHole(s);
        if (!r.ok) {
            QMessageBox::warning(&dlg, title, QString::fromStdString(r.message));
            return;
        }
        spec = s;
        dlg.accept();
    });
    if (dlg.exec() != QDialog::Accepted) return false;
    f.hole = spec;
    f.reverse = reverse->isChecked();
    m_lastHole = spec;
    return true;
}

void MainWindow::holeCommand() {
    // Esquisse d'un perçage existant en cours de modification : même chose que « Terminer ».
    if (m_featEdit.part >= 0) {
        applyFeatureSketchEdit();
        return;
    }
    if (!m_sketching) {
        TopoDS_Face face;
        int part = -1;
        if (selectedFace(face, part) && part >= 0) {
            startSketchOnFace(false);
            if (m_sketching)
                QMessageBox::information(this, vt("Perçage"),
                    vt("Dessinez un cercle par trou (son centre donne la position ; cotez-le par rapport aux bords), "
                       "puis relancez « Perçage »."));
            return;
        }
        QMessageBox::information(this, vt("Perçage"),
            vt("Activez « Sélectionner des faces » (menu Sélection), cliquez la face plane à percer, puis lancez « Perçage » : "
               "une esquisse s'ouvre sur la face. Dessinez un cercle par trou, puis relancez « Perçage »."));
        return;
    }
    const bool hasTarget = m_sketchTarget >= 0 && m_sketchTarget < m_doc.count();
    if (!hasTarget) {
        QMessageBox::information(this, vt("Perçage"),
            vt("Le perçage s'applique à une pièce : commencez l'esquisse sur une face de la pièce "
               "(Esquisse > Nouvelle esquisse sur la face sélectionnée)."));
        return;
    }
    const geom::Drawing& drawing = m_canvas->drawing();
    const int n = int(geom::holeCenters(drawing).size());
    if (n == 0) {
        QMessageBox::information(this, vt("Perçage"),
            vt("Dessinez un cercle par trou : son centre donne la position (le diamètre dessiné n'a pas d'importance)."));
        return;
    }
    geom::Feature feature;
    feature.kind = geom::FeatureKind::Hole;
    feature.op = geom::FeatureOp::Cut;
    feature.sketch = drawing;
    feature.frame = m_sketchFrame;
    feature.sketchLabel = m_sketchLabel.toStdString();
    feature.hole = m_lastHole;
    TopoDS_Shape tool;
    for (;;) {
        if (!askHole(vt("Perçage"), feature, n)) return;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const geom::IoResult r = geom::featureSolid(feature, m_doc.part(m_sketchTarget).shape, tool);
        QApplication::restoreOverrideCursor();
        if (r.ok) break;
        showError(vt("Perçage"), QString::fromStdString(r.message));
    }
    applySketchSolid(tool, 2, vt("Esquisse"), std::move(feature));
}

} // namespace cao::ui
