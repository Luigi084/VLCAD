#include "MoveSnap.h"
#include "geom/Text.h"
#include "Contact.h"
#include "MeshIO.h"

#include <algorithm>
#include <cmath>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Ax1.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>

namespace cao::geom {

namespace {

constexpr double kAng = 1e-6;

double along(const gp_Pnt& p, const gp_Dir& d) { return p.X() * d.X() + p.Y() * d.Y() + p.Z() * d.Z(); }

struct PlaneAt { double at; int sign; };          // position le long de dir, sens de la normale (+1 / -1)
struct AxisAt { gp_Dir axis; double at; };        // axe de cylindre perpendiculaire à dir

void collect(const TopoDS_Shape& s, const gp_Dir& dir, std::vector<PlaneAt>& planes, std::vector<AxisAt>& axes) {
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face f = TopoDS::Face(ex.Current());
        if (isMeshFace(f)) continue;
        try {
            BRepAdaptor_Surface a(f, false);
            if (a.GetType() == GeomAbs_Plane) {
                const gp_Pln pl = a.Plane();
                gp_Dir n = pl.Axis().Direction();
                if (!pl.Direct()) n.Reverse();
                if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
                if (!n.IsParallel(dir, kAng)) continue;
                planes.push_back({along(pl.Location(), dir), n.Dot(dir) > 0 ? 1 : -1});
            } else if (a.GetType() == GeomAbs_Cylinder) {
                const gp_Ax1 ax = a.Cylinder().Axis();
                if (std::abs(ax.Direction().Dot(dir)) > kAng) continue;   // axe perpendiculaire au déplacement seulement
                const double at = along(ax.Location(), dir);
                bool dup = false;
                for (const auto& e : axes)
                    if (e.axis.IsParallel(ax.Direction(), kAng) && std::abs(e.at - at) < 1e-6) { dup = true; break; }
                if (!dup) axes.push_back({ax.Direction(), at});
            }
        } catch (const Standard_Failure&) {
        }
    }
}

bool centreAlong(const TopoDS_Shape& s, const gp_Dir& dir, double& c) {
    Bnd_Box b;
    BRepBndLib::Add(s, b);
    if (b.IsVoid()) return false;
    double x0, y0, z0, x1, y1, z1;
    b.Get(x0, y0, z0, x1, y1, z1);
    double lo = 1e300, hi = -1e300;
    for (int i = 0; i < 8; ++i) {
        const double v = along(gp_Pnt(i & 1 ? x1 : x0, i & 2 ? y1 : y0, i & 4 ? z1 : z0), dir);
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }
    c = 0.5 * (lo + hi);
    return true;
}

int priority(MoveSnapKind k) {
    switch (k) {
    case MoveSnapKind::Contact: return 0;
    case MoveSnapKind::FaceOnFace: return 1;
    case MoveSnapKind::Axis: return 2;
    case MoveSnapKind::FaceAligned: return 3;
    case MoveSnapKind::Centre: return 4;
    case MoveSnapKind::Start: return 5;
    default: return 9;
    }
}

} // namespace

void MoveSnapper::prepare(const TopoDS_Shape& moving, const std::vector<TopoDS_Shape>& obstacles, const gp_Dir& dir) {
    m_targets.clear();
    m_contactsSet = false;
    m_contactPlus = m_contactMinus = -1;
    m_targets.push_back({0.0, MoveSnapKind::Start, -1});

    std::vector<PlaneAt> mp;
    std::vector<AxisAt> ma;
    collect(moving, dir, mp, ma);
    double mc = 0;
    const bool hasCentre = centreAlong(moving, dir, mc);

    for (size_t i = 0; i < obstacles.size(); ++i) {
        std::vector<PlaneAt> op;
        std::vector<AxisAt> oa;
        collect(obstacles[i], dir, op, oa);
        for (const auto& a : mp)
            for (const auto& b : op)
                m_targets.push_back({b.at - a.at, a.sign != b.sign ? MoveSnapKind::FaceOnFace : MoveSnapKind::FaceAligned, int(i)});
        for (const auto& a : ma)
            for (const auto& b : oa)
                if (a.axis.IsParallel(b.axis, kAng)) m_targets.push_back({b.at - a.at, MoveSnapKind::Axis, int(i)});
        double oc = 0;
        if (hasCentre && centreAlong(obstacles[i], dir, oc)) m_targets.push_back({oc - mc, MoveSnapKind::Centre, int(i)});
    }

    // Tri par course, puis une seule accroche par position (la plus parlante).
    std::sort(m_targets.begin(), m_targets.end(), [](const MoveSnapTarget& a, const MoveSnapTarget& b) {
        if (std::abs(a.t - b.t) > 1e-6) return a.t < b.t;
        return priority(a.kind) < priority(b.kind);
    });
    std::vector<MoveSnapTarget> u;
    for (const auto& t : m_targets)
        if (u.empty() || std::abs(u.back().t - t.t) > 1e-6) u.push_back(t);
    m_targets.swap(u);
}

