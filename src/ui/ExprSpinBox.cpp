#include "ExprSpinBox.h"

#include <algorithm>

#include <QKeyEvent>
#include <QLineEdit>
#include <QLocale>
#include <QToolTip>

#include "core/Expression.h"

namespace cao::ui {

ExprSpinBox::ExprSpinBox(QWidget* parent) : QDoubleSpinBox(parent) {
    setToolTip(QStringLiteral("Valeur ou calcul : ex. « 200 mm - 50 mm », « 12,5 × 4 », « 3 cm + 2 » puis Entrée."));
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
    const std::optional<double> v = core::evaluateExpression(c, lengthField());
    if (!v || *v < minimum() - 1e-9 || *v > maximum() + 1e-9) return QValidator::Intermediate;   // calcul en cours de saisie
    return QValidator::Acceptable;
}

double ExprSpinBox::valueFromText(const QString& text) const {
    const QString c = core(text);
    if (!isCalc(c)) return QDoubleSpinBox::valueFromText(text);
    const std::optional<double> v = core::evaluateExpression(c, lengthField());
    return v ? std::clamp(*v, minimum(), maximum()) : value();
}

void ExprSpinBox::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        const QString c = core(lineEdit()->text());
        if (isCalc(c)) {
            // Premier Entrée : le calcul est remplacé par son résultat, le dialogue reste ouvert pour vérifier.
            QString err;
            const std::optional<double> v = core::evaluateExpression(c, lengthField(), &err);
            if (!v) {
                QToolTip::showText(mapToGlobal(QPoint(0, height())), QStringLiteral("Calcul impossible : %1").arg(err), this);
            } else {
                if (*v < minimum() - 1e-9 || *v > maximum() + 1e-9)
                    QToolTip::showText(mapToGlobal(QPoint(0, height())),
                                       QStringLiteral("%1 hors limites (%2 à %3) : valeur ramenée dans les limites.")
                                           .arg(locale().toString(*v, 'f', decimals()), locale().toString(minimum(), 'f', decimals()),
                                                locale().toString(maximum(), 'f', decimals())), this);
                setValue(std::clamp(*v, minimum(), maximum()));
                selectAll();
            }
            e->accept();
            return;
        }
    }
    QDoubleSpinBox::keyPressEvent(e);
}

} // namespace cao::ui
