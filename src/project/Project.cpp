#include "Project.h"
#include <algorithm>
#include <cstring>
#include "core/I18n.h"
#include "geom/SketchSolver.h"

#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Iterator.hxx>

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <cmath>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include "geom/BinaryShape.h"

namespace cao::project {
namespace {

const char* kGeometryEncoding = "occt-brep-bin-v4/zlib/base64";

QJsonArray vec2(const geom::Vec2& v) { return QJsonArray{v.x, v.y}; }

bool readVec2(const QJsonValue& v, geom::Vec2& out) {
    const QJsonArray a = v.toArray();
    if (a.size() != 2 || !a[0].isDouble() || !a[1].isDouble()) return false;
    out = {a[0].toDouble(), a[1].toDouble()};
    return true;
}

QJsonObject entityToJson(const geom::Entity2D& e) {
    QJsonObject o;
    o["layer"] = QString::fromStdString(e.layer);
    if (e.id) o["id"] = static_cast<qint64>(e.id);
    switch (e.kind) {
    case geom::EntityKind::Line:
        o["type"] = "line";
        o["a"] = vec2(e.a);
        o["b"] = vec2(e.b);
        break;
    case geom::EntityKind::Circle:
        o["type"] = "circle";
        o["center"] = vec2(e.center);
        o["radius"] = e.radius;
        break;
    case geom::EntityKind::Arc:
        o["type"] = "arc";
        o["center"] = vec2(e.center);
        o["radius"] = e.radius;
        o["startDeg"] = e.startDeg;
        o["endDeg"] = e.endDeg;
        break;
    case geom::EntityKind::Polyline: {
        o["type"] = "polyline";
        QJsonArray pts, bulges;
        for (const auto& p : e.points) pts.append(vec2(p));
        for (size_t i = 0; i < e.points.size(); ++i) bulges.append(i < e.bulges.size() ? e.bulges[i] : 0.0);
        o["points"] = pts;
        o["bulges"] = bulges;
        o["closed"] = e.closed;
        break;
    }
    }
    return o;
}

bool entityFromJson(const QJsonObject& o, geom::Entity2D& e) {
    e = geom::Entity2D{};
    e.layer = o.value("layer").toString(QStringLiteral("0")).toStdString();
    const qint64 id = o.value("id").toInteger(0);
    e.id = (id > 0 && id < 0xFFFFFFFFLL) ? static_cast<unsigned>(id) : 0u;
    const QString t = o.value("type").toString();
    if (t == "line") {
        e.kind = geom::EntityKind::Line;
        return readVec2(o["a"], e.a) && readVec2(o["b"], e.b);
    }
    if (t == "circle" || t == "arc") {
        e.kind = t == "circle" ? geom::EntityKind::Circle : geom::EntityKind::Arc;
        e.radius = o.value("radius").toDouble(-1);
        if (t == "arc") {
            e.startDeg = o.value("startDeg").toDouble();
            e.endDeg = o.value("endDeg").toDouble();
        }
        return readVec2(o["center"], e.center) && e.radius > 0;
    }
    if (t == "polyline") {
        e.kind = geom::EntityKind::Polyline;
        e.closed = o.value("closed").toBool();
        const QJsonArray pts = o.value("points").toArray();
        const QJsonArray bul = o.value("bulges").toArray();
        for (int i = 0; i < pts.size(); ++i) {
            geom::Vec2 v;
            if (!readVec2(pts[i], v)) return false;
            e.points.push_back(v);
            e.bulges.push_back(i < bul.size() ? bul[i].toDouble() : 0.0);
        }
        return e.points.size() >= 2;
    }
    return false;
}

QJsonArray drawingToJson(const geom::Drawing& d) {
    QJsonArray a;
    for (const auto& e : d.entities) a.append(entityToJson(e));
    return a;
}

int drawingFromJson(const QJsonValue& v, geom::Drawing& d) {   // renvoie le nombre d'entités illisibles
    int bad = 0;
    for (const QJsonValue& x : v.toArray()) {
        geom::Entity2D e;
        if (entityFromJson(x.toObject(), e)) d.entities.push_back(std::move(e));
        else ++bad;
    }
    return bad;
}

// Contraintes d'esquisse : type en clair (format ouvert, lisible), entités par identifiant.
const std::pair<geom::ConstraintType, const char*> kConstraintNames[] = {
    {geom::ConstraintType::Coincident, "coincident"},
    {geom::ConstraintType::Horizontal, "horizontal"},
    {geom::ConstraintType::Vertical, "vertical"},
    {geom::ConstraintType::Parallel, "parallel"},
    {geom::ConstraintType::Perpendicular, "perpendicular"},
    {geom::ConstraintType::Equal, "equal"},
    {geom::ConstraintType::Tangent, "tangent"},
    {geom::ConstraintType::Concentric, "concentric"},
    {geom::ConstraintType::Fixed, "fixed"},
    {geom::ConstraintType::Midpoint, "midpoint"},
    {geom::ConstraintType::PointOnEntity, "pointOnEntity"},
    {geom::ConstraintType::Length, "length"},
    {geom::ConstraintType::Radius, "radius"},
    {geom::ConstraintType::Diameter, "diameter"},
    {geom::ConstraintType::Angle, "angle"},
    {geom::ConstraintType::Distance, "distance"},
    {geom::ConstraintType::PointLineDistance, "pointLineDistance"},
    {geom::ConstraintType::Symmetric, "symmetric"},   // alpha 0.36 ; ignorée (type inconnu) par les versions précédentes
};

QJsonArray constraintsToJson(const geom::Drawing& d) {
    QJsonArray a;
    for (const geom::SketchConstraint& c : d.constraints) {
        QJsonObject o;
        for (const auto& [t, n] : kConstraintNames)
            if (t == c.type) o["type"] = QString::fromLatin1(n);
        o["e1"] = static_cast<qint64>(c.e1);
        if (c.e2) o["e2"] = static_cast<qint64>(c.e2);
        if (c.e3) o["e3"] = static_cast<qint64>(c.e3);
        if (c.p1 >= 0) o["p1"] = c.p1;
        if (c.p2 >= 0) o["p2"] = c.p2;
        if (geom::isDimension(c.type)) o["value"] = c.value;
        if (!c.expr.empty()) o["expr"] = QString::fromStdString(c.expr);
        a.append(o);
    }
    return a;
}

int constraintsFromJson(const QJsonValue& v, geom::Drawing& d) {   // renvoie le nombre de contraintes ignorées
    int skipped = 0;
    for (const QJsonValue& x : v.toArray()) {
        const QJsonObject o = x.toObject();
        geom::SketchConstraint c;
        bool known = false;
        for (const auto& [t, n] : kConstraintNames)
            if (o.value("type").toString() == QLatin1String(n)) { c.type = t; known = true; }
        const qint64 e1 = o.value("e1").toInteger(0), e2 = o.value("e2").toInteger(0), e3 = o.value("e3").toInteger(0);
        if (!known || e1 <= 0 || e1 >= 0xFFFFFFFFLL || e2 < 0 || e2 >= 0xFFFFFFFFLL || e3 < 0 || e3 >= 0xFFFFFFFFLL) { ++skipped; continue; }
        c.e1 = static_cast<unsigned>(e1);
        c.e2 = static_cast<unsigned>(e2);
        c.e3 = static_cast<unsigned>(e3);
        c.p1 = o.value("p1").toInt(-1);
        c.p2 = o.value("p2").toInt(-1);
        c.value = o.value("value").toDouble(0);
        c.expr = o.value("expr").toString().toStdString();
        d.constraints.push_back(c);
    }
    return skipped;
}

QJsonObject frameToJson(const geom::Frame3& f);
bool frameFromJson(const QJsonObject& o, geom::Frame3& f);

// Historique de construction (alpha 0.17) : fonctions en clair ; formes non paramétriques (pièce importée,
// modification directe) dans une géométrie à part (« historyGeometry »), désignées par leur rang.
const std::pair<geom::FeatureKind, const char*> kFeatureKinds[] = {
    {geom::FeatureKind::Base, "base"},         {geom::FeatureKind::Extrude, "extrude"},
    {geom::FeatureKind::Revolve, "revolve"},   {geom::FeatureKind::Box, "box"},
    {geom::FeatureKind::Cylinder, "cylinder"}, {geom::FeatureKind::Frozen, "frozen"},
    {geom::FeatureKind::Move, "move"},         {geom::FeatureKind::Fillet, "fillet"},
    {geom::FeatureKind::Chamfer, "chamfer"},
    {geom::FeatureKind::Shell, "shell"},       {geom::FeatureKind::LinearPattern, "linearPattern"},
    {geom::FeatureKind::CircularPattern, "circularPattern"}, {geom::FeatureKind::Mirror, "mirror"},
    {geom::FeatureKind::Sweep, "sweep"},       {geom::FeatureKind::Hole, "hole"},
    {geom::FeatureKind::Thread, "thread"},     {geom::FeatureKind::SheetMetal, "sheetMetal"},
};
const char* kHoleTypes[] = {"simple", "tapped", "counterbore", "countersink"};
const char* kMateTypes[] = {"coincident", "distance", "concentric", "parallel", "angle", "tangent", "gear", "rackPinion"};
static_assert(sizeof(kMateTypes) / sizeof(kMateTypes[0]) == geom::kMateTypeCount);
const char* kOpNames[] = {"new", "add", "cut"};

const char* kEndNames[] = {"blind", "throughAll", "midPlane", "upToPlane", "upToFace"};

QJsonObject sideToJson(const geom::ExtrudeSide& sd, std::vector<TopoDS_Shape>& shapes) {
    QJsonObject o;
    o["type"] = QString::fromLatin1(kEndNames[static_cast<int>(sd.end)]);
    o["distance"] = sd.distance;
    if (sd.end == geom::ExtrudeEnd::UpToPlane) {
        o["plane"] = frameToJson(sd.upTo);
        o["offset"] = sd.upToOffset;
        o["label"] = QString::fromStdString(sd.upToLabel);
    }
    if (sd.end == geom::ExtrudeEnd::UpToFace) {
        o["faceIndex"] = static_cast<int>(shapes.size());   // face enregistrée avec la géométrie du projet
        shapes.push_back(sd.upToFace);
        o["label"] = QString::fromStdString(sd.upToLabel);
    }
    return o;
}

bool sideFromJson(const QJsonObject& o, const std::vector<TopoDS_Shape>& shapes, geom::ExtrudeSide& sd) {
    bool known = false;
    for (int k = 0; k < 5; ++k)
        if (o.value("type").toString() == QLatin1String(kEndNames[k])) { sd.end = static_cast<geom::ExtrudeEnd>(k); known = true; }
    if (!known) return false;
    sd.distance = o.value("distance").toDouble(sd.distance);
    if (sd.end == geom::ExtrudeEnd::UpToPlane) {
        if (!frameFromJson(o.value("plane").toObject(), sd.upTo)) return false;
        sd.upToOffset = o.value("offset").toDouble(0);
        sd.upToLabel = o.value("label").toString().toStdString();
    }
    if (sd.end == geom::ExtrudeEnd::UpToFace) {
        const int k = o.value("faceIndex").toInt(-1);
        if (k < 0 || k >= static_cast<int>(shapes.size()) || shapes[size_t(k)].IsNull()) return false;
        sd.upToFace = shapes[size_t(k)];
        sd.upToLabel = o.value("label").toString().toStdString();
    }
    return true;
}

QJsonObject featureToJson(const geom::Feature& f, std::vector<TopoDS_Shape>& shapes) {
    QJsonObject o;
    for (const auto& [k, n] : kFeatureKinds)
        if (k == f.kind) o["kind"] = QString::fromLatin1(n);
    o["name"] = QString::fromStdString(f.name);
    o["op"] = QString::fromLatin1(kOpNames[static_cast<int>(f.op)]);
    if (f.id) o["id"] = static_cast<qint64>(f.id);
    if (!f.exprs.empty()) {
        QJsonObject ex;
        for (const auto& [k, e] : f.exprs) ex[QString::fromStdString(k)] = QString::fromStdString(e);
        o["exprs"] = ex;
    }
    switch (f.kind) {
    case geom::FeatureKind::Base:
    case geom::FeatureKind::Frozen:
        o["shapeIndex"] = static_cast<int>(shapes.size());
        shapes.push_back(f.shape);
        break;
    case geom::FeatureKind::Extrude:
    case geom::FeatureKind::Revolve:
    case geom::FeatureKind::Sweep:
    case geom::FeatureKind::Hole:
    case geom::FeatureKind::SheetMetal: {
        QJsonObject sk;
        sk["label"] = QString::fromStdString(f.sketchLabel);
        sk["frame"] = frameToJson(f.frame);
        sk["entities"] = drawingToJson(f.sketch);
        if (!f.sketch.constraints.empty()) sk["constraints"] = constraintsToJson(f.sketch);
        o["sketch"] = sk;
        if (f.kind == geom::FeatureKind::SheetMetal) {   // bêta 0.12 (format 11)
            const geom::SheetMetalSpec& sm = f.sheet;
            QJsonObject so;
            so["thickness"] = sm.thickness;
            so["radius"] = sm.radius;
            if (sm.kFactor > 0) so["kFactor"] = sm.kFactor;
            so["reverse"] = sm.reverse;
            QJsonArray fl;
            for (const geom::SheetFlange& g : sm.flanges) {
                QJsonObject go;
                if (g.edgeId != 0) go["edge"] = static_cast<qint64>(g.edgeId);
                else go["edgeIndex"] = g.edgeIndex;
                go["angle"] = g.angle;
                go["length"] = g.length;
                go["direction"] = g.down ? "down" : "up";
                if (g.radius >= 0) go["radius"] = g.radius;   // bêta 0.13 : rayon propre au pli
                if (g.offsetStart > 0 || g.offsetEnd > 0) go["offsets"] = QJsonArray{g.offsetStart, g.offsetEnd};   // bêta 0.14
                if (!g.next.empty()) {   // bêta 0.15 : rabats sur le rabat
                    QJsonArray nx;
                    for (const geom::SheetFlange::Next& n : g.next) {
                        QJsonObject no{{"angle", n.angle}, {"length", n.length}};
                        if (n.radius >= 0) no["radius"] = n.radius;
                        if (n.down) no["down"] = true;
                        nx.append(no);
                    }
                    go["next"] = nx;
                }
                fl.append(go);
            }
            so["flanges"] = fl;
            if (geom::usesSheetBeta14(sm)) {   // bêta 0.14 : dégagements
                static const char* bend[] = {"none", "rectangular", "obround"};
                static const char* corner[] = {"none", "round", "square"};
                QJsonObject ro;
                ro["bend"] = bend[static_cast<int>(sm.bendRelief)];
                if (sm.reliefWidth > 0) ro["width"] = sm.reliefWidth;
                if (sm.reliefDepth > 0) ro["depth"] = sm.reliefDepth;
                ro["corner"] = corner[static_cast<int>(sm.cornerRelief)];
                if (sm.cornerSize > 0) ro["cornerSize"] = sm.cornerSize;
                so["reliefs"] = ro;
            }
            // Bêta 0.16 : longueur à l'arête vive, facteur K selon le matériau.
            if (sm.lengthRef != geom::FlangeLength::Tangent)
                so["lengthRef"] = sm.lengthRef == geom::FlangeLength::OuterSharp ? QStringLiteral("outerSharp") : QStringLiteral("innerSharp");
            if (sm.kByMaterial)
                so["kByMaterial"] = QJsonObject{{"material", QString::fromStdString(sm.kMaterial)},
                                                {"k", QJsonArray{sm.kTable[0], sm.kTable[1], sm.kTable[2]}}};
            o["sheet"] = so;
        } else if (f.kind == geom::FeatureKind::Sweep) {
            QJsonObject pa;
            pa["label"] = QString::fromStdString(f.pathLabel);
            pa["frame"] = frameToJson(f.pathFrame);
            pa["entities"] = drawingToJson(f.path);
            if (!f.path.constraints.empty()) pa["constraints"] = constraintsToJson(f.path);
            o["path"] = pa;
        } else if (f.kind == geom::FeatureKind::Hole) {
            const geom::HoleSpec& h = f.hole;
            QJsonObject ho;
            ho["type"] = QString::fromLatin1(kHoleTypes[static_cast<int>(h.type)]);
            if (!h.size.empty()) ho["size"] = QString::fromStdString(h.size);
            ho["fit"] = h.fit == geom::HoleFit::Fine ? "fine" : "medium";
            ho["diameter"] = h.diameter;
            ho["through"] = h.through;
            ho["depth"] = h.depth;
            ho["tipAngle"] = h.tipAngle;
            if (h.type == geom::HoleType::Counterbore) ho["counterbore"] = QJsonArray{h.cboreDiameter, h.cboreDepth};
            if (h.type == geom::HoleType::Countersink) ho["countersink"] = QJsonArray{h.cskDiameter, h.cskAngle};
            if (h.type == geom::HoleType::Tapped) ho["thread"] = QJsonArray{h.threadPitch, h.threadDepth};
            if (h.type == geom::HoleType::Tapped && h.threadModeled) {   // bêta 0.5 (format 8)
                ho["threadModeled"] = true;
                if (h.threadLeftHand) ho["leftHand"] = true;
            }
            o["hole"] = ho;
            o["reverse"] = f.reverse;
        } else if (f.kind == geom::FeatureKind::Extrude) {
            o["distance"] = f.distance;
            o["reverse"] = f.reverse;
            o["throughAll"] = f.end == geom::ExtrudeEnd::ThroughAll;   // lu par les versions antérieures à 0.27
            if (f.end != geom::ExtrudeEnd::Blind && f.end != geom::ExtrudeEnd::ThroughAll) o["end"] = sideToJson(geom::side1Of(f), shapes);
            if (f.twoSided && f.end != geom::ExtrudeEnd::MidPlane) o["side2"] = sideToJson(f.side2, shapes);
        } else {
            o["axis"] = static_cast<qint64>(f.axisId);
            o["angle"] = f.angle;
        }
        break;
    }
    case geom::FeatureKind::Box:
        o["size"] = QJsonArray{f.sx, f.sy, f.sz};
        break;
    case geom::FeatureKind::Thread: {   // bêta 0.5 (format 8)
        const geom::ThreadSpec& t = f.thread;
        QJsonObject th;
        th["diameter"] = t.diameter;
        th["pitch"] = t.pitch;
        th["length"] = t.length;
        th["internal"] = t.internal;
        th["leftHand"] = t.leftHand;
        th["wholeLength"] = f.end == geom::ExtrudeEnd::ThroughAll;
        th["start"] = QJsonArray{f.axisX, f.axisY, f.axisZ};
        th["direction"] = QJsonArray{f.dir1x, f.dir1y, f.dir1z};
        th["cylinder"] = QJsonArray{2.0 * f.radius, f.distance, f.reverse};   // Ø, longueur, autre extrémité débouchante
        o["thread"] = th;
        break;
    }
    case geom::FeatureKind::Cylinder:
        o["radius"] = f.radius;
        o["height"] = f.height;
        break;
    case geom::FeatureKind::Move:
        o["vector"] = QJsonArray{f.mx, f.my, f.mz};
        if (geom::moveHasRotation(f)) {   // bêta 0.2 : matrice de rotation par lignes, appliquée avant la translation
            QJsonArray r;
            for (double v : f.rot) r.append(v);
            o["rotation"] = r;
        }
        break;
    case geom::FeatureKind::Fillet:
    case geom::FeatureKind::Chamfer: {
        if (f.kind == geom::FeatureKind::Fillet) o["radius"] = f.radius;
        else o["distance"] = f.distance;
        // Par arête : [x, y, z, longueur] (milieu, longueur), puis la signature si connue :
        // type, direction (3), nombre de faces planes voisines, normale 1 (3), normale 2 (3).
        QJsonArray edges;
        for (const geom::EdgeRef& e : f.edges) {
            QJsonArray a{e.mid.X(), e.mid.Y(), e.mid.Z(), e.length};
            if (e.hasSignature)
                for (double v : {double(e.type), e.dir.X(), e.dir.Y(), e.dir.Z(), double(e.planarFaces), e.n1.X(), e.n1.Y(), e.n1.Z(),
                                 e.n2.X(), e.n2.Y(), e.n2.Z()})
                    a.append(v);
            edges.append(a);
        }
        o["edges"] = edges;
        break;
    }
    case geom::FeatureKind::Shell: {
        o["thickness"] = f.distance;
        o["outward"] = f.reverse;
        // Par face retirée : [cx, cy, cz, aire, type, dx, dy, dz] (centre, aire, type de surface, normale ou axe).
        QJsonArray faces;
        for (const geom::FaceRef& r : f.faces)
            faces.append(QJsonArray{r.center.X(), r.center.Y(), r.center.Z(), r.area, double(r.type), r.dir.X(), r.dir.Y(), r.dir.Z()});
        o["faces"] = faces;
        break;
    }
    case geom::FeatureKind::LinearPattern:
    case geom::FeatureKind::CircularPattern:
    case geom::FeatureKind::Mirror: {
        if (f.kind == geom::FeatureKind::Mirror && f.wholeBody) {
            o["wholeBody"] = true;
        } else {
            QJsonArray src;
            for (unsigned id : f.sources) src.append(static_cast<qint64>(id));
            o["sources"] = src;
        }
        if (f.kind == geom::FeatureKind::Mirror) {
            o["plane"] = frameToJson(f.frame);
            o["label"] = QString::fromStdString(f.sketchLabel);
        } else if (f.kind == geom::FeatureKind::LinearPattern) {
            o["direction"] = QJsonArray{f.dir1x, f.dir1y, f.dir1z};
            o["directionLabel"] = QString::fromStdString(f.dirLabel);
            o["spacing"] = f.distance;
            o["count"] = f.count1;
            if (f.twoSided) {
                o["direction2"] = QJsonArray{f.dir2x, f.dir2y, f.dir2z};
                o["direction2Label"] = QString::fromStdString(f.dir2Label);
                o["spacing2"] = f.side2.distance;
                o["count2"] = f.count2;
            }
        } else {
            o["axisPoint"] = QJsonArray{f.axisX, f.axisY, f.axisZ};
            o["axisDirection"] = QJsonArray{f.dir1x, f.dir1y, f.dir1z};
            o["axisLabel"] = QString::fromStdString(f.dirLabel);
            o["count"] = f.count1;
            o["angle"] = f.angle;
            o["equalSpacing"] = f.equalSpacing;
        }
        break;
    }
    }
    return o;
}

// Faux si la fonction est illisible (le reste du projet reste utilisable : l'historique de la pièce est ignoré).
bool featureFromJson(const QJsonObject& o, const std::vector<TopoDS_Shape>& shapes, geom::Feature& f) {
    bool known = false;
    for (const auto& [k, n] : kFeatureKinds)
        if (o.value("kind").toString() == QLatin1String(n)) { f.kind = k; known = true; }
    if (!known) return false;
    f.name = o.value("name").toString().toStdString();
    const QString op = o.value("op").toString(QStringLiteral("new"));
    f.op = op == QLatin1String("cut") ? geom::FeatureOp::Cut : op == QLatin1String("add") ? geom::FeatureOp::Add : geom::FeatureOp::NewBody;
    if (const qint64 id = o.value("id").toInteger(0); id > 0 && id < 0xFFFFFFFFLL) f.id = static_cast<unsigned>(id);
    {
        const QJsonObject ex = o.value("exprs").toObject();
        for (auto it = ex.begin(); it != ex.end(); ++it)
            if (!it.value().toString().isEmpty()) f.exprs[it.key().toStdString()] = it.value().toString().toStdString();
    }
    auto vec3 = [&o](const char* key, double& x, double& y, double& z) {
        const QJsonArray a = o.value(QLatin1String(key)).toArray();
        if (a.size() != 3) return false;
        x = a[0].toDouble(); y = a[1].toDouble(); z = a[2].toDouble();
        return std::abs(x) + std::abs(y) + std::abs(z) > 0 || std::strcmp(key, "axisPoint") == 0;
    };
    switch (f.kind) {
    case geom::FeatureKind::Base:
    case geom::FeatureKind::Frozen: {
        const int k = o.value("shapeIndex").toInt(-1);
        if (k < 0 || k >= static_cast<int>(shapes.size()) || shapes[size_t(k)].IsNull()) return false;
        f.shape = shapes[size_t(k)];
        return true;
    }
    case geom::FeatureKind::Extrude:
    case geom::FeatureKind::Revolve:
    case geom::FeatureKind::Sweep:
    case geom::FeatureKind::Hole:
    case geom::FeatureKind::SheetMetal: {
        const QJsonObject sk = o.value("sketch").toObject();
        f.sketchLabel = sk.value("label").toString().toStdString();
        if (!frameFromJson(sk.value("frame").toObject(), f.frame)) return false;
        if (drawingFromJson(sk.value("entities"), f.sketch) > 0) return false;
        constraintsFromJson(sk.value("constraints"), f.sketch);
        if (f.kind == geom::FeatureKind::SheetMetal) {
            const QJsonObject so = o.value("sheet").toObject();
            geom::SheetMetalSpec& sm = f.sheet;
            sm.thickness = so.value("thickness").toDouble(0);
            sm.radius = so.value("radius").toDouble(-1);
            sm.kFactor = so.value("kFactor").toDouble(-1);
            sm.reverse = so.value("reverse").toBool(false);
            if (!(sm.thickness > 0) || sm.radius < 0) return false;
            for (const QJsonValue& v : so.value("flanges").toArray()) {
                const QJsonObject go = v.toObject();
                geom::SheetFlange g;
                g.edgeId = static_cast<unsigned>(go.value("edge").toInteger(0));
                g.edgeIndex = go.value("edgeIndex").toInt(-1);
                g.angle = go.value("angle").toDouble(90);
                g.length = go.value("length").toDouble(0);
                g.down = go.value("direction").toString() == QLatin1String("down");
                g.radius = go.value("radius").toDouble(-1);
                if (go.contains("offsets")) {
                    const QJsonArray off = go.value("offsets").toArray();
                    if (off.size() != 2) return false;
                    g.offsetStart = off[0].toDouble();
                    g.offsetEnd = off[1].toDouble();
                    if (g.offsetStart < 0 || g.offsetEnd < 0) return false;
                }
                for (const QJsonValue& nv : go.value("next").toArray()) {
                    const QJsonObject no = nv.toObject();
                    geom::SheetFlange::Next n;
                    n.angle = no.value("angle").toDouble(90);
                    n.length = no.value("length").toDouble(0);
                    n.radius = no.value("radius").toDouble(-1);
                    n.down = no.value("down").toBool(false);
                    if (!(n.angle >= 1 && n.angle <= 180) || n.length < 0) return false;
                    g.next.push_back(n);
                }
                if (g.edgeId == 0 && g.edgeIndex < 0) return false;
                sm.flanges.push_back(g);
            }
            if (so.contains("reliefs")) {
                const QJsonObject ro = so.value("reliefs").toObject();
                const QString bend = ro.value("bend").toString(QStringLiteral("rectangular"));
                const QString corner = ro.value("corner").toString(QStringLiteral("none"));
                if (bend == QLatin1String("none")) sm.bendRelief = geom::BendRelief::None;
                else if (bend == QLatin1String("obround")) sm.bendRelief = geom::BendRelief::Obround;
                else if (bend == QLatin1String("rectangular")) sm.bendRelief = geom::BendRelief::Rectangular;
                else return false;
                if (corner == QLatin1String("round")) sm.cornerRelief = geom::CornerRelief::Round;
                else if (corner == QLatin1String("square")) sm.cornerRelief = geom::CornerRelief::Square;
                else if (corner == QLatin1String("none")) sm.cornerRelief = geom::CornerRelief::None;
                else return false;
                sm.reliefWidth = ro.value("width").toDouble(0);
                sm.reliefDepth = ro.value("depth").toDouble(0);
                sm.cornerSize = ro.value("cornerSize").toDouble(0);
                if (sm.reliefWidth < 0 || sm.reliefDepth < 0 || sm.cornerSize < 0) return false;
            }
            if (so.contains("lengthRef")) {   // bêta 0.16
                const QString lr = so.value("lengthRef").toString();
                if (lr == QLatin1String("outerSharp")) sm.lengthRef = geom::FlangeLength::OuterSharp;
                else if (lr == QLatin1String("innerSharp")) sm.lengthRef = geom::FlangeLength::InnerSharp;
                else if (lr == QLatin1String("tangent")) sm.lengthRef = geom::FlangeLength::Tangent;
                else return false;
            }
            if (so.contains("kByMaterial")) {
                const QJsonObject ko = so.value("kByMaterial").toObject();
                const QJsonArray k = ko.value("k").toArray();
                if (k.size() != 3) return false;
                for (int i = 0; i < 3; ++i) {
                    sm.kTable[i] = k[i].toDouble(-1);
                    if (!(sm.kTable[i] > 0) || sm.kTable[i] > 1) return false;
                }
                sm.kByMaterial = true;
                sm.kMaterial = ko.value("material").toString().toStdString();
            }
            return true;
        }
        if (f.kind == geom::FeatureKind::Sweep) {
            const QJsonObject pa = o.value("path").toObject();
            f.pathLabel = pa.value("label").toString().toStdString();
            if (!frameFromJson(pa.value("frame").toObject(), f.pathFrame)) return false;
            if (drawingFromJson(pa.value("entities"), f.path) > 0) return false;
            constraintsFromJson(pa.value("constraints"), f.path);
        } else if (f.kind == geom::FeatureKind::Hole) {
            const QJsonObject ho = o.value("hole").toObject();
            geom::HoleSpec& h = f.hole;
            bool typeKnown = false;
            for (int k = 0; k < 4; ++k)
                if (ho.value("type").toString() == QLatin1String(kHoleTypes[k])) { h.type = static_cast<geom::HoleType>(k); typeKnown = true; }
            if (!typeKnown) return false;
            h.size = ho.value("size").toString().toStdString();
            h.fit = ho.value("fit").toString() == QLatin1String("fine") ? geom::HoleFit::Fine : geom::HoleFit::Medium;
            h.diameter = ho.value("diameter").toDouble(0);
            h.through = ho.value("through").toBool(true);
            h.depth = ho.value("depth").toDouble(h.depth);
            h.tipAngle = ho.value("tipAngle").toDouble(118);
            auto pair = [&ho](const char* key, double& a, double& b) {
                const QJsonArray v = ho.value(QLatin1String(key)).toArray();
                if (v.size() != 2) return false;
                a = v[0].toDouble();
                b = v[1].toDouble();
                return true;
            };
            if (h.type == geom::HoleType::Counterbore && !pair("counterbore", h.cboreDiameter, h.cboreDepth)) return false;
            if (h.type == geom::HoleType::Countersink && !pair("countersink", h.cskDiameter, h.cskAngle)) return false;
            if (h.type == geom::HoleType::Tapped && !pair("thread", h.threadPitch, h.threadDepth)) return false;
            h.threadModeled = h.type == geom::HoleType::Tapped && ho.value("threadModeled").toBool(false);
            h.threadLeftHand = h.threadModeled && ho.value("leftHand").toBool(false);
            if (!geom::validateHole(h).ok) return false;
            f.reverse = o.value("reverse").toBool(false);
            f.op = geom::FeatureOp::Cut;
        } else if (f.kind == geom::FeatureKind::Extrude) {
            f.distance = o.value("distance").toDouble(10);
            f.reverse = o.value("reverse").toBool(false);
            f.end = o.value("throughAll").toBool(false) ? geom::ExtrudeEnd::ThroughAll : geom::ExtrudeEnd::Blind;
            if (o.contains("end")) {
                geom::ExtrudeSide sd = geom::side1Of(f);
                if (!sideFromJson(o.value("end").toObject(), shapes, sd)) return false;
                geom::setSide1(f, sd);
            }
            if (o.contains("side2")) {
                if (!sideFromJson(o.value("side2").toObject(), shapes, f.side2)) return false;
                f.twoSided = true;
            }
        } else {
            const qint64 a = o.value("axis").toInteger(0);
            f.axisId = (a > 0 && a < 0xFFFFFFFFLL) ? static_cast<unsigned>(a) : 0u;
            f.angle = o.value("angle").toDouble(360);
        }
        return true;
    }
    case geom::FeatureKind::Thread: {
        const QJsonObject th = o.value("thread").toObject();
        geom::ThreadSpec& t = f.thread;
        t.diameter = th.value("diameter").toDouble(0);
        t.pitch = th.value("pitch").toDouble(0);
        t.length = th.value("length").toDouble(0);
        t.internal = th.value("internal").toBool(false);
        t.leftHand = th.value("leftHand").toBool(false);
        if (!geom::validateThread(t).ok) return false;
        f.end = th.value("wholeLength").toBool(false) ? geom::ExtrudeEnd::ThroughAll : geom::ExtrudeEnd::Blind;
        const QJsonArray s = th.value("start").toArray(), d = th.value("direction").toArray();
        if (s.size() != 3 || d.size() != 3) return false;
        f.axisX = s[0].toDouble(); f.axisY = s[1].toDouble(); f.axisZ = s[2].toDouble();
        f.dir1x = d[0].toDouble(); f.dir1y = d[1].toDouble(); f.dir1z = d[2].toDouble();
        if (gp_XYZ(f.dir1x, f.dir1y, f.dir1z).Modulus() < 1e-12) return false;
        const QJsonArray cy = th.value("cylinder").toArray();
        f.radius = cy.size() == 3 ? cy[0].toDouble() / 2.0 : 0.0;
        f.distance = cy.size() == 3 ? cy[1].toDouble() : 0.0;
        f.reverse = cy.size() == 3 && cy[2].toBool();
        f.op = geom::FeatureOp::Cut;
        return true;
    }
    case geom::FeatureKind::Box: {
        const QJsonArray a = o.value("size").toArray();
        if (a.size() != 3) return false;
        f.sx = a[0].toDouble(); f.sy = a[1].toDouble(); f.sz = a[2].toDouble();
        return true;
    }
    case geom::FeatureKind::Cylinder:
        f.radius = o.value("radius").toDouble();
        f.height = o.value("height").toDouble();
        return true;
    case geom::FeatureKind::Move: {
        const QJsonArray a = o.value("vector").toArray();
        if (a.size() != 3) return false;
        f.mx = a[0].toDouble(); f.my = a[1].toDouble(); f.mz = a[2].toDouble();
        if (o.contains("rotation")) {
            const QJsonArray r = o.value("rotation").toArray();
            if (r.size() != 9) return false;
            for (int k = 0; k < 9; ++k) f.rot[k] = r[k].toDouble();
            // Rotation propre attendue (orthonormée, déterminant 1).
            const double* m = f.rot;
            const double det = m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * m[7] - m[4] * m[6]);
            if (std::abs(det - 1) > 1e-6) return false;
        }
        return true;
    }
    case geom::FeatureKind::Fillet:
    case geom::FeatureKind::Chamfer: {
        if (f.kind == geom::FeatureKind::Fillet) f.radius = o.value("radius").toDouble();
        else f.distance = o.value("distance").toDouble();
        for (const QJsonValue& v : o.value("edges").toArray()) {
            const QJsonArray a = v.toArray();
            if (a.size() != 4 && a.size() != 15) return false;
            geom::EdgeRef e;
            e.mid.SetCoord(a[0].toDouble(), a[1].toDouble(), a[2].toDouble());
            e.length = a[3].toDouble();
            if (a.size() == 15) {
                auto dir = [&a](int k, gp_Dir& d) {
                    const gp_XYZ x(a[k].toDouble(), a[k + 1].toDouble(), a[k + 2].toDouble());
                    if (x.Modulus() > 1e-12) d = gp_Dir(x);
                };
                e.type = a[4].toInt();
                dir(5, e.dir);
                e.planarFaces = a[8].toInt();
                dir(9, e.n1);
                dir(12, e.n2);
                e.hasSignature = true;
            }
            f.edges.push_back(e);
        }
        return !f.edges.empty();
    }
    case geom::FeatureKind::Shell: {
        f.distance = o.value("thickness").toDouble();
        f.reverse = o.value("outward").toBool(false);
        for (const QJsonValue& v : o.value("faces").toArray()) {
            const QJsonArray a = v.toArray();
            if (a.size() != 8) return false;
            geom::FaceRef r;
            r.center.SetCoord(a[0].toDouble(), a[1].toDouble(), a[2].toDouble());
            r.area = a[3].toDouble();
            r.type = a[4].toInt();
            const gp_XYZ d(a[5].toDouble(), a[6].toDouble(), a[7].toDouble());
            if (d.Modulus() > 1e-12) r.dir = gp_Dir(d);
            f.faces.push_back(r);
        }
        return f.distance > 0;
    }
    case geom::FeatureKind::LinearPattern:
    case geom::FeatureKind::CircularPattern:
    case geom::FeatureKind::Mirror: {
        f.wholeBody = f.kind == geom::FeatureKind::Mirror && o.value("wholeBody").toBool(false);
        for (const QJsonValue& v : o.value("sources").toArray()) {
            const qint64 id = v.toInteger(0);
            if (id > 0 && id < 0xFFFFFFFFLL) f.sources.push_back(static_cast<unsigned>(id));
        }
        if (!f.wholeBody && f.sources.empty()) return false;
        if (f.kind == geom::FeatureKind::Mirror) {
            f.sketchLabel = o.value("label").toString().toStdString();
            return frameFromJson(o.value("plane").toObject(), f.frame);
        }
        f.count1 = o.value("count").toInt(2);
        if (f.kind == geom::FeatureKind::LinearPattern) {
            if (!vec3("direction", f.dir1x, f.dir1y, f.dir1z)) return false;
            f.dirLabel = o.value("directionLabel").toString().toStdString();
            f.distance = o.value("spacing").toDouble(10);
            if (o.contains("direction2")) {
                if (!vec3("direction2", f.dir2x, f.dir2y, f.dir2z)) return false;
                f.twoSided = true;
                f.dir2Label = o.value("direction2Label").toString().toStdString();
                f.side2.distance = o.value("spacing2").toDouble(10);
                f.count2 = o.value("count2").toInt(2);
            }
            return true;
        }
        if (!vec3("axisPoint", f.axisX, f.axisY, f.axisZ) || !vec3("axisDirection", f.dir1x, f.dir1y, f.dir1z)) return false;
        f.dirLabel = o.value("axisLabel").toString().toStdString();
        f.angle = o.value("angle").toDouble(360);
        f.equalSpacing = o.value("equalSpacing").toBool(true);
        return true;
    }
    }
    return false;
}

QJsonObject frameToJson(const geom::Frame3& f) {
    QJsonObject o;
    o["origin"] = QJsonArray{f.ox, f.oy, f.oz};
    o["normal"] = QJsonArray{f.nx, f.ny, f.nz};
    o["xDir"] = QJsonArray{f.xx, f.xy, f.xz};
    return o;
}

bool frameFromJson(const QJsonObject& o, geom::Frame3& f) {
    auto v3 = [&](const char* k, double& x, double& y, double& z) {
        const QJsonArray a = o.value(k).toArray();
        if (a.size() != 3) return false;
        x = a[0].toDouble(); y = a[1].toDouble(); z = a[2].toDouble();
        return true;
    };
    return v3("origin", f.ox, f.oy, f.oz) && v3("normal", f.nx, f.ny, f.nz) && v3("xDir", f.xx, f.xy, f.xz);
}

ProjectResult fail(const QString& msg) {
    ProjectResult r;
    r.message = msg;
    return r;
}

} // namespace

