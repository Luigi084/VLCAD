#include "geom/SketchClipboard.h"

#include <algorithm>
#include <map>
#include <set>

namespace cao::geom {

Drawing copyEntities(const Drawing& d, const std::vector<int>& selection) {
    Drawing clip;
    std::set<unsigned> ids;
    std::vector<int> sel = selection;
    std::sort(sel.begin(), sel.end());
    sel.erase(std::unique(sel.begin(), sel.end()), sel.end());
    for (int i : sel) {
        if (i < 0 || i >= static_cast<int>(d.entities.size())) continue;
        clip.entities.push_back(d.entities[static_cast<size_t>(i)]);
        if (d.entities[static_cast<size_t>(i)].id) ids.insert(d.entities[static_cast<size_t>(i)].id);
    }
    for (const SketchConstraint& c : d.constraints) {
        const bool in1 = ids.count(c.e1) > 0;
        const bool in2 = c.e2 == 0 || ids.count(c.e2) > 0;   // e2 = 0 : contrainte sur une seule entité
        const bool in3 = c.e3 == 0 || ids.count(c.e3) > 0;   // axe d'une symétrie
        if (in1 && in2 && in3) clip.constraints.push_back(c);
    }
    return clip;
}

std::vector<int> pasteEntities(Drawing& target, const Drawing& clip, double dx, double dy) {
    unsigned next = 0;
    for (const Entity2D& e : target.entities) next = std::max(next, e.id);
    std::map<unsigned, unsigned> remap;
    std::vector<int> added;
    Drawing moved = clip;
    translate(moved, dx, dy);
    for (Entity2D e : moved.entities) {
        const unsigned old = e.id;
        e.id = ++next;
        if (old) remap[old] = e.id;
        added.push_back(static_cast<int>(target.entities.size()));
        target.entities.push_back(std::move(e));
    }
    for (SketchConstraint c : clip.constraints) {
        const auto a = remap.find(c.e1);
        if (a == remap.end()) continue;
        c.e1 = a->second;
        if (c.e2) {
            const auto b = remap.find(c.e2);
            if (b == remap.end()) continue;
            c.e2 = b->second;
        }
        if (c.e3) {
            const auto x = remap.find(c.e3);
            if (x == remap.end()) continue;
            c.e3 = x->second;
        }
        target.constraints.push_back(c);
    }
    return added;
}

double pasteStep(double width) {
    width = std::max(width, 0.0);
    return width + std::max(0.1 * width, 5.0);
}

} // namespace cao::geom
