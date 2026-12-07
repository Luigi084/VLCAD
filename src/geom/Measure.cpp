#include "Measure.h"
#include "geom/Text.h"
#include "NumFormat.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepGProp.hxx>
#include <BRepLProp_CLProps.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRepTools.hxx>
#include <BRep_Tool.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <GProp_GProps.hxx>
#include <GeomAPI_ProjectPointOnSurf.hxx>
#include <Geom_Surface.hxx>
#include <Standard_Failure.hxx>
#include <string>
#include <TopLoc_Location.hxx>
#include <Poly_Triangulation.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gp_Circ.hxx>
#include <gp_Cone.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Elips.hxx>
#include <gp_Lin.hxx>
#include <gp_Pln.hxx>
#include <gp_Sphere.hxx>
#include <gp_Torus.hxx>

namespace cao::geom {

namespace {

constexpr double kPi = 3.14159265358979323846;
double deg(double rad) { return rad * 180.0 / kPi; }

void add(MeasureResult& r, const std::string& label, double v, MeasureKind k) {
    r.items.push_back({label, v, k, {}});
}
void info(MeasureResult& r, const std::string& label, const std::string& text) {
    r.items.push_back({label, 0, MeasureKind::Info, text});
}
std::string fmt(double v, int dec = 3) { return fixedNumber(v, dec); }
std::string vecText(const gp_XYZ& v, int dec = 3) {
    return fmt(v.X(), dec) + " ; " + fmt(v.Y(), dec) + " ; " + fmt(v.Z(), dec);
}

// Géométrie simple utile aux mesures entre deux éléments.
struct Simple {
    enum class T { Other, Point, Line, Circle, Plane, Cylinder } t = T::Other;
    gp_Pnt p;      // Point ; Circle : centre ; Plane / Line / Cylinder : point de référence
    gp_Dir d;      // Line : direction ; Circle / Cylinder : axe ; Plane : normale (extérieure)
    double r = 0;
};

Simple simpleOf(const TopoDS_Shape& s) {
    Simple g;
    if (s.IsNull()) return g;
    if (s.ShapeType() == TopAbs_VERTEX) {
        g.t = Simple::T::Point;
        g.p = BRep_Tool::Pnt(TopoDS::Vertex(s));
    } else if (s.ShapeType() == TopAbs_EDGE) {
        BRepAdaptor_Curve c(TopoDS::Edge(s));
        if (c.GetType() == GeomAbs_Line) {
            g.t = Simple::T::Line;
            g.p = c.Value(c.FirstParameter());
            g.d = c.Line().Direction();
        } else if (c.GetType() == GeomAbs_Circle) {
            g.t = Simple::T::Circle;
            g.p = c.Circle().Location();
            g.d = c.Circle().Axis().Direction();
            g.r = c.Circle().Radius();
        }
    } else if (s.ShapeType() == TopAbs_FACE) {
        const TopoDS_Face f = TopoDS::Face(s);
        BRepAdaptor_Surface su(f, true);
        if (su.GetType() == GeomAbs_Plane) {
            g.t = Simple::T::Plane;
            g.p = su.Plane().Location();
            g.d = su.Plane().Axis().Direction();
            if (f.Orientation() == TopAbs_REVERSED) g.d.Reverse();
        } else if (su.GetType() == GeomAbs_Cylinder) {
            g.t = Simple::T::Cylinder;
            g.p = su.Cylinder().Location();
            g.d = su.Cylinder().Axis().Direction();
            g.r = su.Cylinder().Radius();
        }
    }
    return g;
}

void curvatureItems(MeasureResult& r, const BRepAdaptor_Surface& s, double u, double v) {
    BRepLProp_SLProps props(s, u, v, 2, 1e-7);
    if (!props.IsCurvatureDefined()) return;
    const double kmin = std::abs(props.MinCurvature()), kmax = std::abs(props.MaxCurvature());
    const double big = std::max(kmin, kmax), small = std::min(kmin, kmax);
    if (big < 1e-9) {
        info(r, tr("Courbure au point"), tr("nulle (zone plane)"));
        return;
    }
    add(r, tr("Rayon de courbure mini au point"), 1.0 / big, MeasureKind::Curvature);
    if (small > 1e-9) add(r, tr("Rayon de courbure maxi au point"), 1.0 / small, MeasureKind::Curvature);
    else info(r, tr("Rayon de courbure maxi au point"), tr("infini (droite)"));
}

void measureEdge(const TopoDS_Edge& e, const std::optional<gp_Pnt>& pick, MeasureResult& r) {
    BRepAdaptor_Curve c(e);
    const double f = c.FirstParameter(), l = c.LastParameter();
    const double len = GCPnts_AbscissaPoint::Length(c);
    switch (c.GetType()) {
    case GeomAbs_Line: {
        r.title = tr("Arête droite");
        add(r, tr("Longueur"), len, MeasureKind::Length);
        const gp_Pnt a = c.Value(f), b = c.Value(l);
        info(r, tr("Composantes ΔX ; ΔY ; ΔZ"), vecText(b.XYZ() - a.XYZ()));
        r.annotation.type = MeasureAnnotation::Type::Length;
        r.annotation.p1 = a;
        r.annotation.p2 = b;
        r.annotation.value = len;
        break;
    }
    case GeomAbs_Circle: {
        const gp_Circ ci = c.Circle();
        const double span = l - f;
        const bool full = std::abs(span - 2 * kPi) < 1e-6;
        r.title = full ? tr("Cercle") : tr("Arc de cercle");
        add(r, tr("Diamètre"), 2 * ci.Radius(), MeasureKind::Diameter);
        add(r, tr("Rayon"), ci.Radius(), MeasureKind::Radius);
        if (!full) add(r, tr("Angle de l'arc"), deg(span), MeasureKind::Angle);
        add(r, tr("Longueur"), len, MeasureKind::Length);
        info(r, tr("Centre"), vecText(ci.Location().XYZ()));
        r.annotation.type = MeasureAnnotation::Type::Diameter;
        r.annotation.center = ci.Location();
        r.annotation.p1 = c.Value(0.5 * (f + l));
        r.annotation.normal = ci.Axis().Direction();
        r.annotation.value = 2 * ci.Radius();
        break;
    }
    case GeomAbs_Ellipse: {
        const gp_Elips el = c.Ellipse();
        r.title = tr("Arête elliptique");
        add(r, tr("Grand rayon"), el.MajorRadius(), MeasureKind::Radius);
        add(r, tr("Petit rayon"), el.MinorRadius(), MeasureKind::Radius);
        add(r, tr("Longueur"), len, MeasureKind::Length);
        break;
    }
    default: {
        r.title = tr("Arête courbe");
        add(r, tr("Longueur"), len, MeasureKind::Length);
        double u = 0.5 * (f + l);
        if (pick) {   // paramètre le plus proche du point cliqué (échantillonnage)
            double best = 1e300;
            for (int i = 0; i <= 200; ++i) {
                const double t = f + (l - f) * i / 200.0;
                const double d = c.Value(t).SquareDistance(*pick);
                if (d < best) { best = d; u = t; }
            }
        }
        BRepLProp_CLProps props(c, u, 2, 1e-7);
        if (props.IsTangentDefined()) {
            const double k = props.Curvature();
            if (k > 1e-9) add(r, tr("Rayon de courbure au point"), 1.0 / k, MeasureKind::Curvature);
            else info(r, tr("Courbure au point"), tr("nulle"));
        }
        break;
    }
    }
}

// Face sans surface exacte (maillage importé : STL, OBJ, 3MF) : aire et nombre de triangles.
bool measureMeshFace(const TopoDS_Face& face, MeasureResult& r) {
    TopLoc_Location loc;
    if (!BRep_Tool::Surface(face, loc).IsNull()) return false;
    const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);
    r.title = tr("Maillage (triangles)");
    if (tri.IsNull()) return true;
    const gp_Trsf t = loc.Transformation();
    double area = 0;
    for (int i = 1; i <= tri->NbTriangles(); ++i) {
        int a = 0, b = 0, c = 0;
        tri->Triangle(i).Get(a, b, c);
        const gp_XYZ pa = tri->Node(a).Transformed(t).XYZ(), pb = tri->Node(b).Transformed(t).XYZ(),
                     pc = tri->Node(c).Transformed(t).XYZ();
        area += 0.5 * (pb - pa).Crossed(pc - pa).Modulus();
    }
    add(r, tr("Aire"), area, MeasureKind::Area);
    info(r, tr("Triangles"), std::to_string(tri->NbTriangles()));
    info(r, tr("Remarque"), tr("maillage sans géométrie exacte : diamètres et rayons non mesurables"));
    return true;
}

bool isMeshFace(const TopoDS_Shape& s) {
    if (s.IsNull()) return false;
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) {
        TopLoc_Location loc;
        if (BRep_Tool::Surface(TopoDS::Face(ex.Current()), loc).IsNull()) return true;
    }
    return false;
}