void MoveSnapper::setContacts(double plus, int plusObstacle, double minus, int minusObstacle) {
    m_contactPlus = plus;
    m_plusObstacle = plusObstacle;
    m_contactMinus = minus;
    m_minusObstacle = minusObstacle;
    m_contactsSet = true;
}

void MoveSnapper::computeContacts(const TopoDS_Shape& moving, const std::vector<TopoDS_Shape>& obstacles, const gp_Dir& dir,
                                  double& plus, int& plusObstacle, double& minus, int& minusObstacle) {
    plus = minus = -1;
    plusObstacle = minusObstacle = -1;
    if (obstacles.empty()) return;
    const ContactResult p = contactAlong(moving, obstacles, dir);
    if (p.hit) { plus = p.distance; plusObstacle = p.obstacle; }
    const ContactResult m = contactAlong(moving, obstacles, dir.Reversed());
    if (m.hit) { minus = m.distance; minusObstacle = m.obstacle; }
}

MoveSnapResult MoveSnapper::snap(double raw, double tolerance, double step) const {
    // Contact « collant » : au-delà du contact, la pièce reste en appui tant qu'on ne tire pas franchement plus loin.
    if (m_contactsSet) {
        if (m_contactPlus >= 0 && raw >= m_contactPlus - tolerance && raw <= m_contactPlus + 3 * tolerance)
            return {m_contactPlus, MoveSnapKind::Contact, m_plusObstacle};
        if (m_contactMinus >= 0 && raw <= -m_contactMinus + tolerance && raw >= -m_contactMinus - 3 * tolerance)
            return {-m_contactMinus, MoveSnapKind::Contact, m_minusObstacle};
    }
    // Accroche la plus proche dans le rayon d'attraction (à égalité, la plus parlante).
    const auto it = std::lower_bound(m_targets.begin(), m_targets.end(), raw - tolerance,
                                     [](const MoveSnapTarget& a, double v) { return a.t < v; });
    const MoveSnapTarget* best = nullptr;
    for (auto j = it; j != m_targets.end() && j->t <= raw + tolerance; ++j) {
        if (!best) { best = &*j; continue; }
        const double dj = std::abs(j->t - raw), db = std::abs(best->t - raw);
        if (dj < db - 1e-9 || (std::abs(dj - db) <= 1e-9 && priority(j->kind) < priority(best->kind))) best = &*j;
    }
    if (best) return {best->t, best->kind, best->obstacle};
    if (step > 0) return {std::round(raw / step) * step, MoveSnapKind::None, -1};
    return {raw, MoveSnapKind::None, -1};
}

double niceStep(double minStep) {
    if (!(minStep > 0)) return 0;
    const double p = std::pow(10.0, std::floor(std::log10(minStep)));
    for (double m : {1.0, 5.0, 10.0})
        if (m * p >= minStep - 1e-12) return m * p;
    return 10 * p;
}

const char* snapKindLabel(MoveSnapKind k) {
    switch (k) {
    case MoveSnapKind::Start: return GT_NOOP("position de départ");
    case MoveSnapKind::Contact: return GT_NOOP("contact");
    case MoveSnapKind::FaceOnFace: return GT_NOOP("appui face contre face");
    case MoveSnapKind::FaceAligned: return GT_NOOP("faces alignées");
    case MoveSnapKind::Axis: return GT_NOOP("axes alignés");
    case MoveSnapKind::Centre: return GT_NOOP("centres alignés");
    default: return "";
    }
}

} // namespace cao::geom
