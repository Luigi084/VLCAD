#include "Expression.h"

#include <cmath>

namespace cao::core {
namespace {

// Analyse descendante : expr := terme (± terme)* ; terme := unaire (× ÷ unaire)* ; unaire := ± unaire | primaire ;
// primaire := nombre [unité] | ( expr ) [unité].
class Parser {
public:
    Parser(const QString& t, bool units) : m_t(t), m_units(units) {}

    std::optional<double> run(QString* error) {
        skip();
        if (m_pos >= m_t.size()) return fail(QStringLiteral("valeur vide"), error);
        const std::optional<double> v = expr();
        if (!v) return fail(m_err, error);
        skip();
        if (m_pos < m_t.size()) return fail(QStringLiteral("« %1 » inattendu").arg(m_t.mid(m_pos, 6)), error);
        if (!std::isfinite(*v)) return fail(QStringLiteral("résultat infini"), error);
        return v;
    }

private:
    static std::optional<double> fail(const QString& e, QString* error) {
        if (error) *error = e;
        return std::nullopt;
    }
    void skip() {
        while (m_pos < m_t.size() && m_t[m_pos].isSpace()) ++m_pos;
    }
    bool eat(QChar c) {
        skip();
        if (m_pos < m_t.size() && m_t[m_pos] == c) {
            ++m_pos;
            return true;
        }
        return false;
    }
    std::optional<double> err(const QString& e) {
        if (m_err.isEmpty()) m_err = e;
        return std::nullopt;
    }

    std::optional<double> expr() {
        std::optional<double> v = term();
        while (v) {
            skip();
            if (m_pos >= m_t.size()) break;
            const QChar c = m_t[m_pos];
            if (c == '+') {
                ++m_pos;
                const auto r = term();
                if (!r) return r;
                *v += *r;
            } else if (c == '-' || c == QChar(0x2212)) {
                ++m_pos;
                const auto r = term();
                if (!r) return r;
                *v -= *r;
            } else {
                break;
            }
        }
        return v;
    }

    std::optional<double> term() {
        std::optional<double> v = unary();
        while (v) {
            skip();
            if (m_pos >= m_t.size()) break;
            const QChar c = m_t[m_pos];
            const bool mul = c == '*' || c == QChar(0x00D7) || c == 'x' || c == 'X';
            const bool div = c == '/' || c == QChar(0x00F7);
            if (!mul && !div) break;
            ++m_pos;
            const auto r = unary();
            if (!r) return r;
            if (div) {
                if (std::abs(*r) < 1e-300) return err(QStringLiteral("division par zéro"));
                *v /= *r;
            } else {
                *v *= *r;
            }
        }
        return v;
    }

    std::optional<double> unary() {
        skip();
        if (eat('+')) return unary();
        if (m_pos < m_t.size() && (m_t[m_pos] == '-' || m_t[m_pos] == QChar(0x2212))) {
            ++m_pos;
            const auto v = unary();
            if (!v) return v;
            return -*v;
        }
        return primary();
    }

    std::optional<double> primary() {
        skip();
        if (m_pos >= m_t.size()) return err(QStringLiteral("valeur manquante en fin de calcul"));
        std::optional<double> v;
        if (eat('(')) {
            v = expr();
            if (!v) return v;
            if (!eat(')')) return err(QStringLiteral("parenthèse fermante manquante"));
        } else {
            v = number();
            if (!v) return v;
        }
        return unit(*v);
    }

    std::optional<double> number() {
        const qsizetype start = m_pos;
        QString digits;
        bool dot = false;
        while (m_pos < m_t.size()) {
            const QChar c = m_t[m_pos];
            if (c.isDigit()) {
                digits += c;
            } else if ((c == '.' || c == ',') && !dot) {
                dot = true;
                digits += '.';
            } else {
                break;
            }
            ++m_pos;
        }
        if (digits.isEmpty() || digits == QStringLiteral("."))
            return err(m_pos < m_t.size() ? QStringLiteral("« %1 » inattendu").arg(m_t.mid(start, 6)) : QStringLiteral("nombre attendu"));
        bool ok = false;
        const double d = digits.toDouble(&ok);
        if (!ok) return err(QStringLiteral("nombre « %1 » illisible").arg(digits));
        return d;
    }

    // Unité facultative après un nombre ou une parenthèse.
    std::optional<double> unit(double v) {
        skip();
        if (m_pos >= m_t.size()) return v;
        if (m_t[m_pos] == QChar(0x00B0)) {   // °
            ++m_pos;
            return v;
        }
        qsizetype end = m_pos;
        while (end < m_t.size() && m_t[end].isLetter() && m_t[end] != 'x' && m_t[end] != 'X') ++end;
        if (end == m_pos) return v;
        const QString u = m_t.mid(m_pos, end - m_pos).toLower();
        double f = 0;
        if (m_units && u == QStringLiteral("mm")) f = 1;
        else if (m_units && u == QStringLiteral("cm")) f = 10;
        else if (m_units && u == QStringLiteral("m")) f = 1000;
        else if (!m_units && (u == QStringLiteral("deg") || u == QStringLiteral("degre") || u == QStringLiteral("degres"))) f = 1;
        else return err(m_units ? QStringLiteral("unité « %1 » inconnue (mm, cm ou m)").arg(u) : QStringLiteral("unité « %1 » inconnue").arg(u));
        m_pos = end;
        return v * f;
    }

    const QString m_t;
    const bool m_units;
    qsizetype m_pos = 0;
    QString m_err;
};

} // namespace

std::optional<double> evaluateExpression(const QString& text, bool lengthUnits, QString* error) {
    return Parser(text, lengthUnits).run(error);
}

bool looksLikeExpression(const QString& text) {
    const QString t = text.trimmed();
    for (qsizetype i = 0; i < t.size(); ++i) {
        const QChar c = t[i];
        if (c == '+' || c == '*' || c == '/' || c == '(' || c == ')' || c == QChar(0x00D7) || c == QChar(0x00F7) || c.isLetter()) return true;
        if ((c == '-' || c == QChar(0x2212)) && i > 0) return true;
    }
    return false;
}

} // namespace cao::core