void measureFace(const TopoDS_Face& face, const std::optional<gp_Pnt>& pick, MeasureResult& r) {
    if (measureMeshFace(face, r)) return;
    BRepAdaptor_Surface s(face, true);
    GProp_GProps gp;
    BRepGProp::SurfaceProperties(face, gp);
    double u0, u1, v0, v1;
    BRepTools::UVBounds(face, u0, u1, v0, v1);
    double u = 0.5 * (u0 + u1), v = 0.5 * (v0 + v1);
    if (pick) {
        GeomAPI_ProjectPointOnSurf proj(*pick, BRep_Tool::Surface(face));
        if (proj.IsDone() && proj.NbPoints() > 0) proj.LowerDistanceParameters(u, v);
    }
    switch (s.GetType()) {
    case GeomAbs_Plane: {
        r.title = tr("Face plane");
        add(r, tr("Aire"), gp.Mass(), MeasureKind::Area);
        gp_Dir n = s.Plane().Axis().Direction();
        if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
        info(r, tr("Normale"), vecText(n.XYZ(), 4));
        break;
    }
    case GeomAbs_Cylinder: {
        const gp_Cylinder cy = s.Cylinder();
        r.title = tr("Face cylindrique");
        add(r, tr("Diamètre"), 2 * cy.Radius(), MeasureKind::Diameter);
        add(r, tr("Rayon"), cy.Radius(), MeasureKind::Radius);
        add(r, tr("Aire"), gp.Mass(), MeasureKind::Area);
        info(r, tr("Axe (direction)"), vecText(cy.Axis().Direction().XYZ(), 4));
        const gp_Pnt p = s.Value(u, v);
        const gp_Vec ax(cy.Axis().Direction());
        const gp_Pnt c = cy.Location().Translated(ax * gp_Vec(cy.Location(), p).Dot(ax));
        r.annotation.type = MeasureAnnotation::Type::Diameter;
        r.annotation.center = c;
        r.annotation.p1 = p;
        r.annotation.normal = cy.Axis().Direction();
        r.annotation.value = 2 * cy.Radius();
        break;
    }
    case GeomAbs_Cone: {
        const gp_Cone co = s.Cone();
        r.title = tr("Face conique");
        add(r, tr("Angle au sommet"), deg(2 * co.SemiAngle()), MeasureKind::Angle);
        add(r, tr("Aire"), gp.Mass(), MeasureKind::Area);
        break;
    }
    case GeomAbs_Sphere: {
        const gp_Sphere sp = s.Sphere();
        r.title = tr("Face sphérique");
        add(r, tr("Diamètre"), 2 * sp.Radius(), MeasureKind::Diameter);
        add(r, tr("Rayon"), sp.Radius(), MeasureKind::Radius);
        add(r, tr("Aire"), gp.Mass(), MeasureKind::Area);
        info(r, tr("Centre"), vecText(sp.Location().XYZ()));
        break;
    }
    case GeomAbs_Torus: {
        const gp_Torus to = s.Torus();
        r.title = tr("Face torique (congé)");
        add(r, tr("Rayon du congé (petit rayon)"), to.MinorRadius(), MeasureKind::Radius);
        add(r, tr("Grand rayon"), to.MajorRadius(), MeasureKind::Radius);
        add(r, tr("Aire"), gp.Mass(), MeasureKind::Area);
        break;
    }
    default:
        r.title = tr("Surface gauche");
        add(r, tr("Aire"), gp.Mass(), MeasureKind::Area);
        curvatureItems(r, s, u, v);
        break;
    }
}

} // namespace

