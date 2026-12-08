#include "ExprSpinBox.h"
#include "core/I18n.h"

#include <algorithm>
#include <cmath>

#include <QKeyEvent>
#include <QLineEdit>
#include <QLocale>
#include <QToolTip>

#include "core/Expression.h"

namespace cao::ui {

const core::Variables* ExprSpinBox::s_vars = nullptr;

ExprSpinBox::ExprSpinBox(QWidget* parent) : QDoubleSpinBox(parent) {
    setToolTip(vt("Valeur ou calcul : ex. « 200 mm - 50 mm », « 12,5 × 4 », « 3 cm + 2 » puis Entrée."));
}

void ExprSpinBox::setVariables(const core::Variables* vars) { s_vars = vars; }
const core::Variables* ExprSpinBox::variables() { return s_vars; }

void ExprSpinBox::rememberExpression(const QString& c, double v) const {
    if (core::usesVariables(c)) {
        m_expr = c;
        const double k = std::pow(10.0, decimals());
        m_exprValue = std::round(v * k) / k;   // valeur telle que le champ la garde (arrondie à ses décimales)
    } else {
        m_expr.clear();
    }
}

QString ExprSpinBox::expression() const {
    if (m_expr.isEmpty() || std::abs(value() - m_exprValue) > 1e-9) return {};
    return m_expr;
}

void ExprSpinBox::setExpression(const QString& expr) {
    if (expr.trimmed().isEmpty()) return;
    const std::optional<double> v = core::evaluateExpression(expr, lengthField(), nullptr, s_vars);
    if (!v) return;
    rememberExpression(expr.trimmed(), std::clamp(*v, minimum(), maximum()));
    if (m_expr.isEmpty()) return;
    setValue(m_exprValue);
    lineEdit()->setText(prefix() + m_expr + suffix());   // le texte peut déjà avoir été produit avant l'expression
    setToolTip(vt("Lié à une cote nommée : %1 = %2").arg(m_expr, locale().toString(m_exprValue, 'f', decimals())));
}

QString ExprSpinBox::textFromValue(double v) const {
    if (!m_expr.isEmpty() && std::abs(v - m_exprValue) <= 1e-9) return m_expr;
    return QDoubleSpinBox::textFromValue(v);
}

bool ExprSpinBox::lengthField() const {
    return suffix().trimmed() == QStringLiteral("mm");
}

QString ExprSpinBox::core(const QString& text) const {
    QString t = text;
    if (!prefix().isEmpty() && t.startsWith(prefix())) t = t.mid(prefix().size());
    const QString suf = suffix().trimmed();
    QString trimmed = t.trimmed();
    if (!suf.isEmpty() && trimmed.endsWith(suf)) {
        trimmed.chop(suf.size());
        // « 200 mm - 50 mm » : le dernier « mm » est le suffixe du champ ; sans lui, 50 reste en mm par défaut.
    }
    return trimmed.trimmed();
}

bool ExprSpinBox::isCalc(const QString& c) const {
    if (core::looksLikeExpression(c)) return true;
    // Point décimal alors que la langue attend une virgule (ou l'inverse) : lu par le calcul, pas refusé.
    const QChar other = locale().decimalPoint() == QStringLiteral(",") ? QChar('.') : QChar(',');
    return c.contains(other);
}

QValidator::State ExprSpinBox::validate(QString& input, int& pos) const {
    const QString c = core(input);
    if (!isCalc(c)) return QDoubleSpinBox::validate(input, pos);
    for (const QChar ch : c)
        if (!(ch.isDigit() || ch.isSpace() || ch.isLetter() || QStringLiteral(".,+-*/()").contains(ch) || ch == QChar(0x00D7) ||
              ch == QChar(0x00F7) || ch == QChar(0x2212) || ch == QChar(0x00B0)))
            return QValidator::Invalid;
    const std::optional<double> v = core::evaluateExpression(c, lengthField(), nullptr, s_vars);
    if (!v || *v < minimum() - 1e-9 || *v > maximum() + 1e-9) return QValidator::Intermediate;   // calcul en cours de saisie
    return QValidator::Acceptable;
}

double ExprSpinBox::valueFromText(const QString& text) const {
    const QString c = core(text);
    if (!isCalc(c)) {
        m_expr.clear();
        return QDoubleSpinBox::valueFromText(text);
    }
    const std::optional<double> v = core::evaluateExpression(c, lengthField(), nullptr, s_vars);
    if (!v) return value();
    const double r = std::clamp(*v, minimum(), maximum());
    rememberExpression(c, r);
    return r;
}

void ExprSpinBox::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        const QString c = core(lineEdit()->text());
        if (isCalc(c)) {
            // Premier Entrée : le calcul est remplacé par son résultat, le dialogue reste ouvert pour vérifier.
            QString err;
            const std::optional<double> v = core::evaluateExpression(c, lengthField(), &err, s_vars);
            if (!v) {
                QToolTip::showText(mapToGlobal(QPoint(0, height())), vt("Calcul impossible : %1").arg(err), this);
            } else {
                if (*v < minimum() - 1e-9 || *v > maximum() + 1e-9)
                    QToolTip::showText(mapToGlobal(QPoint(0, height())),
                                       vt("%1 hors limites (%2 à %3) : valeur ramenée dans les limites.")
                                           .arg(locale().toString(*v, 'f', decimals()), locale().toString(minimum(), 'f', decimals()),
                                                locale().toString(maximum(), 'f', decimals())), this);
                const double r = std::clamp(*v, minimum(), maximum());
                rememberExpression(c, r);   // cote nommée : le champ garde l'expression (liée), sinon le résultat
                setValue(r);
                if (!m_expr.isEmpty()) {
                    lineEdit()->setText(prefix() + m_expr + suffix());
                    QToolTip::showText(mapToGlobal(QPoint(0, height())),
                                       vt("Lié à une cote nommée : %1 = %2").arg(m_expr, locale().toString(r, 'f', decimals())), this);
                }
                selectAll();
            }
            e->accept();
            return;
        }
    }
    QDoubleSpinBox::keyPressEvent(e);
}

} // namespace cao::ui