QByteArray projectToJson(const ProjectData& data, const QString& createdBy) {
    QJsonObject root;
    root["format"] = "VLCAD";
    {   // version 2 seulement si nécessaire : le projet reste lisible par les versions précédentes sinon
        bool extended = false, face = false, patterns = false, sweep = false, beta2 = false;
        for (const geom::Part& p : data.parts)
            for (const geom::Feature& f : p.history) {
                extended = extended || geom::usesExtendedExtrude(f);
                face = face || geom::usesUpToFace(f);
                patterns = patterns || f.kind == geom::FeatureKind::Shell || f.kind == geom::FeatureKind::LinearPattern ||
                           f.kind == geom::FeatureKind::CircularPattern || f.kind == geom::FeatureKind::Mirror;
                sweep = sweep || f.kind == geom::FeatureKind::Sweep || !f.exprs.empty();
                beta2 = beta2 || f.kind == geom::FeatureKind::Hole || (f.kind == geom::FeatureKind::Move && geom::moveHasRotation(f));
            }
        sweep = sweep || !data.variables.empty();
        beta2 = beta2 || !data.mates.empty();
        for (const geom::Part& p : data.parts) beta2 = beta2 || p.fixed;
        bool beta3 = false;   // contraintes de parallélisme, d'angle, de tangence
        for (const geom::Mate& m : data.mates) beta3 = beta3 || static_cast<int>(m.type) >= static_cast<int>(geom::MateType::Parallel);
        bool beta5 = false;   // filetages et taraudages modélisés
        for (const geom::Part& p : data.parts)
            for (const geom::Feature& f : p.history)
                beta5 = beta5 || f.kind == geom::FeatureKind::Thread || (f.kind == geom::FeatureKind::Hole && f.hole.threadModeled);
        bool beta8 = false;   // sous-ensembles : un VLCAD plus ancien les perdrait en silence
        for (const geom::Part& p : data.parts) beta8 = beta8 || !p.assembly.empty();
        const bool beta11 = !data.drawing.empty() || !data.emptyGroups.empty();   // mise en plan, sous-ensembles vides
        bool beta12 = geom::usesDrawingAnnotations(data.drawing);   // annotations, vues avancées : perdues avant 0.12
        bool beta13 = geom::usesDrawingBeta13(data.drawing);        // tolérances géométriques, soudures, développé…
        for (const geom::Part& p : data.parts)
            for (const geom::Feature& f : p.history) {
                beta12 = beta12 || f.kind == geom::FeatureKind::SheetMetal;
                if (f.kind == geom::FeatureKind::SheetMetal)   // rayon propre à un pli : ignoré (pièce fausse) avant 0.13
                    for (const geom::SheetFlange& g : f.sheet.flanges) beta13 = beta13 || g.radius >= 0;
            }
        bool beta16 = !data.patterns.empty() || geom::usesDrawingBeta16(data.drawing) || geom::usesMatesBeta16(data.mates);   // répétitions de composants paramétriques, tôle (arête vive, K du matériau)
        for (const geom::Part& p : data.parts)
            for (const geom::Feature& f : p.history)
                beta16 = beta16 || (f.kind == geom::FeatureKind::SheetMetal && geom::usesSheetBeta16(f.sheet));
        bool beta15 = geom::usesDrawingBeta15(data.drawing);   // rabats sur un rabat, cotes entre arêtes, coupes obliques
        for (const geom::Part& p : data.parts)
            for (const geom::Feature& f : p.history)
                beta15 = beta15 || (f.kind == geom::FeatureKind::SheetMetal && geom::usesSheetBeta15(f.sheet));
        bool beta14 = geom::usesMatesBeta14(data.mates);   // contraintes sur arêtes, sommets, bornes ; dégagements de tôle
        for (const geom::Part& p : data.parts)
            for (const geom::Feature& f : p.history)
                beta14 = beta14 || (f.kind == geom::FeatureKind::SheetMetal && geom::usesSheetBeta14(f.sheet));
        root["formatVersion"] = beta16 ? 15 : beta15 ? 14 : beta14 ? 13 : beta13 ? 12 : beta12 ? 11 : beta11 ? 10 : beta8 ? 9 : beta5 ? 8 : beta3 ? 7 : beta2 ? 6 : sweep ? 5 : patterns ? 4 : face ? 3 : extended ? 2 : 1;
    }
    if (!createdBy.isEmpty()) root["createdBy"] = createdBy;
    root["savedAt"] = QDateTime::currentDateTime().toString(Qt::ISODate);
    root["units"] = "mm";

    // Toutes les pièces dans un seul compound : la géométrie partagée (instances) n'est écrite qu'une fois.
    BRep_Builder builder;
    std::vector<TopoDS_Shape> historyShapes;
    TopoDS_Compound all;
    builder.MakeCompound(all);
    QJsonArray parts;
    for (const geom::Part& p : data.parts) {
        QJsonObject o;
        o["name"] = QString::fromStdString(p.name);
        o["visible"] = p.visible;
        if (!p.material.empty()) o["material"] = QString::fromStdString(p.material);
        if (p.color >= 0) o["color"] = QStringLiteral("#%1").arg(p.color & 0xFFFFFF, 6, 16, QLatin1Char('0'));
        if (!p.surfaces.empty()) {   // bêta 0.18 : matières du maillage, une par face
            QJsonArray a;
            for (const geom::Surface& s : p.surfaces)
                a.append(QJsonObject{{"name", QString::fromStdString(s.name)},
                                     {"rgba", QJsonArray{double(s.color[0]), double(s.color[1]), double(s.color[2]), double(s.color[3])}},
                                     {"metallic", double(s.metallic)}, {"roughness", double(s.roughness)}, {"clearcoat", double(s.clearcoat)}});
            o["surfaces"] = a;
        }
        if (p.id) o["id"] = static_cast<qint64>(p.id);
        if (p.fixed) o["fixed"] = true;
        if (!p.assembly.empty()) {   // bêta 0.8
            QJsonArray path;
            for (const std::string& s : p.assembly) path.append(QString::fromStdString(s));
            o["assembly"] = path;
        }
        if (!p.product.empty() && p.product != p.name) o["product"] = QString::fromStdString(p.product);
        if (!p.history.empty()) {
            QJsonArray h;
            for (const geom::Feature& f : p.history) h.append(featureToJson(f, historyShapes));
            o["history"] = h;
        }
        parts.append(o);
        if (p.shape.IsNull()) {
            TopoDS_Compound empty;
            builder.MakeCompound(empty);
            builder.Add(all, empty);
        } else {
            builder.Add(all, p.shape);
        }
    }
    root["parts"] = parts;
    if (!data.refPlanes.empty()) {
        QJsonArray planes;
        for (const geom::RefPlane& rp : data.refPlanes) {
            QJsonObject o;
            o["name"] = QString::fromStdString(rp.name);
            o["frame"] = frameToJson(rp.frame);
            if (!rp.definition.empty()) o["definition"] = QString::fromStdString(rp.definition);
            o["visible"] = rp.visible;
            planes.append(o);
        }
        root["refPlanes"] = planes;
    }
    if (!data.refAxes.empty()) {
        QJsonArray axes;
        for (const geom::RefAxis& a : data.refAxes)
            axes.append(QJsonObject{{"name", QString::fromStdString(a.name)}, {"origin", QJsonArray{a.ox, a.oy, a.oz}},
                                    {"direction", QJsonArray{a.dx, a.dy, a.dz}}, {"definition", QString::fromStdString(a.definition)},
                                    {"visible", a.visible}});
        root["refAxes"] = axes;
    }
    if (!data.refPoints.empty()) {
        QJsonArray pts;
        for (const geom::RefPoint& p : data.refPoints)
            pts.append(QJsonObject{{"name", QString::fromStdString(p.name)}, {"position", QJsonArray{p.x, p.y, p.z}},
                                   {"definition", QString::fromStdString(p.definition)}, {"visible", p.visible}});
        root["refPoints"] = pts;
    }
    if (!data.variables.empty()) {
        QJsonArray vars;
        for (const geom::NamedValue& v : data.variables)
            vars.append(QJsonObject{{"name", QString::fromStdString(v.name)}, {"expr", QString::fromStdString(v.expr)}, {"value", v.value}});
        root["variables"] = vars;
    }
    if (!data.mates.empty()) {   // bêta 0.2
        QJsonArray mates;
        for (const geom::Mate& m : data.mates)
            mates.append(mateToJson(m, QStringLiteral("part"), [](unsigned id) { return QJsonValue(static_cast<qint64>(id)); }));
        root["mates"] = mates;
    }
    if (!data.patterns.empty()) {   // bêta 0.16
        QJsonArray pats;
        for (const geom::ComponentPattern& p : data.patterns)
            pats.append(patternToJson(p, [](unsigned id) { return QJsonValue(static_cast<qint64>(id)); }));
        root["patterns"] = pats;
    }
    const std::string bytes = geom::shapeToBytes(all);
    QJsonObject geo;
    geo["encoding"] = kGeometryEncoding;
    geo["count"] = static_cast<int>(data.parts.size());
    geo["data"] = QString::fromLatin1(qCompress(QByteArray(bytes.data(), static_cast<qsizetype>(bytes.size())), 6).toBase64());
    root["geometry"] = geo;
    if (!historyShapes.empty()) {
        TopoDS_Compound hist;
        builder.MakeCompound(hist);
        for (const TopoDS_Shape& sh : historyShapes) builder.Add(hist, sh);
        const std::string hb = geom::shapeToBytes(hist);
        QJsonObject hg;
        hg["encoding"] = kGeometryEncoding;
        hg["count"] = static_cast<int>(historyShapes.size());
        hg["data"] = QString::fromLatin1(qCompress(QByteArray(hb.data(), static_cast<qsizetype>(hb.size())), 6).toBase64());
        root["historyGeometry"] = hg;
    }

    if (data.sketch.exists) {
        QJsonObject sk;
        sk["label"] = QString::fromStdString(data.sketch.label);
        sk["placed"] = data.sketch.placed;
        sk["onFace"] = data.sketch.onFace;
        sk["target"] = data.sketch.target;
        sk["frame"] = frameToJson(data.sketch.frame);
        sk["entities"] = drawingToJson(data.sketch.drawing);
        if (!data.sketch.drawing.constraints.empty()) sk["constraints"] = constraintsToJson(data.sketch.drawing);
        sk["reference"] = drawingToJson(data.sketch.reference);
        root["sketch"] = sk;
    }
    if (!data.drawing.empty()) root["drawing"] = drawingModelToJson(data.drawing);
    if (!data.emptyGroups.empty()) {
        QJsonArray groups;
        for (const auto& g : data.emptyGroups) {
            QJsonArray path;
            for (const std::string& n : g) path.append(QString::fromStdString(n));
            groups.append(path);
        }
        root["emptyGroups"] = groups;
    }
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

ProjectResult projectFromJson(const QByteArray& json, ProjectData& out) {
    QJsonParseError perr;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &perr);
    if (doc.isNull() || !doc.isObject())
        return fail(vt("Ce fichier n'est pas un projet VLCAD (contenu illisible : %1).").arg(perr.errorString()));
    const QJsonObject root = doc.object();
    if (root.value("format").toString() != QLatin1String("VLCAD"))
        return fail(vt("Ce fichier n'est pas un projet VLCAD."));
    const int version = root.value("formatVersion").toInt(0);
    if (version < 1)
        return fail(vt("Projet VLCAD sans numéro de version : fichier abîmé."));
    if (version > kFormatVersion)
        return fail(vt("Ce projet a été créé par une version plus récente de VLCAD (format %1, cette version lit "
                                   "jusqu'au format %2). Mettez VLCAD à jour.").arg(version).arg(kFormatVersion));

    const QJsonArray parts = root.value("parts").toArray();
    const QJsonObject geo = root.value("geometry").toObject();
    if (geo.value("encoding").toString() != QLatin1String(kGeometryEncoding))
        return fail(vt("Encodage de la géométrie inconnu : %1.").arg(geo.value("encoding").toString()));
    if (geo.value("count").toInt(-1) != parts.size())
        return fail(vt("Projet abîmé : nombre de pièces incohérent."));

    ProjectData data;
    data.createdBy = root.value("createdBy").toString();
    // Formes de l'historique (facultatives).
    std::vector<TopoDS_Shape> historyShapes;
    bool historyReadable = true;
    if (root.contains("historyGeometry")) {
        const QJsonObject hg = root.value("historyGeometry").toObject();
        const QByteArray raw = qUncompress(QByteArray::fromBase64(hg.value("data").toString().toLatin1()));
        TopoDS_Shape all;
        if (hg.value("encoding").toString() != QLatin1String(kGeometryEncoding) || raw.isEmpty() ||
            !geom::shapeFromBytes(std::string(raw.constData(), static_cast<size_t>(raw.size())), all)) {
            historyReadable = false;
        } else {
            for (TopoDS_Iterator it(all, Standard_False, Standard_False); it.More(); it.Next()) historyShapes.push_back(it.Value());
            if (static_cast<int>(historyShapes.size()) != hg.value("count").toInt(-1)) historyReadable = false;
        }
    }
    if (!parts.isEmpty()) {
        const QByteArray zipped = QByteArray::fromBase64(geo.value("data").toString().toLatin1());
        const QByteArray raw = qUncompress(zipped);
        if (raw.isEmpty()) return fail(vt("Projet abîmé : géométrie illisible (décompression)."));
        TopoDS_Shape all;
        std::string err;
        if (!geom::shapeFromBytes(std::string(raw.constData(), static_cast<size_t>(raw.size())), all, &err))
            return fail(vt("Projet abîmé : %1.").arg(QString::fromStdString(err)));
        std::vector<TopoDS_Shape> shapes;
        for (TopoDS_Iterator it(all, Standard_False, Standard_False); it.More(); it.Next()) shapes.push_back(it.Value());
        if (static_cast<int>(shapes.size()) != parts.size())
            return fail(vt("Projet abîmé : %1 géométries pour %2 pièces.").arg(shapes.size()).arg(parts.size()));
        for (int i = 0; i < parts.size(); ++i) {
            const QJsonObject o = parts[i].toObject();
            geom::Part p;
            p.name = o.value("name").toString().toStdString();
            p.visible = o.value("visible").toBool(true);
            p.material = o.value("material").toString().toStdString();
            {   // couleur « #rrggbb » facultative ; toute autre valeur : couleur par défaut
                const QString c = o.value("color").toString();
                bool ok = false;
                const int rgb = c.size() == 7 && c.startsWith(QLatin1Char('#')) ? c.mid(1).toInt(&ok, 16) : -1;
                p.color = ok ? rgb : -1;
            }
            for (const QJsonValue& v : o.value("surfaces").toArray()) {
                const QJsonObject so = v.toObject();
                const QJsonArray c = so.value("rgba").toArray();
                const auto unit = [](const QJsonValue& x, double fallback) { return float(std::clamp(x.toDouble(fallback), 0.0, 1.0)); };
                geom::Surface s;
                s.name = so.value("name").toString().toStdString();
                for (int k = 0; k < 4; ++k) s.color[size_t(k)] = unit(c.at(k), k == 3 ? 1.0 : 0.5);
                s.metallic = unit(so.value("metallic"), 0);
                s.roughness = unit(so.value("roughness"), 0.5);
                s.clearcoat = unit(so.value("clearcoat"), 0);
                p.surfaces.push_back(std::move(s));
            }
            if (const qint64 id = o.value("id").toInteger(0); id > 0 && id < 0xFFFFFFFFLL) p.id = static_cast<unsigned>(id);
            p.fixed = o.value("fixed").toBool(false);
            for (const QJsonValue& v : o.value("assembly").toArray()) {   // noms vides ignorés (fichier retouché à la main)
                const QString s = v.toString().trimmed();
                if (!s.isEmpty()) p.assembly.push_back(s.toStdString());
            }
            p.product = o.value("product").toString().toStdString();
            p.shape = shapes[static_cast<size_t>(i)];
            // Historique : tout ou rien par pièce (une fonction illisible -> pièce sans historique, forme intacte).
            if (historyReadable && o.contains("history")) {
                for (const QJsonValue& v : o.value("history").toArray()) {
                    geom::Feature f;
                    if (!featureFromJson(v.toObject(), historyShapes, f)) {
                        p.history.clear();
                        ++data.historyDropped;
                        break;
                    }
                    p.history.push_back(std::move(f));
                }
                geom::ensureFeatureIds(p.history);   // projets d'avant l'alpha 0.34 : pas d'identifiants
            }
            data.parts.push_back(std::move(p));
        }
    }

    // Plans de référence (alpha 0.27) : un plan illisible est ignoré.
    for (const QJsonValue& v : root.value("refPlanes").toArray()) {
        const QJsonObject o = v.toObject();
        geom::RefPlane rp;
        rp.name = o.value("name").toString().toStdString();
        if (rp.name.empty() || !frameFromJson(o.value("frame").toObject(), rp.frame) || !geom::normalizeFrame(rp.frame)) continue;
        rp.definition = o.value("definition").toString().toStdString();
        rp.visible = o.value("visible").toBool(true);
        data.refPlanes.push_back(std::move(rp));
    }

    // Axes et points de référence (alpha 0.30) : un élément illisible est ignoré.
    auto vec3 = [](const QJsonValue& v, double& x, double& y, double& z) {
        const QJsonArray a = v.toArray();
        if (a.size() != 3) return false;
        x = a[0].toDouble(); y = a[1].toDouble(); z = a[2].toDouble();
        return true;
    };
    for (const QJsonValue& v : root.value("refAxes").toArray()) {
        const QJsonObject o = v.toObject();
        geom::RefAxis a;
        a.name = o.value("name").toString().toStdString();
        if (a.name.empty() || !vec3(o.value("origin"), a.ox, a.oy, a.oz) || !vec3(o.value("direction"), a.dx, a.dy, a.dz)) continue;
        if (std::sqrt(a.dx * a.dx + a.dy * a.dy + a.dz * a.dz) < 1e-12) continue;
        a.definition = o.value("definition").toString().toStdString();
        a.visible = o.value("visible").toBool(true);
        data.refAxes.push_back(std::move(a));
    }
    for (const QJsonValue& v : root.value("refPoints").toArray()) {
        const QJsonObject o = v.toObject();
        geom::RefPoint p;
        p.name = o.value("name").toString().toStdString();
        if (p.name.empty() || !vec3(o.value("position"), p.x, p.y, p.z)) continue;
        p.definition = o.value("definition").toString().toStdString();
        p.visible = o.value("visible").toBool(true);
        data.refPoints.push_back(std::move(p));
    }
    // Cotes nommées (alpha 0.35) : une cote sans nom est ignorée.
    for (const QJsonValue& v : root.value("variables").toArray()) {
        const QJsonObject o = v.toObject();
        geom::NamedValue nv;
        nv.name = o.value("name").toString().toStdString();
        nv.expr = o.value("expr").toString().toStdString();
        nv.value = o.value("value").toDouble(0);
        if (!nv.name.empty()) data.variables.push_back(std::move(nv));
    }
    // Contraintes d'assemblage (bêta 0.2) : une contrainte illisible ou qui cite une pièce absente est ignorée.
    for (const QJsonValue& v : root.value("mates").toArray()) {
        geom::Mate m;
        const bool ok = mateFromJson(v.toObject(), QStringLiteral("part"), [&data](const QJsonValue& r, unsigned& id) {
            const qint64 n = r.toInteger(0);
            if (n <= 0 || n >= 0xFFFFFFFFLL) return false;
            id = static_cast<unsigned>(n);
            return std::any_of(data.parts.begin(), data.parts.end(), [id](const geom::Part& p) { return p.id == id; });
        }, m);
        if (!ok) {
            ++data.matesDropped;
            continue;
        }
        data.mates.push_back(std::move(m));
    }
    // Répétitions de composants (bêta 0.16) : une répétition illisible est ignorée (ses copies restent des pièces).
    for (const QJsonValue& v : root.value("patterns").toArray()) {
        geom::ComponentPattern p;
        if (patternFromJson(v.toObject(), [&data](const QJsonValue& r, unsigned& id) {
                const qint64 n = r.toInteger(0);
                if (n <= 0 || n >= 0xFFFFFFFFLL) return false;
                id = static_cast<unsigned>(n);
                return std::any_of(data.parts.begin(), data.parts.end(), [id](const geom::Part& q) { return q.id == id; });
            }, p))
            data.patterns.push_back(std::move(p));
    }

    if (root.contains("sketch") && root.value("sketch").isObject()) {
        const QJsonObject sk = root.value("sketch").toObject();
        SketchState& s = data.sketch;
        s.exists = true;
        s.label = sk.value("label").toString().toStdString();
        s.placed = sk.value("placed").toBool(true);
        s.onFace = sk.value("onFace").toBool(false);
        s.target = sk.value("target").toInt(-1);
        if (s.target >= static_cast<int>(data.parts.size())) s.target = -1;
        if (!frameFromJson(sk.value("frame").toObject(), s.frame)) s.placed = false;
        const int bad = drawingFromJson(sk.value("entities"), s.drawing) + drawingFromJson(sk.value("reference"), s.reference);
        if (bad > 0) return fail(vt("Projet abîmé : %1 entité(s) d'esquisse illisible(s).").arg(bad));
        // Contraintes (alpha 0.16) : facultatives ; celles d'un type inconnu (version plus récente) sont ignorées,
        // celles qui désignent des entités absentes sont retirées à l'ouverture de l'esquisse.
        constraintsFromJson(sk.value("constraints"), s.drawing);
    }
    if (root.value("drawing").isObject()) drawingModelFromJson(root.value("drawing").toObject(), data.drawing);
    for (const QJsonValue& g : root.value("emptyGroups").toArray()) {
        std::vector<std::string> path;
        for (const QJsonValue& n : g.toArray())
            if (!n.toString().isEmpty()) path.push_back(n.toString().toStdString());
        if (!path.empty()) data.emptyGroups.push_back(path);
    }
    out = std::move(data);
    ProjectResult r;
    r.ok = true;
    return r;
}