const MeasureItem* MeasureResult::find(MeasureKind kind) const {
    for (const auto& i : items)
        if (i.kind == kind) return &i;
    return nullptr;
}

MeasureResult measurePoints(const gp_Pnt& a, const gp_Pnt& b, const std::string& kindA, const std::string& kindB) {
    MeasureResult r;
    r.title = tr("Distance entre 2 points");
    const double d = a.Distance(b);
    add(r, tr("Distance"), d, MeasureKind::Distance);
    info(r, tr("Distance en cm"), fmt(d / 10.0, 4) + " cm");
    add(r, "ΔX", std::abs(b.X() - a.X()), MeasureKind::Distance);
    add(r, "ΔY", std::abs(b.Y() - a.Y()), MeasureKind::Distance);
    add(r, "ΔZ", std::abs(b.Z() - a.Z()), MeasureKind::Distance);
    info(r, trf("Point A (%1)", {kindA}), vecText(a.XYZ()));
    info(r, trf("Point B (%1)", {kindB}), vecText(b.XYZ()));
    if (d > 1e-9) {
        r.annotation.type = MeasureAnnotation::Type::Length;
        r.annotation.p1 = a;
        r.annotation.p2 = b;
        r.annotation.value = d;
    }
    return r;
}

std::string formatValue(const MeasureItem& i) {
    switch (i.kind) {
    case MeasureKind::Info: return i.text;
    case MeasureKind::Angle: return fmt(i.value, 3) + " °";
    case MeasureKind::Area: return fmt(i.value, 3) + " mm²";
    case MeasureKind::Volume: return fmt(i.value, 3) + " mm³";
    case MeasureKind::Diameter: return "Ø " + fmt(i.value, 3) + " mm";
    case MeasureKind::Radius: return "R " + fmt(i.value, 3) + " mm";
    case MeasureKind::Curvature: return "R " + fmt(i.value, 3) + " mm";
    default: return fmt(i.value, 3) + " mm";
    }
}

