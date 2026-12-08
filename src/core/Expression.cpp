#include "Expression.h"
#include "core/I18n.h"

#include <cmath>
#include <functional>

namespace cao::core {
namespace {

// Analyse descendante : expr := terme (± terme)* ; terme := unaire (× ÷ unaire)* ; unaire := ± unaire | primaire ;
// primaire := nombre [unité] | ( expr ) [unité].
class Parser {
public:
    Parser(const QString& t, bool units, const Variables* vars = nullptr, QStringList* used = nullptr)
        : m_t(t), m_units(units), m_vars(vars), m_used(used) {}

    std::optional<double> run(QString* error) {
        skip();
        if (m_pos >= m_t.size()) return fail(vt("valeur vide"), error);
        const std::optional<double> v = expr();
        if (!v) return fail(m_err, error);
        skip();
        if (m_pos < m_t.size()) return fail(vt("« %1 » inattendu").arg(m_t.mid(m_pos, 6)), error);
        if (!std::isfinite(*v)) return fail(vt("résultat infini"), error);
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
                if (std::abs(*r) < 1e-300) return err(vt("division par zéro"));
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
        if (m_pos >= m_t.size()) return err(vt("valeur manquante en fin de calcul"));
        std::optional<double> v;
        if (eat('(')) {
            v = expr();
            if (!v) return v;
            if (!eat(')')) return err(vt("parenthèse fermante manquante"));
        } else if (m_t[m_pos].isLetter() || m_t[m_pos] == '_') {
            return name();   // cote nommée : déjà en mm (ou en degrés), pas d'unité après
        } else {
            v = number();
            if (!v) return v;
        }
        return unit(*v);
    }

    std::optional<double> name() {
        const qsizetype start = m_pos;
        while (m_pos < m_t.size() && (m_t[m_pos].isLetterOrNumber() || m_t[m_pos] == '_')) ++m_pos;
        const QString n = m_t.mid(start, m_pos - start);
        const QString key = n.toLower();
        if (m_used && !m_used->contains(key)) m_used->append(key);
        if (m_vars) {
            const auto it = m_vars->constFind(key);
            if (it != m_vars->constEnd()) return *it;
            return err(vt("cote nommée « %1 » inconnue").arg(n));
        }
        return err(vt("« %1 » inattendu").arg(n.left(6)));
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
            return err(m_pos < m_t.size() ? vt("« %1 » inattendu").arg(m_t.mid(start, 6)) : vt("nombre attendu"));
        bool ok = false;
        const double d = digits.toDouble(&ok);
        if (!ok) return err(vt("nombre « %1 » illisible").arg(digits));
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
        else return err(m_units ? vt("unité « %1 » inconnue (mm, cm ou m)").arg(u) : vt("unité « %1 » inconnue").arg(u));
        m_pos = end;
        return v * f;
    }

    const QString m_t;
    const bool m_units;
    const Variables* m_vars = nullptr;
    QStringList* m_used = nullptr;
    qsizetype m_pos = 0;
    QString m_err;
};

} // namespace

std::optional<double> evaluateExpression(const QString& text, bool lengthUnits, QString* error) {
    return Parser(text, lengthUnits).run(error);
}

std::optional<double> evaluateExpression(const QString& text, bool lengthUnits, QString* error, const Variables* vars, QStringList* used) {
    static const Variables none;
    return Parser(text, lengthUnits, vars ? vars : &none, used).run(error);
}

bool usesVariables(const QString& text) {
    QStringList used;
    static const Variables none;
    Parser(text, true, &none, &used).run(nullptr);
    if (!used.isEmpty()) return true;
    Parser(text, false, &none, &used).run(nullptr);
    return !used.isEmpty();
}

bool isValidVariableName(const QString& name, QString* why) {
    auto no = [why](const QString& m) {
        if (why) *why = m;
        return false;
    };
    if (name.isEmpty()) return no(vt("nom vide"));
    if (!name[0].isLetter()) return no(vt("« %1 » : le nom doit commencer par une lettre").arg(name));
    for (const QChar c : name)
        if (!(c.isLetterOrNumber() || c == '_')) return no(vt("« %1 » : lettres, chiffres et _ seulement (pas d'espace)").arg(name));
    const QString l = name.toLower();
    if (l == QStringLiteral("mm") || l == QStringLiteral("cm") || l == QStringLiteral("m") || l == QStringLiteral("x") ||
        l == QStringLiteral("deg") || l == QStringLiteral("degre") || l == QStringLiteral("degres"))
        return no(vt("« %1 » est réservé (unité ou signe de multiplication)").arg(name));
    if (l.startsWith('x') && l.size() > 1 && l[1].isDigit()) return no(vt("« %1 » se lirait comme une multiplication").arg(name));
    return true;
}

bool resolveVariables(const QList<NamedExpression>& list, Variables& out, QString* error) {
    auto no = [error](const QString& m) {
        if (error) *error = m;
        return false;
    };
    out.clear();
    QHash<QString, int> index;
    for (int i = 0; i < list.size(); ++i) {
        QString why;
        if (!isValidVariableName(list[i].name, &why)) return no(why);
        const QString key = list[i].name.toLower();
        if (index.contains(key)) return no(vt("« %1 » est nommée deux fois").arg(list[i].name));
        index.insert(key, i);
    }
    // Calcul en profondeur avec repérage des boucles : 0 = à faire, 1 = en cours, 2 = fait.
    QList<int> state(list.size(), 0);
    std::function<bool(int, QStringList&)> eval = [&](int i, QStringList& chain) -> bool {
        if (state[i] == 2) return true;
        if (state[i] == 1) {
            chain << list[i].name;
            return no(vt("boucle entre cotes nommées : %1").arg(chain.join(QStringLiteral(" → "))));
        }
        state[i] = 1;
        chain << list[i].name;
        // Le calcul s'arrête au premier nom encore inconnu : on calcule cette cote, puis on recommence.
        std::optional<double> v;
        for (;;) {
            QStringList used;
            QString err;
            v = evaluateExpression(list[i].expression, true, &err, &out, &used);
            if (v) break;
            QString missing;
            for (const QString& u : used)
                if (!out.contains(u)) missing = u;
            if (missing.isEmpty()) return no(vt("« %1 » : %2").arg(list[i].name, err));
            const auto it = index.constFind(missing);
            if (it == index.constEnd()) return no(vt("« %1 » : cote nommée « %2 » inconnue").arg(list[i].name, missing));
            if (!eval(*it, chain)) return false;
        }
        out.insert(list[i].name.toLower(), *v);
        state[i] = 2;
        chain.removeLast();
        return true;
    };
    for (int i = 0; i < list.size(); ++i) {
        QStringList chain;
        if (!eval(i, chain)) return false;
    }
    return true;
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
