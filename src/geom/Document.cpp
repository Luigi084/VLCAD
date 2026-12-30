#include "Document.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include "Pattern.h"
#include "Text.h"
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
        out.push_back({p.name, p.shape, p.assembly, p.product, p.surfaces});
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
    const unsigned id = m_parts.at(size_t(index)).id;
    dropMatesOf(m_mates, id);
    m_parts.erase(m_parts.begin() + index);
    // Répétitions : une copie supprimée le reste (place vide) ; une pièce répétée supprimée laisse ses copies libres.
    for (size_t pi = 0; pi < m_patterns.size();) {
        ComponentPattern& p = m_patterns[pi];
        for (auto& row : p.copies)
            for (unsigned& c : row)
                if (c == id) c = 0;
        for (size_t si = 0; si < p.sources.size();) {
            if (p.sources[si] == id) {
                p.sources.erase(p.sources.begin() + long(si));
                for (auto& row : p.copies)
                    if (si < row.size()) row.erase(row.begin() + long(si));
            } else {
                ++si;
            }
        }
        if (p.sources.empty()) m_patterns.erase(m_patterns.begin() + long(pi));
        else ++pi;
    }
    ++m_rev;
}

// --- Répétitions paramétriques (bêta 0.16) ---

IoResult validatePattern(const ComponentPattern& p) {
    if (p.sources.empty()) return {false, tr("Aucune pièce à répéter.")};
    if (p.count < 2 || p.count > 500) return {false, tr("Nombre de positions : de 2 à 500 (original compris).")};
    if (!std::isfinite(p.step) || std::abs(p.step) < 1e-9)
        return {false, p.circular ? tr("Angle nul : les copies seraient toutes au même endroit.")
                                  : tr("Pas nul : les copies seraient toutes au même endroit.")};
    if (p.circular && std::abs(p.step) > 360 + 1e-9) return {false, tr("Angle : de -360 à 360°.")};
    if (std::sqrt(p.dx * p.dx + p.dy * p.dy + p.dz * p.dz) < 1e-12) return {false, tr("Direction nulle.")};
    return {true, {}};
}

std::vector<gp_Trsf> patternMoves(const ComponentPattern& p) {
    if (!validatePattern(p).ok) return {};
    const gp_Dir d(p.dx, p.dy, p.dz);
    return p.circular ? circularPatternTransforms(gp_Pnt(p.ox, p.oy, p.oz), d, p.count, p.step, p.equal)
                      : linearPatternTransforms(d, p.step, p.count, nullptr, 0, 1);
}

int Document::patternOfCopy(unsigned partId) const {
    if (partId == 0) return -1;
    for (size_t i = 0; i < m_patterns.size(); ++i)
        for (const auto& row : m_patterns[i].copies)
            if (std::find(row.begin(), row.end(), partId) != row.end()) return int(i);
    return -1;
}

int Document::patternOfSource(unsigned partId) const {
    for (size_t i = 0; i < m_patterns.size(); ++i)
        if (std::find(m_patterns[i].sources.begin(), m_patterns[i].sources.end(), partId) != m_patterns[i].sources.end()) return int(i);
    return -1;
}

std::vector<int> Document::takeFollowed(bool& all) {
    all = m_followedAll;
    m_followedAll = false;
    std::vector<int> r;
    r.swap(m_followed);
    std::sort(r.begin(), r.end());
    r.erase(std::unique(r.begin(), r.end()), r.end());
    return r;
}

void Document::followPart(int index) {
    if (m_syncing || m_patterns.empty() || index < 0 || index >= count()) return;
    const unsigned id = m_parts[size_t(index)].id;
    for (size_t i = 0; i < m_patterns.size(); ++i)
        if (std::find(m_patterns[i].sources.begin(), m_patterns[i].sources.end(), id) != m_patterns[i].sources.end()) syncPattern(i);
}