MeasureResult measureOne(const TopoDS_Shape& s, const std::optional<gp_Pnt>& pick) {
    MeasureResult r;
    if (s.IsNull()) return r;
    try {
        switch (s.ShapeType()) {
        case TopAbs_VERTEX: {
            const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(s));
            r.title = tr("Sommet");
            add(r, "X", p.X(), MeasureKind::Coordinate);
            add(r, "Y", p.Y(), MeasureKind::Coordinate);
            add(r, "Z", p.Z(), MeasureKind::Coordinate);
            break;
        }
        case TopAbs_EDGE: measureEdge(TopoDS::Edge(s), pick, r); break;
        case TopAbs_FACE: measureFace(TopoDS::Face(s), pick, r); break;
        default: {
            r.title = tr("Pièce");
            GProp_GProps vp, sp;
            bool hasSolid = false;
            for (TopExp_Explorer ex(s, TopAbs_SOLID); ex.More(); ex.Next()) hasSolid = true;
            if (hasSolid) {
                BRepGProp::VolumeProperties(s, vp);
                add(r, tr("Volume"), vp.Mass(), MeasureKind::Volume);
            }
            BRepGProp::SurfaceProperties(s, sp);
            add(r, tr("Aire"), sp.Mass(), MeasureKind::Area);
            break;
        }
        }
    } catch (const Standard_Failure& e) {
        info(r, tr("Erreur"), e.GetMessageString() ? std::string(e.GetMessageString()) : tr("inconnue"));
    }
    return r;
}

