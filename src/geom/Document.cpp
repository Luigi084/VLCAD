#include "Document.h"
#include <algorithm>
#include <set>
#include <BRep_Builder.hxx>

namespace cao::geom {

void Document::ensurePartIds() {
    unsigned next = 1;
    for (const Part& p : m_parts) next = std::max(next, p.id + 1);
    std::set<unsigned> seen;
    for (Part& p : m_parts) {
        if (p.id == 0 || !seen.insert(p.id).second) {   // sans identifiant, ou copie d'une autre pièce
            p.id = next++;
            seen.insert(p.id);
        }
    }
}

int Document::indexOfId(unsigned id) const {
    for (size_t i = 0; i < m_parts.size(); ++i)
        if (m_parts[i].id == id) return int(i);
    return -1;
}

std::vector<NamedShape> Document::namedShapes(const std::vector<int>& indices) const {
    std::vector<NamedShape> out;
    auto one = [&out, this](int i) {
        const Part& p = m_parts.at(static_cast<size_t>(i));
        out.push_back({p.name, p.shape, p.assembly, p.product});
    };
    if (indices.empty())
        for (int i = 0; i < count(); ++i) one(i);
    else
        for (int i : indices) one(i);
    return out;
}

int Document::add(std::string name, TopoDS_Shape shape) {
    Part p;
    p.name = std::move(name);
    p.shape = std::move(shape);
    m_parts.push_back(std::move(p));
    ensurePartIds();
    ++m_rev;
    return count() - 1;
}

void Document::remove(int index) {
    dropMatesOf(m_mates, m_parts.at(size_t(index)).id);
    m_parts.erase(m_parts.begin() + index);
    ++m_rev;
}

void Document::insert(int index, Part part) {
    if (index < 0 || index > count()) index = count();
    m_parts.insert(m_parts.begin() + index, std::move(part));
    ensurePartIds();
    ++m_rev;
}

int Document::addPatternCopies(const std::vector<int>& parts, const std::vector<gp_Trsf>& moves, const std::string& moveName) {
    auto exists = [this](const std::string& n) {
        return std::any_of(m_parts.begin(), m_parts.end(), [&](const Part& p) { return p.name == n; });
    };
    // Copies faites depuis l'état d'origine (indices valables tant qu'on ajoute à la fin).
    std::vector<Part> sources;
    for (int i : parts)
        if (i >= 0 && i < count()) sources.push_back(m_parts[size_t(i)]);
    int added = 0;
    std::vector<int> next(sources.size(), 2);   // « nom (2) », « nom (3) »… : premier numéro libre
    for (const gp_Trsf& t : moves) {
        for (size_t si = 0; si < sources.size(); ++si) {
            const Part& src = sources[si];
            Part q = src;
            q.id = 0;   // nouvel identifiant (les contraintes de l'original ne s'appliquent pas à la copie)
            // Copie d'une copie (« Patte (3) ») : numérotée comme l'original (« Patte (5) »), pas « Patte (3) (2) ».
            std::string base = src.name;
            if (const size_t open = base.rfind(" ("); open != std::string::npos && base.size() > open + 3 && base.back() == ')' &&
                std::all_of(base.begin() + long(open) + 2, base.end() - 1, [](char c) { return c >= '0' && c <= '9'; }))
                base.erase(open);
            std::string n;
            do n = base + " (" + std::to_string(next[si]++) + ")";
            while (exists(n));
            q.name = n;
            m_parts.push_back(std::move(q));
            ensurePartIds();
            Part& added_ = m_parts.back();
            if (added_.history.empty()) added_.shape = rigidMoved(added_.shape, t);
            else {
                int nm = 1;
                for (const Feature& f : added_.history)
                    if (f.kind == FeatureKind::Move) ++nm;
                appendRigidMove(added_.history, t, moveName + std::to_string(nm));
                added_.shape = rigidMoved(added_.shape, t);
            }
            ++added;
        }
    }
    ++m_rev;
    return added;
}

void Document::moveRigid(int index, const gp_Trsf& t, const std::string& moveName) {
    Part& p = m_parts.at(size_t(index));
    if (p.history.empty()) {
        p.shape = rigidMoved(p.shape, t);
    } else {
        appendRigidMove(p.history, t, moveName);
        p.shape = rigidMoved(p.shape, t);   // même résultat que le recalcul : le déplacement final s'applique à la forme
    }
    transformMateRefs(m_mates, p.id, t);
    ++m_rev;
}

void Document::clear() {
    m_parts.clear();
    m_planes.clear();
    m_axes.clear();
    m_points.clear();
    m_vars.clear();
    m_mates.clear();
    m_drawing = {};
    m_groups.clear();
    m_undo.clear();
    m_redo.clear();
    ++m_rev;
}

void Document::setParts(std::vector<Part> parts) {
    m_parts = std::move(parts);
    ensurePartIds();
    m_planes.clear();
    m_axes.clear();
    m_points.clear();
    m_vars.clear();
    m_mates.clear();
    m_drawing = {};
    m_groups.clear();
    m_undo.clear();
    m_redo.clear();
    ++m_rev;
}

TopoDS_Compound Document::asCompound(bool visibleOnly) const {
    BRep_Builder builder;
    TopoDS_Compound compound;
    builder.MakeCompound(compound);
    for (const Part& p : m_parts)
        if (!p.shape.IsNull() && (p.visible || !visibleOnly)) builder.Add(compound, p.shape);
    return compound;
}

void Document::checkpoint() {
    m_undo.push_back({m_parts, m_planes, m_axes, m_points, m_vars, m_mates, m_drawing, m_groups});
    if (m_undo.size() > kMaxHistory) m_undo.erase(m_undo.begin());
    m_redo.clear();
}

bool Document::undo() {
    if (m_undo.empty()) return false;
    m_redo.push_back({std::move(m_parts), std::move(m_planes), std::move(m_axes), std::move(m_points), std::move(m_vars), std::move(m_mates),
                         std::move(m_drawing), std::move(m_groups)});
    m_parts = std::move(m_undo.back().parts);
    m_planes = std::move(m_undo.back().planes);
    m_axes = std::move(m_undo.back().axes);
    m_points = std::move(m_undo.back().points);
    m_vars = std::move(m_undo.back().vars);
    m_mates = std::move(m_undo.back().mates);
    m_drawing = std::move(m_undo.back().drawing);
    m_groups = std::move(m_undo.back().groups);
    m_undo.pop_back();
    ++m_rev;
    return true;
}

bool Document::redo() {
    if (m_redo.empty()) return false;
    m_undo.push_back({std::move(m_parts), std::move(m_planes), std::move(m_axes), std::move(m_points), std::move(m_vars), std::move(m_mates),
                         std::move(m_drawing), std::move(m_groups)});
    m_parts = std::move(m_redo.back().parts);
    m_planes = std::move(m_redo.back().planes);
    m_axes = std::move(m_redo.back().axes);
    m_points = std::move(m_redo.back().points);
    m_vars = std::move(m_redo.back().vars);
    m_mates = std::move(m_redo.back().mates);
    m_drawing = std::move(m_redo.back().drawing);
    m_groups = std::move(m_redo.back().groups);
    m_redo.pop_back();
    ++m_rev;
    return true;
}

} // namespace cao::geom