namespace {
const char* const kViewNames[] = {"top", "bottom", "front", "back", "left", "right"};
const char* const kViewKinds[] = {"standard", "section", "detail", "auxiliary", "flat"};
const char* const kDimKinds[] = {"horizontal", "vertical", "aligned", "diameter", "radius", "angle", "chamfer", "parallel", "edgePoint"};
const char* const kNoteKinds[] = {"text", "balloon", "surface", "gdt", "datum", "weld"};
const char* const kTolKinds[] = {"none", "symmetric", "deviations", "fit", "limits"};

QJsonArray pt(geom::Vec2 p) { return QJsonArray{p.x, p.y}; }
geom::Vec2 ptOf(const QJsonValue& v) { return {v.toArray().at(0).toDouble(), v.toArray().at(1).toDouble()}; }

template <size_t N>
int indexOf(const char* const (&names)[N], const QString& s, int fallback) {
    for (size_t i = 0; i < N; ++i)
        if (s == QLatin1String(names[i])) return int(i);
    return fallback;
}

QJsonObject anchorToJson(const geom::DAnchor& a) {
    QJsonObject o{{"part", QString::fromStdString(a.part)}, {"p", QJsonArray{a.p[0], a.p[1], a.p[2]}},
                  {"rel", QJsonArray{a.rel[0], a.rel[1], a.rel[2]}}};
    if (a.kind == 1) {
        o["kind"] = "center";
        o["radius"] = a.radius;
    } else if (a.kind == 2) {
        o["kind"] = "mid";   // bêta 0.13 : milieu d'une arête droite
    }
    return o;
}

void anchorFromJson(const QJsonObject& o, geom::DAnchor& a) {
    a.part = o.value("part").toString().toStdString();
    const QString kind = o.value("kind").toString();
    a.kind = kind == QLatin1String("center") ? 1 : kind == QLatin1String("mid") ? 2 : 0;
    a.radius = o.value("radius").toDouble(0);
    const QJsonArray p = o.value("p").toArray(), rel = o.value("rel").toArray();
    for (int k = 0; k < 3; ++k) {
        a.p[k] = p.at(k).toDouble(0);
        a.rel[k] = rel.at(k).toDouble(0.5);
    }
}
} // namespace