MeasureResult measureTwo(const TopoDS_Shape& a, const TopoDS_Shape& b, const std::optional<gp_Pnt>& pickA,
                         const std::optional<gp_Pnt>& pickB) {
    MeasureResult r;
    r.title = tr("Mesure entre 2 éléments");
    if (a.IsNull() || b.IsNull()) return r;
    if (isMeshFace(a) || isMeshFace(b)) {
        // Maillage : pas de calcul exact entre surfaces ; distance entre les deux points cliqués.
        if (!pickA || !pickB) {
            info(r, tr("Remarque"), tr("mesure entre éléments d'un maillage : points cliqués indisponibles"));
            return r;
        }
        r.title = tr("Distance entre 2 points cliqués (maillage)");
        const gp_XYZ d = pickB->XYZ() - pickA->XYZ();
        add(r, tr("Distance"), d.Modulus(), MeasureKind::Distance);
        add(r, "ΔX", std::abs(d.X()), MeasureKind::Distance);
        add(r, "ΔY", std::abs(d.Y()), MeasureKind::Distance);
        add(r, "ΔZ", std::abs(d.Z()), MeasureKind::Distance);
        if (d.Modulus() > 1e-9) {
            r.annotation.type = MeasureAnnotation::Type::Length;
            r.annotation.p1 = *pickA;
            r.annotation.p2 = *pickB;
            r.annotation.value = d.Modulus();
        }
        return r;
    }
    try {
        BRepExtrema_DistShapeShape dss(a, b);
        std::vector<MeasureItem> distItems;   // ajoutés après les angles / entraxes, plus parlants
        if (dss.IsDone() && dss.NbSolution() > 0) {
            const gp_Pnt p1 = dss.PointOnShape1(1), p2 = dss.PointOnShape2(1);
            if (dss.Value() > 1e-6) {
                distItems.push_back({tr("Distance minimale"), dss.Value(), MeasureKind::Distance, {}});
                const gp_XYZ d = p2.XYZ() - p1.XYZ();
                distItems.push_back({"ΔX", std::abs(d.X()), MeasureKind::Distance, {}});
                distItems.push_back({"ΔY", std::abs(d.Y()), MeasureKind::Distance, {}});
                distItems.push_back({"ΔZ", std::abs(d.Z()), MeasureKind::Distance, {}});
                r.annotation.type = MeasureAnnotation::Type::Length;
                r.annotation.p1 = p1;
                r.annotation.p2 = p2;
                r.annotation.value = dss.Value();
            } else {
                distItems.push_back({tr("Distance minimale"), 0.0, MeasureKind::Distance, {}});
                distItems.push_back({tr("Contact"), 0, MeasureKind::Info, tr("les éléments se touchent")});
            }
        }

        const Simple ga = simpleOf(a), gb = simpleOf(b);
        using T = Simple::T;
        auto isAxis = [](const Simple& g) { return g.t == T::Line || g.t == T::Circle || g.t == T::Cylinder; };

        if (ga.t == T::Line && gb.t == T::Line) {
            const double ang = deg(std::acos(std::min(1.0, std::abs(ga.d.Dot(gb.d)))));
            add(r, tr("Angle entre les arêtes"), ang, MeasureKind::Angle);
            if (ang < 1e-3) {
                add(r, tr("Écart entre droites parallèles"), gp_Lin(ga.p, ga.d).Distance(gb.p), MeasureKind::Distance);
            } else if (dss.IsDone() && dss.NbSolution() > 0 && dss.Value() < 1e-6) {
                // Arêtes concourantes : cote angulaire au sommet commun.
                const gp_Pnt c = dss.PointOnShape1(1);
                auto farEnd = [&c](const TopoDS_Shape& e) {
                    BRepAdaptor_Curve cu(TopoDS::Edge(e));
                    const gp_Pnt s0 = cu.Value(cu.FirstParameter()), s1 = cu.Value(cu.LastParameter());
                    return s0.Distance(c) > s1.Distance(c) ? s0 : s1;
                };
                r.annotation.type = MeasureAnnotation::Type::Angle;
                r.annotation.center = c;
                r.annotation.p1 = farEnd(a);
                r.annotation.p2 = farEnd(b);
                r.annotation.value = ang;
            }
        } else if (ga.t == T::Plane && gb.t == T::Plane) {
            const double ang = deg(std::acos(std::max(-1.0, std::min(1.0, ga.d.Dot(gb.d)))));
            if (ang < 1e-3 || ang > 180.0 - 1e-3) {
                info(r, tr("Faces"), tr("parallèles"));
                add(r, tr("Distance entre les plans"), std::abs(gp_Vec(ga.p, gb.p).Dot(gp_Vec(ga.d))), MeasureKind::Distance);
            } else {
                add(r, tr("Angle entre les faces"), 180.0 - ang, MeasureKind::Angle);
                add(r, tr("Angle entre les normales"), ang, MeasureKind::Angle);
            }
        } else if ((ga.t == T::Line && gb.t == T::Plane) || (ga.t == T::Plane && gb.t == T::Line)) {
            const gp_Dir ld = ga.t == T::Line ? ga.d : gb.d;
            const gp_Dir pn = ga.t == T::Plane ? ga.d : gb.d;
            add(r, tr("Angle arête / face"), 90.0 - deg(std::acos(std::min(1.0, std::abs(ld.Dot(pn))))), MeasureKind::Angle);
        }

        // Entraxe : deux cercles, deux cylindres, ou un mélange (axes parallèles ou centres).
        if (isAxis(ga) && isAxis(gb) && !(ga.t == T::Line && gb.t == T::Line)) {
            if (ga.t == T::Circle && gb.t == T::Circle) {
                add(r, tr("Entraxe (distance entre centres)"), ga.p.Distance(gb.p), MeasureKind::Distance);
                r.annotation.type = MeasureAnnotation::Type::Length;
                r.annotation.p1 = ga.p;
                r.annotation.p2 = gb.p;
                r.annotation.value = ga.p.Distance(gb.p);
            } else if (ga.d.IsParallel(gb.d, 1e-4)) {
                const gp_Lin la(ga.p, ga.d);
                const double e = la.Distance(gb.p);
                add(r, tr("Entraxe (distance entre axes)"), e, MeasureKind::Distance);
                if (e > 1e-6) {
                    // points des deux axes à la même hauteur
                    const gp_Vec ax(ga.d);
                    const gp_Pnt q2 = gb.p;
                    const gp_Pnt q1 = ga.p.Translated(ax * gp_Vec(ga.p, q2).Dot(ax));
                    r.annotation.type = MeasureAnnotation::Type::Length;
                    r.annotation.p1 = q1;
                    r.annotation.p2 = q2;
                    r.annotation.value = e;
                }
            }
        }
        // Angle et entraxe d'abord ; une distance déjà donnée par l'entraxe ou les plans n'est pas répétée en tête.
        r.items.insert(r.items.end(), distItems.begin(), distItems.end());
    } catch (const Standard_Failure& e) {
        info(r, tr("Erreur"), e.GetMessageString() ? std::string(e.GetMessageString()) : tr("inconnue"));
    }
    return r;
}

} // namespace cao::geom
