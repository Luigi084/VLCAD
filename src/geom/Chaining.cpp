#include "Chaining.h"

#include <cmath>

namespace cao::geom {

namespace {

double dist(const Vec2& a, const Vec2& b) { return std::hypot(a.x - b.x, a.y - b.y); }

void addBulgeSegment(const Vec2& p, const Vec2& q, double bulge, std::vector<Piece>& out) {
    const double d = dist(p, q);
    if (d < 1e-9) return;
    Piece pc;
    pc.p = p;
    pc.q = q;
    if (std::fabs(bulge) > 1e-12) {
        const double dx = q.x - p.x, dy = q.y - p.y;
        const double sagitta = bulge * d / 2.0;
        const Vec2 rightNormal{dy / d, -dx / d};
        pc.arc = true;
        pc.m = {(p.x + q.x) / 2.0 + rightNormal.x * sagitta, (p.y + q.y) / 2.0 + rightNormal.y * sagitta};
    }
    out.push_back(pc);
}

void reverse(Piece& pc) { std::swap(pc.p, pc.q); }

} // namespace

std::vector<Piece> piecesFromDrawing(const Drawing& d, std::vector<Entity2D>& circles) {
    std::vector<Piece> out;
    for (const Entity2D& e : d.entities) {
        switch (e.kind) {
        case EntityKind::Line:
            addBulgeSegment(e.a, e.b, 0.0, out);
            break;
        case EntityKind::Circle:
            if (e.radius > 1e-9) circles.push_back(e);
            break;
        case EntityKind::Arc: {
            if (e.radius <= 1e-9) break;
            double sweep = normalizeDeg(e.endDeg - e.startDeg);
            if (sweep <= 1e-9) sweep = 360.0;
            if (sweep >= 360.0 - 1e-6) {
                Entity2D c = e;
                c.kind = EntityKind::Circle;
                circles.push_back(c);
                break;
            }
            Piece pc;
            pc.arc = true;
            pc.p = arcPoint(e, e.startDeg);
            pc.m = arcPoint(e, e.startDeg + sweep / 2.0);
            pc.q = arcPoint(e, e.startDeg + sweep);
            out.push_back(pc);
            break;
        }
        case EntityKind::Polyline: {
            const size_t n = e.points.size();
            if (n < 2) break;
            const size_t segs = e.closed ? n : n - 1;
            for (size_t i = 0; i < segs; ++i) {
                const double b = i < e.bulges.size() ? e.bulges[i] : 0.0;
                addBulgeSegment(e.points[i], e.points[(i + 1) % n], b, out);
            }
            break;
        }
        }
    }
    return out;
}

std::vector<Chain> chainPieces(std::vector<Piece> pieces, double tol) {
    std::vector<Chain> chains;
    std::vector<char> used(pieces.size(), 0);

    for (size_t i = 0; i < pieces.size(); ++i) {
        if (used[i]) continue;
        used[i] = 1;
        Chain chain;
        chain.pieces.push_back(pieces[i]);
        const Vec2 head = pieces[i].p;
        Vec2 tail = pieces[i].q;

        while (dist(head, tail) > tol) {
            size_t best = pieces.size();
            bool bestReversed = false;
            double bestDist = tol;
            for (size_t j = 0; j < pieces.size(); ++j) {
                if (used[j]) continue;
                const double dp = dist(pieces[j].p, tail);
                const double dq = dist(pieces[j].q, tail);
                if (dp <= bestDist) { best = j; bestReversed = false; bestDist = dp; }
                if (dq < bestDist || (dq <= bestDist && best == pieces.size())) { best = j; bestReversed = true; bestDist = dq; }
            }
            if (best == pieces.size()) break;
            used[best] = 1;
            Piece next = pieces[best];
            if (bestReversed) reverse(next);
            next.p = tail;                 // accrochage exact
            chain.pieces.push_back(next);
            tail = next.q;
        }

        if (dist(head, tail) <= tol) {
            chain.pieces.back().q = head;  // fermeture exacte
            chain.closed = true;
        }
        chains.push_back(std::move(chain));
    }
    return chains;
}

} // namespace cao::geom