QJsonObject drawingModelToJson(const geom::DrawingModel& m) {
    QJsonArray sheets;
    for (const geom::DSheet& sh : m.sheets) {
        const geom::TitleBlock& t = sh.title;
        QJsonObject o{{"paper", sh.paper}, {"scale", sh.scale}, {"bom", sh.bom},
                      {"title", QJsonObject{{"title", QString::fromStdString(t.title)},
                                            {"number", QString::fromStdString(t.drawingNumber)},
                                            {"author", QString::fromStdString(t.author)},
                                            {"company", QString::fromStdString(t.company)},
                                            {"material", QString::fromStdString(t.material)},
                                            {"date", QString::fromStdString(t.date)},
                                            {"mass", QString::fromStdString(t.mass)},
                                            {"sheet", QString::fromStdString(t.sheet)}}}};
        QJsonArray views;
        for (const geom::DView& v : sh.views) {
            QJsonObject vo{{"kind", kViewKinds[int(v.kind)]}, {"view", kViewNames[int(v.view)]}, {"at", QJsonArray{v.x, v.y}}};
            if (v.hiddenLines) vo["hiddenLines"] = true;
            if (v.align >= 0) {
                vo["align"] = v.align;
                vo["alignX"] = v.alignX;
            }
            if (v.kind == geom::DViewKind::Standard || v.kind == geom::DViewKind::Flat) {
                QJsonArray ps;
                for (const std::string& n : v.parts) ps.append(QString::fromStdString(n));
                if (!ps.isEmpty()) vo["parts"] = ps;
                if (v.autoDims) vo["autoDims"] = true;
            } else {
                vo["parent"] = v.parent;
                vo["label"] = QString::fromStdString(v.label);
            }
            if (v.kind == geom::DViewKind::Section) {
                vo["horizontal"] = v.horizontal;
                vo["cut"] = v.cut;
                if (v.flip) vo["flip"] = true;
                if (std::abs(v.angle) > 1e-9 && v.path.size() < 2) {   // bêta 0.15 : coupe oblique
                    vo["angle"] = v.angle;
                    vo["through"] = pt(v.center);
                }
                if (v.path.size() >= 2) {
                    QJsonArray path;
                    for (const geom::Vec2& q : v.path) path.append(pt(q));
                    vo["path"] = path;
                }
            } else if (v.kind == geom::DViewKind::Auxiliary) {
                vo["edge"] = QJsonArray{pt(v.auxA), pt(v.auxB)};
                if (v.flip) vo["flip"] = true;
            } else if (v.kind == geom::DViewKind::Detail) {
                vo["center"] = QJsonArray{v.center.x, v.center.y};
                vo["radius"] = v.radius;
                vo["magnify"] = v.magnify;
            }
            views.append(vo);
        }
        o["views"] = views;
        QJsonArray dims;
        for (const geom::DDim& d : sh.dims) {
            QJsonObject dobj{{"kind", kDimKinds[int(d.kind)]}, {"view", d.view}, {"a", anchorToJson(d.a)}, {"at", QJsonArray{d.px, d.py}}};
            if (d.kind != geom::DDimKind::Diameter && d.kind != geom::DDimKind::Radius) dobj["b"] = anchorToJson(d.b);
            if (d.kind == geom::DDimKind::Angle) dobj["c"] = anchorToJson(d.c);
            if (!d.text.empty()) dobj["text"] = QString::fromStdString(d.text);
            if (d.tol.kind > 0 && d.tol.kind <= 4) {
                QJsonObject t{{"kind", kTolKinds[d.tol.kind]}};
                if (d.tol.kind == 3) t["fit"] = QString::fromStdString(d.tol.fit);
                else {
                    t["upper"] = d.tol.upper;
                    if (d.tol.kind != 1) t["lower"] = d.tol.lower;
                }
                dobj["tolerance"] = t;
            }
            dims.append(dobj);
        }
        if (!dims.isEmpty()) o["dims"] = dims;
        QJsonArray notes;
        for (const geom::DNote& n : sh.notes) {
            QJsonObject no{{"kind", kNoteKinds[int(n.kind)]}, {"at", QJsonArray{n.px, n.py}}, {"height", n.height}};
            if (n.view >= 0) no["view"] = n.view;
            const bool anchored = n.leader || n.kind == geom::DNoteKind::Balloon || n.kind == geom::DNoteKind::Datum ||
                                  n.kind == geom::DNoteKind::Weld;
            if (anchored) no["anchor"] = anchorToJson(n.anchor);
            if (n.leader) no["leader"] = true;
            if (!n.text.empty()) no["text"] = QString::fromStdString(n.text);
            if (n.kind == geom::DNoteKind::Surface && !n.removal) no["removal"] = false;
            if (!n.symbol.empty()) no["symbol"] = QString::fromStdString(n.symbol);   // bêta 0.13
            if (!n.datums.empty()) no["datums"] = QString::fromStdString(n.datums);
            if (!n.extra.empty()) no["extra"] = QString::fromStdString(n.extra);
            if (n.diameter) no["diameter"] = true;
            if (n.modifier) no["modifier"] = QString(QChar(n.modifier));
            if (n.otherSide) no["otherSide"] = true;
            if (n.allAround) no["allAround"] = true;
            if (n.fieldWeld) no["fieldWeld"] = true;
            notes.append(no);
        }
        if (!notes.isEmpty()) o["notes"] = notes;
        if (sh.bomMoved) o["bomAt"] = QJsonArray{sh.bomX, sh.bomY};
        if (sh.bomSheet) o["bomSheet"] = true;   // bêta 0.16
        sheets.append(o);
    }
    return QJsonObject{{"sheets", sheets}};
}