// Met les copies d'une répétition d'accord avec ses pièces répétées et ses réglages : positions ajoutées (copies
// créées), retirées (copies supprimées), copies existantes refaites à leur place (historique de l'original + un
// déplacement, matière, couleur, produit). Les copies sont fixes pour les contraintes d'assemblage : c'est la
// répétition qui les place.
void Document::syncPattern(size_t index) {
    if (index >= m_patterns.size()) return;
    m_syncing = true;
    ComponentPattern& p = m_patterns[index];
    const std::vector<gp_Trsf> moves = patternMoves(p);
    const size_t ns = p.sources.size();
    for (auto& row : p.copies) row.resize(ns, UINT_MAX);
    // Positions en trop : copies supprimées.
    std::vector<unsigned> drop;
    while (p.copies.size() > moves.size()) {
        for (unsigned c : p.copies.back())
            if (c != 0 && c != UINT_MAX) drop.push_back(c);
        p.copies.pop_back();
    }
    for (unsigned c : drop) {
        const int i = indexOfId(c);
        if (i < 0) continue;
        dropMatesOf(m_mates, c);
        m_parts.erase(m_parts.begin() + i);
        m_followedAll = true;
    }
    while (p.copies.size() < moves.size()) p.copies.emplace_back(ns, UINT_MAX);
    auto exists = [this](const std::string& n) {
        return std::any_of(m_parts.begin(), m_parts.end(), [&](const Part& q) { return q.name == n; });
    };
    const std::string moveName = tr("Répétition ");
    for (size_t si = 0; si < ns; ++si) {
        const int src = indexOfId(p.sources[si]);
        if (src < 0) continue;
        int next = 2;
        for (size_t k = 0; k < moves.size(); ++k) {
            unsigned& c = p.copies[k][si];
            if (c == 0) continue;   // copie supprimée : la place reste vide
            int ci = c == UINT_MAX ? -1 : indexOfId(c);
            if (c != UINT_MAX && ci < 0) { c = 0; continue; }
            const Part& s = m_parts[size_t(src)];
            Part q = s;
            if (ci < 0) {   // nouvelle copie
                std::string base = s.name, n;
                do n = base + " (" + std::to_string(next++) + ")";
                while (exists(n));
                q.name = n;
                q.id = 0;
                q.visible = s.visible;
            } else {
                const Part& old = m_parts[size_t(ci)];
                q.name = old.name;
                q.id = old.id;
                q.visible = old.visible;
                q.assembly = old.assembly;
                q.file = old.file;
                q.fileSig = old.fileSig;
                q.fileTime = old.fileTime;
            }
            q.fixed = true;
            if (!q.history.empty()) appendRigidMove(q.history, moves[k], moveName + std::to_string(int(k) + 2));
            q.shape = rigidMoved(s.shape, moves[k]);
            if (ci < 0) {
                m_parts.push_back(std::move(q));
                ensurePartIds();
                c = m_parts.back().id;
                m_followedAll = true;
            } else {
                m_parts[size_t(ci)] = std::move(q);
                m_followed.push_back(ci);
            }
        }
    }
    ++m_rev;
    m_syncing = false;
}

int Document::addPattern(ComponentPattern p) {
    if (!validatePattern(p).ok) return -1;
    for (unsigned s : p.sources)
        if (indexOfId(s) < 0) return -1;
    unsigned id = 1;
    for (const ComponentPattern& q : m_patterns) id = std::max(id, q.id + 1);
    p.id = id;
    p.copies.clear();
    if (p.name.empty()) p.name = (p.circular ? tr("Répétition circulaire ") : tr("Répétition linéaire ")) + std::to_string(id);
    const int before = count();
    m_patterns.push_back(std::move(p));
    syncPattern(m_patterns.size() - 1);
    return count() - before;
}

