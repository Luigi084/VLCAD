#pragma once
#include <QDoubleSpinBox>

#include "core/Expression.h"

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
    QString textFromValue(double value) const override;

    // Cotes nommées (alpha 0.35) du document ouvert, communes à tous les champs : un calcul peut les citer
    // (« épaisseur * 2 »). nullptr : aucune.
    static void setVariables(const core::Variables* vars);
    static const core::Variables* variables();
    // Expression qui cite des cotes nommées, si la valeur actuelle en vient (le champ l'affiche à la place du
    // nombre) ; vide sinon (simple nombre ou calcul sans nom).
    QString expression() const;
    // Affiche et calcule une expression liée (fonction déjà liée à une cote nommée). Vide : rien.
    void setExpression(const QString& expr);

protected:
    void keyPressEvent(QKeyEvent* e) override;

private:
    QString core(const QString& text) const;   // texte sans préfixe ni suffixe
    bool isCalc(const QString& core) const;
    bool lengthField() const;
    void rememberExpression(const QString& core, double v) const;

    mutable QString m_expr;      // expression citant des cotes nommées
    mutable double m_exprValue = 0;
    static const core::Variables* s_vars;
};

} // namespace cao::ui