void drawingModelFromJson(const QJsonObject& root, geom::DrawingModel& m) {
    m.sheets.clear();
    for (const QJsonValue& sv : root.value("sheets").toArray()) {
        const QJsonObject o = sv.toObject();
        geom::DSheet sh;
        sh.paper = std::clamp(o.value("paper").toInt(2), 0, geom::paperCount() - 1);
        sh.scale = o.value("scale").toDouble(1);
        if (!(sh.scale > 0)) sh.scale = 1;
        sh.bom = o.value("bom").toBool(false);
        sh.bomSheet = o.value("bomSheet").toBool(false);
        if (o.value("bomAt").isArray()) {   // bêta 0.13 : nomenclature déplacée
            sh.bomMoved = true;
            sh.bomX = o.value("bomAt").toArray().at(0).toDouble();
            sh.bomY = o.value("bomAt").toArray().at(1).toDouble();
        }
        const QJsonObject t = o.value("title").toObject();
        sh.title.title = t.value("title").toString().toStdString();
        sh.title.drawingNumber = t.value("number").toString().toStdString();
        sh.title.author = t.value("author").toString().toStdString();
        sh.title.company = t.value("company").toString().toStdString();
        sh.title.material = t.value("material").toString().toStdString();
        sh.title.date = t.value("date").toString().toStdString();
        sh.title.mass = t.value("mass").toString().toStdString();
        sh.title.sheet = t.value("sheet").toString(QStringLiteral("1/1")).toStdString();
        for (const QJsonValue& vv : o.value("views").toArray()) {
            const QJsonObject vo = vv.toObject();
            geom::DView v;
            v.kind = geom::DViewKind(indexOf(kViewKinds, vo.value("kind").toString(), 0));
            v.view = geom::ProjView(indexOf(kViewNames, vo.value("view").toString(), 2));
            v.x = vo.value("at").toArray().at(0).toDouble();
            v.y = vo.value("at").toArray().at(1).toDouble();
            v.hiddenLines = vo.value("hiddenLines").toBool(false);
            v.autoDims = vo.value("autoDims").toBool(false);
            for (const QJsonValue& n : vo.value("parts").toArray()) v.parts.push_back(n.toString().toStdString());
            v.parent = vo.value("parent").toInt(-1);
            v.label = vo.value("label").toString().toStdString();
            v.horizontal = vo.value("horizontal").toBool(true);
            v.cut = vo.value("cut").toDouble(0);
            v.flip = vo.value("flip").toBool(false);
            v.center = {vo.value("center").toArray().at(0).toDouble(), vo.value("center").toArray().at(1).toDouble()};
            v.radius = vo.value("radius").toDouble(10);
            v.magnify = vo.value("magnify").toDouble(2);
            v.align = vo.value("align").toInt(-1);
            v.alignX = vo.value("alignX").toBool(true);
            for (const QJsonValue& q : vo.value("path").toArray()) v.path.push_back(ptOf(q));
            if (v.kind == geom::DViewKind::Section && vo.value("through").isArray()) {
                const double ang = vo.value("angle").toDouble(0);
                if (std::isfinite(ang)) {
                    v.angle = std::remainder(ang, 180.0);   // trait sans sens : -90..90
                    v.center = ptOf(vo.value("through"));
                }
            }
            if (vo.value("edge").isArray()) {
                v.auxA = ptOf(vo.value("edge").toArray().at(0));
                v.auxB = ptOf(vo.value("edge").toArray().at(1));
            }
            sh.views.push_back(v);
        }
        for (const QJsonValue& dv : o.value("dims").toArray()) {
            const QJsonObject dobj = dv.toObject();
            geom::DDim d;
            d.kind = geom::DDimKind(indexOf(kDimKinds, dobj.value("kind").toString(), 0));
            d.view = dobj.value("view").toInt(0);
            anchorFromJson(dobj.value("a").toObject(), d.a);
            anchorFromJson(dobj.value("b").toObject(), d.b);
            d.px = dobj.value("at").toArray().at(0).toDouble();
            d.py = dobj.value("at").toArray().at(1).toDouble();
            d.text = dobj.value("text").toString().toStdString();
            anchorFromJson(dobj.value("c").toObject(), d.c);
            const QJsonObject t = dobj.value("tolerance").toObject();
            d.tol.kind = indexOf(kTolKinds, t.value("kind").toString(), 0);
            d.tol.upper = t.value("upper").toDouble(0);
            d.tol.lower = t.value("lower").toDouble(0);
            d.tol.fit = t.value("fit").toString().toStdString();
            sh.dims.push_back(d);
        }
        for (const QJsonValue& nv : o.value("notes").toArray()) {
            const QJsonObject no = nv.toObject();
            geom::DNote n;
            n.kind = geom::DNoteKind(indexOf(kNoteKinds, no.value("kind").toString(), 0));
            n.view = no.value("view").toInt(-1);
            n.leader = no.value("leader").toBool(false);
            anchorFromJson(no.value("anchor").toObject(), n.anchor);
            n.px = no.value("at").toArray().at(0).toDouble();
            n.py = no.value("at").toArray().at(1).toDouble();
            n.text = no.value("text").toString().toStdString();
            n.height = no.value("height").toDouble(3.5);
            n.removal = no.value("removal").toBool(true);
            n.symbol = no.value("symbol").toString().toStdString();
            n.datums = no.value("datums").toString().toStdString();
            n.extra = no.value("extra").toString().toStdString();
            n.diameter = no.value("diameter").toBool(false);
            const QString mod = no.value("modifier").toString();
            n.modifier = mod == QLatin1String("M") ? 'M' : mod == QLatin1String("L") ? 'L' : 0;
            n.otherSide = no.value("otherSide").toBool(false);
            n.allAround = no.value("allAround").toBool(false);
            n.fieldWeld = no.value("fieldWeld").toBool(false);
            sh.notes.push_back(n);
        }
        m.sheets.push_back(std::move(sh));
    }
}