IoResult Document::updatePattern(int index, ComponentPattern p) {
    if (index < 0 || index >= int(m_patterns.size())) return {false, tr("Répétition introuvable.")};
    if (IoResult r = validatePattern(p); !r.ok) return r;
    ComponentPattern& cur = m_patterns[size_t(index)];
    // Colonnes des pièces répétées gardées / ajoutées / retirées (une pièce retirée laisse ses copies libres).
    std::vector<std::vector<unsigned>> copies(cur.copies.size(), std::vector<unsigned>(p.sources.size(), UINT_MAX));
    for (size_t si = 0; si < p.sources.size(); ++si) {
        if (indexOfId(p.sources[si]) < 0) return {false, tr("Pièce répétée introuvable.")};
        if (patternOfCopy(p.sources[si]) == index) return {false, tr("Une copie ne peut pas être répétée par sa propre répétition.")};
        const auto it = std::find(cur.sources.begin(), cur.sources.end(), p.sources[si]);
        if (it == cur.sources.end()) continue;
        const size_t old = size_t(it - cur.sources.begin());
        for (size_t k = 0; k < cur.copies.size(); ++k) copies[k][si] = old < cur.copies[k].size() ? cur.copies[k][old] : UINT_MAX;
    }
    p.id = cur.id;
    p.copies = std::move(copies);
    cur = std::move(p);
    syncPattern(size_t(index));
    return {true, {}};
}

void Document::removePattern(int index, bool removeCopies) {
    if (index < 0 || index >= int(m_patterns.size())) return;
    ComponentPattern p = m_patterns[size_t(index)];
    m_patterns.erase(m_patterns.begin() + index);
    for (const auto& row : p.copies)
        for (unsigned c : row) {
            const int i = indexOfId(c);
            if (i < 0) continue;
            if (removeCopies) {
                dropMatesOf(m_mates, c);
                m_parts.erase(m_parts.begin() + i);
            } else {
                m_parts[size_t(i)].fixed = false;   // pièce indépendante, libre pour les contraintes
            }
        }
    m_followedAll = true;
    ++m_rev;
}

void Document::setPatterns(std::vector<ComponentPattern> p) {
    m_patterns = std::move(p);
    for (size_t i = 0; i < m_patterns.size(); ++i) syncPattern(i);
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
    followPart(index);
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
    m_patterns.clear();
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
    m_patterns.clear();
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
    m_undo.push_back({m_parts, m_planes, m_axes, m_points, m_vars, m_mates, m_drawing, m_groups, m_patterns});
    if (m_undo.size() > kMaxHistory) m_undo.erase(m_undo.begin());
    m_redo.clear();
}

bool Document::undo() {
    if (m_undo.empty()) return false;
    m_redo.push_back({std::move(m_parts), std::move(m_planes), std::move(m_axes), std::move(m_points), std::move(m_vars), std::move(m_mates),
                         std::move(m_drawing), std::move(m_groups), std::move(m_patterns)});
    m_parts = std::move(m_undo.back().parts);
    m_planes = std::move(m_undo.back().planes);
    m_axes = std::move(m_undo.back().axes);
    m_points = std::move(m_undo.back().points);
    m_vars = std::move(m_undo.back().vars);
    m_mates = std::move(m_undo.back().mates);
    m_drawing = std::move(m_undo.back().drawing);
    m_groups = std::move(m_undo.back().groups);
    m_patterns = std::move(m_undo.back().patterns);
    m_undo.pop_back();
    ++m_rev;
    return true;
}

bool Document::redo() {
    if (m_redo.empty()) return false;
    m_undo.push_back({std::move(m_parts), std::move(m_planes), std::move(m_axes), std::move(m_points), std::move(m_vars), std::move(m_mates),
                         std::move(m_drawing), std::move(m_groups), std::move(m_patterns)});
    m_parts = std::move(m_redo.back().parts);
    m_planes = std::move(m_redo.back().planes);
    m_axes = std::move(m_redo.back().axes);
    m_points = std::move(m_redo.back().points);
    m_vars = std::move(m_redo.back().vars);
    m_mates = std::move(m_redo.back().mates);
    m_drawing = std::move(m_redo.back().drawing);
    m_groups = std::move(m_redo.back().groups);
    m_patterns = std::move(m_redo.back().patterns);
    m_redo.pop_back();
    ++m_rev;
    return true;
}

} // namespace cao::geom
