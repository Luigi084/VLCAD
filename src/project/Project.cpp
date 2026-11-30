#include "Project.h"
#include "geom/SketchSolver.h"

#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Iterator.hxx>

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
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
};

QJsonArray constraintsToJson(const geom::Drawing& d) {
    QJsonArray a;
    for (const geom::SketchConstraint& c : d.constraints) {
        QJsonObject o;
        for (const auto& [t, n] : kConstraintNames)
            if (t == c.type) o["type"] = QString::fromLatin1(n);
        o["e1"] = static_cast<qint64>(c.e1);
        if (c.e2) o["e2"] = static_cast<qint64>(c.e2);
        if (c.p1 >= 0) o["p1"] = c.p1;
        if (c.p2 >= 0) o["p2"] = c.p2;
        if (geom::isDimension(c.type)) o["value"] = c.value;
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
        const qint64 e1 = o.value("e1").toInteger(0), e2 = o.value("e2").toInteger(0);
        if (!known || e1 <= 0 || e1 >= 0xFFFFFFFFLL || e2 < 0 || e2 >= 0xFFFFFFFFLL) { ++skipped; continue; }
        c.e1 = static_cast<unsigned>(e1);
        c.e2 = static_cast<unsigned>(e2);
        c.p1 = o.value("p1").toInt(-1);
        c.p2 = o.value("p2").toInt(-1);
        c.value = o.value("value").toDouble(0);
        d.constraints.push_back(c);
    }
    return skipped;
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
    root["formatVersion"] = kFormatVersion;
    if (!createdBy.isEmpty()) root["createdBy"] = createdBy;
    root["savedAt"] = QDateTime::currentDateTime().toString(Qt::ISODate);
    root["units"] = "mm";

    // Toutes les pièces dans un seul compound : la géométrie partagée (instances) n'est écrite qu'une fois.
    BRep_Builder builder;
    TopoDS_Compound all;
    builder.MakeCompound(all);
    QJsonArray parts;
    for (const geom::Part& p : data.parts) {
        QJsonObject o;
        o["name"] = QString::fromStdString(p.name);
        o["visible"] = p.visible;
        if (!p.material.empty()) o["material"] = QString::fromStdString(p.material);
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
    const std::string bytes = geom::shapeToBytes(all);
    QJsonObject geo;
    geo["encoding"] = kGeometryEncoding;
    geo["count"] = static_cast<int>(data.parts.size());
    geo["data"] = QString::fromLatin1(qCompress(QByteArray(bytes.data(), static_cast<qsizetype>(bytes.size())), 6).toBase64());
    root["geometry"] = geo;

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
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

ProjectResult projectFromJson(const QByteArray& json, ProjectData& out) {
    QJsonParseError perr;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &perr);
    if (doc.isNull() || !doc.isObject())
        return fail(QStringLiteral("Ce fichier n'est pas un projet VLCAD (contenu illisible : %1).").arg(perr.errorString()));
    const QJsonObject root = doc.object();
    if (root.value("format").toString() != QLatin1String("VLCAD"))
        return fail(QStringLiteral("Ce fichier n'est pas un projet VLCAD."));
    const int version = root.value("formatVersion").toInt(0);
    if (version < 1)
        return fail(QStringLiteral("Projet VLCAD sans numéro de version : fichier abîmé."));
    if (version > kFormatVersion)
        return fail(QStringLiteral("Ce projet a été créé par une version plus récente de VLCAD (format %1, cette version lit "
                                   "jusqu'au format %2). Mettez VLCAD à jour.").arg(version).arg(kFormatVersion));

    const QJsonArray parts = root.value("parts").toArray();
    const QJsonObject geo = root.value("geometry").toObject();
    if (geo.value("encoding").toString() != QLatin1String(kGeometryEncoding))
        return fail(QStringLiteral("Encodage de la géométrie inconnu : %1.").arg(geo.value("encoding").toString()));
    if (geo.value("count").toInt(-1) != parts.size())
        return fail(QStringLiteral("Projet abîmé : nombre de pièces incohérent."));

    ProjectData data;
    if (!parts.isEmpty()) {
        const QByteArray zipped = QByteArray::fromBase64(geo.value("data").toString().toLatin1());
        const QByteArray raw = qUncompress(zipped);
        if (raw.isEmpty()) return fail(QStringLiteral("Projet abîmé : géométrie illisible (décompression)."));
        TopoDS_Shape all;
        std::string err;
        if (!geom::shapeFromBytes(std::string(raw.constData(), static_cast<size_t>(raw.size())), all, &err))
            return fail(QStringLiteral("Projet abîmé : %1.").arg(QString::fromStdString(err)));
        std::vector<TopoDS_Shape> shapes;
        for (TopoDS_Iterator it(all, Standard_False, Standard_False); it.More(); it.Next()) shapes.push_back(it.Value());
        if (static_cast<int>(shapes.size()) != parts.size())
            return fail(QStringLiteral("Projet abîmé : %1 géométries pour %2 pièces.").arg(shapes.size()).arg(parts.size()));
        for (int i = 0; i < parts.size(); ++i) {
            const QJsonObject o = parts[i].toObject();
            geom::Part p;
            p.name = o.value("name").toString().toStdString();
            p.visible = o.value("visible").toBool(true);
            p.material = o.value("material").toString().toStdString();
            p.shape = shapes[static_cast<size_t>(i)];
            data.parts.push_back(std::move(p));
        }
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
        if (bad > 0) return fail(QStringLiteral("Projet abîmé : %1 entité(s) d'esquisse illisible(s).").arg(bad));
        // Contraintes (alpha 0.16) : facultatives ; celles d'un type inconnu (version plus récente) sont ignorées,
        // celles qui désignent des entités absentes sont retirées à l'ouverture de l'esquisse.
        constraintsFromJson(sk.value("constraints"), s.drawing);
    }
    out = std::move(data);
    ProjectResult r;
    r.ok = true;
    return r;
}

ProjectResult saveProject(const QString& path, const ProjectData& data, const QString& createdBy) {
    QSaveFile f(path);   // écriture atomique : l'ancien fichier reste intact en cas d'erreur
    if (!f.open(QIODevice::WriteOnly))
        return fail(QStringLiteral("Impossible d'écrire « %1 » : %2").arg(path, f.errorString()));
    const QByteArray json = projectToJson(data, createdBy);
    if (f.write(json) != json.size() || !f.commit())
        return fail(QStringLiteral("Écriture de « %1 » incomplète : %2").arg(path, f.errorString()));
    ProjectResult r;
    r.ok = true;
    return r;
}

ProjectResult loadProject(const QString& path, ProjectData& out) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return fail(QStringLiteral("Impossible de lire « %1 » : %2").arg(path, f.errorString()));
    return projectFromJson(f.readAll(), out);
}

} // namespace cao::project