QJsonObject patternToJson(const geom::ComponentPattern& p, const std::function<QJsonValue(unsigned)>& partRef) {
    QJsonObject o;
    o["id"] = static_cast<qint64>(p.id);
    o["name"] = QString::fromStdString(p.name);
    o["type"] = p.circular ? QStringLiteral("circular") : QStringLiteral("linear");
    QJsonArray src;
    for (unsigned s : p.sources) src.append(partRef(s));
    o["parts"] = src;
    if (p.circular) o["origin"] = QJsonArray{p.ox, p.oy, p.oz};
    o["direction"] = QJsonArray{p.dx, p.dy, p.dz};
    if (!p.axisLabel.empty()) o["axisLabel"] = QString::fromStdString(p.axisLabel);
    o[p.circular ? "angle" : "spacing"] = p.step;
    o["count"] = p.count;
    if (p.circular) o["equalSpacing"] = p.equal;
    QJsonArray rows;
    for (const auto& row : p.copies) {
        QJsonArray r;
        for (unsigned c : row) r.append(c == 0 ? QJsonValue(QJsonValue::Null) : partRef(c));
        rows.append(r);
    }
    o["copies"] = rows;
    return o;
}

bool patternFromJson(const QJsonObject& o, const std::function<bool(const QJsonValue&, unsigned&)>& resolve, geom::ComponentPattern& out) {
    geom::ComponentPattern p;
    const qint64 id = o.value("id").toInteger(0);
    if (id <= 0 || id >= 0xFFFFFFFFLL) return false;
    p.id = static_cast<unsigned>(id);
    p.name = o.value("name").toString().toStdString();
    p.circular = o.value("type").toString() == QLatin1String("circular");
    for (const QJsonValue& v : o.value("parts").toArray()) {
        unsigned s = 0;
        if (!resolve(v, s)) return false;
        p.sources.push_back(s);
    }
    auto vec = [&o](const char* key, double& x, double& y, double& z) {
        const QJsonArray a = o.value(key).toArray();
        if (a.size() != 3) return false;
        x = a[0].toDouble(0);
        y = a[1].toDouble(0);
        z = a[2].toDouble(0);
        return std::isfinite(x) && std::isfinite(y) && std::isfinite(z);
    };
    if (!vec("direction", p.dx, p.dy, p.dz)) return false;
    if (p.circular && !vec("origin", p.ox, p.oy, p.oz)) return false;
    p.axisLabel = o.value("axisLabel").toString().toStdString();
    p.step = o.value(p.circular ? "angle" : "spacing").toDouble(0);
    p.count = o.value("count").toInt(0);
    p.equal = o.value("equalSpacing").toBool(true);
    if (!geom::validatePattern(p).ok) return false;
    for (const QJsonValue& rv : o.value("copies").toArray()) {
        std::vector<unsigned> row;
        for (const QJsonValue& c : rv.toArray()) {
            unsigned cid = 0;
            if (c.isNull() || !resolve(c, cid)) cid = 0;   // supprimée, ou introuvable : place vide
            row.push_back(cid);
        }
        row.resize(p.sources.size(), 0);
        p.copies.push_back(std::move(row));
    }
    out = std::move(p);
    return true;
}

