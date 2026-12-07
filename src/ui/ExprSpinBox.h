#pragma once
#include <QDoubleSpinBox>

namespace cao::ui {

// Champ numérique qui accepte un calcul : « 200 mm - 50 mm » puis Entrée affiche 150 mm (un second Entrée valide
// le dialogue). Unités mm, cm, m quand le champ est en millimètres ; virgule ou point décimal ; + − × ÷ et
// parenthèses. Un simple nombre se comporte comme dans un QDoubleSpinBox ordinaire.
class ExprSpinBox : public QDoubleSpinBox {
    Q_OBJECT
public:
    explicit ExprSpinBox(QWidget* parent = nullptr);

    QValidator::State validate(QString& input, int& pos) const override;
    double valueFromText(const QString& text) const override;

protected:
    void keyPressEvent(QKeyEvent* e) override;

private:
    QString core(const QString& text) const;   // texte sans préfixe ni suffixe
    bool isCalc(const QString& core) const;
    bool lengthField() const;
};

} // namespace cao::ui
