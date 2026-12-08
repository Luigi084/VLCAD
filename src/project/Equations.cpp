#include "Equations.h"
#include "core/I18n.h"
#include "geom/SketchSolver.h"

#include <cmath>

namespace cao::project {

namespace {

bool fail(QString* error, const QString& m) {
    if (error) *error = m;
    return false;
}

// Cotes d'esquisse liées : valeur écrite puis esquisse résolue. Faux en cas d'échec.
bool applySketch(geom::Drawing& d, const core::Variables& table, const QString& feature, bool& changed, QString* error) {
    bool any = false;
    for (geom::SketchConstraint& c : d.constraints) {
        if (c.expr.empty() || !geom::isDimension(c.type)) continue;
        QString err;
        const bool angle = c.type == geom::ConstraintType::Angle;
        const std::optional<double> v = core::evaluateExpression(QString::fromStdString(c.expr), !angle, &err, &table);
        if (!v) return fail(error, vt("« %1 » : cote d'esquisse « %2 » : %3").arg(feature, QString::fromStdString(c.expr), err));
        if (!angle && *v <= 0) return fail(error, vt("« %1 » : la cote « %2 » vaut %3 mm (positive attendue).").arg(feature, QString::fromStdString(c.expr)).arg(*v));
        if (std::abs(c.value - *v) > 1e-12) {
            c.value = *v;
            any = true;
        }
    }
    if (!any) return true;
    changed = true;
    const geom::SolveResult r = geom::solveSketch(d);
    if (!r.ok)
        return fail(error, vt("« %1 » : l'esquisse ne peut pas prendre ces cotes (%2).").arg(feature, QString::fromStdString(r.message)));
    return true;
}

} // namespace

bool recomputeVariables(std::vector<geom::NamedValue>& vars, core::Variables& table, QString* error) {
    QList<core::NamedExpression> list;
    for (const geom::NamedValue& v : vars) list.append({QString::fromStdString(v.name), QString::fromStdString(v.expr)});
    if (!core::resolveVariables(list, table, error)) return false;
    for (geom::NamedValue& v : vars) v.value = table.value(QString::fromStdString(v.name).toLower());
    return true;
}

bool applyExpressions(std::vector<geom::Feature>& history, const core::Variables& table, bool* changed, QString* error) {
    bool any = false;
    for (geom::Feature& f : history) {
        const QString name = QString::fromStdString(f.name);
        for (const auto& [key, expr] : f.exprs) {
            QString err;
            if (int* count = geom::featureCount(f, key)) {
                const std::optional<double> v = core::evaluateExpression(QString::fromStdString(expr), false, &err, &table);
                if (!v) return fail(error, vt("« %1 » : %2").arg(name, err));
                const int n = int(std::lround(*v));
                if (n < 1 || n > 1000) return fail(error, vt("« %1 » : nombre « %2 » = %3 (1 à 1000 attendu).").arg(name, QString::fromStdString(expr)).arg(*v));
                if (*count != n) {
                    *count = n;
                    any = true;
                }
                continue;
            }
            bool found = false;
            for (geom::FeatureParam& p : geom::featureParams(f)) {
                if (key != p.key) continue;
                found = true;
                const std::optional<double> v = core::evaluateExpression(QString::fromStdString(expr), !p.angle, &err, &table);
                if (!v) return fail(error, vt("« %1 » : %2").arg(name, err));
                if (std::abs(*p.value - *v) > 1e-12) {
                    *p.value = *v;
                    any = true;
                }
            }
            (void)found;   // paramètre devenu sans objet (2e direction retirée…) : expression ignorée
        }
        if (!applySketch(f.sketch, table, name, any, error)) return false;
        if (f.kind == geom::FeatureKind::Sweep && !applySketch(f.path, table, name, any, error)) return false;
    }
    if (changed) *changed = any;
    return true;
}

QStringList featuresUsing(const std::vector<geom::Feature>& history, const QString& name) {
    const QString key = name.toLower();
    QStringList out;
    auto cites = [&key](const std::string& expr) {
        QStringList used;
        core::evaluateExpression(QString::fromStdString(expr), true, nullptr, nullptr, &used);
        // Le calcul s'arrête au premier nom inconnu : on teste aussi la présence du nom comme mot.
        if (used.contains(key)) return true;
        const QString e = QString::fromStdString(expr).toLower();
        qsizetype i = e.indexOf(key);
        while (i >= 0) {
            const bool before = i == 0 || !(e[i - 1].isLetterOrNumber() || e[i - 1] == '_');
            const qsizetype j = i + key.size();
            const bool after = j >= e.size() || !(e[j].isLetterOrNumber() || e[j] == '_');
            if (before && after) return true;
            i = e.indexOf(key, i + 1);
        }
        return false;
    };
    for (const geom::Feature& f : history) {
        bool uses = false;
        for (const auto& kv : f.exprs) uses = uses || cites(kv.second);
        for (const geom::SketchConstraint& c : f.sketch.constraints) uses = uses || (!c.expr.empty() && cites(c.expr));
        for (const geom::SketchConstraint& c : f.path.constraints) uses = uses || (!c.expr.empty() && cites(c.expr));
        if (uses) out << QString::fromStdString(f.name);
    }
    return out;
}

} // namespace cao::project