QJsonObject mateToJson(const geom::Mate& m, const QString& refKey, const std::function<QJsonValue(unsigned)>& partRef) {
    auto ref = [&](const geom::MateRef& r) {
        const geom::FaceRef& f = r.face;
        QJsonObject o{{refKey, partRef(r.part)},
                      {"face", QJsonArray{f.center.X(), f.center.Y(), f.center.Z(), f.area, double(f.type), f.dir.X(), f.dir.Y(), f.dir.Z()}}};
        if (r.kind == geom::MateRefKind::Edge) o["kind"] = "edge";        // bêta 0.14 : « face » porte la signature de l'arête
        if (r.kind == geom::MateRefKind::Vertex) o["kind"] = "vertex";    // … ou le point du sommet
        return o;
    };
    QJsonObject o;
    o["type"] = QString::fromLatin1(kMateTypes[static_cast<int>(m.type)]);
    o["name"] = QString::fromStdString(m.name);
    if (m.type == geom::MateType::Distance || m.type == geom::MateType::Angle || m.type == geom::MateType::Gear ||
        m.type == geom::MateType::RackPinion)
        o["value"] = m.value;   // bêta 0.16 : rapport de l'engrenage, rayon primitif du pignon
    if (m.flip) o["flip"] = true;
    if (m.limited && (m.type == geom::MateType::Distance || m.type == geom::MateType::Angle)) o["limits"] = QJsonArray{m.min, m.max};
    o["a"] = ref(m.a);
    o["b"] = ref(m.b);
    return o;
}

