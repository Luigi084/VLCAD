#include "AiTools.h"

#include <QDate>
#include <QFileInfo>

#include <algorithm>
#include <cmath>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Circ.hxx>
#include <gp_Lin.hxx>
#include <gp_Cone.hxx>
#include <gp_Sphere.hxx>

#include <QJsonDocument>
#include <QStringList>

#include "geom/Bom.h"
#include "geom/DrawingModel.h"
#include "geom/Sheet.h"
#include "geom/Boolean.h"
#include "geom/EdgeFeatures.h"
#include "geom/Materials.h"
#include "geom/Measure.h"
#include "geom/NumFormat.h"
#include "geom/RefGeometry.h"
#include "geom/ShapeProps.h"
#include "geom/SketchModel.h"
#include "geom/SketchSolver.h"
#include "geom/Sweep.h"
#include "geom/Interference.h"
#include "geom/Pattern.h"
#include "geom/Text.h"
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include "project/Equations.h"

namespace cao::ai {
namespace {

constexpr double kPi = 3.14159265358979323846;

// Nombre compact : 3 décimales au plus, sans zéros inutiles (point décimal quel que soit le système).
QString n(double v) {
    std::string t = geom::fixedNumber(v, 3);
    if (t.find('.') != std::string::npos) {
        while (!t.empty() && t.back() == '0') t.pop_back();
        if (!t.empty() && t.back() == '.') t.pop_back();
    }
    if (t == "-0") t = "0";
    return QString::fromStdString(t);
}
QString p3(double x, double y, double z) { return QStringLiteral("(%1 ; %2 ; %3)").arg(n(x), n(y), n(z)); }
QString p3(const gp_Pnt& p) { return p3(p.X(), p.Y(), p.Z()); }
QString p3(const gp_Dir& d) { return p3(d.X(), d.Y(), d.Z()); }
QString p3(const gp_Vec& d) { return p3(d.X(), d.Y(), d.Z()); }

AiTools::Result okText(const QString& t, bool changed = false) { return {t, true, changed}; }
AiTools::Result error(const QString& t) { return {QStringLiteral("ERREUR : ") + t, false, false}; }

bool readVec3(const QJsonValue& v, gp_Vec& out) {
    const QJsonArray a = v.toArray();
    if (a.size() != 3) return false;
    for (const QJsonValue& c : a)
        if (!c.isDouble()) return false;
    out = gp_Vec(a[0].toDouble(), a[1].toDouble(), a[2].toDouble());
    return true;
}
bool readVec2(const QJsonValue& v, geom::Vec2& out) {
    const QJsonArray a = v.toArray();
    if (a.size() != 2 || !a[0].isDouble() || !a[1].isDouble()) return false;
    out = {a[0].toDouble(), a[1].toDouble()};
    return true;
}

// Pièce désignée par son numéro (à partir de 1).
bool partIndex(const geom::Document& doc, const QJsonValue& v, int& idx, QString& err) {
    if (!v.isDouble()) { err = QStringLiteral("numéro de pièce « part » attendu (1 à %1).").arg(doc.count()); return false; }
    idx = v.toInt() - 1;
    if (idx < 0 || idx >= doc.count()) { err = QStringLiteral("pièce %1 inexistante (le document en a %2).").arg(v.toInt()).arg(doc.count()); return false; }
    return true;
}

TopTools_IndexedMapOfShape mapOf(const TopoDS_Shape& s, TopAbs_ShapeEnum t) {
    TopTools_IndexedMapOfShape m;
    if (!s.IsNull()) TopExp::MapShapes(s, t, m);
    return m;
}

const char* stdNames[3] = {"Dessus", "Face", "Droite"};
const geom::SketchPlane stdPlanes[3] = {geom::SketchPlane::XY, geom::SketchPlane::XZ, geom::SketchPlane::YZ};

// Plan désigné : « Dessus » / « Face » / « Droite » (ou XY / XZ / YZ), nom d'un plan de référence, objet
// {"name"}, {"part", "face"} ou {"origin", "normal", "x_axis"} ; « offset » facultatif le long de la normale.
bool resolvePlane(const geom::Document& doc, const QJsonValue& v, geom::Frame3& out, QString& label, QString& err) {
    QJsonObject o = v.isString() ? QJsonObject{{"name", v.toString()}} : v.toObject();
    bool done = false;
    if (o.contains("name")) {
        const QString name = o.value("name").toString().trimmed();
        const QString low = name.toLower();
        for (int k = 0; k < 3 && !done; ++k) {
            const QString code = k == 0 ? QStringLiteral("xy") : k == 1 ? QStringLiteral("xz") : QStringLiteral("yz");
            if (low == QString::fromUtf8(stdNames[k]).toLower() || low == QStringLiteral("plan ") + QString::fromUtf8(stdNames[k]).toLower() || low == code) {
                out = geom::frameOf(stdPlanes[k]);
                label = QStringLiteral("plan ") + QString::fromUtf8(stdNames[k]);
                done = true;
            }
        }
        for (const geom::RefPlane& rp : doc.refPlanes())
            if (!done && QString::fromStdString(rp.name).compare(name, Qt::CaseInsensitive) == 0) {
                out = rp.frame;
                label = QString::fromStdString(rp.name);
                done = true;
            }
        if (!done) {
            QStringList names = {"Dessus", "Face", "Droite"};
            for (const geom::RefPlane& rp : doc.refPlanes()) names << QString::fromStdString(rp.name);
            err = QStringLiteral("plan « %1 » inconnu (plans : %2).").arg(name, names.join(", "));
            return false;
        }
    } else if (o.contains("face")) {
        int part = -1;
        if (!partIndex(doc, o.value("part"), part, err)) return false;
        const TopTools_IndexedMapOfShape faces = mapOf(doc.part(part).shape, TopAbs_FACE);
        const int f = o.value("face").toInt();
        if (f < 1 || f > faces.Extent()) { err = QStringLiteral("face F%1 inexistante (la pièce %2 a %3 faces).").arg(f).arg(part + 1).arg(faces.Extent()); return false; }
        if (!geom::planeOfFace(TopoDS::Face(faces(f)), out)) { err = QStringLiteral("la face F%1 n'est pas plane.").arg(f); return false; }
        label = QStringLiteral("face F%1 de « %2 »").arg(f).arg(QString::fromStdString(doc.part(part).name));
        done = true;
    } else if (o.contains("origin") && o.contains("normal")) {
        gp_Vec org, nn, xx(1, 0, 0);
        if (!readVec3(o.value("origin"), org) || !readVec3(o.value("normal"), nn)) { err = QStringLiteral("« origin » et « normal » : [x, y, z] attendus."); return false; }
        if (o.contains("x_axis") && !readVec3(o.value("x_axis"), xx)) { err = QStringLiteral("« x_axis » : [x, y, z] attendu."); return false; }
        out.ox = org.X(); out.oy = org.Y(); out.oz = org.Z();
        out.nx = nn.X(); out.ny = nn.Y(); out.nz = nn.Z();
        out.xx = xx.X(); out.xy = xx.Y(); out.xz = xx.Z();
        label = QStringLiteral("plan d'origine %1").arg(p3(org));
        done = true;
    } else {
        err = QStringLiteral("plan attendu : \"Dessus\", \"Face\", \"Droite\", nom d'un plan de référence, {\"part\", \"face\"} ou {\"origin\", \"normal\"}.");
        return false;
    }
    if (!geom::normalizeFrame(out)) { err = QStringLiteral("normale du plan nulle."); return false; }
    const double off = o.value("offset").toDouble(0);
    if (std::abs(off) > 1e-12) {
        geom::planeOffset(out, off, out);
        label += QStringLiteral(" décalé de %1 mm").arg(n(off));
    }
    return true;
}

QString frameText(const geom::Frame3& f) {
    const gp_Vec nn(f.nx, f.ny, f.nz), x(f.xx, f.xy, f.xz);
    return QStringLiteral("origine %1, normale %2, axe u %3, axe v %4").arg(p3(f.ox, f.oy, f.oz), p3(nn), p3(x), p3(nn ^ x));
}

// Profils (coordonnées u, v du plan d'esquisse, mm) -> dessin. Un profil à l'intérieur d'un autre fait un trou.
bool buildSketch(const QJsonArray& profiles, geom::Drawing& d, QString& err) {
    if (profiles.isEmpty()) { err = QStringLiteral("« profiles » vide."); return false; }
    auto line = [&](geom::Vec2 a, geom::Vec2 b) {
        geom::Entity2D e;
        e.kind = geom::EntityKind::Line;
        e.layer = "CONTOUR";
        e.a = a;
        e.b = b;
        d.entities.push_back(e);
    };
    auto arc = [&](geom::Vec2 c, double r, double s, double t) {
        geom::Entity2D e;
        e.kind = geom::EntityKind::Arc;
        e.layer = "CONTOUR";
        e.center = c;
        e.radius = r;
        e.startDeg = geom::normalizeDeg(s);
        e.endDeg = geom::normalizeDeg(t);
        d.entities.push_back(e);
    };
    int k = 0;
    for (const QJsonValue& pv : profiles) {
        ++k;
        const QJsonObject p = pv.toObject();
        const QString type = p.value("type").toString();
        const QString where = QStringLiteral("profil %1 (%2) : ").arg(k).arg(type);
        if (type == "rectangle") {
            const double w = p.value("width").toDouble(), h = p.value("height").toDouble();
            if (!(w > 0) || !(h > 0)) { err = where + "width et height positifs attendus."; return false; }
            geom::Vec2 c0;
            if (p.contains("center")) {
                geom::Vec2 c;
                if (!readVec2(p.value("center"), c)) { err = where + "center : [u, v] attendu."; return false; }
                c0 = {c.x - w / 2, c.y - h / 2};
            } else {
                c0 = {p.value("x").toDouble(), p.value("y").toDouble()};
            }
            for (const geom::Entity2D& e : geom::rectangleLines(c0, {c0.x + w, c0.y + h})) d.entities.push_back(e);
        } else if (type == "circle") {
            geom::Vec2 c;
            if (!readVec2(p.value("center"), c)) { err = where + "center : [u, v] attendu."; return false; }
            const double r = p.contains("diameter") ? p.value("diameter").toDouble() / 2 : p.value("radius").toDouble();
            if (!(r > 0)) { err = where + "radius ou diameter positif attendu."; return false; }
            geom::Entity2D e;
            e.kind = geom::EntityKind::Circle;
            e.layer = "CONTOUR";
            e.center = c;
            e.radius = r;
            d.entities.push_back(e);
        } else if (type == "polygon") {
            const QJsonArray pts = p.value("points").toArray();
            if (pts.size() < 3) { err = where + "au moins 3 points [u, v]."; return false; }
            std::vector<geom::Vec2> v;
            for (const QJsonValue& q : pts) {
                geom::Vec2 a;
                if (!readVec2(q, a)) { err = where + "points : liste de [u, v]."; return false; }
                v.push_back(a);
            }
            for (size_t i = 0; i < v.size(); ++i) line(v[i], v[(i + 1) % v.size()]);
        } else if (type == "regular_polygon") {
            geom::Vec2 c;
            if (!readVec2(p.value("center"), c)) { err = where + "center : [u, v] attendu."; return false; }
            const int sides = p.value("sides").toInt();
            if (sides < 3 || sides > 64) { err = where + "sides de 3 à 64."; return false; }
            double r = p.value("radius").toDouble();   // cercle circonscrit
            if (p.contains("across_flats")) r = p.value("across_flats").toDouble() / 2 / std::cos(kPi / sides);
            if (!(r > 0)) { err = where + "radius (circonscrit) ou across_flats (sur plats) positif attendu."; return false; }
            const double a0 = p.value("angle").toDouble(0) * kPi / 180;
            std::vector<geom::Vec2> v;
            for (int i = 0; i < sides; ++i) v.push_back({c.x + r * std::cos(a0 + 2 * kPi * i / sides), c.y + r * std::sin(a0 + 2 * kPi * i / sides)});
            for (size_t i = 0; i < v.size(); ++i) line(v[i], v[(i + 1) % v.size()]);
        } else if (type == "slot") {
            geom::Vec2 a, b;
            if (!readVec2(p.value("start"), a) || !readVec2(p.value("end"), b)) { err = where + "start et end : [u, v] attendus."; return false; }
            const double r = p.value("width").toDouble() / 2;
            const double dx = b.x - a.x, dy = b.y - a.y, L = std::hypot(dx, dy);
            if (!(r > 0) || L < 1e-9) { err = where + "width positif et start différent de end attendus."; return false; }
            const double nx = -dy / L * r, ny = dx / L * r;
            const double th = std::atan2(dy, dx) * 180 / kPi;
            line({a.x + nx, a.y + ny}, {b.x + nx, b.y + ny});
            line({b.x - nx, b.y - ny}, {a.x - nx, a.y - ny});
            arc(b, r, th - 90, th + 90);
            arc(a, r, th + 90, th + 270);
        } else {
            err = where + "type inconnu (rectangle, circle, polygon, regular_polygon, slot).";
            return false;
        }
    }
    geom::ensureIds(d);
    return true;
}

bool readSide(const QJsonObject& o, const geom::Document& doc, geom::ExtrudeSide& sd, QString& err) {
    const QString t = o.value("type").toString("blind");
    if (t == "blind") sd.end = geom::ExtrudeEnd::Blind;
    else if (t == "through_all") sd.end = geom::ExtrudeEnd::ThroughAll;
    else if (t == "mid_plane") sd.end = geom::ExtrudeEnd::MidPlane;
    else if (t == "up_to_plane") sd.end = geom::ExtrudeEnd::UpToPlane;
    else if (t == "up_to_face") sd.end = geom::ExtrudeEnd::UpToFace;
    else { err = QStringLiteral("type de fin « %1 » inconnu (blind, through_all, mid_plane, up_to_plane, up_to_face).").arg(t); return false; }
    if (sd.end == geom::ExtrudeEnd::UpToFace) {
        int part = -1;
        if (!partIndex(doc, o.value("part"), part, err)) { err = QStringLiteral("up_to_face : ") + err; return false; }
        const TopTools_IndexedMapOfShape faces = mapOf(doc.part(part).shape, TopAbs_FACE);
        const int id = o.value("face").toInt();
        if (id < 1 || id > faces.Extent()) { err = QStringLiteral("up_to_face : face F%1 inexistante.").arg(id); return false; }
        sd.upToFace = faces(id);
        sd.upToLabel = QStringLiteral("face F%1 de « %2 »").arg(id).arg(QString::fromStdString(doc.part(part).name)).toStdString();
        return true;
    }
    sd.distance = o.value("distance").toDouble(10);
    if (sd.end == geom::ExtrudeEnd::UpToPlane) {
        QString label;
        if (!resolvePlane(doc, o.value("plane"), sd.upTo, label, err)) { err = QStringLiteral("up_to_plane : ") + err; return false; }
        sd.upToLabel = label.toStdString();
        sd.upToOffset = o.value("offset").toDouble(0);
    }
    return true;
}

QString surfaceText(const TopoDS_Face& face) {
    BRepAdaptor_Surface s(face, Standard_True);
    GProp_GProps g;
    BRepGProp::SurfaceProperties(face, g);
    const QString area = QStringLiteral("aire %1 mm²").arg(n(g.Mass()));
    switch (s.GetType()) {
    case GeomAbs_Plane: {
        geom::Frame3 f;
        geom::planeOfFace(face, f);
        return QStringLiteral("plane, %1, centre %2, normale extérieure %3").arg(area, p3(g.CentreOfMass()), p3(f.nx, f.ny, f.nz));
    }
    case GeomAbs_Cylinder: {
        const gp_Cylinder c = s.Cylinder();
        double sign = c.Position().Direct() ? 1 : -1;
        if (face.Orientation() == TopAbs_REVERSED) sign = -sign;
        return QStringLiteral("cylindrique %1 Ø %2, axe %3 passant par %4, %5")
            .arg(sign < 0 ? QStringLiteral("concave (trou / alésage)") : QStringLiteral("convexe (arbre / bossage / arrondi)"),
                 n(2 * c.Radius()), p3(c.Axis().Direction()), p3(c.Location()), area);
    }
    case GeomAbs_Cone: {
        const gp_Cone c = s.Cone();
        return QStringLiteral("conique, demi-angle %1°, axe %2, %3").arg(n(c.SemiAngle() * 180 / kPi), p3(c.Axis().Direction()), area);
    }
    case GeomAbs_Sphere: return QStringLiteral("sphérique R %1, centre %2, %3").arg(n(s.Sphere().Radius()), p3(s.Sphere().Location()), area);
    case GeomAbs_Torus: return QStringLiteral("torique (congé), %1, centre de la face %2").arg(area, p3(g.CentreOfMass()));
    default: return QStringLiteral("gauche (surface libre), %1, centre %2").arg(area, p3(g.CentreOfMass()));
    }
}

QString edgeText(const TopoDS_Edge& e) {
    BRepAdaptor_Curve c(e);
    const double len = GCPnts_AbscissaPoint::Length(c);
    const gp_Pnt a = c.Value(c.FirstParameter()), b = c.Value(c.LastParameter());
    switch (c.GetType()) {
    case GeomAbs_Line: return QStringLiteral("droite L %1 de %2 à %3").arg(n(len), p3(a), p3(b));
    case GeomAbs_Circle: {
        const gp_Circ ci = c.Circle();
        const bool full = a.Distance(b) < 1e-7 && len > 1e-6;
        return QStringLiteral("%1 R %2 (Ø %3), centre %4, axe %5%6")
            .arg(full ? QStringLiteral("cercle") : QStringLiteral("arc"), n(ci.Radius()), n(2 * ci.Radius()), p3(ci.Location()), p3(ci.Axis().Direction()),
                 full ? QString() : QStringLiteral(", de %1 à %2").arg(p3(a), p3(b)));
    }
    default: return QStringLiteral("courbe L %1 de %2 à %3").arg(n(len), p3(a), p3(b));
    }
}

QString kindWord(geom::FeatureKind k, geom::FeatureOp op) {
    switch (k) {
    case geom::FeatureKind::Extrude: return op == geom::FeatureOp::Cut ? QStringLiteral("Enlèvement") : QStringLiteral("Extrusion");
    case geom::FeatureKind::Revolve: return op == geom::FeatureOp::Cut ? QStringLiteral("Enlèvement tourné") : QStringLiteral("Révolution");
    case geom::FeatureKind::Fillet: return QStringLiteral("Congé");
    case geom::FeatureKind::Chamfer: return QStringLiteral("Chanfrein");
    case geom::FeatureKind::Move: return QStringLiteral("Déplacement");
    case geom::FeatureKind::Shell: return QStringLiteral("Coque");
    case geom::FeatureKind::LinearPattern: return QStringLiteral("Répétition linéaire");
    case geom::FeatureKind::CircularPattern: return QStringLiteral("Répétition circulaire");
    case geom::FeatureKind::Mirror: return QStringLiteral("Symétrie");
    case geom::FeatureKind::Sweep: return op == geom::FeatureOp::Cut ? QStringLiteral("Enlèvement balayé") : QStringLiteral("Balayage");
    case geom::FeatureKind::Hole: return QStringLiteral("Perçage");
    case geom::FeatureKind::Thread: return QStringLiteral("Filetage");
    case geom::FeatureKind::SheetMetal: return QStringLiteral("Tôle");
    default: return QStringLiteral("Fonction");
    }
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------

void AiTools::checkpoint() {
    if (!m_checkpointed) {
        m_doc.checkpoint();
        m_checkpointed = true;
    }
}

QString AiTools::featureName(int part, geom::FeatureKind kind, geom::FeatureOp op) const {
    const QString w = kindWord(kind, op);
    int k = 1;
    if (part >= 0)
        for (const geom::Feature& f : m_doc.part(part).history)
            if (QString::fromStdString(f.name).startsWith(w + " ")) ++k;
    return QStringLiteral("%1 %2").arg(w).arg(k);
}

QString AiTools::partReport(int part) const {
    const geom::Part& p = m_doc.part(part);
    const geom::ShapeProps pr = geom::computeProps(p.shape);
    QString t = QStringLiteral("[%1] « %2 »").arg(part + 1).arg(QString::fromStdString(p.name));
    if (!p.visible) t += QStringLiteral(" (masquée)");
    if (!p.assembly.empty()) {   // bêta 0.8 : sous-ensemble
        QStringList l;
        for (const std::string& s : p.assembly) l << QString::fromStdString(s);
        t += QStringLiteral(", sous-ensemble %1").arg(l.join(QStringLiteral(" / ")));
    }
    if (pr.hasBox)
        t += QStringLiteral(", boîte X %1…%2 Y %3…%4 Z %5…%6").arg(n(pr.xmin), n(pr.xmax), n(pr.ymin), n(pr.ymax), n(pr.zmin), n(pr.zmax));
    if (pr.hasVolume) t += QStringLiteral(", volume %1 mm³").arg(n(pr.volume));
    if (pr.solidCount > 1) t += QStringLiteral(", %1 solides séparés").arg(pr.solidCount);
    if (!p.material.empty()) {
        t += QStringLiteral(", matériau %1").arg(QString::fromStdString(p.material));
        if (const geom::IndustrialMaterial* m = geom::findMaterial(p.material); m && pr.hasVolume)
            t += QStringLiteral(" (%1 kg)").arg(n(geom::massKg(pr.volume, m->density)));
    }
    t += QStringLiteral(", %1 faces, %2 arêtes").arg(mapOf(p.shape, TopAbs_FACE).Extent()).arg(mapOf(p.shape, TopAbs_EDGE).Extent());
    if (!p.history.empty()) {
        QStringList h;
        for (size_t i = 0; i < p.history.size(); ++i) {
            const geom::Feature& f = p.history[i];
            QString s = QStringLiteral("%1. %2").arg(i + 1).arg(QString::fromStdString(geom::featureSummary(f)));
            if (f.kind == geom::FeatureKind::Extrude || f.kind == geom::FeatureKind::Revolve)
                s += QStringLiteral(" (esquisse : %1)").arg(QString::fromStdString(f.sketchLabel));
            QStringList links;   // paramètres liés à des cotes nommées
            for (const auto& [key, expr] : f.exprs) links << QStringLiteral("%1 = %2").arg(QString::fromStdString(key), QString::fromStdString(expr));
            if (!links.isEmpty()) s += QStringLiteral(" [liés : %1]").arg(links.join(QStringLiteral(", ")));
            h << s;
        }
        t += QStringLiteral("\n    historique : ") + h.join(QStringLiteral(" ; "));
    } else {
        t += QStringLiteral("\n    pièce importée sans historique");
    }
    return t;
}

QString AiTools::documentSummary() const {
    QString t = QStringLiteral("Document (mm) : %1 pièce(s).").arg(m_doc.count());
    const int shown = std::min(m_doc.count(), 30);
    for (int i = 0; i < shown; ++i) t += QStringLiteral("\n") + partReport(i);
    if (shown < m_doc.count()) t += QStringLiteral("\n… %1 autres pièces (describe_part pour le détail).").arg(m_doc.count() - shown);
    if (!m_doc.variables().empty()) {
        t += QStringLiteral("\nCotes nommées :");
        for (const geom::NamedValue& v : m_doc.variables())
            t += QStringLiteral(" %1 = %2 (%3) ;").arg(QString::fromStdString(v.name), QString::fromStdString(v.expr), n(v.value));
        t.chop(2);
    }
    if (!m_doc.refPlanes().empty()) {
        t += QStringLiteral("\nPlans de référence :");
        for (const geom::RefPlane& rp : m_doc.refPlanes())
            t += QStringLiteral("\n  « %1 »%2 : %3").arg(QString::fromStdString(rp.name), rp.visible ? QString() : QStringLiteral(" (masqué)"), frameText(rp.frame));
    }
    if (!m_doc.refAxes().empty()) {
        t += QStringLiteral("\nAxes de référence :");
        for (const geom::RefAxis& ax : m_doc.refAxes())
            t += QStringLiteral("\n  « %1 » : passe par %2, direction %3").arg(QString::fromStdString(ax.name), p3(ax.ox, ax.oy, ax.oz), p3(ax.dx, ax.dy, ax.dz));
    }
    if (!m_doc.refPoints().empty()) {
        t += QStringLiteral("\nPoints de référence :");
        for (const geom::RefPoint& rp : m_doc.refPoints()) t += QStringLiteral("\n  « %1 » %2").arg(QString::fromStdString(rp.name), p3(rp.x, rp.y, rp.z));
    }
    // Assemblage (bêta 0.2) : pièces fixes et contraintes, avec leur état.
    QStringList fixedParts;
    for (const geom::Part& p : m_doc.parts())
        if (p.fixed) fixedParts << QStringLiteral("« %1 »").arg(QString::fromStdString(p.name));
    if (!fixedParts.isEmpty()) t += QStringLiteral("\nPièces fixes (assemblage) : %1").arg(fixedParts.join(QStringLiteral(", ")));
    if (!m_doc.patterns().empty()) {   // bêta 0.16
        t += QStringLiteral("\nRépétitions de composants (les copies suivent les pièces répétées, ne pas les modifier directement) :");
        for (size_t k = 0; k < m_doc.patterns().size(); ++k) {
            const geom::ComponentPattern& p = m_doc.patterns()[k];
            QStringList src, cps;
            for (unsigned id : p.sources)
                if (const int i = m_doc.indexOfId(id); i >= 0) src << QString::number(i + 1);
            for (const auto& row : p.copies)
                for (unsigned c : row)
                    if (const int i = m_doc.indexOfId(c); i >= 0) cps << QString::number(i + 1);
            t += QStringLiteral("\n  %1. « %2 » : %3, %4 positions, %5 %6 ; pièces %7 ; copies %8")
                     .arg(k + 1).arg(QString::fromStdString(p.name), p.circular ? QStringLiteral("circulaire") : QStringLiteral("linéaire"))
                     .arg(p.count).arg(n(p.step), p.circular ? QStringLiteral("°") : QStringLiteral("mm"))
                     .arg(src.join(QStringLiteral(", ")), cps.isEmpty() ? QStringLiteral("aucune") : cps.join(QStringLiteral(", ")));
        }
    }
    if (!m_doc.mates().empty()) {
        t += QStringLiteral("\nContraintes d'assemblage :");
        auto name = [this](unsigned id) {
            const int i = m_doc.indexOfId(id);
            return i >= 0 ? QString::fromStdString(m_doc.part(i).name) : QStringLiteral("?");
        };
        for (const geom::Mate& m : m_doc.mates()) {
            t += QStringLiteral("\n  « %1 » : « %2 » / « %3 »").arg(QString::fromStdString(m.name), name(m.a.part), name(m.b.part));
            if (m.type == geom::MateType::Distance) t += QStringLiteral(", distance %1 mm").arg(n(m.value));
            if (m.type == geom::MateType::Angle) t += QStringLiteral(", angle %1°").arg(n(m.value));
            if (m.flip && (m.type == geom::MateType::Coincident || m.type == geom::MateType::Distance)) t += QStringLiteral(", faces alignées");
            if (m.flip && m.type == geom::MateType::Tangent) t += QStringLiteral(", tangence intérieure");
            const double err = geom::mateError(m_doc.parts(), m);
            if (err < 0) t += QStringLiteral(" — face introuvable");
            else if (err > 1e-6) t += QStringLiteral(" — non satisfaite (écart %1 mm)").arg(n(err));
        }
    }
    return t;
}

bool AiTools::isReadOnly(const QString& name) {
    static const QStringList ro = {"describe_document", "describe_part", "plane_info", "list_materials", "measure", "mass_properties",
                                   "check_interferences", "bill_of_materials", "describe_drawing", "drawing_view_points"};
    return ro.contains(name);
}

AiTools::Result AiTools::run(const QString& name, const QJsonObject& a) {
    try {
        if (name == "describe_document") return okText(documentSummary());
        if (name == "describe_part") return describePart(a);
        if (name == "plane_info") return planeInfo(a);
        if (name == "create_extrusion") return createExtrusion(a);
        if (name == "create_revolution") return createRevolution(a);
        if (name == "create_sweep") return createSweep(a);
        if (name == "set_named_dimensions") return setNamedDimensions(a);
        if (name == "fillet_edges") return edgeFeature(a, false);
        if (name == "chamfer_edges") return edgeFeature(a, true);
        if (name == "shell") return shell(a);
        if (name == "create_thread") return createThread(a);
        if (name == "linear_pattern") return pattern(a, geom::FeatureKind::LinearPattern);
        if (name == "circular_pattern") return pattern(a, geom::FeatureKind::CircularPattern);
        if (name == "mirror") return pattern(a, geom::FeatureKind::Mirror);
        if (name == "pattern_components") return patternComponents(a);
        if (name == "create_reference_plane") return createRefPlane(a);
        if (name == "create_reference_axis") return createRefAxis(a);
        if (name == "create_reference_point") return createRefPoint(a);
        if (name == "edit_feature") return editFeature(a);
        if (name == "set_material") return setMaterial(a);
        if (name == "list_materials") return listMaterials(a);
        if (name == "modify_part") return modifyPart(a);
        if (name == "move_part") return movePart(a);
        if (name == "measure") return measure(a);
        if (name == "check_interferences") return checkInterferences(a);
        if (name == "bill_of_materials") return billOfMaterials(a);
        if (name == "mass_properties") return massProperties(a);
        if (name == "describe_drawing") return describeDrawing(a);
        if (name == "drawing_view_points") return drawingViewPoints(a);
        if (name == "create_drawing_sheet") return createDrawingSheet(a);
        if (name == "add_drawing_view") return addDrawingView(a);
        if (name == "add_drawing_dimension") return addDrawingDimension(a);
        if (name == "add_drawing_annotation") return addDrawingAnnotation(a);
        if (name == "edit_drawing") return editDrawing(a);
        return error(QStringLiteral("outil « %1 » inconnu.").arg(name));
    } catch (const Standard_Failure& e) {
        return error(QStringLiteral("OpenCASCADE : %1").arg(QString::fromUtf8(e.GetMessageString() ? e.GetMessageString() : "?")));
    } catch (const std::exception& e) {
        return error(QString::fromUtf8(e.what()));
    }
}

AiTools::Result AiTools::describePart(const QJsonObject& a) const {
    int part = -1;
    QString err;
    if (!partIndex(m_doc, a.value("part"), part, err)) return error(err);
    const QString what = a.value("detail").toString("all");
    const int maxItems = std::clamp(a.value("max").toInt(150), 1, 600);
    const TopoDS_Shape& s = m_doc.part(part).shape;
    QString t = partReport(part);
    if (what == "faces" || what == "all") {
        const TopTools_IndexedMapOfShape faces = mapOf(s, TopAbs_FACE);
        t += QStringLiteral("\nFaces :");
        for (int i = 1; i <= faces.Extent() && i <= maxItems; ++i) t += QStringLiteral("\n  F%1 %2").arg(i).arg(surfaceText(TopoDS::Face(faces(i))));
        if (faces.Extent() > maxItems) t += QStringLiteral("\n  … %1 faces de plus (max plus grand pour les voir).").arg(faces.Extent() - maxItems);
    }
    if (what == "edges" || what == "all") {
        const TopTools_IndexedMapOfShape edges = mapOf(s, TopAbs_EDGE);
        t += QStringLiteral("\nArêtes :");
        int shown = 0;
        for (int i = 1; i <= edges.Extent() && shown < maxItems; ++i) {
            const TopoDS_Edge e = TopoDS::Edge(edges(i));
            if (BRep_Tool::Degenerated(e)) continue;
            t += QStringLiteral("\n  E%1 %2").arg(i).arg(edgeText(e));
            ++shown;
        }
        if (edges.Extent() > shown) t += QStringLiteral("\n  (%1 arêtes au total)").arg(edges.Extent());
    }
    return okText(t);
}

AiTools::Result AiTools::planeInfo(const QJsonObject& a) const {
    geom::Frame3 f;
    QString label, err;
    if (!resolvePlane(m_doc, a.value("plane"), f, label, err)) return error(err);
    return okText(QStringLiteral("%1 : %2. Un point (u, v) de l'esquisse est à origine + u·axe u + v·axe v ; l'extrusion « normale » part vers la normale (ajout).")
                      .arg(label, frameText(f)));
}

AiTools::Result AiTools::applySolid(geom::Feature f, int part, const QString& newName) {
    if (f.op == geom::FeatureOp::NewBody) {
        TopoDS_Shape s;
        if (geom::IoResult r = geom::featureSolid(f, {}, s); !r.ok) return error(QString::fromStdString(r.message));
        checkpoint();
        f.name = featureName(-1, f.kind, geom::FeatureOp::Add).toStdString();
        const QString name = newName.isEmpty() ? QStringLiteral("Pièce %1").arg(m_doc.count() + 1) : newName;
        const int idx = m_doc.add(name.toStdString(), s);
        m_doc.setHistory(idx, {f});
        return okText(QStringLiteral("Pièce créée : ") + partReport(idx), true);
    }
    std::vector<geom::Feature> h = m_doc.part(part).history;
    if (h.empty()) {   // pièce importée : sa forme devient la fonction de départ
        geom::Feature base;
        base.kind = geom::FeatureKind::Base;
        base.name = "Corps de départ";
        base.shape = m_doc.part(part).shape;
        h.push_back(base);
    }
    f.name = featureName(part, f.kind, f.op).toStdString();
    if (f.kind == geom::FeatureKind::Thread && f.thread.internal) {   // taraudage : nom propre
        int k = 1;
        for (const geom::Feature& g : h)
            if (QString::fromStdString(g.name).startsWith(QStringLiteral("Taraudage "))) ++k;
        f.name = QStringLiteral("Taraudage %1").arg(k).toStdString();
    }
    h.push_back(f);
    TopoDS_Shape s;
    if (geom::IoResult r = geom::rebuildPart(h, s); !r.ok) return error(QString::fromStdString(r.message));
    // Ajout ou enlèvement sans effet (souvent : mauvais sens, la matière est de l'autre côté du plan) : refusé, pour que
    // l'IA corrige au lieu de croire la pièce modifiée.
    const geom::ShapeProps before = geom::computeProps(m_doc.part(part).shape), after = geom::computeProps(s);
    const bool sketchSolid = f.kind == geom::FeatureKind::Extrude || f.kind == geom::FeatureKind::Revolve || f.kind == geom::FeatureKind::Sweep;
    if (sketchSolid && (f.op == geom::FeatureOp::Add || f.op == geom::FeatureOp::Cut) && before.hasVolume && after.hasVolume &&
        std::abs(after.volume - before.volume) <= 1e-7 * std::max(1.0, before.volume)) {
        return error(f.op == geom::FeatureOp::Cut
                         ? QStringLiteral("l'enlèvement ne retire aucune matière : dans le sens choisi, le profil ne rencontre pas la pièce "
                                          "(volume inchangé %1 mm³). Inverse le sens (reverse: true) ou esquisse sur une face de la pièce.").arg(before.volume, 0, 'f', 3)
                         : QStringLiteral("l'ajout ne change pas la pièce (volume inchangé %1 mm³) : le profil est déjà dans la matière. "
                                          "Vérifie le plan, le sens (reverse) ou la distance.").arg(before.volume, 0, 'f', 3));
    }
    checkpoint();
    m_doc.replace(part, s);
    m_doc.setHistory(part, std::move(h));
    return okText(QStringLiteral("« %1 » ajoutée. ").arg(QString::fromStdString(f.name)) + partReport(part), true);
}

namespace {
bool readOp(const QJsonObject& a, const geom::Document& doc, geom::FeatureOp& op, int& part, QString& err) {
    const QString o = a.value("operation").toString("new");
    if (o == "new") { op = geom::FeatureOp::NewBody; part = -1; return true; }
    if (o == "add") op = geom::FeatureOp::Add;
    else if (o == "cut") op = geom::FeatureOp::Cut;
    else { err = QStringLiteral("operation : new, add ou cut."); return false; }
    return partIndex(doc, a.value("part"), part, err);
}
} // namespace

AiTools::Result AiTools::createExtrusion(const QJsonObject& a) {
    geom::Frame3 frame;
    QString label, err;
    if (!resolvePlane(m_doc, a.value("plane"), frame, label, err)) return error(err);
    geom::Drawing d;
    if (!buildSketch(a.value("profiles").toArray(), d, err)) return error(err);
    geom::FeatureOp op;
    int part = -1;
    if (!readOp(a, m_doc, op, part, err)) return error(err);
    geom::Feature f = geom::makeExtrude(d, frame, label.toStdString(), op, 10, a.value("reverse").toBool(false), false);
    f.op = op;
    geom::ExtrudeSide s1;
    if (!readSide(a.value("end").toObject(), m_doc, s1, err)) return error(err);
    geom::setSide1(f, s1);
    if (a.contains("second_direction")) {
        if (!readSide(a.value("second_direction").toObject(), m_doc, f.side2, err)) return error(QStringLiteral("2e direction : ") + err);
        f.twoSided = true;
    }
    return applySolid(f, part, a.value("name").toString());
}

AiTools::Result AiTools::createRevolution(const QJsonObject& a) {
    geom::Frame3 frame;
    QString label, err;
    if (!resolvePlane(m_doc, a.value("plane"), frame, label, err)) return error(err);
    geom::Drawing d;
    if (!buildSketch(a.value("profiles").toArray(), d, err)) return error(err);
    const QJsonObject ax = a.value("axis").toObject();
    geom::Vec2 p, q;
    if (!readVec2(ax.value("from"), p) || !readVec2(ax.value("to"), q)) return error(QStringLiteral("axis : {\"from\": [u, v], \"to\": [u, v]} attendu."));
    geom::Entity2D axis;
    axis.kind = geom::EntityKind::Line;
    axis.layer = geom::kAxisLayer;
    axis.a = p;
    axis.b = q;
    d.entities.push_back(axis);
    geom::ensureIds(d);
    geom::FeatureOp op;
    int part = -1;
    if (!readOp(a, m_doc, op, part, err)) return error(err);
    geom::Feature f;
    f.kind = geom::FeatureKind::Revolve;
    f.op = op;
    f.sketch = d;
    f.frame = frame;
    f.sketchLabel = label.toStdString();
    f.axisId = d.entities.back().id;
    f.angle = a.value("angle").toDouble(360);
    return applySolid(f, part, a.value("name").toString());
}

namespace {
// Chemin d'un balayage : [{"type":"line","from","to"}, {"type":"arc","center","radius","start_angle","end_angle"},
// {"type":"polyline","points"}, {"type":"circle","center","radius"}] en (u, v) du plan du chemin.
bool buildPath(const QJsonArray& segs, geom::Drawing& d, QString& err) {
    if (segs.isEmpty()) { err = QStringLiteral("« path » vide : liste de segments attendue."); return false; }
    int k = 0;
    for (const QJsonValue& sv : segs) {
        ++k;
        const QJsonObject o = sv.toObject();
        const QString type = o.value("type").toString();
        const QString where = QStringLiteral("segment %1 (%2) : ").arg(k).arg(type);
        geom::Entity2D e;
        e.layer = "CHEMIN";
        if (type == "line") {
            e.kind = geom::EntityKind::Line;
            if (!readVec2(o.value("from"), e.a) || !readVec2(o.value("to"), e.b)) { err = where + "from et to : [u, v] attendus."; return false; }
            d.entities.push_back(e);
        } else if (type == "polyline") {
            const QJsonArray pts = o.value("points").toArray();
            if (pts.size() < 2) { err = where + "au moins 2 points [u, v]."; return false; }
            std::vector<geom::Vec2> v;
            for (const QJsonValue& q : pts) {
                geom::Vec2 pt;
                if (!readVec2(q, pt)) { err = where + "points : liste de [u, v]."; return false; }
                v.push_back(pt);
            }
            for (size_t i = 0; i + 1 < v.size(); ++i) {
                geom::Entity2D l = e;
                l.kind = geom::EntityKind::Line;
                l.a = v[i];
                l.b = v[i + 1];
                d.entities.push_back(l);
            }
        } else if (type == "arc" || type == "circle") {
            if (!readVec2(o.value("center"), e.center)) { err = where + "center : [u, v] attendu."; return false; }
            e.radius = o.value("radius").toDouble();
            if (!(e.radius > 0)) { err = where + "radius positif attendu."; return false; }
            if (type == "circle") {
                e.kind = geom::EntityKind::Circle;
            } else {
                e.kind = geom::EntityKind::Arc;
                e.startDeg = geom::normalizeDeg(o.value("start_angle").toDouble());
                e.endDeg = geom::normalizeDeg(o.value("end_angle").toDouble());
                if (std::abs(e.startDeg - e.endDeg) < 1e-9) { err = where + "start_angle et end_angle égaux."; return false; }
            }
            d.entities.push_back(e);
        } else {
            err = where + "type line, polyline, arc ou circle attendu.";
            return false;
        }
    }
    geom::ensureIds(d);
    return true;
}
} // namespace

AiTools::Result AiTools::createSweep(const QJsonObject& a) {
    geom::Frame3 pathFrame;
    QString label, err;
    if (!resolvePlane(m_doc, a.value("plane"), pathFrame, label, err)) return error(err);
    geom::Drawing path;
    if (!buildPath(a.value("path").toArray(), path, err)) return error(err);
    geom::Frame3 profileFrame;
    if (geom::IoResult r = geom::sweepProfileFrame(path, pathFrame, profileFrame); !r.ok) return error(QString::fromStdString(r.message));
    geom::Drawing profile;
    if (!buildSketch(a.value("profiles").toArray(), profile, err)) return error(err);
    geom::ensureIds(profile);
    geom::FeatureOp op;
    int part = -1;
    if (!readOp(a, m_doc, op, part, err)) return error(err);
    geom::Feature f;
    f.kind = geom::FeatureKind::Sweep;
    f.op = op;
    f.sketch = profile;
    f.frame = profileFrame;
    f.sketchLabel = "plan perpendiculaire au chemin";
    f.path = path;
    f.pathFrame = pathFrame;
    f.pathLabel = label.toStdString();
    Result res = applySolid(f, part, a.value("name").toString());
    if (res.ok) res.text += QStringLiteral("\nPlan du profil : %1.").arg(frameText(profileFrame));
    else res.text += QStringLiteral(" (plan du profil : %1)").arg(frameText(profileFrame));
    return res;
}

AiTools::Result AiTools::setNamedDimensions(const QJsonObject& a) {
    std::vector<geom::NamedValue> vars = m_doc.variables();
    auto find = [&](const QString& name) {
        return std::find_if(vars.begin(), vars.end(), [&](const geom::NamedValue& v) {
            return QString::fromStdString(v.name).compare(name, Qt::CaseInsensitive) == 0;
        });
    };
    for (const QJsonValue& rv : a.value("remove").toArray()) {
        const QString name = rv.toString().trimmed();
        const auto it = find(name);
        if (it == vars.end()) return error(QStringLiteral("cote nommée « %1 » inexistante.").arg(name));
        vars.erase(it);
    }
    for (const QJsonValue& sv : a.value("set").toArray()) {
        const QJsonObject o = sv.toObject();
        const QString name = o.value("name").toString().trimmed();
        const QJsonValue ev = o.value("expression");
        const QString expr = ev.isDouble() ? QString::number(ev.toDouble(), 'g', 15) : ev.toString().trimmed();
        QString why;
        if (!core::isValidVariableName(name, &why)) return error(QStringLiteral("nom « %1 » refusé : %2.").arg(name, why));
        if (expr.isEmpty()) return error(QStringLiteral("« %1 » : expression vide.").arg(name));
        if (const auto it = find(name); it != vars.end()) it->expr = expr.toStdString();
        else vars.push_back({name.toStdString(), expr.toStdString(), 0.0});
    }
    core::Variables table;
    QString err;
    if (!project::recomputeVariables(vars, table, &err)) return error(err + QStringLiteral(" (rien n'a changé)"));
    // Toutes les pièces liées sont recalculées ; au moindre échec, rien ne change.
    struct Update { int part; std::vector<geom::Feature> history; TopoDS_Shape shape; };
    std::vector<Update> updates;
    for (int i = 0; i < m_doc.count(); ++i) {
        std::vector<geom::Feature> h = m_doc.part(i).history;
        bool changed = false;
        if (!project::applyExpressions(h, table, &changed, &err))
            return error(QStringLiteral("pièce [%1] : %2 (rien n'a changé)").arg(i + 1).arg(err));
        if (!changed) continue;
        TopoDS_Shape s;
        if (geom::IoResult r = geom::rebuildPart(h, s); !r.ok)
            return error(QStringLiteral("pièce [%1] : %2 (rien n'a changé)").arg(i + 1).arg(QString::fromStdString(r.message)));
        updates.push_back({i, std::move(h), s});
    }
    checkpoint();
    m_doc.setVariables(vars);
    QString t = QStringLiteral("Cotes nommées :");
    for (const geom::NamedValue& v : vars)
        t += QStringLiteral("\n  %1 = %2 → %3").arg(QString::fromStdString(v.name), QString::fromStdString(v.expr), n(v.value));
    if (vars.empty()) t += QStringLiteral(" aucune.");
    for (Update& u : updates) {
        m_doc.replace(u.part, u.shape);
        m_doc.setHistory(u.part, std::move(u.history));
        t += QStringLiteral("\nRecalculée : ") + partReport(u.part);
    }
    return okText(t, true);
}

AiTools::Result AiTools::edgeFeature(const QJsonObject& a, bool chamfer) {
    int part = -1;
    QString err;
    if (!partIndex(m_doc, a.value("part"), part, err)) return error(err);
    const double v = chamfer ? a.value("distance").toDouble() : a.value("radius").toDouble();
    if (!(v > 0)) return error(chamfer ? QStringLiteral("distance positive attendue.") : QStringLiteral("radius positif attendu."));
    const TopoDS_Shape& s = m_doc.part(part).shape;
    const TopTools_IndexedMapOfShape edges = mapOf(s, TopAbs_EDGE);
    std::vector<TopoDS_Edge> picked;
    for (const QJsonValue& ev : a.value("edges").toArray()) {
        const int id = ev.toInt();
        if (id < 1 || id > edges.Extent()) return error(QStringLiteral("arête E%1 inexistante (la pièce a %2 arêtes ; describe_part pour les numéros).").arg(id).arg(edges.Extent()));
        picked.push_back(TopoDS::Edge(edges(id)));
    }
    if (picked.empty()) return error(QStringLiteral("« edges » : liste de numéros d'arêtes attendue."));
    geom::Feature f;
    f.kind = chamfer ? geom::FeatureKind::Chamfer : geom::FeatureKind::Fillet;
    f.op = geom::FeatureOp::Add;
    if (chamfer) f.distance = v;
    else f.radius = v;
    for (const TopoDS_Edge& e : picked) f.edges.push_back(geom::edgeRef(e, s));
    return applySolid(f, part, {});
}

AiTools::Result AiTools::shell(const QJsonObject& a) {
    int part = -1;
    QString err;
    if (!partIndex(m_doc, a.value("part"), part, err)) return error(err);
    const double t = a.value("thickness").toDouble();
    if (!(t > 0)) return error(QStringLiteral("thickness positive attendue (mm)."));
    const TopoDS_Shape& s = m_doc.part(part).shape;
    const TopTools_IndexedMapOfShape faces = mapOf(s, TopAbs_FACE);
    geom::Feature f;
    f.kind = geom::FeatureKind::Shell;
    f.op = geom::FeatureOp::Add;
    f.distance = t;
    f.reverse = a.value("outward").toBool(false);
    for (const QJsonValue& fv : a.value("open_faces").toArray()) {
        const int id = fv.toInt();
        if (id < 1 || id > faces.Extent()) return error(QStringLiteral("face F%1 inexistante (la pièce a %2 faces ; describe_part pour les numéros).").arg(id).arg(faces.Extent()));
        f.faces.push_back(geom::faceRef(TopoDS::Face(faces(id))));
    }
    return applySolid(f, part, {});
}

AiTools::Result AiTools::createThread(const QJsonObject& a) {
    int part = -1;
    QString err;
    if (!partIndex(m_doc, a.value("part"), part, err)) return error(err);
    const TopoDS_Shape s = m_doc.part(part).shape;
    const TopTools_IndexedMapOfShape faces = mapOf(s, TopAbs_FACE);
    const int id = a.value("face").toInt();
    if (id < 1 || id > faces.Extent())
        return error(QStringLiteral("face F%1 inexistante (la pièce a %2 faces ; describe_part pour les numéros).").arg(id).arg(faces.Extent()));
    geom::Feature f;
    if (geom::IoResult r = geom::threadFeatureOn(s, TopoDS::Face(faces(id)), a.value("other_end").toBool(false), f); !r.ok)
        return error(QString::fromStdString(r.message) +
                     QStringLiteral(" Choisis une face cylindrique dans describe_part : concave = trou (taraudage), convexe = arbre (filetage)."));
    geom::ThreadSpec& t = f.thread;
    if (a.contains("diameter")) {
        t.diameter = a.value("diameter").toDouble();
        if (const double c = geom::coarsePitch(t.diameter); c > 0) t.pitch = c;   // pas gros par défaut
    }
    if (a.contains("pitch")) t.pitch = a.value("pitch").toDouble();
    if (a.value("whole_length").toBool(false)) {
        f.end = geom::ExtrudeEnd::ThroughAll;
        t.length = geom::threadWholeLength(f);
    } else if (a.contains("length")) {
        f.end = geom::ExtrudeEnd::Blind;
        t.length = a.value("length").toDouble();
        if (t.length > f.distance + 1e-9)
            return error(QStringLiteral("length %1 mm dépasse le cylindre (%2 mm) : réduis-la ou demande whole_length.")
                             .arg(t.length).arg(f.distance));
    } else if (f.end == geom::ExtrudeEnd::ThroughAll) {
        t.length = geom::threadWholeLength(f);   // le pas a pu changer
    } else {
        t.length = std::min(f.distance, (t.internal ? 1.5 : 2.0) * t.diameter);
    }
    t.leftHand = a.value("left_hand").toBool(false);
    if (geom::IoResult r = geom::validateThread(t); !r.ok) return error(QString::fromStdString(r.message));
    if (geom::IoResult r = geom::checkThreadFits(t, 2.0 * f.radius); !r.ok) return error(QString::fromStdString(r.message));
    return applySolid(f, part, {});
}

// Direction / axe : "X", "Y", "Z", nom d'un axe de référence, ou {"part", "edge"} (droite : direction ; cercle : son axe) /
// {"part", "face"} (axe d'un cylindre).
bool AiTools::readAxisArg(const QJsonValue& v, gp_Pnt& p, gp_Dir& d, QString& label, QString& err) const {
    if (v.isString()) {
        const QString ax = v.toString().toUpper();
        if (ax == "X" || ax == "Y" || ax == "Z") {
            p = gp::Origin();
            d = ax == "X" ? gp::DX() : ax == "Y" ? gp::DY() : gp::DZ();
            label = QStringLiteral("axe %1").arg(ax);
            return true;
        }
        for (const geom::RefAxis& ra : m_doc.refAxes())
            if (QString::fromStdString(ra.name).compare(v.toString(), Qt::CaseInsensitive) == 0) {
                p = gp_Pnt(ra.ox, ra.oy, ra.oz);
                d = gp_Dir(ra.dx, ra.dy, ra.dz);
                label = QString::fromStdString(ra.name);
                return true;
            }
        err = QStringLiteral("axe « %1 » inconnu (\"X\", \"Y\", \"Z\", nom d'un axe de référence ou {\"part\", \"edge\"|\"face\"}).").arg(v.toString());
        return false;
    }
    const QJsonObject o = v.toObject();
    int ap = -1;
    if (!partIndex(m_doc, o.value("part"), ap, err)) return false;
    geom::RefAxis ax;
    geom::IoResult r;
    if (o.contains("edge")) {
        const TopTools_IndexedMapOfShape edges = mapOf(m_doc.part(ap).shape, TopAbs_EDGE);
        const int id = o.value("edge").toInt();
        if (id < 1 || id > edges.Extent()) { err = QStringLiteral("arête E%1 inexistante.").arg(id); return false; }
        r = geom::axisOfEdge(TopoDS::Edge(edges(id)), ax);
        label = QStringLiteral("arête E%1").arg(id);
    } else {
        const TopTools_IndexedMapOfShape faces = mapOf(m_doc.part(ap).shape, TopAbs_FACE);
        const int id = o.value("face").toInt();
        if (id < 1 || id > faces.Extent()) { err = QStringLiteral("face F%1 inexistante.").arg(id); return false; }
        r = geom::axisOfFace(TopoDS::Face(faces(id)), ax);
        label = QStringLiteral("axe de F%1").arg(id);
    }
    if (!r.ok) { err = QString::fromStdString(r.message); return false; }
    p = gp_Pnt(ax.ox, ax.oy, ax.oz);
    d = gp_Dir(ax.dx, ax.dy, ax.dz);
    return true;
}

// Bêta 0.15 : répétition de composants (copies des pièces, géométrie partagée).
AiTools::Result AiTools::patternComponents(const QJsonObject& a) {
    QString err;
    std::vector<int> parts;
    for (const QJsonValue& v : a.value("parts").toArray()) {
        int p = -1;
        if (!partIndex(m_doc, v, p, err)) return error(err);
        if (std::find(parts.begin(), parts.end(), p) == parts.end()) parts.push_back(p);
    }
    if (parts.empty()) return error(QStringLiteral("« parts » : numéros des pièces à répéter attendus."));
    const bool circular = a.value("type").toString(QStringLiteral("linear")) == QLatin1String("circular");
    const int count = a.value("count").toInt(0);
    if (count < 2 || count > 500) return error(QStringLiteral("« count » : 2 à 500 positions (original compris)."));
    gp_Pnt p;
    gp_Dir d;
    QString label;
    if (!readAxisArg(a.value(circular ? "axis" : "direction"), p, d, label, err)) return error(err);
    if (a.value("reverse").toBool(false)) d.Reverse();
    std::vector<gp_Trsf> moves;
    QString how;
    if (circular) {
        const double angle = a.value("angle").toDouble(360);
        if (std::abs(angle) < 1e-9 || std::abs(angle) > 360 + 1e-9) return error(QStringLiteral("« angle » : de -360 à 360°, non nul."));
        const bool equal = a.value("equal_spacing").toBool(true);
        moves = geom::circularPatternTransforms(p, d, count, angle, equal);
        how = QStringLiteral("%1 positions autour de %2, %3°%4").arg(count).arg(label, n(angle), equal ? QStringLiteral(" (réparties)") : QString());
    } else {
        const double spacing = a.value("spacing").toDouble(0);
        if (std::abs(spacing) < 1e-9) return error(QStringLiteral("« spacing » : pas non nul attendu (mm)."));
        moves = geom::linearPatternTransforms(d, spacing, count, nullptr, 0, 1);
        how = QStringLiteral("%1 positions selon %2, pas %3 mm").arg(count).arg(label, n(spacing));
    }
    geom::ComponentPattern pt;
    for (int i : parts) {
        if (m_doc.patternOfCopy(m_doc.part(i).id) >= 0)
            return error(QStringLiteral("la pièce %1 est une copie d'une répétition : répétez l'original.").arg(i + 1));
        pt.sources.push_back(m_doc.part(i).id);
    }
    pt.circular = circular;
    pt.ox = p.X();
    pt.oy = p.Y();
    pt.oz = p.Z();
    pt.dx = d.X();
    pt.dy = d.Y();
    pt.dz = d.Z();
    pt.axisLabel = label.toStdString();
    pt.count = count;
    pt.step = circular ? a.value("angle").toDouble(360) : a.value("spacing").toDouble(0);
    pt.equal = a.value("equal_spacing").toBool(true);
    (void)moves;
    const int edit = a.value("pattern").toInt(0);   // modifier la répétition n° (describe_document)
    if (a.contains("pattern") && (edit < 1 || edit > int(m_doc.patterns().size())))
        return error(QStringLiteral("« pattern » : numéro de répétition de 1 à %1 (describe_document).").arg(m_doc.patterns().size()));
    checkpoint();
    const int first = m_doc.count();
    int added = 0;
    if (edit > 0) {
        pt.name = m_doc.patterns()[size_t(edit - 1)].name;
        if (const geom::IoResult r = m_doc.updatePattern(edit - 1, pt); !r.ok) return error(QString::fromStdString(r.message));
        added = m_doc.count() - first;
    } else {
        added = m_doc.addPattern(pt);
        if (added < 0) return error(QStringLiteral("répétition refusée (valeurs invalides)."));
    }
    QStringList names;
    for (int i = first; i < m_doc.count(); ++i) names << QStringLiteral("%1 « %2 »").arg(i + 1).arg(QString::fromStdString(m_doc.part(i).name));
    if (edit > 0)
        return okText(QStringLiteral("Répétition %1 modifiée (%2) ; %3 copie(s) en plus ou en moins.").arg(edit).arg(how).arg(added), true);
    return okText(QStringLiteral("%1 copie(s) ajoutée(s) (%2) : pièces %3. Elles suivent les pièces répétées (répétition %4 : la "
                                 "modifier par pattern_components avec « pattern »).")
                      .arg(added).arg(how, names.join(QStringLiteral(", "))).arg(m_doc.patterns().size()), true);
}

AiTools::Result AiTools::pattern(const QJsonObject& a, geom::FeatureKind kind) {
    int part = -1;
    QString err;
    if (!partIndex(m_doc, a.value("part"), part, err)) return error(err);
    const std::vector<geom::Feature>& h = m_doc.part(part).history;
    geom::Feature f;
    f.kind = kind;
    f.op = geom::FeatureOp::Add;
    f.wholeBody = kind == geom::FeatureKind::Mirror && a.value("whole_part").toBool(false);
    if (!f.wholeBody) {
        for (const QJsonValue& v : a.value("features").toArray()) {
            const int k = v.toInt() - 1;
            if (k < 0 || k >= int(h.size()))
                return error(QStringLiteral("fonction %1 inexistante (la pièce en a %2 ; numéros de describe_document).").arg(v.toInt()).arg(h.size()));
            if (!geom::isPatternable(h[size_t(k)].kind))
                return error(QStringLiteral("« %1 » ne peut pas être reproduite : seules les extrusions, enlèvements, révolutions, boîtes, "
                                            "cylindres, répétitions et symétries de fonctions le peuvent.").arg(QString::fromStdString(h[size_t(k)].name)));
            f.sources.push_back(h[size_t(k)].id);
        }
        if (f.sources.empty()) return error(kind == geom::FeatureKind::Mirror ? QStringLiteral("« features » (numéros) ou « whole_part »: true attendu.")
                                                                             : QStringLiteral("« features » : numéros des fonctions à répéter attendus."));
    }
    // Direction / axe : "X", "Y", "Z", nom d'un axe de référence, ou {"part", "edge"} (droite : direction ; cercle : son axe) /
    // {"part", "face"} (axe d'un cylindre).
    auto readAxis = [&](const QJsonValue& v, gp_Pnt& p, gp_Dir& d, QString& label) { return readAxisArg(v, p, d, label, err); };
    if (kind == geom::FeatureKind::LinearPattern) {
        gp_Pnt p;
        gp_Dir d;
        QString label;
        if (!readAxis(a.value("direction"), p, d, label)) return error(err);
        if (a.value("reverse").toBool(false)) d.Reverse();
        f.dir1x = d.X(); f.dir1y = d.Y(); f.dir1z = d.Z();
        f.dirLabel = label.toStdString();
        f.distance = a.value("spacing").toDouble();
        f.count1 = a.value("count").toInt(0);
        if (a.contains("direction2")) {
            if (!readAxis(a.value("direction2"), p, d, label)) return error(err);
            if (a.value("reverse2").toBool(false)) d.Reverse();
            f.twoSided = true;
            f.dir2x = d.X(); f.dir2y = d.Y(); f.dir2z = d.Z();
            f.dir2Label = label.toStdString();
            f.side2.distance = a.value("spacing2").toDouble();
            f.count2 = a.value("count2").toInt(0);
        }
    } else if (kind == geom::FeatureKind::CircularPattern) {
        gp_Pnt p;
        gp_Dir d;
        QString label;
        if (!readAxis(a.value("axis"), p, d, label)) return error(err);
        f.axisX = p.X(); f.axisY = p.Y(); f.axisZ = p.Z();
        f.dir1x = d.X(); f.dir1y = d.Y(); f.dir1z = d.Z();
        f.dirLabel = label.toStdString();
        f.count1 = a.value("count").toInt(0);
        f.angle = a.value("angle").toDouble(360);
        f.equalSpacing = a.value("equal_spacing").toBool(true);
    } else {
        QString label;
        if (!resolvePlane(m_doc, a.value("plane"), f.frame, label, err)) return error(err);
        f.sketchLabel = label.toStdString();
    }
    if (h.empty()) {
        if (!f.wholeBody) return error(QStringLiteral("pièce sans historique (importée) : seule la symétrie de toute la pièce (whole_part) s'applique."));
        TopoDS_Shape s;
        if (geom::IoResult r = geom::mirrorBody(m_doc.part(part).shape, f.frame, s); !r.ok) return error(QString::fromStdString(r.message));
        checkpoint();
        m_doc.replace(part, s);
        return okText(QStringLiteral("Symétrie appliquée. ") + partReport(part), true);
    }
    std::vector<geom::Feature> test = h;
    f.name = featureName(part, kind, f.op).toStdString();
    test.push_back(f);
    TopoDS_Shape s;
    std::string warning;
    if (geom::IoResult r = geom::rebuildPart(test, s, nullptr, &warning); !r.ok) return error(QString::fromStdString(r.message));
    // Copies toutes hors de la pièce (mauvais sens) : refusé pour que l'IA corrige ; sinon l'avertissement est rapporté.
    if (!warning.empty() && std::abs(geom::computeProps(s).volume - geom::computeProps(m_doc.part(part).shape).volume) <=
                                1e-7 * std::max(1.0, geom::computeProps(m_doc.part(part).shape).volume))
        return error(QString::fromStdString(warning) + QStringLiteral(" Pièce inchangée."));
    checkpoint();
    m_doc.replace(part, s);
    m_doc.setHistory(part, std::move(test));
    QString text = QStringLiteral("« %1 » ajoutée. ").arg(QString::fromStdString(f.name)) + partReport(part);
    if (!warning.empty()) text += QStringLiteral("\nAttention : ") + QString::fromStdString(warning);
    return okText(text, true);
}

AiTools::Result AiTools::createRefPlane(const QJsonObject& a) {
    const QString method = a.value("method").toString();
    geom::Frame3 out, base;
    QString label, err, def;
    if (method == "offset") {
        if (!resolvePlane(m_doc, a.value("base"), base, label, err)) return error(err);
        const double d = a.value("distance").toDouble();
        geom::planeOffset(base, d, out);
        def = QStringLiteral("Décalé de %1 mm de %2").arg(n(d), label);
    } else if (method == "angle") {
        if (!resolvePlane(m_doc, a.value("base"), base, label, err)) return error(err);
        const double ang = a.value("angle").toDouble();
        const QJsonValue axv = a.value("axis");
        geom::IoResult r;
        QString axisName;
        if (axv.isString()) {
            const QString ax = axv.toString().toUpper();
            gp_Vec dir = ax == "X" ? gp_Vec(1, 0, 0) : ax == "Y" ? gp_Vec(0, 1, 0) : ax == "Z" ? gp_Vec(0, 0, 1) : gp_Vec();
            gp_Pnt at = gp::Origin();
            axisName = QStringLiteral("l'axe %1 de l'origine").arg(ax);
            if (dir.Magnitude() < 0.5)   // axe de référence par son nom
                for (const geom::RefAxis& ra : m_doc.refAxes())
                    if (QString::fromStdString(ra.name).compare(axv.toString(), Qt::CaseInsensitive) == 0) {
                        dir = gp_Vec(ra.dx, ra.dy, ra.dz);
                        at = gp_Pnt(ra.ox, ra.oy, ra.oz);
                        axisName = QString::fromStdString(ra.name);
                    }
            if (dir.Magnitude() < 0.5) return error(QStringLiteral("axis : \"X\", \"Y\", \"Z\", nom d'un axe de référence ou {\"part\", \"edge\"}."));
            r = geom::planeAngledAboutLine(base, at, dir, ang, out);
        } else {
            const QJsonObject eo = axv.toObject();
            int part = -1;
            if (!partIndex(m_doc, eo.value("part"), part, err)) return error(err);
            const TopTools_IndexedMapOfShape edges = mapOf(m_doc.part(part).shape, TopAbs_EDGE);
            const int id = eo.value("edge").toInt();
            if (id < 1 || id > edges.Extent()) return error(QStringLiteral("arête E%1 inexistante.").arg(id));
            r = geom::planeAngled(base, TopoDS::Edge(edges(id)), ang, out);
            axisName = QStringLiteral("l'arête E%1").arg(id);
        }
        if (!r.ok) return error(QString::fromStdString(r.message));
        def = QStringLiteral("Incliné de %1° sur %2, autour de %3").arg(n(ang), label, axisName);
    } else if (method == "three_points") {
        const QJsonArray pts = a.value("points").toArray();
        gp_Vec v[3];
        if (pts.size() != 3 || !readVec3(pts[0], v[0]) || !readVec3(pts[1], v[1]) || !readVec3(pts[2], v[2]))
            return error(QStringLiteral("points : 3 points [x, y, z] attendus."));
        if (geom::IoResult r = geom::planeThreePoints(gp_Pnt(v[0].XYZ()), gp_Pnt(v[1].XYZ()), gp_Pnt(v[2].XYZ()), out); !r.ok)
            return error(QString::fromStdString(r.message));
        def = QStringLiteral("Par 3 points");
    } else if (method == "mid") {
        geom::Frame3 b2;
        QString l2;
        if (!resolvePlane(m_doc, a.value("base"), base, label, err) || !resolvePlane(m_doc, a.value("base2"), b2, l2, err)) return error(err);
        if (geom::IoResult r = geom::planeMid(base, b2, out); !r.ok) return error(QString::fromStdString(r.message));
        def = QStringLiteral("Plan milieu de %1 et %2").arg(label, l2);
    } else if (method == "normal_to_edge") {
        int part = -1;
        if (!partIndex(m_doc, a.value("part"), part, err)) return error(err);
        const TopTools_IndexedMapOfShape edges = mapOf(m_doc.part(part).shape, TopAbs_EDGE);
        const int id = a.value("edge").toInt();
        if (id < 1 || id > edges.Extent()) return error(QStringLiteral("arête E%1 inexistante.").arg(id));
        const double pos = a.value("position").toDouble(0.5);
        if (geom::IoResult r = geom::planeNormalToEdge(TopoDS::Edge(edges(id)), pos, out); !r.ok) return error(QString::fromStdString(r.message));
        def = QStringLiteral("Perpendiculaire à l'arête E%1, à %2 % de sa longueur").arg(id).arg(n(pos * 100));
    } else if (method == "normal_to_axis") {
        const QString an = a.value("axis").toString();
        geom::RefAxis found;
        bool ok = false;
        for (const geom::RefAxis& ra : m_doc.refAxes())
            if (QString::fromStdString(ra.name).compare(an, Qt::CaseInsensitive) == 0) { found = ra; ok = true; }
        const QString up = an.toUpper();
        if (!ok && (up == "X" || up == "Y" || up == "Z")) {
            found.dx = up == "X"; found.dy = up == "Y"; found.dz = up == "Z";
            ok = true;
        }
        if (!ok) return error(QStringLiteral("axis : nom d'un axe de référence, ou \"X\", \"Y\", \"Z\"."));
        gp_Vec pt;
        if (!readVec3(a.value("point"), pt)) return error(QStringLiteral("point : [x, y, z] attendu."));
        if (geom::IoResult r = geom::planeNormalToAxis(found, gp_Pnt(pt.XYZ()), out); !r.ok) return error(QString::fromStdString(r.message));
        def = QStringLiteral("Perpendiculaire à %1 par %2").arg(an, p3(pt));
    } else {
        return error(QStringLiteral("method : offset, angle, three_points, mid, normal_to_edge ou normal_to_axis."));
    }
    geom::RefPlane rp;
    rp.name = a.value("name").toString().trimmed().toStdString();
    if (rp.name.empty()) rp.name = geom::nextPlaneName(m_doc.refPlanes());
    for (const geom::RefPlane& o : m_doc.refPlanes())
        if (o.name == rp.name) return error(QStringLiteral("un plan s'appelle déjà « %1 ».").arg(QString::fromStdString(rp.name)));
    rp.frame = out;
    geom::normalizeFrame(rp.frame);
    rp.definition = def.toStdString();
    checkpoint();
    m_doc.addRefPlane(rp);
    return okText(QStringLiteral("Plan « %1 » créé (%2) : %3").arg(QString::fromStdString(rp.name), def, frameText(rp.frame)), true);
}

AiTools::Result AiTools::createRefAxis(const QJsonObject& a) {
    const QString method = a.value("method").toString();
    geom::RefAxis ax;
    geom::IoResult r;
    QString def, err;
    auto elem = [&](TopAbs_ShapeEnum t, TopoDS_Shape& out, QString& what) {
        int part = -1;
        if (!partIndex(m_doc, a.value("part"), part, err)) return false;
        const TopTools_IndexedMapOfShape m = mapOf(m_doc.part(part).shape, t);
        const QString letter = t == TopAbs_EDGE ? QStringLiteral("E") : QStringLiteral("F");
        const int id = a.value(t == TopAbs_EDGE ? "edge" : "face").toInt();
        if (id < 1 || id > m.Extent()) { err = QStringLiteral("%1%2 inexistante.").arg(letter).arg(id); return false; }
        out = m(id);
        what = QStringLiteral("%1%2 de « %3 »").arg(letter).arg(id).arg(QString::fromStdString(m_doc.part(part).name));
        return true;
    };
    if (method == "edge" || method == "face") {
        TopoDS_Shape s;
        QString what;
        if (!elem(method == "edge" ? TopAbs_EDGE : TopAbs_FACE, s, what)) return error(err);
        r = method == "edge" ? geom::axisOfEdge(TopoDS::Edge(s), ax) : geom::axisOfFace(TopoDS::Face(s), ax);
        def = QStringLiteral("Axe de %1").arg(what);
    } else if (method == "two_points") {
        const QJsonArray pts = a.value("points").toArray();
        gp_Vec p, q;
        if (pts.size() != 2 || !readVec3(pts[0], p) || !readVec3(pts[1], q)) return error(QStringLiteral("points : 2 points [x, y, z]."));
        r = geom::axisTwoPoints(gp_Pnt(p.XYZ()), gp_Pnt(q.XYZ()), ax);
        def = QStringLiteral("Par 2 points");
    } else if (method == "two_planes") {
        geom::Frame3 b1, b2;
        QString l1, l2;
        if (!resolvePlane(m_doc, a.value("base"), b1, l1, err) || !resolvePlane(m_doc, a.value("base2"), b2, l2, err)) return error(err);
        r = geom::axisTwoPlanes(b1, b2, ax);
        def = QStringLiteral("Intersection de %1 et %2").arg(l1, l2);
    } else {
        return error(QStringLiteral("method : edge, face, two_points ou two_planes."));
    }
    if (!r.ok) return error(QString::fromStdString(r.message));
    ax.name = a.value("name").toString().trimmed().toStdString();
    if (ax.name.empty()) ax.name = geom::nextAxisName(m_doc.refAxes());
    for (const geom::RefAxis& o : m_doc.refAxes())
        if (o.name == ax.name) return error(QStringLiteral("un axe s'appelle déjà « %1 ».").arg(QString::fromStdString(ax.name)));
    ax.definition = def.toStdString();
    checkpoint();
    m_doc.refAxesMut().push_back(ax);
    return okText(QStringLiteral("Axe « %1 » créé (%2) : passe par %3, direction %4.")
                      .arg(QString::fromStdString(ax.name), def, p3(ax.ox, ax.oy, ax.oz), p3(ax.dx, ax.dy, ax.dz)), true);
}

AiTools::Result AiTools::createRefPoint(const QJsonObject& a) {
    const QString method = a.value("method").toString("coordinates");
    gp_Pnt p;
    QString def, err;
    if (method == "coordinates") {
        gp_Vec v;
        if (!readVec3(a.value("position"), v)) return error(QStringLiteral("position : [x, y, z] attendu."));
        p = gp_Pnt(v.XYZ());
        def = QStringLiteral("Par coordonnées");
    } else if (method == "edge_center" || method == "face_center") {
        int part = -1;
        if (!partIndex(m_doc, a.value("part"), part, err)) return error(err);
        const bool edge = method == "edge_center";
        const QString letter = edge ? QStringLiteral("E") : QStringLiteral("F");
        const TopTools_IndexedMapOfShape m = mapOf(m_doc.part(part).shape, edge ? TopAbs_EDGE : TopAbs_FACE);
        const int id = a.value(edge ? "edge" : "face").toInt();
        if (id < 1 || id > m.Extent()) return error(QStringLiteral("%1%2 inexistante.").arg(letter).arg(id));
        const geom::IoResult r = edge ? geom::pointCenterOfEdge(TopoDS::Edge(m(id)), p) : geom::pointCenterOfFace(TopoDS::Face(m(id)), p);
        if (!r.ok) return error(QString::fromStdString(r.message));
        def = QStringLiteral("Centre de %1%2").arg(letter).arg(id);
    } else {
        return error(QStringLiteral("method : coordinates, edge_center ou face_center."));
    }
    geom::RefPoint rp;
    rp.name = a.value("name").toString().trimmed().toStdString();
    if (rp.name.empty()) rp.name = geom::nextPointName(m_doc.refPoints());
    for (const geom::RefPoint& o : m_doc.refPoints())
        if (o.name == rp.name) return error(QStringLiteral("un point s'appelle déjà « %1 ».").arg(QString::fromStdString(rp.name)));
    rp.x = p.X(); rp.y = p.Y(); rp.z = p.Z();
    rp.definition = def.toStdString();
    checkpoint();
    m_doc.refPointsMut().push_back(rp);
    return okText(QStringLiteral("Point « %1 » créé en %2 (%3).").arg(QString::fromStdString(rp.name), p3(p), def), true);
}

AiTools::Result AiTools::editFeature(const QJsonObject& a) {
    int part = -1;
    QString err;
    if (!partIndex(m_doc, a.value("part"), part, err)) return error(err);
    std::vector<geom::Feature> h = m_doc.part(part).history;
    const int k = a.value("feature").toInt() - 1;
    if (k < 0 || k >= int(h.size())) return error(QStringLiteral("fonction %1 inexistante (la pièce en a %2).").arg(k + 1).arg(h.size()));
    geom::Feature& f = h[size_t(k)];
    bool any = false;
    // Valeur : nombre (lien éventuel à une cote nommée retiré) ou texte citant des cotes nommées (« largeur / 2 »),
    // gardé dans la fonction pour suivre la cote.
    core::Variables vars;
    {
        std::vector<geom::NamedValue> copy = m_doc.variables();
        project::recomputeVariables(copy, vars);
    }
    QString exprErr;
    auto value = [&](const char* key, const char* exprKey, double& field, bool length) {
        if (!a.contains(key) || !exprErr.isEmpty()) return;
        const QJsonValue v = a.value(key);
        any = true;
        if (!v.isString()) {
            field = v.toDouble(field);
            f.exprs.erase(exprKey);
            return;
        }
        const QString text = v.toString().trimmed();
        QString e;
        const std::optional<double> r = core::evaluateExpression(text, length, &e, &vars);
        if (!r) { exprErr = QStringLiteral("%1 « %2 » : %3").arg(QString::fromUtf8(key), text, e); return; }
        field = *r;
        if (core::usesVariables(text)) f.exprs[exprKey] = text.toStdString();
        else f.exprs.erase(exprKey);
    };
    auto num = [&](const char* key, double& field) { value(key, key, field, true); };
    auto count = [&](const char* key, int& field) {
        double d = field;
        value(key, key, d, false);
        field = int(std::lround(d));
    };
    switch (f.kind) {
    case geom::FeatureKind::Extrude:
        if (a.contains("end")) {
            geom::ExtrudeSide sd = geom::side1Of(f);
            if (!readSide(a.value("end").toObject(), m_doc, sd, err)) return error(err);
            geom::setSide1(f, sd);
            any = true;
        }
        num("distance", f.distance);
        if (a.contains("reverse")) { f.reverse = a.value("reverse").toBool(); any = true; }
        break;
    case geom::FeatureKind::Revolve: value("angle", "angle", f.angle, false); break;
    case geom::FeatureKind::Fillet: num("radius", f.radius); break;
    case geom::FeatureKind::Chamfer: num("distance", f.distance); break;
    case geom::FeatureKind::Box: num("sx", f.sx); num("sy", f.sy); num("sz", f.sz); break;
    case geom::FeatureKind::Cylinder: num("radius", f.radius); num("height", f.height); break;
    case geom::FeatureKind::Move:
        value("dx", "mx", f.mx, true);
        value("dy", "my", f.my, true);
        value("dz", "mz", f.mz, true);
        break;
    case geom::FeatureKind::Shell: num("thickness", f.distance); break;
    case geom::FeatureKind::SheetMetal: num("thickness", f.sheet.thickness); num("radius", f.sheet.radius); break;
    case geom::FeatureKind::LinearPattern:
        num("spacing", f.distance);
        num("spacing2", f.side2.distance);
        count("count", f.count1);
        count("count2", f.count2);
        break;
    case geom::FeatureKind::CircularPattern:
        value("angle", "angle", f.angle, false);
        count("count", f.count1);
        break;
    default: return error(QStringLiteral("cette fonction (%1) n'a pas de paramètre modifiable ici.").arg(QString::fromStdString(f.name)));
    }
    if (!exprErr.isEmpty()) return error(exprErr + QStringLiteral(" (set_named_dimensions pour créer la cote ; pièce inchangée)"));
    if (!any) return error(QStringLiteral("aucun paramètre reconnu pour « %1 ».").arg(QString::fromStdString(f.name)));
    if ((f.kind == geom::FeatureKind::LinearPattern || f.kind == geom::FeatureKind::CircularPattern) &&
        (f.count1 < 1 || f.count1 > 1000 || f.count2 < 1 || f.count2 > 1000))
        return error(QStringLiteral("nombre de 1 à 1000 attendu (pièce inchangée)."));
    TopoDS_Shape s;
    size_t failed = 0;
    if (geom::IoResult r = geom::rebuildPart(h, s, &failed); !r.ok) return error(QString::fromStdString(r.message) + QStringLiteral(" (pièce inchangée)"));
    checkpoint();
    m_doc.replace(part, s);
    m_doc.setHistory(part, std::move(h));
    return okText(QStringLiteral("Modifié. ") + partReport(part), true);
}

AiTools::Result AiTools::setMaterial(const QJsonObject& a) {
    int part = -1;
    QString err;
    if (!partIndex(m_doc, a.value("part"), part, err)) return error(err);
    const QString want = a.value("material").toString().trimmed();
    const geom::IndustrialMaterial* found = geom::findMaterial(want.toStdString());
    if (!found)
        for (const geom::IndustrialMaterial& m : geom::materialLibrary())
            if (QString::fromStdString(m.name).compare(want, Qt::CaseInsensitive) == 0 ||
                QString::fromStdString(m.designation).contains(want, Qt::CaseInsensitive)) { found = &m; break; }
    if (!found) {
        QStringList close;
        for (const geom::IndustrialMaterial& m : geom::materialLibrary())
            if (QString::fromStdString(m.name).contains(want.section(' ', 0, 0), Qt::CaseInsensitive)) close << QString::fromStdString(m.name);
        return error(QStringLiteral("matériau « %1 » absent de la bibliothèque%2 (list_materials pour la liste).")
                         .arg(want, close.isEmpty() ? QString() : QStringLiteral(" ; proches : ") + close.mid(0, 10).join(", ")));
    }
    checkpoint();
    m_doc.setMaterial(part, found->name);
    m_doc.setColor(part, -1);
    return okText(QStringLiteral("Matériau %1 (%2 g/cm³). ").arg(QString::fromStdString(found->name), n(found->density)) + partReport(part), true);
}

AiTools::Result AiTools::listMaterials(const QJsonObject& a) const {
    const QString filter = a.value("filter").toString();
    QString t;
    QString family;
    for (const geom::IndustrialMaterial& m : geom::materialLibrary()) {
        const QString name = QString::fromStdString(m.name), fam = QString::fromStdString(m.family);
        if (!filter.isEmpty() && !name.contains(filter, Qt::CaseInsensitive) && !fam.contains(filter, Qt::CaseInsensitive) &&
            !QString::fromStdString(m.designation).contains(filter, Qt::CaseInsensitive))
            continue;
        if (fam != family) { t += QStringLiteral("\n%1 :").arg(fam); family = fam; }
        t += QStringLiteral("\n  %1 (%2 g/cm³)").arg(name, n(m.density));
    }
    return okText(t.isEmpty() ? QStringLiteral("Aucun matériau ne correspond.") : t.mid(1));
}

AiTools::Result AiTools::modifyPart(const QJsonObject& a) {
    int part = -1;
    QString err;
    if (!partIndex(m_doc, a.value("part"), part, err)) return error(err);
    const QString old = QString::fromStdString(m_doc.part(part).name);
    if (a.value("delete").toBool(false)) {
        checkpoint();
        m_doc.remove(part);
        return okText(QStringLiteral("« %1 » supprimée ; les pièces suivantes sont renumérotées.").arg(old), true);
    }
    bool any = false;
    if (a.contains("name")) { checkpoint(); m_doc.rename(part, a.value("name").toString().toStdString()); any = true; }
    if (a.contains("visible")) { checkpoint(); m_doc.setVisible(part, a.value("visible").toBool()); any = true; }
    if (!any) return error(QStringLiteral("rien à modifier (name, visible ou delete)."));
    return okText(partReport(part), true);
}

AiTools::Result AiTools::importParts(const std::vector<geom::NamedShape>& parts, const QString& fileName) {
    int added = 0;
    QString t;
    for (const geom::NamedShape& p : parts) {
        if (p.shape.IsNull()) continue;
        if (added == 0) checkpoint();
        const std::string name = p.name.empty() ? QFileInfo(fileName).completeBaseName().toStdString() : p.name;
        const int idx = m_doc.add(name, p.shape);
        m_doc.setAssembly(idx, p.assembly);   // arborescence du STEP gardée (bêta 0.8)
        m_doc.setProduct(idx, p.product);
        ++added;
        t += QStringLiteral("\n") + partReport(idx);
    }
    if (added == 0) return error(QStringLiteral("aucune pièce lisible dans « %1 ».").arg(fileName));
    return okText(QStringLiteral("%1 pièce(s) importée(s) de « %2 » :%3").arg(added).arg(fileName, t), true);
}

AiTools::Result AiTools::movePart(const QJsonObject& a) {
    int part = -1;
    QString err;
    if (!partIndex(m_doc, a.value("part"), part, err)) return error(err);
    const double dx = a.value("dx").toDouble(0), dy = a.value("dy").toDouble(0), dz = a.value("dz").toDouble(0);
    if (std::abs(dx) + std::abs(dy) + std::abs(dz) < 1e-12) return error(QStringLiteral("déplacement nul."));
    const unsigned pid = m_doc.part(part).id;
    auto followMates = [&] {   // contraintes d'assemblage : les références de la pièce suivent
        if (m_doc.mates().empty()) return;
        gp_Trsf t;
        t.SetTranslation(gp_Vec(dx, dy, dz));
        std::vector<geom::Mate> m = m_doc.mates();
        geom::transformMateRefs(m, pid, t);
        m_doc.setMates(std::move(m));
    };
    if (m_doc.part(part).history.empty()) {
        checkpoint();
        m_doc.replace(part, geom::translated(m_doc.part(part).shape, dx, dy, dz));
        followMates();
        return okText(QStringLiteral("Déplacée. ") + partReport(part), true);
    }
    geom::Feature f;
    f.kind = geom::FeatureKind::Move;
    f.op = geom::FeatureOp::Add;
    f.mx = dx; f.my = dy; f.mz = dz;
    Result r = applySolid(f, part, {});
    if (r.ok) followMates();
    return r;
}

AiTools::Result AiTools::measure(const QJsonObject& a) const {
    auto element = [&](const QJsonObject& o, TopoDS_Shape& s, QString& what, QString& err) {
        int part = -1;
        if (!partIndex(m_doc, o.value("part"), part, err)) return false;
        const TopoDS_Shape& ps = m_doc.part(part).shape;
        if (o.contains("face")) {
            const TopTools_IndexedMapOfShape m = mapOf(ps, TopAbs_FACE);
            const int id = o.value("face").toInt();
            if (id < 1 || id > m.Extent()) { err = QStringLiteral("face F%1 inexistante.").arg(id); return false; }
            s = m(id);
            what = QStringLiteral("F%1").arg(id);
        } else if (o.contains("edge")) {
            const TopTools_IndexedMapOfShape m = mapOf(ps, TopAbs_EDGE);
            const int id = o.value("edge").toInt();
            if (id < 1 || id > m.Extent()) { err = QStringLiteral("arête E%1 inexistante.").arg(id); return false; }
            s = m(id);
            what = QStringLiteral("E%1").arg(id);
        } else {
            s = ps;
            what = QStringLiteral("pièce %1").arg(part + 1);
        }
        return true;
    };
    TopoDS_Shape s1, s2;
    QString w1, w2, err;
    const QJsonObject first = a.contains("a") ? a.value("a").toObject() : a;
    if (!element(first, s1, w1, err)) return error(err);
    geom::MeasureResult r;
    if (a.contains("b")) {
        if (!element(a.value("b").toObject(), s2, w2, err)) return error(err);
        r = geom::measureTwo(s1, s2);
    } else {
        r = geom::measureOne(s1);
    }
    QString t = QString::fromStdString(r.title) + (w2.isEmpty() ? QStringLiteral(" (%1)").arg(w1) : QStringLiteral(" (%1 – %2)").arg(w1, w2));
    for (const geom::MeasureItem& it : r.items) t += QStringLiteral("\n  %1 : %2").arg(QString::fromStdString(it.label), QString::fromStdString(geom::formatValue(it)));
    return okText(t);
}

AiTools::Result AiTools::billOfMaterials(const QJsonObject& a) const {
    if (m_doc.empty()) return error(QStringLiteral("le document est vide."));
    geom::BomOptions o;
    o.groupIdentical = a.value("group").toBool(true);
    o.includeHidden = a.value("include_hidden").toBool(true);
    const auto& parts = m_doc.parts();
    const std::vector<geom::BomLine> lines = geom::buildBom(parts, [&parts](int i, std::string& label) {
        const geom::IndustrialMaterial* m = geom::findMaterial(parts[size_t(i)].material);
        if (!m) return 0.0;
        label = m->name;
        return m->density;
    }, o);
    QString t = QStringLiteral("Nomenclature (%1 ligne(s)) :").arg(lines.size());
    for (const geom::BomLine& l : lines) {
        QStringList nums;
        for (int i : l.parts) nums << QString::number(i + 1);
        t += QStringLiteral("\n  %1. « %2 » × %3 — %4").arg(l.item).arg(QString::fromStdString(l.name)).arg(l.quantity)
                 .arg(l.material.empty() ? QStringLiteral("sans matériau") : QString::fromStdString(l.material));
        if (l.unitMass >= 0) t += QStringLiteral(", %1 kg l'unité, %2 kg au total").arg(QString::number(l.unitMass, 'f', 4), QString::number(l.unitMass * l.quantity, 'f', 4));
        if (l.size[0] > 0) t += QStringLiteral(", encombrement %1 × %2 × %3 mm").arg(n(l.size[0]), n(l.size[1]), n(l.size[2]));
        t += QStringLiteral(" (pièce(s) %1)").arg(nums.join(QStringLiteral(", ")));
    }
    const geom::BomTotals tot = geom::bomTotals(lines);
    t += QStringLiteral("\nTotal : %1 pièce(s), %2 kg").arg(tot.pieces).arg(QString::number(tot.mass, 'f', 4));
    if (tot.unknownMass) t += QStringLiteral(" (%1 ligne(s) sans masse : matériau manquant ou pas de volume)").arg(tot.unknownMass);
    return okText(t);
}

AiTools::Result AiTools::checkInterferences(const QJsonObject& a) const {
    std::vector<int> parts;
    if (a.contains("parts")) {
        for (const QJsonValue& v : a.value("parts").toArray()) {
            int p = -1;
            QString err;
            if (!partIndex(m_doc, v, p, err)) return error(err);
            parts.push_back(p);
        }
    } else {
        for (int i = 0; i < m_doc.count(); ++i)
            if (m_doc.part(i).visible) parts.push_back(i);
    }
    std::vector<TopoDS_Shape> shapes;
    for (int p : parts) shapes.push_back(m_doc.part(p).shape);
    geom::InterferenceReport r;
    if (geom::IoResult res = geom::findInterferences(shapes, r); !res.ok) return error(QString::fromStdString(res.message));
    auto label = [&](int k) { return QStringLiteral("[%1] %2").arg(parts[size_t(k)] + 1).arg(QString::fromStdString(m_doc.part(parts[size_t(k)]).name)); };
    QString t = r.interferences.empty() ? QStringLiteral("Aucune interférence.") : QStringLiteral("Interférences :");
    for (const auto& p : r.interferences) {
        Bnd_Box b;
        BRepBndLib::Add(p.common, b);
        double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
        if (!b.IsVoid()) b.Get(x0, y0, z0, x1, y1, z1);
        t += QStringLiteral("\n  %1 et %2 : %3 mm³, zone %4 à %5").arg(label(p.a), label(p.b), n(p.volume), p3(x0, y0, z0), p3(x1, y1, z1));
    }
    for (const auto& [x, y] : r.contacts) t += QStringLiteral("\nEn contact (sans interférence) : %1 et %2").arg(label(x), label(y));
    for (int k : r.skipped) t += QStringLiteral("\nNon vérifiée (maillage, pas de solide exact) : %1").arg(label(k));
    for (const auto& [x, y] : r.failed) t += QStringLiteral("\nCalcul impossible : %1 et %2").arg(label(x), label(y));
    return okText(t);
}

AiTools::Result AiTools::massProperties(const QJsonObject& a) const {
    std::vector<int> parts;
    if (a.contains("part")) {
        int p = -1;
        QString err;
        if (!partIndex(m_doc, a.value("part"), p, err)) return error(err);
        parts.push_back(p);
    } else {
        for (int i = 0; i < m_doc.count(); ++i)
            if (m_doc.part(i).visible) parts.push_back(i);
    }
    double vol = 0, mass = 0, mx = 0, my = 0, mz = 0;
    bool allMat = true;
    QString t;
    for (int p : parts) {
        const geom::ShapeProps pr = geom::computeProps(m_doc.part(p).shape);
        if (!pr.hasVolume) continue;
        const geom::IndustrialMaterial* m = geom::findMaterial(m_doc.part(p).material);
        const double kg = m ? geom::massKg(pr.volume, m->density) : 0;
        allMat = allMat && m;
        vol += pr.volume;
        mass += kg;
        const double w = m ? kg : pr.volume;
        mx += pr.cx * w; my += pr.cy * w; mz += pr.cz * w;
        t += QStringLiteral("\n[%1] %2 mm³%3, centre de gravité %4").arg(p + 1).arg(n(pr.volume), m ? QStringLiteral(", %1 kg").arg(n(kg)) : QStringLiteral(" (sans matériau)"), p3(pr.cx, pr.cy, pr.cz));
    }
    const double wsum = allMat ? mass : vol;
    if (wsum > 0) t += QStringLiteral("\nTotal : %1 mm³%2, centre de gravité %3").arg(n(vol), allMat ? QStringLiteral(", %1 kg").arg(n(mass)) : QString(), p3(mx / wsum, my / wsum, mz / wsum));
    return okText(t.isEmpty() ? QStringLiteral("Aucun solide.") : t.mid(1));
}

// ---------------------------------------------------------------------------------------------------------------
// Mise en plan (bêta 0.14) : feuilles, vues, cotes, tolérances et annotations demandées en texte à l'assistant.

namespace {
std::vector<geom::DrawPart> drawPartsOf(const geom::Document& d) {
    std::vector<geom::DrawPart> out;
    for (const geom::Part& p : d.parts())
        if (!p.shape.IsNull()) out.push_back({p.name, p.shape, p.history});
    return out;
}

// Directions de vue : clés anglaises (ordre de ProjView) et mots français acceptés.
const char* kViewKeys[6] = {"top", "bottom", "front", "back", "left", "right"};
const char* kViewFr[6] = {"dessus", "dessous", "face", "arrière", "gauche", "droite"};
bool readView(const QJsonValue& v, geom::ProjView& out) {
    const QString s = v.toString().trimmed().toLower();
    for (int k = 0; k < 6; ++k)
        if (s == QLatin1String(kViewKeys[k]) || s == QString::fromUtf8(kViewFr[k]) || (k == 3 && s == QLatin1String("arriere"))) {
            out = geom::ProjView(k);
            return true;
        }
    return false;
}
QString viewKey(geom::ProjView v) { return QString::fromUtf8(kViewFr[int(v)]); }

const char* kDimKeys[9] = {"horizontal", "vertical", "aligned", "diameter", "radius", "angle", "chamfer", "parallel", "edge_point"};
const char* kNoteKeys[6] = {"text", "balloon", "surface", "gdt", "datum", "weld"};
const char* kDimFr[9] = {"horizontale", "verticale", "alignée", "diamètre", "rayon", "angle", "chanfrein", "entre arêtes", "arête-point"};
const char* kNoteFr[6] = {"texte", "bulle", "état de surface", "tolérance géométrique", "référence", "soudure"};

QString scaleText(double s) {
    if (s >= 1 - 1e-9) return QStringLiteral("%1:1").arg(n(s));
    return QStringLiteral("1:%1").arg(n(1 / s));
}
// Échelle : nombre (0.5) ou texte « 1:2 », « 2:1 ».
bool readScale(const QJsonValue& v, double& out) {
    if (v.isDouble()) {
        out = v.toDouble();
        return out > 0;
    }
    const QStringList p = v.toString().split(QLatin1Char(':'));
    if (p.size() != 2) return false;
    bool a = false, b = false;
    const double x = p[0].trimmed().replace(QLatin1Char(','), QLatin1Char('.')).toDouble(&a);
    const double y = p[1].trimmed().replace(QLatin1Char(','), QLatin1Char('.')).toDouble(&b);
    if (!a || !b || x <= 0 || y <= 0) return false;
    out = x / y;
    return true;
}
// Format : « A4 » (vertical), « A4 paysage », « A3 »… ou numéro interne.
bool readPaper(const QJsonValue& v, int& out) {
    if (v.isDouble()) {
        out = v.toInt();
        return out >= 0 && out < geom::paperCount();
    }
    const QString s = v.toString().trimmed().toLower();
    if (s.startsWith(QLatin1String("a4"))) {
        out = s.contains(QLatin1String("pay")) || s.contains(QLatin1String("land")) || s.contains(QLatin1String("horiz")) ? 1 : 0;
        return true;
    }
    for (int k = 2; k < geom::paperCount(); ++k)
        if (s.startsWith(QString::fromLatin1(geom::paperFormat(k).name).toLower())) {
            out = k;
            return true;
        }
    return false;
}

QString snapWord(const geom::DSnap& s) {
    if (s.anchor.kind == 1) return QStringLiteral("centre Ø %1").arg(n(2 * s.anchor.radius));
    if (s.anchor.kind == 2) return QStringLiteral("milieu d'arête");
    return QStringLiteral("sommet");
}

// Points d'accroche d'une vue, dans l'ordre de la composition (P1, P2…).
std::vector<geom::DSnap> viewSnaps(const geom::ComposedSheet& c, int view) {
    std::vector<geom::DSnap> out;
    for (const geom::DSnap& s : c.snaps)
        if (s.view == view) out.push_back(s);
    return out;
}

// Point désigné dans une vue : « P3 » (drawing_view_points) ou [x, y, z] (point 3D de la pièce, sommet ou centre).
// circle : il faut un centre de cercle.
// only : -1 tout point ; 1 centre de cercle ; 2 milieu d'arête droite (cote entre arêtes, bêta 0.15).
bool readSnap(const geom::ComposedSheet& c, int view, const QJsonValue& v, int only, geom::DSnap& out, QString& err) {
    const bool circle = only == 1;
    const std::vector<geom::DSnap> snaps = viewSnaps(c, view);
    if (snaps.empty()) {
        err = QStringLiteral("la vue %1 n'a aucun point d'accroche.").arg(view + 1);
        return false;
    }
    if (v.isString()) {
        QString t = v.toString().trimmed();
        if (t.startsWith(QLatin1Char('P'), Qt::CaseInsensitive)) t = t.mid(1);
        bool ok = false;
        const int k = t.toInt(&ok) - 1;
        if (!ok || k < 0 || k >= int(snaps.size())) {
            err = QStringLiteral("point « %1 » inconnu dans la vue %2 (P1 à P%3, voir drawing_view_points).").arg(v.toString()).arg(view + 1).arg(snaps.size());
            return false;
        }
        out = snaps[size_t(k)];
    } else {
        gp_Vec p;
        if (!readVec3(v, p)) {
            err = QStringLiteral("point attendu : « P3 » ou [x, y, z].");
            return false;
        }
        double best = 1e300;
        for (const geom::DSnap& s : snaps) {
            if (only >= 0 && s.anchor.kind != only) continue;
            const double d = std::hypot(s.anchor.p[0] - p.X(), s.anchor.p[1] - p.Y(), s.anchor.p[2] - p.Z());
            if (d < best) {
                best = d;
                out = s;
            }
        }
        if (best > 0.05) {
            err = QStringLiteral("aucun %1 de la vue %2 en %3 (le plus proche est à %4 mm) : voir drawing_view_points.")
                      .arg(circle ? QStringLiteral("centre de cercle") : only == 2 ? QStringLiteral("milieu d'arête") : QStringLiteral("point"))
                      .arg(view + 1).arg(p3(p.X(), p.Y(), p.Z()), best > 1e299 ? QStringLiteral("∞") : n(best));
            return false;
        }
    }
    if (circle && out.anchor.kind != 1) {
        err = QStringLiteral("il faut un centre de cercle (Ø) pour une cote de diamètre ou de rayon.");
        return false;
    }
    if (only == 2 && out.anchor.kind != 2) {
        err = QStringLiteral("il faut le milieu d'une arête droite (drawing_view_points, kind midpoint) pour une cote entre arêtes.");
        return false;
    }
    return true;
}

// Tolérance : {"type": "symmetric", "value"} | {"type": "deviation", "upper", "lower"} | {"type": "fit", "fit": "H7"} |
// {"type": "limits", "upper", "lower"} | {"type": "none"}.
bool readTolerance(const QJsonValue& v, geom::DTolerance& t, QString& err) {
    const QJsonObject o = v.toObject();
    const QString type = o.value("type").toString();
    t = geom::DTolerance{};
    if (type.isEmpty() || type == QLatin1String("none")) return true;
    if (type == QLatin1String("symmetric")) {
        t.kind = 1;
        t.upper = std::abs(o.value("value").toDouble(o.value("upper").toDouble()));
        if (t.upper <= 0) { err = QStringLiteral("tolérance symétrique : « value » > 0 attendu."); return false; }
        return true;
    }
    if (type == QLatin1String("deviation") || type == QLatin1String("limits")) {
        t.kind = type == QLatin1String("deviation") ? 2 : 4;
        t.upper = o.value("upper").toDouble();
        t.lower = o.value("lower").toDouble();
        if (!(t.upper > t.lower)) { err = QStringLiteral("écarts : « upper » doit dépasser « lower » (ex. upper 0.1, lower -0.05)."); return false; }
        return true;
    }
    if (type == QLatin1String("fit")) {
        t.kind = 3;
        t.fit = o.value("fit").toString().trimmed().toStdString();
        if (t.fit.empty()) { err = QStringLiteral("ajustement : « fit » attendu (ex. H7, g6)."); return false; }
        return true;
    }
    err = QStringLiteral("type de tolérance « %1 » inconnu (symmetric, deviation, fit, limits, none).").arg(type);
    return false;
}
QString toleranceText(const geom::DTolerance& t) {
    switch (t.kind) {
    case 1: return QStringLiteral(" ±%1").arg(n(t.upper));
    case 2: return QStringLiteral(" %1%2 / %3%4").arg(t.upper >= 0 ? "+" : "").arg(n(t.upper)).arg(t.lower >= 0 ? "+" : "").arg(n(t.lower));
    case 3: return QStringLiteral(" %1").arg(QString::fromStdString(t.fit));
    case 4: return QStringLiteral(" (limites %1 / %2)").arg(n(t.upper), n(t.lower));
    default: return {};
    }
}
} // namespace

void AiTools::setDrawingModel(geom::DrawingModel m) {
    checkpoint();
    m_doc.setDrawing(std::move(m));
}

geom::ComposedSheet AiTools::composeDrawingSheet(const geom::DSheet& sheet, geom::DSheet& prepared) const {
    prepared = sheet;
    geom::ComposeOptions o;
    o.decimalComma = false;
    if (prepared.bom || prepared.bomSheet) {
        const auto& parts = m_doc.parts();
        o.bom = geom::buildBom(parts, [&parts](int i, std::string& label) {
            const geom::IndustrialMaterial* m = geom::findMaterial(parts[size_t(i)].material);
            if (!m) return 0.0;
            label = m->name;
            return m->density;
        }, {});
    }
    for (const geom::DNote& nt : prepared.notes)
        if (nt.kind == geom::DNoteKind::Balloon && o.partItems.empty()) {
            const auto& parts = m_doc.parts();
            for (const geom::BomLine& l : geom::buildBom(parts, [](int, std::string&) { return 0.0; }, {}))
                for (const std::string& name : l.names) o.partItems[name] = l.item;
        }
    return geom::composeSheet(prepared, drawPartsOf(m_doc), o, *m_drawCache);
}

geom::ComposedSheet AiTools::composeDrawingSheet(int sheet, geom::DSheet& prepared) const {
    return composeDrawingSheet(m_doc.drawing().sheets[size_t(sheet)], prepared);
}

namespace {
// Feuille désignée (à partir de 1) ; absente : la dernière.
bool sheetIndex(const geom::Document& d, const QJsonValue& v, int& s, QString& err) {
    const int count = int(d.drawing().sheets.size());
    if (count == 0) { err = QStringLiteral("aucune feuille : crée-la d'abord avec create_drawing_sheet."); return false; }
    if (v.isUndefined() || v.isNull()) { s = count - 1; return true; }
    s = v.toInt() - 1;
    if (!v.isDouble() || s < 0 || s >= count) { err = QStringLiteral("feuille %1 inexistante (1 à %2).").arg(v.toInt()).arg(count); return false; }
    return true;
}
bool viewIndex(const geom::DSheet& sh, const QJsonValue& v, int& i, QString& err) {
    i = v.toInt() - 1;
    if (!v.isDouble() || i < 0 || i >= int(sh.views.size())) {
        err = QStringLiteral("vue %1 inexistante (1 à %2).").arg(v.toInt()).arg(sh.views.size());
        return false;
    }
    return true;
}
QString viewText(const geom::DSheet& sh, const geom::DSheet& prep, const geom::ComposedSheet& c, int i) {
    const geom::DView& v = sh.views[size_t(i)];
    QString kind;
    switch (v.kind) {
    case geom::DViewKind::Standard: kind = QStringLiteral("vue de %1").arg(viewKey(v.view)); break;
    case geom::DViewKind::Section:
        kind = QStringLiteral("coupe %1-%1 dans la vue %2").arg(QString::fromStdString(v.label)).arg(v.parent + 1);
        if (std::abs(v.angle) > 1e-9 && v.path.size() < 2) kind += QStringLiteral(" (oblique, trait à %1°)").arg(n(v.angle));
        break;
    case geom::DViewKind::Detail: kind = QStringLiteral("détail %1 (%2:1) de la vue %3").arg(QString::fromStdString(v.label), n(v.magnify)).arg(v.parent + 1); break;
    case geom::DViewKind::Auxiliary: kind = QStringLiteral("vue auxiliaire %1 de la vue %2").arg(QString::fromStdString(v.label)).arg(v.parent + 1); break;
    case geom::DViewKind::Flat: kind = QStringLiteral("développé de tôle"); break;
    }
    QString t = QStringLiteral("  V%1 : %2").arg(i + 1).arg(kind);
    if (!v.parts.empty()) {
        QStringList p;
        for (const std::string& s : v.parts) p << QStringLiteral("« %1 »").arg(QString::fromStdString(s));
        t += QStringLiteral(", pièces %1").arg(p.join(QStringLiteral(", ")));
    }
    if (i < int(prep.views.size())) t += QStringLiteral(", centre (%1 ; %2)").arg(n(prep.views[size_t(i)].x), n(prep.views[size_t(i)].y));
    if (i < int(c.views.size())) {
        const geom::DViewBox& b = c.views[size_t(i)];
        if (!b.ok) t += QStringLiteral(" — IMPOSSIBLE : %1").arg(QString::fromStdString(b.message));
        else if (b.rect.valid) t += QStringLiteral(", emprise x %1 à %2, y %3 à %4").arg(n(b.rect.xmin), n(b.rect.xmax), n(b.rect.ymin), n(b.rect.ymax));
    }
    if (v.align >= 0) t += QStringLiteral(", alignée sur V%1").arg(v.align + 1);
    if (v.autoDims) t += QStringLiteral(", cotation automatique");
    if (v.hiddenLines) t += QStringLiteral(", arêtes cachées");
    return t;
}
} // namespace

AiTools::Result AiTools::describeDrawing(const QJsonObject& a) const {
    const geom::DrawingModel& m = m_doc.drawing();
    if (m.empty()) return okText(QStringLiteral("Aucune mise en plan (create_drawing_sheet pour la commencer)."));
    QString t = QStringLiteral("Mise en plan : %1 feuille(s). Coordonnées en mm papier, origine en bas à gauche de la feuille.").arg(m.sheets.size());
    for (int s = 0; s < int(m.sheets.size()); ++s) {
        if (a.contains("sheet") && a.value("sheet").toInt() != s + 1) continue;
        const geom::DSheet& sh = m.sheets[size_t(s)];
        geom::DSheet prep;
        const geom::ComposedSheet c = composeDrawingSheet(s, prep);
        const geom::PaperFormat& f = geom::paperFormat(sh.paper);
        t += QStringLiteral("\nFeuille %1 : %2 (%3 × %4 mm), échelle %5, titre « %6 »%7")
                 .arg(s + 1).arg(QString::fromLatin1(f.name), n(f.width), n(f.height), scaleText(sh.scale), QString::fromStdString(sh.title.title),
                      sh.bom ? QStringLiteral(", nomenclature") : QString());
        if (!c.status.ok) t += QStringLiteral("\n  ERREUR de composition : %1").arg(QString::fromStdString(c.status.message));
        for (int i = 0; i < int(sh.views.size()); ++i) t += QLatin1Char('\n') + viewText(sh, prep, c, i);
        for (int i = 0; i < int(sh.dims.size()); ++i) {
            const geom::DDim& d = sh.dims[size_t(i)];
            t += QStringLiteral("\n  D%1 : cote %2 (vue %3)").arg(i + 1).arg(QString::fromUtf8(kDimFr[int(d.kind)])).arg(d.view + 1);
            if (i < int(c.dims.size())) {
                if (c.dims[size_t(i)].dangling) t += QStringLiteral(" — point introuvable (pièce modifiée)");
                else t += QStringLiteral(" = %1%2").arg(n(c.dims[size_t(i)].value), d.kind == geom::DDimKind::Angle ? QStringLiteral("°") : QStringLiteral(" mm"));
            }
            t += toleranceText(d.tol);
            if (!d.text.empty()) t += QStringLiteral(", texte « %1 »").arg(QString::fromStdString(d.text));
        }
        for (int i = 0; i < int(sh.notes.size()); ++i) {
            const geom::DNote& nt = sh.notes[size_t(i)];
            t += QStringLiteral("\n  N%1 : %2").arg(i + 1).arg(QString::fromUtf8(kNoteFr[int(nt.kind)]));
            if (nt.view >= 0) t += QStringLiteral(" (vue %1)").arg(nt.view + 1);
            if (!nt.symbol.empty()) t += QStringLiteral(" %1").arg(QString::fromStdString(nt.symbol));
            if (!nt.text.empty()) t += QStringLiteral(" « %1 »").arg(QString::fromStdString(nt.text));
            if (!nt.datums.empty()) t += QStringLiteral(" | %1").arg(QString::fromStdString(nt.datums));
        }
    }
    return okText(t);
}

AiTools::Result AiTools::drawingViewPoints(const QJsonObject& a) const {
    QString err;
    int s = -1, v = -1;
    if (!sheetIndex(m_doc, a.value("sheet"), s, err)) return error(err);
    if (!viewIndex(m_doc.drawing().sheets[size_t(s)], a.value("view"), v, err)) return error(err);
    geom::DSheet prep;
    const geom::ComposedSheet c = composeDrawingSheet(s, prep);
    if (v >= int(c.views.size()) || !c.views[size_t(v)].ok) return error(QStringLiteral("vue %1 impossible à calculer.").arg(v + 1));
    const std::vector<geom::DSnap> snaps = viewSnaps(c, v);
    const int max = std::max(1, a.value("max").toInt(150));
    const QString filter = a.value("kind").toString();
    QString t = QStringLiteral("Vue %1 : %2 point(s) d'accroche (point 3D de la pièce ; position sur la feuille en mm papier).").arg(v + 1).arg(snaps.size());
    int shown = 0;
    for (size_t k = 0; k < snaps.size() && shown < max; ++k) {
        const geom::DSnap& sn = snaps[k];
        if (filter == QLatin1String("vertex") && sn.anchor.kind != 0) continue;
        if (filter == QLatin1String("center") && sn.anchor.kind != 1) continue;
        if (filter == QLatin1String("midpoint") && sn.anchor.kind != 2) continue;
        t += QStringLiteral("\n  P%1 %2 %3 « %4 » — feuille (%5 ; %6)")
                 .arg(k + 1).arg(snapWord(sn), p3(sn.anchor.p[0], sn.anchor.p[1], sn.anchor.p[2]), QString::fromStdString(sn.anchor.part), n(sn.at.x), n(sn.at.y));
        ++shown;
    }
    if (shown < int(snaps.size()) && filter.isEmpty()) t += QStringLiteral("\n  … (max %1 ; filtre « kind » : vertex, center, midpoint)").arg(max);
    return okText(t);
}

AiTools::Result AiTools::createDrawingSheet(const QJsonObject& a) {
    const std::vector<geom::DrawPart> parts = drawPartsOf(m_doc);
    if (parts.empty()) return error(QStringLiteral("aucune pièce à mettre en plan."));
    std::vector<std::string> names;
    for (const QJsonValue& v : a.value("parts").toArray()) {
        int p = -1;
        QString err;
        if (!partIndex(m_doc, v, p, err)) return error(err);
        names.push_back(m_doc.part(p).name);
    }
    int paper = -1;
    double scale = 0;
    if (a.contains("paper") && !readPaper(a.value("paper"), paper)) return error(QStringLiteral("format inconnu (A4, A4 paysage, A3, A2, A1, A0)."));
    if (a.contains("scale") && !readScale(a.value("scale"), scale)) return error(QStringLiteral("échelle attendue : 1, 0.5, « 1:2 », « 2:1 »…"));
    geom::TitleBlock tb;
    const QJsonObject title = a.value("title").toObject();
    tb.title = (title.contains("title") ? title.value("title").toString()
                : names.size() == 1 ? QString::fromStdString(names.front())
                : m_doc.count() == 1 ? QString::fromStdString(m_doc.part(0).name) : QString()).toStdString();
    tb.drawingNumber = title.value("number").toString().toStdString();
    tb.author = title.value("author").toString().toStdString();
    tb.company = title.value("company").toString().toStdString();
    tb.material = title.value("material").toString().toStdString();
    tb.date = QDate::currentDate().toString(Qt::ISODate).toStdString();
    if (tb.material.empty()) {   // matériau unique des pièces montrées
        std::string mat;
        bool unique = true;
        for (const geom::Part& p : m_doc.parts()) {
            if (!names.empty() && std::find(names.begin(), names.end(), p.name) == names.end()) continue;
            if (mat.empty()) mat = p.material;
            else if (p.material != mat) unique = false;
        }
        if (unique) tb.material = mat;
    }
    const bool bom = a.contains("bom") ? a.value("bom").toBool() : (names.size() != 1 && parts.size() > 1);
    if (a.value("bom_sheet").toBool(false)) {   // bêta 0.16 : feuille de nomenclature seule
        geom::DSheet sh;
        sh.bomSheet = true;
        sh.paper = paper >= 0 ? paper : 0;
        sh.title = tb;
        geom::DrawingModel m = m_doc.drawing();
        for (geom::DSheet& o : m.sheets) o.bom = false;
        sh.title.sheet = QStringLiteral("%1/%1").arg(m.sheets.size() + 1).toStdString();
        m.sheets.push_back(sh);
        setDrawingModel(std::move(m));
        const int s = int(m_doc.drawing().sheets.size()) - 1;
        geom::DSheet prep;
        const geom::ComposedSheet c = composeDrawingSheet(s, prep);
        QString t = QStringLiteral("Feuille de nomenclature %1 créée (%2) : %3 colonne(s).").arg(s + 1).arg(QString::fromLatin1(geom::paperFormat(sh.paper).name)).arg(c.bomColumns);
        if (c.bomOverflow > 0) t += QStringLiteral(" ATTENTION : %1 ligne(s) ne tiennent pas, prends un format plus grand.").arg(c.bomOverflow);
        Result r = okText(t, true);
        r.drawing = true;
        return r;
    }
    bool fits = true;
    geom::DSheet sh = geom::defaultSheet(parts, names, tb, bom, paper, scale, &fits);
    if (!a.value("three_views").toBool(true)) sh.views.resize(1);   // face seulement
    for (geom::DView& v : sh.views) v.autoDims = a.value("auto_dimensions").toBool(false);
    geom::DrawingModel m = m_doc.drawing();
    sh.title.sheet = QStringLiteral("%1/%1").arg(m.sheets.size() + 1).toStdString();
    m.sheets.push_back(sh);
    setDrawingModel(std::move(m));
    const int s = int(m_doc.drawing().sheets.size()) - 1;
    geom::DSheet prep;
    const geom::ComposedSheet c = composeDrawingSheet(s, prep);
    QString t = QStringLiteral("Feuille %1 créée : %2, échelle %3.").arg(s + 1).arg(QString::fromLatin1(geom::paperFormat(sh.paper).name), scaleText(sh.scale));
    if (!fits) t += QStringLiteral(" ATTENTION : les vues ne tiennent pas dans ce format à cette échelle (choisis un format plus grand ou une échelle plus petite).");
    for (int i = 0; i < int(sh.views.size()); ++i) t += QLatin1Char('\n') + viewText(m_doc.drawing().sheets[size_t(s)], prep, c, i);
    Result r = okText(t, true);
    r.drawing = true;
    return r;
}

AiTools::Result AiTools::addDrawingView(const QJsonObject& a) {
    QString err;
    int s = -1;
    if (!sheetIndex(m_doc, a.value("sheet"), s, err)) return error(err);
    geom::DSheet sheet = m_doc.drawing().sheets[size_t(s)];
    geom::DSheet prep;
    const geom::ComposedSheet before = composeDrawingSheet(sheet, prep);
    const QString kind = a.value("kind").toString(QStringLiteral("standard"));
    geom::DView v;
    int parent = -1;
    auto needParent = [&]() {
        if (!viewIndex(sheet, a.value("parent"), parent, err)) return false;
        if (parent >= int(before.views.size()) || !before.views[size_t(parent)].ok) {
            err = QStringLiteral("la vue mère %1 n'est pas calculable.").arg(parent + 1);
            return false;
        }
        const geom::DViewKind pk = sheet.views[size_t(parent)].kind;
        if (pk == geom::DViewKind::Detail || pk == geom::DViewKind::Flat) {
            err = QStringLiteral("une coupe ou un détail se prend dans une vue standard, une coupe ou une vue auxiliaire.");
            return false;
        }
        return true;
    };
    // Point de la vue mère (P…, [x,y,z]) ou centre de son emprise.
    auto parentPoint = [&](const QJsonValue& pv, double& px, double& py) {
        const geom::DViewBox& b = before.views[size_t(parent)];
        if (pv.isUndefined() || pv.isNull()) {
            px = (b.rect.xmin + b.rect.xmax) / 2;
            py = (b.rect.ymin + b.rect.ymax) / 2;
            return true;
        }
        geom::DSnap sn;
        if (!readSnap(before, parent, pv, -1, sn, err)) return false;
        px = sn.at.x;
        py = sn.at.y;
        return true;
    };
    double prefX = 0, prefY = 0;
    QString what;
    if (kind == QLatin1String("standard")) {
        if (!readView(a.value("direction"), v.view)) return error(QStringLiteral("« direction » attendue : front, top, right, left, bottom, back."));
        for (const QJsonValue& pv : a.value("parts").toArray()) {
            int p = -1;
            if (!partIndex(m_doc, pv, p, err)) return error(err);
            v.parts.push_back(m_doc.part(p).name);
        }
        if (a.contains("align_to")) {
            int al = -1;
            if (!viewIndex(sheet, a.value("align_to"), al, err)) return error(err);
            v.align = al;
            const geom::DView& av = prep.views[size_t(al)];
            // Vue projetée : la direction indique de quel côté elle se pose (méthode européenne).
            v.alignX = true;
            for (double dx : {-1.0, 1.0})
                if (geom::projectedDirection(av.view, dx, 0) == v.view) v.alignX = false;
            if (v.parts.empty()) v.parts = av.parts;
        }
        v.autoDims = a.value("auto_dimensions").toBool(false);
        v.hiddenLines = a.value("hidden_lines").toBool(false);
        what = QStringLiteral("vue de %1").arg(viewKey(v.view));
        double xmax = geom::kFrameLeft + 20, ymid = geom::paperFormat(sheet.paper).height / 2;
        for (const geom::DViewBox& b : before.views)
            if (b.rect.valid) xmax = std::max(xmax, b.rect.xmax);
        prefX = xmax + 60;
        prefY = ymid;
        if (v.align >= 0) {
            const geom::DView& av = prep.views[size_t(v.align)];
            const geom::DViewBox& ab = before.views[size_t(v.align)];
            for (double sx : {-1.0, 1.0})
                for (double sy : {-1.0, 1.0})
                    for (int axis = 0; axis < 2; ++axis) {
                        const double dx = axis == 0 ? sx : 0, dy = axis == 1 ? sy : 0;
                        if (geom::projectedDirection(av.view, dx, dy) != v.view) continue;
                        const double w = ab.rect.xmax - ab.rect.xmin, h = ab.rect.ymax - ab.rect.ymin;
                        prefX = av.x + dx * (w + 40);
                        prefY = av.y + dy * (h + 40);
                    }
        }
    } else if (kind == QLatin1String("section")) {
        if (!needParent()) return error(err);
        v.kind = geom::DViewKind::Section;
        v.parent = parent;
        v.horizontal = a.value("orientation").toString(QStringLiteral("horizontal")) != QLatin1String("vertical");
        v.flip = a.value("flip").toBool(false);
        double px = 0, py = 0;
        if (!parentPoint(a.value("through"), px, py)) return error(err);
        const geom::DViewBox& b = before.views[size_t(parent)];
        v.cut = v.horizontal ? (py - b.origin.y) / b.k : (px - b.origin.x) / b.k;
        if (a.contains("angle")) {   // bêta 0.15 : coupe oblique, angle du trait (degrés, sens trigonométrique)
            const double ang = std::remainder(a.value("angle").toDouble(0), 180.0);
            if (!std::isfinite(ang)) return error(QStringLiteral("« angle » attendu en degrés."));
            if (std::abs(ang) > 1e-9 && std::abs(std::abs(ang) - 90) > 1e-9) {
                v.angle = ang;
                v.center = {(px - b.origin.x) / b.k, (py - b.origin.y) / b.k};
            } else if (std::abs(ang) > 1e-9) {
                v.horizontal = false;
                v.cut = (px - b.origin.x) / b.k;
            }
        }
        v.label = geom::nextViewLabel(m_doc.drawing());
        prefX = v.horizontal ? (b.rect.xmin + b.rect.xmax) / 2 : b.rect.xmax + (b.rect.xmax - b.rect.xmin) / 2 + 25;
        prefY = v.horizontal ? b.rect.ymin - (b.rect.ymax - b.rect.ymin) / 2 - 30 : (b.rect.ymin + b.rect.ymax) / 2;
        what = QStringLiteral("coupe %1-%1").arg(QString::fromStdString(v.label));
    } else if (kind == QLatin1String("detail")) {
        if (!needParent()) return error(err);
        v.kind = geom::DViewKind::Detail;
        v.parent = parent;
        double px = 0, py = 0;
        if (!parentPoint(a.value("center"), px, py)) return error(err);
        const geom::DViewBox& b = before.views[size_t(parent)];
        v.center = {(px - b.origin.x) / b.k, (py - b.origin.y) / b.k};
        v.radius = a.value("radius").toDouble(10);
        v.magnify = a.value("magnify").toDouble(2);
        if (v.radius <= 0 || v.magnify <= 0) return error(QStringLiteral("rayon et agrandissement > 0 attendus."));
        v.label = geom::nextViewLabel(m_doc.drawing());
        const double rp = v.radius * b.k;
        prefX = b.rect.xmax + rp * v.magnify + 25;
        prefY = (b.rect.ymin + b.rect.ymax) / 2;
        what = QStringLiteral("détail %1 (%2:1)").arg(QString::fromStdString(v.label), n(v.magnify));
    } else if (kind == QLatin1String("flat")) {
        int p = -1;
        if (!partIndex(m_doc, a.value("part"), p, err)) return error(err);
        const auto& h = m_doc.part(p).history;
        if (std::none_of(h.begin(), h.end(), [](const geom::Feature& f) { return f.kind == geom::FeatureKind::SheetMetal; }))
            return error(QStringLiteral("la pièce %1 n'est pas une tôle (fonction Tôle).").arg(p + 1));
        v.kind = geom::DViewKind::Flat;
        v.parts = {m_doc.part(p).name};
        double xmax = geom::kFrameLeft + 20;
        for (const geom::DViewBox& b : before.views)
            if (b.rect.valid) xmax = std::max(xmax, b.rect.xmax);
        prefX = xmax + 60;
        prefY = geom::paperFormat(sheet.paper).height / 2;
        what = QStringLiteral("développé de « %1 »").arg(QString::fromStdString(m_doc.part(p).name));
    } else {
        return error(QStringLiteral("« kind » attendu : standard, section, detail, flat."));
    }
    // Place : demandée, sinon la place libre la plus proche de la place naturelle.
    const bool placed = a.contains("x") && a.contains("y");
    v.x = placed ? a.value("x").toDouble() : prefX;
    v.y = placed ? a.value("y").toDouble() : prefY;
    geom::clampToSheet(sheet, v.x, v.y);
    sheet.views.push_back(v);
    const int idx = int(sheet.views.size()) - 1;
    geom::DSheet prep2;
    geom::ComposedSheet c = composeDrawingSheet(sheet, prep2);
    if (idx >= int(c.views.size()) || !c.views[size_t(idx)].ok)
        return error(QStringLiteral("vue impossible : %1").arg(idx < int(c.views.size()) ? QString::fromStdString(c.views[size_t(idx)].message) : QString()));
    bool crowded = false;
    if (!placed && v.align < 0) {
        const geom::Bounds2D r = c.views[size_t(idx)].rect;
        std::vector<geom::DViewBox> others(c.views.begin(), c.views.begin() + idx);
        geom::DView& nv = sheet.views[size_t(idx)];
        // Le centre de la vue n'est pas forcément celui de son emprise (légende dessous) : décalage conservé.
        const double ox = (r.xmin + r.xmax) / 2 - nv.x, oy = (r.ymin + r.ymax) / 2 - nv.y;
        double cx = nv.x + ox, cy = nv.y + oy;
        crowded = !geom::freeSpot(sheet, others, r.xmax - r.xmin, r.ymax - r.ymin, cx, cy);
        nv.x = cx - ox;
        nv.y = cy - oy;
        c = composeDrawingSheet(sheet, prep2);
    }
    geom::DrawingModel m = m_doc.drawing();
    m.sheets[size_t(s)] = sheet;
    setDrawingModel(std::move(m));
    QString t = QStringLiteral("Vue V%1 ajoutée (%2).\n").arg(idx + 1).arg(what) + viewText(sheet, prep2, c, idx);
    if (crowded)
        t += QStringLiteral("\nATTENTION : plus de place libre sur la feuille, la vue chevauche d'autres vues ou le cartouche. Passe à un "
                            "format plus grand (edit_drawing item sheet, paper : les vues y sont réparties), ou mets-la sur une autre feuille.");
    Result r = okText(t, true);
    r.drawing = true;
    return r;
}

AiTools::Result AiTools::addDrawingDimension(const QJsonObject& a) {
    QString err;
    int s = -1, v = -1;
    if (!sheetIndex(m_doc, a.value("sheet"), s, err)) return error(err);
    geom::DSheet sheet = m_doc.drawing().sheets[size_t(s)];
    if (!viewIndex(sheet, a.value("view"), v, err)) return error(err);
    const QString kind = a.value("kind").toString();
    int k = -1;
    for (int i = 0; i < 9; ++i)
        if (kind == QLatin1String(kDimKeys[i])) k = i;
    if (k < 0) return error(QStringLiteral("« kind » attendu : horizontal, vertical, aligned, diameter, radius, angle, chamfer, parallel, edge_point."));
    geom::DSheet prep;
    const geom::ComposedSheet c = composeDrawingSheet(sheet, prep);
    if (v >= int(c.views.size()) || !c.views[size_t(v)].ok) return error(QStringLiteral("vue %1 impossible à calculer.").arg(v + 1));
    geom::DDim d;
    d.kind = geom::DDimKind(k);
    d.view = v;
    const bool circle = d.kind == geom::DDimKind::Diameter || d.kind == geom::DDimKind::Radius;
    const QJsonArray pts = a.value("points").toArray();
    const int need = circle ? 1 : d.kind == geom::DDimKind::Angle ? 3 : 2;
    if (pts.size() != need)
        return error(QStringLiteral("cote %1 : %2 point(s) attendu(s) dans « points »%3.").arg(QString::fromUtf8(kDimFr[k])).arg(need)
                         .arg(d.kind == geom::DDimKind::Angle ? QStringLiteral(" (sommet de l'angle, puis un point sur chaque côté)") : QString()));
    std::vector<geom::DSnap> sn(static_cast<size_t>(need));
    for (int i = 0; i < need; ++i) {
        const int only = circle ? 1 : d.kind == geom::DDimKind::Parallel || (d.kind == geom::DDimKind::EdgePoint && i == 0) ? 2 : -1;
        if (!readSnap(c, v, pts[i], only, sn[size_t(i)], err)) return error(err);
    }
    d.a = sn[0].anchor;
    if (need >= 2) d.b = sn[1].anchor;
    if (need >= 3) d.c = sn[2].anchor;
    for (int i = 1; i < need; ++i)
        if (std::hypot(sn[size_t(i)].at.x - sn[0].at.x, sn[size_t(i)].at.y - sn[0].at.y) < 1e-6 && d.kind != geom::DDimKind::Angle)
            return error(QStringLiteral("les deux points se confondent dans cette vue : choisis des points distincts sur la feuille."));
    // Position de la ligne de cote : demandée (mm papier, feuille), sinon à « offset » mm (10 par défaut) de la
    // géométrie, du côté extérieur de la vue.
    const geom::DView& pv = prep.views[size_t(v)];
    const geom::DViewBox& box = c.views[size_t(v)];
    const double cx = (box.rect.xmin + box.rect.xmax) / 2, cy = (box.rect.ymin + box.rect.ymax) / 2;
    const double off = a.value("offset").toDouble(10);
    double px = 0, py = 0;
    if (a.contains("position")) {
        geom::Vec2 p;
        if (!readVec2(a.value("position"), p)) return error(QStringLiteral("« position » attendue : [x, y] en mm papier."));
        px = p.x;
        py = p.y;
    } else {
        const geom::Vec2 p0 = sn[0].at, p1 = need >= 2 ? sn[1].at : sn[0].at;
        const double mx = (p0.x + p1.x) / 2, my = (p0.y + p1.y) / 2;
        switch (d.kind) {
        case geom::DDimKind::Horizontal:
            px = mx;
            py = my >= cy ? std::max(box.rect.ymax, std::max(p0.y, p1.y)) + off : std::min(box.rect.ymin, std::min(p0.y, p1.y)) - off;
            break;
        case geom::DDimKind::Vertical:
            py = my;
            px = mx >= cx ? std::max(box.rect.xmax, std::max(p0.x, p1.x)) + off : std::min(box.rect.xmin, std::min(p0.x, p1.x)) - off;
            break;
        case geom::DDimKind::Diameter:
        case geom::DDimKind::Radius: {
            const double rr = sn[0].anchor.radius * box.k;
            double ux = p0.x - cx, uy = p0.y - cy;
            const double l = std::hypot(ux, uy);
            if (l < 1e-9) { ux = 1; uy = 1; } else { ux /= l; uy /= l; }
            if (std::abs(ux) < 0.3 && std::abs(uy) < 0.3) { ux = 0.7071; uy = 0.7071; }
            px = p0.x + ux * (rr + off);
            py = p0.y + uy * (rr + off);
            break;
        }
        case geom::DDimKind::Angle: {
            const geom::Vec2 q1 = sn[1].at, q2 = sn[2].at;
            double ux = (q1.x - p0.x) / std::max(1e-9, std::hypot(q1.x - p0.x, q1.y - p0.y)) + (q2.x - p0.x) / std::max(1e-9, std::hypot(q2.x - p0.x, q2.y - p0.y));
            double uy = (q1.y - p0.y) / std::max(1e-9, std::hypot(q1.x - p0.x, q1.y - p0.y)) + (q2.y - p0.y) / std::max(1e-9, std::hypot(q2.x - p0.x, q2.y - p0.y));
            const double l = std::hypot(ux, uy);
            if (l < 1e-9) { ux = 0; uy = 1; } else { ux /= l; uy /= l; }
            const double rad = std::min(std::hypot(q1.x - p0.x, q1.y - p0.y), std::hypot(q2.x - p0.x, q2.y - p0.y)) * 0.6 + off;
            px = p0.x + ux * rad;
            py = p0.y + uy * rad;
            break;
        }
        case geom::DDimKind::Parallel:
        case geom::DDimKind::EdgePoint: {   // entre arêtes / arête-point : au-delà du bout de l'arête, le long d'elle
            double ux = sn[0].e1.x - sn[0].e0.x, uy = sn[0].e1.y - sn[0].e0.y;
            const double l = std::max(1e-9, std::hypot(ux, uy));
            ux /= l;
            uy /= l;
            if ((mx - cx) * ux + (my - cy) * uy < 0) { ux = -ux; uy = -uy; }
            px = mx + ux * (l / 2 + off);
            py = my + uy * (l / 2 + off);
            break;
        }
        default: {   // alignée, chanfrein : perpendiculaire au segment, vers l'extérieur
            double nx = -(p1.y - p0.y), ny = p1.x - p0.x;
            const double l = std::max(1e-9, std::hypot(nx, ny));
            nx /= l;
            ny /= l;
            if ((mx - cx) * nx + (my - cy) * ny < 0) { nx = -nx; ny = -ny; }
            px = mx + nx * off;
            py = my + ny * off;
            break;
        }
        }
    }
    d.px = px - pv.x;
    d.py = py - pv.y;
    d.text = a.value("text").toString().toStdString();
    if (a.contains("tolerance") && !readTolerance(a.value("tolerance"), d.tol, err)) return error(err);
    sheet.dims.push_back(d);
    const int idx = int(sheet.dims.size()) - 1;
    geom::DSheet prep2;
    const geom::ComposedSheet c2 = composeDrawingSheet(sheet, prep2);
    if (idx >= int(c2.dims.size()) || c2.dims[size_t(idx)].dangling) return error(QStringLiteral("cote impossible à placer sur ces points."));
    geom::DrawingModel m = m_doc.drawing();
    m.sheets[size_t(s)] = sheet;
    setDrawingModel(std::move(m));
    const double val = c2.dims[size_t(idx)].value;
    Result r = okText(QStringLiteral("Cote D%1 (%2) ajoutée dans la vue %3 : %4%5%6.")
                          .arg(idx + 1).arg(QString::fromUtf8(kDimFr[k])).arg(v + 1)
                          .arg(n(val), d.kind == geom::DDimKind::Angle ? QStringLiteral("°") : QStringLiteral(" mm"), toleranceText(d.tol)), true);
    r.drawing = true;
    return r;
}

AiTools::Result AiTools::addDrawingAnnotation(const QJsonObject& a) {
    QString err;
    int s = -1;
    if (!sheetIndex(m_doc, a.value("sheet"), s, err)) return error(err);
    geom::DSheet sheet = m_doc.drawing().sheets[size_t(s)];
    const QString kind = a.value("kind").toString();
    int k = -1;
    for (int i = 0; i < 6; ++i)
        if (kind == QLatin1String(kNoteKeys[i])) k = i;
    if (k < 0) return error(QStringLiteral("« kind » attendu : text, balloon, surface, gdt, datum, weld."));
    geom::DNote nt;
    nt.kind = geom::DNoteKind(k);
    nt.text = a.value("text").toString().toStdString();
    if (a.contains("height")) nt.height = std::clamp(a.value("height").toDouble(3.5), 1.8, 20.0);
    geom::DSheet prep;
    const geom::ComposedSheet c = composeDrawingSheet(sheet, prep);
    const bool needsPoint = nt.kind != geom::DNoteKind::Text;
    geom::DSnap sn;
    bool haveSnap = false;
    if (a.contains("view")) {
        if (!viewIndex(sheet, a.value("view"), nt.view, err)) return error(err);
        if (nt.view >= int(c.views.size()) || !c.views[size_t(nt.view)].ok) return error(QStringLiteral("vue %1 impossible à calculer.").arg(nt.view + 1));
        if (a.contains("point")) {
            if (!readSnap(c, nt.view, a.value("point"), -1, sn, err)) return error(err);
            haveSnap = true;
            nt.anchor = sn.anchor;
            nt.leader = true;
        }
    }
    if (needsPoint && !haveSnap)
        return error(QStringLiteral("annotation %1 : « view » et « point » (P… ou [x,y,z]) attendus : elle montre un élément d'une pièce.")
                         .arg(QString::fromUtf8(kNoteFr[k])));
    if (nt.kind == geom::DNoteKind::Text && nt.text.empty()) return error(QStringLiteral("texte vide."));
    switch (nt.kind) {
    case geom::DNoteKind::Surface:
        if (nt.text.empty()) nt.text = "Ra 3,2";
        nt.removal = a.value("removal").toBool(true);
        break;
    case geom::DNoteKind::Datum:
        if (nt.text.empty()) {   // première lettre libre de la feuille
            std::string used;
            for (const geom::DNote& o : sheet.notes)
                if (o.kind == geom::DNoteKind::Datum && o.text.size() == 1) used += o.text;
            char ch = 'A';
            while (ch < 'Z' && used.find(ch) != std::string::npos) ++ch;
            nt.text = std::string(1, ch);
        }
        break;
    case geom::DNoteKind::Gdt: {
        nt.symbol = a.value("symbol").toString().toStdString();
        const auto& syms = geom::gdtSymbols();
        const auto it = std::find_if(syms.begin(), syms.end(), [&](const geom::GdtSymbol& g) { return nt.symbol == g.key; });
        if (it == syms.end()) {
            QStringList keys;
            for (const geom::GdtSymbol& g : syms) keys << QString::fromLatin1(g.key);
            return error(QStringLiteral("« symbol » attendu : %1.").arg(keys.join(QStringLiteral(", "))));
        }
        if (nt.text.empty()) return error(QStringLiteral("tolérance géométrique : « text » = valeur de la zone (ex. \"0,05\")."));
        nt.datums = a.value("datums").toString().toStdString();
        if (!it->datums) nt.datums.clear();
        else if (nt.datums.empty() && nt.symbol != "lineProfile" && nt.symbol != "surfaceProfile") return error(QStringLiteral("cette tolérance (%1) se rapporte à une référence : « datums » (ex. \"A\", \"A|B\").").arg(QString::fromLatin1(it->key)));
        nt.diameter = a.value("diameter").toBool(false);
        const QString mod = a.value("modifier").toString().toUpper();
        nt.modifier = mod == QLatin1String("M") ? 'M' : mod == QLatin1String("L") ? 'L' : 0;
        break;
    }
    case geom::DNoteKind::Weld: {
        nt.symbol = a.value("symbol").toString(QStringLiteral("fillet")).toStdString();
        const auto& syms = geom::weldSymbols();
        if (std::none_of(syms.begin(), syms.end(), [&](const geom::WeldSymbol& w) { return nt.symbol == w.key; })) {
            QStringList keys;
            for (const geom::WeldSymbol& w : syms) keys << QString::fromLatin1(w.key);
            return error(QStringLiteral("« symbol » de soudure attendu : %1.").arg(keys.join(QStringLiteral(", "))));
        }
        nt.extra = a.value("extra").toString().toStdString();
        nt.otherSide = a.value("other_side").toBool(false);
        nt.allAround = a.value("all_around").toBool(false);
        nt.fieldWeld = a.value("field_weld").toBool(false);
        break;
    }
    default: break;
    }
    // Position : demandée (mm papier), sinon en biais au-dessus à droite du point montré (texte seul : coin haut gauche).
    double px = 0, py = 0;
    if (a.contains("position")) {
        geom::Vec2 p;
        if (!readVec2(a.value("position"), p)) return error(QStringLiteral("« position » attendue : [x, y] en mm papier."));
        px = p.x;
        py = p.y;
    } else if (haveSnap) {
        const geom::DViewBox& b = c.views[size_t(nt.view)];
        const double sx = sn.at.x >= (b.rect.xmin + b.rect.xmax) / 2 ? 1 : -1;
        const double sy = sn.at.y >= (b.rect.ymin + b.rect.ymax) / 2 ? 1 : -1;
        px = sn.at.x + sx * 15;
        py = sn.at.y + sy * 12;
    } else {
        const geom::PaperFormat& f = geom::paperFormat(sheet.paper);
        px = geom::kFrameLeft + 15;
        py = f.height - geom::kFrameMargin - 15;
    }
    if (nt.view >= 0) {
        px -= prep.views[size_t(nt.view)].x;
        py -= prep.views[size_t(nt.view)].y;
    }
    nt.px = px;
    nt.py = py;
    sheet.notes.push_back(nt);
    const int idx = int(sheet.notes.size()) - 1;
    geom::DSheet prep2;
    const geom::ComposedSheet c2 = composeDrawingSheet(sheet, prep2);
    if (idx < int(c2.notes.size()) && c2.notes[size_t(idx)].dangling) return error(QStringLiteral("point montré introuvable."));
    geom::DrawingModel m = m_doc.drawing();
    m.sheets[size_t(s)] = sheet;
    setDrawingModel(std::move(m));
    Result r = okText(QStringLiteral("Annotation N%1 (%2) ajoutée%3.").arg(idx + 1).arg(QString::fromUtf8(kNoteFr[k]))
                          .arg(nt.view >= 0 ? QStringLiteral(" dans la vue %1").arg(nt.view + 1) : QString()), true);
    r.drawing = true;
    return r;
}

AiTools::Result AiTools::editDrawing(const QJsonObject& a) {
    QString err;
    int s = -1;
    if (!sheetIndex(m_doc, a.value("sheet"), s, err)) return error(err);
    geom::DrawingModel m = m_doc.drawing();
    geom::DSheet& sh = m.sheets[size_t(s)];
    const QString item = a.value("item").toString();
    const int i = a.value("index").toInt() - 1;
    const bool del = a.value("delete").toBool(false);
    QString done;
    if (item == QLatin1String("sheet")) {
        if (del) {
            m.sheets.erase(m.sheets.begin() + s);
            done = QStringLiteral("Feuille %1 supprimée.").arg(s + 1);
        } else {
            const int oldPaper = sh.paper;
            if (a.contains("paper") && !readPaper(a.value("paper"), sh.paper)) return error(QStringLiteral("format inconnu."));
            if (sh.paper != oldPaper) {   // vues réparties dans le nouveau cadre, dans la même disposition
                const geom::PaperFormat &f0 = geom::paperFormat(oldPaper), &f1 = geom::paperFormat(sh.paper);
                for (geom::DView& v : sh.views) {
                    v.x = geom::kFrameLeft + (v.x - geom::kFrameLeft) * (f1.width - geom::kFrameLeft) / (f0.width - geom::kFrameLeft);
                    v.y = v.y * f1.height / f0.height;
                }
                for (geom::DNote& nt : sh.notes)
                    if (nt.view < 0) {
                        nt.px = geom::kFrameLeft + (nt.px - geom::kFrameLeft) * (f1.width - geom::kFrameLeft) / (f0.width - geom::kFrameLeft);
                        nt.py = nt.py * f1.height / f0.height;
                    }
            }
            if (a.contains("scale") && !readScale(a.value("scale"), sh.scale)) return error(QStringLiteral("échelle invalide."));
            if (a.contains("bom")) sh.bom = a.value("bom").toBool();
            const QJsonObject t = a.value("title").toObject();
            if (t.contains("title")) sh.title.title = t.value("title").toString().toStdString();
            if (t.contains("number")) sh.title.drawingNumber = t.value("number").toString().toStdString();
            if (t.contains("author")) sh.title.author = t.value("author").toString().toStdString();
            if (t.contains("company")) sh.title.company = t.value("company").toString().toStdString();
            if (t.contains("material")) sh.title.material = t.value("material").toString().toStdString();
            done = QStringLiteral("Feuille %1 modifiée : %2, échelle %3.").arg(s + 1).arg(QString::fromLatin1(geom::paperFormat(sh.paper).name), scaleText(sh.scale));
        }
    } else if (item == QLatin1String("view")) {
        if (i < 0 || i >= int(sh.views.size())) return error(QStringLiteral("vue %1 inexistante.").arg(i + 1));
        if (del) {
            geom::removeSheetView(sh, i);
            done = QStringLiteral("Vue %1 supprimée (avec ses coupes, détails, cotes et annotations).").arg(i + 1);
        } else {
            geom::DView& v = sh.views[size_t(i)];
            if (a.contains("x")) v.x = a.value("x").toDouble();
            if (a.contains("y")) v.y = a.value("y").toDouble();
            if (a.contains("x") || a.contains("y")) v.align = -1;   // placée à la main : plus de rappel de projection
            if (a.contains("auto_dimensions")) v.autoDims = a.value("auto_dimensions").toBool();
            if (a.contains("hidden_lines")) v.hiddenLines = a.value("hidden_lines").toBool();
            if (a.contains("magnify") && v.kind == geom::DViewKind::Detail) v.magnify = std::max(0.1, a.value("magnify").toDouble());
            if (a.contains("flip") && v.kind == geom::DViewKind::Section) v.flip = a.value("flip").toBool();
            done = QStringLiteral("Vue %1 modifiée.").arg(i + 1);
        }
    } else if (item == QLatin1String("dimension")) {
        if (i < 0 || i >= int(sh.dims.size())) return error(QStringLiteral("cote %1 inexistante.").arg(i + 1));
        if (del) {
            sh.dims.erase(sh.dims.begin() + i);
            done = QStringLiteral("Cote %1 supprimée.").arg(i + 1);
        } else {
            geom::DDim& d = sh.dims[size_t(i)];
            if (a.contains("tolerance") && !readTolerance(a.value("tolerance"), d.tol, err)) return error(err);
            if (a.contains("text")) d.text = a.value("text").toString().toStdString();
            if (a.contains("move")) {
                geom::Vec2 mv;
                if (!readVec2(a.value("move"), mv)) return error(QStringLiteral("« move » attendu : [dx, dy] mm papier."));
                d.px += mv.x;
                d.py += mv.y;
            }
            done = QStringLiteral("Cote %1 modifiée%2.").arg(i + 1).arg(toleranceText(d.tol));
        }
    } else if (item == QLatin1String("annotation")) {
        if (i < 0 || i >= int(sh.notes.size())) return error(QStringLiteral("annotation %1 inexistante.").arg(i + 1));
        if (del) {
            sh.notes.erase(sh.notes.begin() + i);
            done = QStringLiteral("Annotation %1 supprimée.").arg(i + 1);
        } else {
            geom::DNote& nt = sh.notes[size_t(i)];
            if (a.contains("text")) nt.text = a.value("text").toString().toStdString();
            if (a.contains("datums")) nt.datums = a.value("datums").toString().toStdString();
            if (a.contains("move")) {
                geom::Vec2 mv;
                if (!readVec2(a.value("move"), mv)) return error(QStringLiteral("« move » attendu : [dx, dy] mm papier."));
                nt.px += mv.x;
                nt.py += mv.y;
            }
            done = QStringLiteral("Annotation %1 modifiée.").arg(i + 1);
        }
    } else {
        return error(QStringLiteral("« item » attendu : sheet, view, dimension, annotation."));
    }
    setDrawingModel(std::move(m));
    Result r = okText(done, true);
    r.drawing = true;
    return r;
}

// ---------------------------------------------------------------------------------------------------------------
// Schémas

namespace {
QJsonObject obj(std::initializer_list<QPair<QString, QJsonValue>> l) {
    QJsonObject o;
    for (const auto& p : l) o.insert(p.first, p.second);
    return o;
}
QJsonObject num(const QString& d) { return obj({{"type", "number"}, {"description", d}}); }
QJsonObject integer(const QString& d) { return obj({{"type", "integer"}, {"description", d}}); }
QJsonObject str(const QString& d) { return obj({{"type", "string"}, {"description", d}}); }
QJsonObject boolean(const QString& d) { return obj({{"type", "boolean"}, {"description", d}}); }
QJsonObject enumStr(const QStringList& v, const QString& d) { return obj({{"type", "string"}, {"enum", QJsonArray::fromStringList(v)}, {"description", d}}); }
QJsonObject anyValue(const QString& d) { return obj({{"description", d}}); }
QJsonObject tool(const QString& name, const QString& desc, const QJsonObject& props, const QStringList& required) {
    return obj({{"name", name}, {"description", desc},
                {"input_schema", obj({{"type", "object"}, {"properties", props}, {"required", QJsonArray::fromStringList(required)}})}});
}

const char* kPlaneDesc =
    "Plan : \"Dessus\" (XY, normale +Z), \"Face\" (XZ, normale -Y), \"Droite\" (YZ, normale +X), nom d'un plan de référence, "
    "{\"part\": n, \"face\": id} pour une face plane, ou {\"origin\": [x,y,z], \"normal\": [x,y,z], \"x_axis\": [x,y,z]}. "
    "Option {\"offset\": mm} le long de la normale (avec la forme objet, par ex. {\"name\": \"Dessus\", \"offset\": 20}).";
const char* kSideDesc =
    "Fin d'extrusion : {\"type\": \"blind\"|\"through_all\"|\"mid_plane\"|\"up_to_plane\"|\"up_to_face\", \"distance\": mm, \"plane\": plan visé, "
    "\"offset\": mm avant le plan ; up_to_face : \"part\", \"face\" (face quelconque, courbe comprise, prolongée au besoin)}. through_all : enlèvement seulement. mid_plane : distance totale centrée sur le plan d'esquisse.";
const char* kProfilesDesc =
    "Profils fermés en coordonnées (u, v) du plan d'esquisse, mm. Types : {\"type\":\"rectangle\",\"x\",\"y\",\"width\",\"height\"} (coin bas-gauche) "
    "ou avec \"center\": [u,v] ; {\"type\":\"circle\",\"center\":[u,v],\"diameter\"|\"radius\"} ; {\"type\":\"polygon\",\"points\":[[u,v],...]} ; "
    "{\"type\":\"regular_polygon\",\"center\",\"sides\",\"radius\" (circonscrit) ou \"across_flats\",\"angle\"} ; {\"type\":\"slot\",\"start\",\"end\",\"width\"} (oblong). "
    "Un profil à l'intérieur d'un autre fait un trou (règle pair / impair).";
} // namespace

QJsonArray AiTools::schemas() {
    const QJsonObject plane = anyValue(QString::fromUtf8(kPlaneDesc));
    const QJsonObject profiles = obj({{"type", "array"}, {"items", obj({{"type", "object"}})}, {"description", QString::fromUtf8(kProfilesDesc)}});
    const QJsonObject side = obj({{"type", "object"}, {"description", QString::fromUtf8(kSideDesc)}});
    const QJsonObject part = integer("Numéro de la pièce (à partir de 1).");
    const QJsonObject operation = enumStr({"new", "add", "cut"}, "new : nouvelle pièce ; add : ajout de matière à « part » ; cut : enlèvement dans « part ».");
    QJsonArray t;
    t.append(tool("describe_document", "État du document : pièces (boîte englobante, volume, matériau, historique numéroté), plans de référence, contraintes d'assemblage.", {}, {}));
    t.append(tool("describe_part",
                  "Géométrie détaillée d'une pièce : faces F1… (plane avec normale extérieure, cylindrique concave = trou / convexe avec Ø et axe…) "
                  "et arêtes E1… (droite, cercle, arc avec coordonnées). Numéros valables jusqu'à la prochaine modification de la pièce.",
                  obj({{"part", part}, {"detail", enumStr({"faces", "edges", "all"}, "Par défaut all.")}, {"max", integer("Nombre maximal d'éléments listés (défaut 150).")}}),
                  {"part"}));
    t.append(tool("plane_info", "Repère d'un plan : origine, normale, axes u et v (pour placer des profils sur une face ou un plan incliné).",
                  obj({{"plane", plane}}), {"plane"}));
    t.append(tool("create_extrusion",
                  "Esquisse sur un plan puis extrusion : nouvelle pièce, ajout ou enlèvement (trous, poches, rainures). Sens normal : vers la normale "
                  "du plan pour un ajout, vers l'intérieur de la matière (contre la normale) pour un enlèvement ; reverse inverse.",
                  obj({{"plane", plane}, {"profiles", profiles}, {"operation", operation}, {"part", part},
                       {"name", str("Nom de la nouvelle pièce (operation new).")}, {"end", side}, {"reverse", boolean("Sens inverse.")},
                       {"second_direction", obj({{"type", "object"}, {"description", "Facultatif : 2e direction, de l'autre côté du plan (blind, through_all, up_to_plane)."}})}}),
                  {"plane", "profiles", "end"}));
    t.append(tool("create_revolution",
                  "Révolution d'un profil autour d'un axe du plan d'esquisse (arbre, poulie, bague…). Le profil ne doit pas traverser l'axe.",
                  obj({{"plane", plane}, {"profiles", profiles}, {"axis", obj({{"type", "object"}, {"description", "{\"from\": [u,v], \"to\": [u,v]} dans le plan."}})},
                       {"angle", num("Degrés (défaut 360).")}, {"operation", operation}, {"part", part}, {"name", str("Nom de la nouvelle pièce.")}}),
                  {"plane", "profiles", "axis"}));
    t.append(tool("create_sweep",
                  "Balayage : un profil fermé suit un chemin (tube cintré, main courante, joint, rainure courbe). Le chemin est dans « plane » : "
                  "lignes et arcs bout à bout (ouvert ou fermé) ou un cercle. Le profil est dessiné dans le plan perpendiculaire au départ du "
                  "chemin : origine = premier point du chemin, axe u = normale du plan du chemin, normale = tangente au départ (le résultat "
                  "donne ce repère). Tube : cercle centré [0, 0] (+ cercle intérieur pour un tube creux). Le profil doit tenir dans le plus "
                  "petit arc du chemin (rayon).",
                  obj({{"plane", plane},
                       {"path", obj({{"type", "array"}, {"items", obj({{"type", "object"}})},
                                     {"description", "Segments en (u, v) du plan : {\"type\":\"line\",\"from\":[u,v],\"to\":[u,v]}, "
                                                     "{\"type\":\"polyline\",\"points\":[[u,v],...]}, {\"type\":\"arc\",\"center\":[u,v],\"radius\","
                                                     "\"start_angle\",\"end_angle\"} (degrés, sens trigonométrique), {\"type\":\"circle\",\"center\",\"radius\"}. "
                                                     "Le premier segment donne le départ."}})},
                       {"profiles", profiles}, {"operation", operation}, {"part", part}, {"name", str("Nom de la nouvelle pièce.")}}),
                  {"plane", "path", "profiles"}));
    t.append(tool("set_named_dimensions",
                  "Cotes nommées (paramètres du document, ex. epaisseur = 3, largeur = epaisseur * 12) : crée ou change (set) et supprime "
                  "(remove). Les fonctions liées (edit_feature avec une valeur texte qui cite une cote) sont recalculées ; refus sans "
                  "rien changer en cas de boucle, de cote inconnue ou d'échec d'une pièce. Noms : lettre puis lettres, chiffres, _.",
                  obj({{"set", obj({{"type", "array"}, {"items", obj({{"type", "object"}})},
                                    {"description", "[{\"name\": \"epaisseur\", \"expression\": \"3\"}, {\"name\": \"largeur\", \"expression\": \"epaisseur * 12\"}]"}})},
                       {"remove", obj({{"type", "array"}, {"items", obj({{"type", "string"}})}, {"description", "Noms à supprimer (non utilisés)."}})}}),
                  {}));
    t.append(tool("fillet_edges", "Congé de rayon donné sur des arêtes (numéros E de describe_part).",
                  obj({{"part", part}, {"edges", obj({{"type", "array"}, {"items", obj({{"type", "integer"}})}})}, {"radius", num("mm")}}),
                  {"part", "edges", "radius"}));
    t.append(tool("chamfer_edges", "Chanfrein à 45° de distance donnée sur des arêtes (numéros E de describe_part).",
                  obj({{"part", part}, {"edges", obj({{"type", "array"}, {"items", obj({{"type", "integer"}})}})}, {"distance", num("mm")}}),
                  {"part", "edges", "distance"}));
    const QJsonObject intList = obj({{"type", "array"}, {"items", obj({{"type", "integer"}})}});
    const QJsonObject axis = anyValue("\"X\", \"Y\", \"Z\" (axes de l'origine), nom d'un axe de référence, {\"part\", \"edge\"} (arête droite : sa "
                                      "direction ; cercle : son axe) ou {\"part\", \"face\"} (axe d'un cylindre).");
    t.append(tool("shell",
                  "Coque : évide la pièce avec des parois d'épaisseur donnée ; les faces « open_faces » (numéros F de describe_part) sont "
                  "retirées (ouvertures). Sans face : creux fermé. outward : matière vers l'extérieur (cotes intérieures conservées).",
                  obj({{"part", part}, {"thickness", num("mm")}, {"open_faces", intList}, {"outward", boolean("Défaut false (vers l'intérieur).")}}),
                  {"part", "thickness"}));
    t.append(tool("linear_pattern",
                  "Répétition linéaire de fonctions de l'historique (numéros de describe_document : extrusion, enlèvement, révolution, "
                  "boîte, cylindre, répétition, symétrie). count : positions original compris. 2e direction facultative.",
                  obj({{"part", part}, {"features", intList}, {"direction", axis}, {"reverse", boolean("")}, {"spacing", num("mm entre deux copies")},
                       {"count", integer("")}, {"direction2", axis}, {"reverse2", boolean("")}, {"spacing2", num("mm")}, {"count2", integer("")}}),
                  {"part", "features", "direction", "spacing", "count"}));
    t.append(tool("circular_pattern",
                  "Répétition circulaire de fonctions de l'historique autour d'un axe. count : positions original compris ; equal_spacing "
                  "(défaut true) : réparties sur « angle » (360 : tour complet) ; sinon « angle » entre deux copies.",
                  obj({{"part", part}, {"features", intList}, {"axis", axis}, {"count", integer("")}, {"angle", num("degrés (défaut 360)")},
                       {"equal_spacing", boolean("")}}),
                  {"part", "features", "axis", "count"}));
    t.append(tool("pattern_components",
                  "Répétition de composants d'un assemblage, paramétrique : copies des pièces « parts » qui suivent les pièces "
                  "répétées (géométrie partagée), linear (pas « spacing » le long de « direction ») ou circular (autour de « axis », "
                  "« angle », equal_spacing comme circular_pattern). count : positions original compris. « pattern » (numéro, "
                  "describe_document) : modifie cette répétition au lieu d'en créer une.",
                  obj({{"parts", obj({{"type", "array"}, {"description", "Numéros des pièces (describe_document)."}})},
                       {"type", enumStr({"linear", "circular"}, "Défaut linear.")}, {"direction", axis}, {"axis", axis},
                       {"reverse", boolean("")}, {"spacing", num("mm entre deux copies")}, {"count", integer("")},
                       {"angle", num("degrés (défaut 360)")}, {"equal_spacing", boolean("")},
                       {"pattern", integer("Répétition à modifier (numéro)")}}),
                  {"parts", "count"}));
    t.append(tool("mirror",
                  "Symétrie par rapport à un plan : des fonctions de l'historique (features), ou de toute la pièce (whole_part: true, la moitié "
                  "dessinée est complétée et fusionnée).",
                  obj({{"part", part}, {"features", intList}, {"whole_part", boolean("")}, {"plane", plane}}), {"part", "plane"}));
    t.append(tool("create_reference_plane",
                  "Plan de référence : offset (base, distance), angle (base tournée de « angle » degrés autour de \"X\", \"Y\", \"Z\" de l'origine ou "
                  "d'une arête {\"part\", \"edge\"} parallèle à la base), three_points (points [[x,y,z]×3]), mid (base, base2 : plan de symétrie), "
                  "normal_to_edge (part, edge, position 0 à 1), normal_to_axis (axis : nom d'un axe de référence ou X / Y / Z, point [x,y,z]).",
                  obj({{"method", enumStr({"offset", "angle", "three_points", "mid", "normal_to_edge", "normal_to_axis"}, "Méthode.")}, {"base", plane}, {"base2", plane},
                       {"point", obj({{"type", "array"}, {"description", "[x,y,z] (normal_to_axis)"}})},
                       {"distance", num("mm (offset)")}, {"angle", num("degrés (angle)")}, {"axis", anyValue("\"X\", \"Y\", \"Z\", nom d'un axe de référence ou {\"part\", \"edge\"}")},
                       {"points", obj({{"type", "array"}, {"description", "3 points [x,y,z]"}})}, {"part", part}, {"edge", integer("Numéro d'arête E.")},
                       {"position", num("0 début, 0.5 milieu, 1 fin de l'arête")}, {"name", str("Nom (défaut Plan N).")}}),
                  {"method"}));
    t.append(tool("create_reference_axis",
                  "Axe de référence : edge (part, edge : droite, ou axe d'un cercle), face (part, face : axe d'un cylindre / cône), "
                  "two_points (points [[x,y,z],[x,y,z]]), two_planes (base, base2 : intersection). Réutilisable par son nom comme axe "
                  "d'un plan incliné (method angle) ou perpendiculaire (normal_to_axis).",
                  obj({{"method", enumStr({"edge", "face", "two_points", "two_planes"}, "Méthode.")}, {"part", part}, {"edge", integer("")},
                       {"face", integer("")}, {"points", obj({{"type", "array"}})}, {"base", plane}, {"base2", plane}, {"name", str("Nom (défaut Axe N).")}}),
                  {"method"}));
    t.append(tool("create_reference_point",
                  "Point de référence : coordinates (position [x,y,z]), edge_center (part, edge : centre d'un cercle / arc, sinon milieu), "
                  "face_center (part, face).",
                  obj({{"method", enumStr({"coordinates", "edge_center", "face_center"}, "Méthode.")}, {"position", obj({{"type", "array"}})},
                       {"part", part}, {"edge", integer("")}, {"face", integer("")}, {"name", str("Nom (défaut Point N).")}}),
                  {"method"}));
    t.append(tool("edit_feature",
                  "Modifie une fonction de l'historique (numéro de describe_document) puis recalcule la pièce : extrusion (distance, end, reverse), "
                  "révolution (angle), congé (radius), chanfrein (distance), boîte (sx, sy, sz), cylindre (radius, height), déplacement (dx, dy, dz), "
                  "coque (thickness), répétition linéaire (spacing, count, spacing2, count2), circulaire (angle, count). Chaque valeur peut être un "
                  "nombre ou un texte qui cite des cotes nommées (\"largeur / 2\") : la fonction reste alors liée et suit la cote.",
                  obj({{"part", part}, {"feature", integer("Numéro de la fonction (à partir de 1).")}, {"distance", num("mm")}, {"end", side},
                       {"reverse", boolean("")}, {"angle", num("degrés")}, {"radius", num("mm")}, {"sx", num("mm")}, {"sy", num("mm")}, {"sz", num("mm")},
                       {"height", num("mm")}, {"dx", num("mm")}, {"dy", num("mm")}, {"dz", num("mm")},
                       {"thickness", num("mm")}, {"spacing", num("mm")}, {"spacing2", num("mm")}, {"count", integer("")}, {"count2", integer("")}}),
                  {"part", "feature"}));
    t.append(tool("set_material", "Affecte un matériau de la bibliothèque industrielle (masse calculée).",
                  obj({{"part", part}, {"material", str("Nom exact (list_materials) ou désignation, ex. « Aluminium 6061-T6 ».")}}), {"part", "material"}));
    t.append(tool("list_materials", "Liste des matériaux (filtre facultatif : famille, nom, désignation).", obj({{"filter", str("")}}), {}));
    t.append(tool("modify_part", "Renomme, masque / affiche ou supprime une pièce.",
                  obj({{"part", part}, {"name", str("")}, {"visible", boolean("")}, {"delete", boolean("true pour supprimer.")}}), {"part"}));
    t.append(tool("move_part", "Déplace une pièce (translation en mm).", obj({{"part", part}, {"dx", num("")}, {"dy", num("")}, {"dz", num("")}}), {"part"}));
    t.append(tool("measure",
                  "Mesure une face, une arête ou une pièce ({\"part\", \"face\"|\"edge\"}), ou entre deux éléments : {\"a\": {...}, \"b\": {...}} "
                  "(distance minimale, angle, entraxe).",
                  obj({{"part", part}, {"face", integer("")}, {"edge", integer("")}, {"a", obj({{"type", "object"}})}, {"b", obj({{"type", "object"}})}}), {}));
    t.append(tool("mass_properties", "Volume, masse (selon matériau) et centre de gravité d'une pièce, ou des pièces visibles.", obj({{"part", part}}), {}));
    t.append(tool("check_interferences",
                  "Interférences entre pièces : volume commun de chaque paire (mm³) et sa boîte englobante, pièces en contact, pièces "
                  "non vérifiables (maillage). Par défaut les pièces visibles ; « parts » pour une liste.",
                  obj({{"parts", obj({{"type", "array"}, {"items", obj({{"type", "integer"}})}, {"description", "Numéros de pièces (à partir de 1)."}})}}), {}));
    t.append(tool("create_thread",
                  "Filetage (arbre, face cylindrique convexe) ou taraudage (trou, face concave) MODÉLISÉ : filet hélicoïdal réel, profil "
                  "ISO 68-1. Sans diameter / pitch : désignation proposée d'après le Ø de la face (arbre Ø 8 → M8 ; trou Ø 6,8 → M8). "
                  "Un taraudage se fait dans un trou déjà percé au Ø d − pas. Départ à l'extrémité débouchante ou libre (other_end pour "
                  "l'autre). Calcul de quelques secondes.",
                  obj({{"part", part}, {"face", integer("Numéro F de la face cylindrique (describe_part).")},
                       {"diameter", num("Ø nominal d (mm) ; défaut : proposé d'après la face.")},
                       {"pitch", num("Pas (mm) ; défaut : pas gros ISO du diamètre (M8 → 1,25 ; fin : M8 × 1).")},
                       {"length", num("Longueur filetée (mm) ; défaut : trou débouchant entier, sinon 1,5·d (taraudage) ou 2·d (filetage).")},
                       {"whole_length", boolean("Fileter tout le cylindre.")}, {"left_hand", boolean("Filet à gauche.")},
                       {"other_end", boolean("Partir de l'autre extrémité.")}}),
                  {"part", "face"}));
    t.append(tool("bill_of_materials",
                  "Nomenclature : pièces identiques regroupées (même géométrie et même matériau), quantité, matériau, masse unitaire "
                  "et totale, encombrement (boîte orientée minimale), numéros des pièces de chaque ligne.",
                  obj({{"group", boolean("Regrouper les pièces identiques (défaut true).")},
                       {"include_hidden", boolean("Compter les pièces masquées (défaut true).")}}), {}));
    // Mise en plan (bêta 0.14).
    const QJsonObject sheetArg = integer("Numéro de la feuille (à partir de 1) ; défaut : la dernière.");
    const QJsonObject viewArg = integer("Numéro de la vue dans la feuille (V1…, describe_drawing).");
    const QJsonObject pointArg = anyValue("Point d'une vue : \"P3\" (drawing_view_points) ou [x, y, z] (sommet, centre de cercle ou milieu d'arête de la pièce, mm).");
    const QJsonObject tolArg = obj({{"type", "object"}, {"description",
        "Tolérance : {\"type\":\"symmetric\",\"value\":0.1} (±), {\"type\":\"deviation\",\"upper\":0.1,\"lower\":-0.05} (écarts), "
        "{\"type\":\"fit\",\"fit\":\"H7\"} (ajustement ISO 286), {\"type\":\"limits\",\"upper\",\"lower\"} (cotes limites), {\"type\":\"none\"}."}});
    const QJsonObject titleArg = obj({{"type", "object"}, {"description", "Cartouche : {\"title\", \"number\", \"author\", \"company\", \"material\"}."}});
    t.append(tool("describe_drawing",
                  "État de la mise en plan : feuilles (format, échelle, cartouche), vues V1… (genre, centre et emprise en mm papier), cotes D1… "
                  "(valeur mesurée, tolérance), annotations N1….",
                  obj({{"sheet", sheetArg}}), {}));
    t.append(tool("drawing_view_points",
                  "Points d'accroche d'une vue (P1…) : sommets, centres de cercles (avec Ø), milieux d'arêtes ; point 3D de la pièce et position "
                  "sur la feuille. Sert à choisir les points des cotes et des annotations.",
                  obj({{"sheet", sheetArg}, {"view", viewArg}, {"kind", enumStr({"vertex", "center", "midpoint"}, "Filtre facultatif.")},
                       {"max", integer("Nombre maximal listé (défaut 150).")}}), {"view"}));
    t.append(tool("create_drawing_sheet",
                  "Nouvelle feuille de mise en plan : vue de face, de dessus (dessous) et de gauche (à droite) en projection européenne, "
                  "format et échelle normalisés choisis pour que tout tienne (ou imposés), cartouche ISO 7200.",
                  obj({{"parts", obj({{"type", "array"}, {"items", obj({{"type", "integer"}})}, {"description", "Pièces montrées (numéros) ; défaut : toutes."}})},
                       {"paper", anyValue("Format : \"A4\" (vertical), \"A4 paysage\", \"A3\", \"A2\", \"A1\", \"A0\".")},
                       {"scale", anyValue("Échelle ISO 5455 : 1, 0.5, \"1:2\", \"2:1\"…")}, {"bom", boolean("Nomenclature au-dessus du cartouche.")},
                       {"bom_sheet", boolean("Feuille de nomenclature seule (tableau de l'ensemble en colonnes, sans vue ; bêta 0.16).")},
                       {"three_views", boolean("false : vue de face seule (défaut true).")},
                       {"auto_dimensions", boolean("Cotation automatique des vues (encombrement, perçages).")}, {"title", titleArg}}), {}));
    t.append(tool("add_drawing_view",
                  "Ajoute une vue : standard (direction, alignée en rappel de projection sur align_to), coupe (section : trait horizontal, vertical "
                  "ou oblique (angle) dans la vue mère, passant par « through »), détail (cercle de rayon « radius » mm du modèle autour de « center », agrandi), "
                  "développé d'une tôle (flat). Placée à une place libre sauf x, y imposés (mm papier).",
                  obj({{"sheet", sheetArg}, {"kind", enumStr({"standard", "section", "detail", "flat"}, "Défaut standard.")},
                       {"direction", enumStr({"front", "top", "right", "left", "bottom", "back"}, "Vue standard : côté regardé.")},
                       {"align_to", integer("Vue standard : vue de référence du rappel de projection.")},
                       {"parts", obj({{"type", "array"}, {"items", obj({{"type", "integer"}})}, {"description", "Vue standard : pièces montrées."}})},
                       {"parent", integer("Coupe, détail : vue mère.")}, {"orientation", enumStr({"horizontal", "vertical"}, "Coupe : trait de coupe.")},
                       {"angle", num("Coupe oblique : angle du trait en degrés (0 horizontal, sens trigonométrique), remplace orientation.")},
                       {"through", pointArg}, {"flip", boolean("Coupe : regarder de l'autre côté.")}, {"center", pointArg},
                       {"radius", num("Détail : rayon du cercle (mm du modèle, défaut 10).")}, {"magnify", num("Détail : agrandissement (défaut 2).")},
                       {"part", part}, {"auto_dimensions", boolean("")}, {"hidden_lines", boolean("Arêtes cachées en traits interrompus.")},
                       {"x", num("mm papier")}, {"y", num("mm papier")}}), {}));
    t.append(tool("add_drawing_dimension",
                  "Ajoute une cote accrochée à des points de la pièce (elle suit les modifications) : horizontal / vertical / aligned (2 points), "
                  "diameter / radius (1 centre de cercle), angle (sommet puis un point sur chaque côté), chamfer (2 extrémités de l'arête du "
                  "chanfrein), parallel (milieux de deux arêtes droites parallèles dans la vue : distance perpendiculaire entre elles), edge_point (milieu d'une arête droite puis un point : distance du point à l'arête). Tolérance facultative. Ligne de cote à « offset » mm de la pièce, côté extérieur (ou « position »).",
                  obj({{"sheet", sheetArg}, {"view", viewArg},
                       {"kind", enumStr({"horizontal", "vertical", "aligned", "diameter", "radius", "angle", "chamfer", "parallel", "edge_point"}, "")},
                       {"points", obj({{"type", "array"}, {"description", "Points (P… ou [x,y,z]) dans l'ordre décrit."}})},
                       {"tolerance", tolArg}, {"text", str("Texte imposé ; <> y est remplacé par la valeur (ex. \"4 × <>\").")},
                       {"offset", num("mm papier (défaut 10).")}, {"position", anyValue("[x, y] mm papier de la ligne de cote / du texte.")}}),
                  {"view", "kind", "points"}));
    t.append(tool("add_drawing_annotation",
                  "Ajoute une annotation : text (texte libre, sur la feuille ou une vue), balloon (repère de nomenclature), surface (état de "
                  "surface ISO 1302 : text \"Ra 1,6\"), gdt (tolérance géométrique ISO 1101 : symbol, text = valeur, datums), datum (référence "
                  "spécifiée, lettre suivante libre par défaut), weld (soudure ISO 2553 : symbol, text \"a5\", extra \"4 × 50\"). Toutes "
                  "sauf text montrent un point d'une vue (ligne de repère).",
                  obj({{"sheet", sheetArg}, {"kind", enumStr({"text", "balloon", "surface", "gdt", "datum", "weld"}, "")}, {"view", viewArg},
                       {"point", pointArg}, {"text", str("")},
                       {"symbol", str("gdt : straightness, flatness, circularity, cylindricity, lineProfile, surfaceProfile, parallelism, "
                                      "perpendicularity, angularity, position, concentricity, symmetry, circularRunout, totalRunout ; "
                                      "weld : fillet, square, v, bevel.")},
                       {"datums", str("gdt : références, ex. \"A\", \"A|B\", \"A-B|C\".")}, {"diameter", boolean("gdt : zone cylindrique (Ø).")},
                       {"modifier", enumStr({"M", "L"}, "gdt : maximum / minimum de matière.")}, {"removal", boolean("surface : enlèvement de matière exigé (défaut true).")},
                       {"extra", str("weld : nombre × longueur.")}, {"other_side", boolean("")}, {"all_around", boolean("")}, {"field_weld", boolean("")},
                       {"height", num("Hauteur du texte, mm (défaut 3,5).")}, {"position", anyValue("[x, y] mm papier.")}}),
                  {"kind"}));
    t.append(tool("edit_drawing",
                  "Modifie ou supprime un élément de la mise en plan : sheet (format — les vues sont réparties dans le nouveau cadre —, échelle, nomenclature, cartouche, ou delete), view (x, y, "
                  "auto_dimensions, hidden_lines, magnify, flip, delete — supprime aussi ses coupes, détails et cotes), dimension (tolerance, "
                  "text, move [dx, dy], delete), annotation (text, datums, move, delete).",
                  obj({{"sheet", sheetArg}, {"item", enumStr({"sheet", "view", "dimension", "annotation"}, "")},
                       {"index", integer("Numéro de la vue, de la cote ou de l'annotation (V/D/N de describe_drawing).")},
                       {"delete", boolean("")}, {"paper", anyValue("")}, {"scale", anyValue("")}, {"bom", boolean("")}, {"title", titleArg},
                       {"x", num("")}, {"y", num("")}, {"auto_dimensions", boolean("")}, {"hidden_lines", boolean("")}, {"magnify", num("")},
                       {"flip", boolean("")}, {"tolerance", tolArg}, {"text", str("")}, {"datums", str("")}, {"move", anyValue("[dx, dy] mm papier.")}}),
                  {"item"}));
    return t;
}

QString aiNotice() {
    return QStringLiteral(
        "Tu es l'assistant de VLCAD, logiciel de CAO mécanique (OpenCASCADE). Tu construis et modifies des pièces 3D en appelant les outils. "
        "Réponds en français, brièvement : ce que tu as fait, les cotes importantes, ce qui reste à décider.\n"
        "\n"
        "REPÈRE ET UNITÉS\n"
        "- Millimètres et degrés. Z vers le haut. Plans de base : Dessus = XY (normale +Z ; u = X, v = Y) ; Face = XZ (normale -Y ; u = X, v = Z) ; "
        "Droite = YZ (normale +X ; u = Y, v = Z).\n"
        "- Les profils d'esquisse sont donnés en (u, v) dans le plan : point 3D = origine + u·axe u + v·axe v. Pour une face plane ou un plan incliné, "
        "appelle plane_info pour connaître origine et axes (l'origine d'une face est son centre).\n"
        "- Ajout : la matière part vers la normale du plan. Enlèvement : vers l'intérieur de la matière (contre la normale d'une face de la pièce). "
        "reverse inverse le sens. Une fin up_to_plane derrière l'esquisse est refusée : inverse alors le sens.\n"
        "\n"
        "LIRE LE MODÈLE\n"
        "- Chaque message de l'utilisateur est précédé de l'état du document (pièces numérotées [1], [2]… avec boîte englobante, volume, historique). "
        "Pour viser une face ou une arête, appelle describe_part : faces F1… (plane : normale extérieure ; cylindrique concave = trou, convexe = arbre "
        "ou arrondi) et arêtes E1… avec coordonnées. Ces numéros changent après chaque modification de la pièce : relis describe_part avant de "
        "réutiliser des numéros.\n"
        "- Choisis les arêtes par leur géométrie (ex. les 4 arêtes verticales : droites parallèles à Z), pas au hasard.\n"
        "\n"
        "MÉTHODE\n"
        "- Une pièce prismatique : create_extrusion operation new sur le bon plan, profils extérieurs + trous intérieurs dans la même esquisse si "
        "possible (moins d'appels). Puis poches, perçages (cercles, end through_all, operation cut), congés et chanfreins en dernier.\n"
        "- Pièce tournée (arbre, bague, poulie) : create_revolution avec le demi-profil d'un côté de l'axe.\n"
        "- Pièce inclinée : create_reference_plane method angle (ex. base Dessus, axis X, angle 30) puis esquisse sur ce plan (par son nom).\n"
        "- Bossage ou perçage qui s'arrête sur une surface courbe (tube, sphère) : end up_to_face avec la face lue par describe_part.\n"
        "- Plusieurs pièces d'un ensemble : une pièce par composant, nommée (name), placée par ses cotes ou move_part.\n"
        "- Trous ou bossages répétés : un seul enlèvement / ajout, puis linear_pattern ou circular_pattern sur cette fonction (numéro de "
        "describe_document) ; pièce symétrique : en dessiner la moitié puis mirror whole_part (ou mirror des fonctions).\n"
        "- Boîtier, capot : shell avec la face à ouvrir (de préférence avant les bossages extérieurs, ou ouvert par-dessous).\n"
        "- Vérifier un assemblage (pièces qui se chevauchent, axe trop gros pour son alésage) : check_interferences.\n"
        "- Liste des pièces, quantités et masses : bill_of_materials.\n"
        "- Mise en plan (plan coté) : create_drawing_sheet (3 vues, format et échelle normalisés), puis drawing_view_points pour lire les "
        "points d'une vue, add_drawing_dimension (cotes d'encombrement, entraxes, Ø des perçages, tolérances), add_drawing_view (coupe à "
        "travers les perçages, détail agrandi, développé de tôle), add_drawing_annotation (états de surface, références A, B, tolérances "
        "géométriques, soudures, notes) ; describe_drawing pour vérifier. Cote chaque élément une seule fois, dans la vue où il se voit le mieux, "
        "et ne cote pas un point qui se confond avec un autre dans cette vue.\n"
        "- Filetage réel d'un arbre ou taraudage réel d'un trou (M6, M8 × 1…) : create_thread sur la face cylindrique ; pour un taraudage, "
        "perce d'abord au Ø d − pas (M6 : Ø 5, M8 : Ø 6,8).\n"
        "- Tube cintré, main courante, joint torique, rainure courbe : create_sweep (chemin dans un plan, profil perpendiculaire au départ).\n"
        "- Pièce paramétrée (« épaisseur 3, largeur 12 fois l'épaisseur ») : set_named_dimensions, puis edit_feature avec des valeurs texte "
        "qui citent ces cotes ; changer la cote ensuite met tout à jour.\n"
        "- Modifier une cote existante : edit_feature (numéro de fonction dans l'historique) plutôt que reconstruire.\n"
        "- Après une construction, vérifie le résultat rendu (boîte englobante, volume) ; en cas d'ERREUR, corrige les arguments et réessaie "
        "une ou deux fois, sinon explique le problème.\n"
        "- Tout ce que tu fais pendant une demande s'annule d'un seul Ctrl+Z par l'utilisateur. Ne pose pas de question inutile : si une cote "
        "manque, choisis une valeur raisonnable et dis-le.\n");
}

} // namespace cao::ai
