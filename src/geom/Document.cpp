#include "Document.h"
#include <BRep_Builder.hxx>

namespace cao::geom {

int Document::add(std::string name, TopoDS_Shape shape) {
    m_parts.push_back({std::move(name), std::move(shape), true, {}});
    ++m_rev;
    return count() - 1;
}

void Document::remove(int index) {
    m_parts.erase(m_parts.begin() + index);
    ++m_rev;
}

void Document::insert(int index, Part part) {
    if (index < 0 || index > count()) index = count();
    m_parts.insert(m_parts.begin() + index, std::move(part));
    ++m_rev;
}

void Document::clear() {
    m_parts.clear();
    m_planes.clear();
    m_axes.clear();
    m_points.clear();
    m_vars.clear();
    m_undo.clear();
    m_redo.clear();
    ++m_rev;
}

void Document::setParts(std::vector<Part> parts) {
    m_parts = std::move(parts);
    m_planes.clear();
    m_axes.clear();
    m_points.clear();
    m_vars.clear();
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
    m_undo.push_back({m_parts, m_planes, m_axes, m_points, m_vars});
    if (m_undo.size() > kMaxHistory) m_undo.erase(m_undo.begin());
    m_redo.clear();
}

bool Document::undo() {
    if (m_undo.empty()) return false;
    m_redo.push_back({std::move(m_parts), std::move(m_planes), std::move(m_axes), std::move(m_points), std::move(m_vars)});
    m_parts = std::move(m_undo.back().parts);
    m_planes = std::move(m_undo.back().planes);
    m_axes = std::move(m_undo.back().axes);
    m_points = std::move(m_undo.back().points);
    m_vars = std::move(m_undo.back().vars);
    m_undo.pop_back();
    ++m_rev;
    return true;
}

bool Document::redo() {
    if (m_redo.empty()) return false;
    m_undo.push_back({std::move(m_parts), std::move(m_planes), std::move(m_axes), std::move(m_points), std::move(m_vars)});
    m_parts = std::move(m_redo.back().parts);
    m_planes = std::move(m_redo.back().planes);
    m_axes = std::move(m_redo.back().axes);
    m_points = std::move(m_redo.back().points);
    m_vars = std::move(m_redo.back().vars);
    m_redo.pop_back();
    ++m_rev;
    return true;
}

} // namespace cao::geom