bool mateFromJson(const QJsonObject& o, const QString& refKey, const std::function<bool(const QJsonValue&, unsigned&)>& resolve,
                  geom::Mate& m) {
    bool known = false;
    for (int k = 0; k < geom::kMateTypeCount; ++k)
        if (o.value("type").toString() == QLatin1String(kMateTypes[k])) {
            m.type = static_cast<geom::MateType>(k);
            known = true;
        }
    auto ref = [&](const QJsonObject& r, geom::MateRef& out) {
        if (!resolve(r.value(refKey), out.part)) return false;
        const QString kind = r.value("kind").toString();
        if (kind == QLatin1String("edge")) out.kind = geom::MateRefKind::Edge;
        else if (kind == QLatin1String("vertex")) out.kind = geom::MateRefKind::Vertex;
        else if (!kind.isEmpty()) return false;
        const QJsonArray a = r.value("face").toArray();
        if (a.size() != 8) return false;
        out.face.center.SetCoord(a[0].toDouble(), a[1].toDouble(), a[2].toDouble());
        out.face.area = a[3].toDouble();
        out.face.type = a[4].toInt();
        const gp_XYZ d(a[5].toDouble(), a[6].toDouble(), a[7].toDouble());
        if (d.Modulus() < 1e-12) return false;
        out.face.dir = gp_Dir(d);
        return true;
    };
    m.name = o.value("name").toString().toStdString();
    m.value = o.value("value").toDouble(0);
    m.flip = o.value("flip").toBool(false);
    if (o.contains("limits")) {
        const QJsonArray l = o.value("limits").toArray();
        if (l.size() != 2 || (m.type != geom::MateType::Distance && m.type != geom::MateType::Angle)) return false;
        m.limited = true;
        m.min = l[0].toDouble();
        m.max = l[1].toDouble();
        if (!(m.min <= m.max)) return false;
        if (m.type == geom::MateType::Angle && !(m.min >= 0 && m.max <= 180)) return false;
    }
    if (m.type == geom::MateType::Angle && !(m.value >= 0 && m.value <= 180)) known = false;
    if ((m.type == geom::MateType::Gear || m.type == geom::MateType::RackPinion) && !(m.value > 0 && std::isfinite(m.value))) known = false;
    return known && ref(o.value("a").toObject(), m.a) && ref(o.value("b").toObject(), m.b) && m.a.part != m.b.part;
}

ProjectResult saveProject(const QString& path, const ProjectData& data, const QString& createdBy) {
    QSaveFile f(path);   // écriture atomique : l'ancien fichier reste intact en cas d'erreur
    if (!f.open(QIODevice::WriteOnly))
        return fail(vt("Impossible d'écrire « %1 » : %2").arg(path, f.errorString()));
    const QByteArray json = projectToJson(data, createdBy);
    if (f.write(json) != json.size() || !f.commit())
        return fail(vt("Écriture de « %1 » incomplète : %2").arg(path, f.errorString()));
    ProjectResult r;
    r.ok = true;
    return r;
}

ProjectResult loadProject(const QString& path, ProjectData& out) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return fail(vt("Impossible de lire « %1 » : %2").arg(path, f.errorString()));
    return projectFromJson(f.readAll(), out);
}

} // namespace cao::project
