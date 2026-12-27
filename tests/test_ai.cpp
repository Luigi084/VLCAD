// Assistant IA : outils sur le document et formats des API (sans réseau).
#include <QtTest>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <QJsonDocument>
#include <cmath>

#include "ai/AiProtocol.h"
#include "ai/AiTools.h"
#include "ai/SecretStore.h"
#include "geom/DrawingModel.h"
#include "geom/ShapeProps.h"

using namespace cao;
using namespace cao::ai;

namespace {
QJsonObject J(const char* text) { return QJsonDocument::fromJson(QByteArray(text)).object(); }
bool approx(double a, double b, double tol = 1e-6) { return std::abs(a - b) <= tol * std::max(1.0, std::abs(b)); }
double volumeOf(const geom::Document& d, int i) { return geom::computeProps(d.part(i).shape).volume; }
} // namespace

class TestAi : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    void schemasAreWellFormed() {
        const QJsonArray s = AiTools::schemas();
        QVERIFY(s.size() >= 15);
        QSet<QString> names;
        for (const QJsonValue& v : s) {
            const QJsonObject o = v.toObject();
            QVERIFY(!o.value("name").toString().isEmpty());
            QVERIFY(!o.value("description").toString().isEmpty());
            QCOMPARE(o.value("input_schema").toObject().value("type").toString(), QStringLiteral("object"));
            names.insert(o.value("name").toString());
        }
        QCOMPARE(names.size(), s.size());   // noms uniques
        // Chaque outil déclaré est reconnu par run().
        geom::Document doc;
        AiTools t(doc);
        for (const QString& n : names) QVERIFY2(!t.run(n, {}).text.contains("inconnu"), qPrintable(n));
        QVERIFY(aiNotice().contains("Dessus"));
    }

    void plateWithHolesFilletAndUndo() {
        geom::Document doc;
        AiTools t(doc);
        t.beginRequest();
        // Platine 120 x 80 x 8, 4 trous Ø 6,5 à 10 mm des bords, dans la même esquisse.
        AiTools::Result r = t.run("create_extrusion", J(R"({"plane":"Dessus","name":"Platine","operation":"new",
            "profiles":[{"type":"rectangle","x":0,"y":0,"width":120,"height":80},
                        {"type":"circle","center":[10,10],"diameter":6.5},{"type":"circle","center":[110,10],"diameter":6.5},
                        {"type":"circle","center":[10,70],"diameter":6.5},{"type":"circle","center":[110,70],"diameter":6.5}],
            "end":{"type":"blind","distance":8}})"));
        QVERIFY2(r.ok && r.changed, qPrintable(r.text));
        QCOMPARE(doc.count(), 1);
        QCOMPARE(QString::fromStdString(doc.part(0).name), QStringLiteral("Platine"));
        const double holes = 4 * 3.14159265358979 * 3.25 * 3.25 * 8;
        QVERIFY(approx(volumeOf(doc, 0), 120 * 80 * 8 - holes, 1e-5));
        QVERIFY(t.documentSummary().contains("Platine"));
        // Description : faces, trous concaves, arêtes verticales repérables.
        r = t.run("describe_part", J(R"({"part":1})"));
        QVERIFY(r.ok);
        QVERIFY(r.text.contains("concave (trou"));
        QVERIFY(r.text.contains("Ø 6.5"));
        QVERIFY(r.text.contains("normale extérieure (0 ; 0 ; 1)"));
        // Les 4 arêtes verticales extérieures : droites de 8 mm dans les coins.
        QList<int> vertical;
        for (const QString& line : r.text.split('\n')) {
            static const QRegularExpression re(R"(^\s*E(\d+) droite L 8 de \((0|120) ; (0|80) ; )");
            const auto m = re.match(line);
            if (m.hasMatch()) vertical << m.captured(1).toInt();
        }
        QCOMPARE(vertical.size(), 4);
        QJsonObject args{{"part", 1}, {"radius", 5}};
        QJsonArray edges;
        for (int e : vertical) edges.append(e);
        args["edges"] = edges;
        r = t.run("fillet_edges", args);
        QVERIFY2(r.ok, qPrintable(r.text));
        QVERIFY(approx(volumeOf(doc, 0), 120 * 80 * 8 - holes - 4 * (25 - 3.14159265358979 * 25 / 4) * 8, 1e-5));
        QCOMPARE(int(doc.part(0).history.size()), 2);
        // Une seule annulation défait toute la demande.
        QVERIFY(doc.undo());
        QCOMPARE(doc.count(), 0);
    }

    void cutThroughAllEditAndMaterial() {
        geom::Document doc;
        AiTools t(doc);
        t.beginRequest();
        QVERIFY(t.run("create_extrusion", J(R"({"plane":"Dessus","profiles":[{"type":"rectangle","center":[0,0],"width":50,"height":30}],"end":{"type":"blind","distance":20}})")).ok);
        // Trou débouchant depuis la face du dessus (repérée par describe_part puis plane_info).
        AiTools::Result r = t.run("create_extrusion", J(R"({"plane":{"name":"Dessus","offset":20},"operation":"cut","part":1,
            "profiles":[{"type":"circle","center":[0,0],"radius":5}],"end":{"type":"through_all"}})"));
        QVERIFY2(r.ok, qPrintable(r.text));
        QVERIFY(approx(volumeOf(doc, 0), 50 * 30 * 20 - 3.14159265358979 * 25 * 20, 1e-5));
        // Hauteur changée : fonction 1 à 30 mm, le trou suit (à travers tout).
        r = t.run("edit_feature", J(R"({"part":1,"feature":1,"distance":30})"));
        QVERIFY2(r.ok, qPrintable(r.text));
        QVERIFY(approx(geom::computeProps(doc.part(0).shape).zmax, 30, 1e-6));
        r = t.run("set_material", J(R"({"part":1,"material":"inexistant"})"));
        QVERIFY(!r.ok && r.text.contains("list_materials"));
        r = t.run("list_materials", J(R"({"filter":"Alumin"})"));
        QVERIFY(r.ok && r.text.contains("Aluminium"));
        const QString firstAlu = r.text.section('\n', 1, 1).trimmed().section(" (", 0, 0);
        r = t.run("set_material", QJsonObject{{"part", 1}, {"material", firstAlu}});
        QVERIFY2(r.ok && r.text.contains("kg"), qPrintable(r.text));
        r = t.run("mass_properties", {});
        QVERIFY(r.ok && r.text.contains("Total"));
        // Erreurs claires.
        QVERIFY(t.run("create_extrusion", J(R"({"plane":"Inconnu","profiles":[{"type":"circle","center":[0,0],"radius":1}],"end":{}})")).text.contains("plans : Dessus"));
        QVERIFY(t.run("fillet_edges", J(R"({"part":1,"edges":[999],"radius":1})")).text.contains("E999"));
        QVERIFY(t.run("describe_part", J(R"({"part":7})")).text.contains("inexistante"));
    }

    // Enlèvement dans le mauvais sens (depuis Dessus z = 0, la matière est au-dessus) : refusé, pièce intacte ;
    // avec reverse, le trou est bien percé.
    void noOpCutRefused() {
        geom::Document doc;
        AiTools t(doc);
        t.beginRequest();
        QVERIFY(t.run("create_extrusion", J(R"({"plane":"Dessus","profiles":[{"type":"rectangle","x":0,"y":0,"width":60,"height":40}],"end":{"type":"blind","distance":20}})")).ok);
        AiTools::Result r = t.run("create_extrusion", J(R"({"plane":"Dessus","operation":"cut","part":1,
            "profiles":[{"type":"circle","center":[30,20],"diameter":10}],"end":{"type":"through_all"}})"));
        QVERIFY2(!r.ok && r.text.contains("reverse") && r.text.contains("48000"), qPrintable(r.text));
        QCOMPARE(int(doc.part(0).history.size()), 1);   // rien ajouté à l'historique
        r = t.run("create_extrusion", J(R"({"plane":"Dessus","operation":"cut","part":1,"reverse":true,
            "profiles":[{"type":"circle","center":[30,20],"diameter":10}],"end":{"type":"through_all"}})"));
        QVERIFY2(r.ok, qPrintable(r.text));
        QVERIFY(approx(volumeOf(doc, 0), 48000 - 3.14159265358979 * 25 * 20, 1e-5));
        // Ajout entièrement dans la matière : refusé aussi.
        r = t.run("create_extrusion", J(R"({"plane":"Dessus","operation":"add","part":1,
            "profiles":[{"type":"rectangle","x":5,"y":5,"width":10,"height":10}],"end":{"type":"blind","distance":5}})"));
        QVERIFY2(!r.ok && r.text.contains("ajout"), qPrintable(r.text));
    }

    void inclinedPartAndRevolution() {
        geom::Document doc;
        AiTools t(doc);
        t.beginRequest();
        AiTools::Result r = t.run("create_reference_plane", J(R"({"method":"angle","base":"Dessus","axis":"X","angle":30,"name":"Incliné 30"})"));
        QVERIFY2(r.ok, qPrintable(r.text));
        QCOMPARE(int(doc.refPlanes().size()), 1);
        r = t.run("plane_info", J(R"({"plane":"Incliné 30"})"));
        QVERIFY(r.ok && r.text.contains("normale (0 ; -0.5 ; 0.866)"));
        r = t.run("create_extrusion", J(R"({"plane":"Incliné 30","profiles":[{"type":"rectangle","x":0,"y":0,"width":50,"height":30}],"end":{"type":"blind","distance":10}})"));
        QVERIFY2(r.ok, qPrintable(r.text));
        const geom::ShapeProps p = geom::computeProps(doc.part(0).shape);
        QVERIFY(approx(p.volume, 15000, 1e-5) && approx(p.zmax - p.zmin, 23.660254, 1e-5));
        // Arbre étagé tourné autour de l'axe X (plan Face : u = X, v = Z).
        r = t.run("create_revolution", J(R"({"plane":"Face","name":"Arbre","axis":{"from":[0,0],"to":[1,0]},
            "profiles":[{"type":"polygon","points":[[0,0],[40,0],[40,10],[20,10],[20,6],[0,6]]}]})"));
        QVERIFY2(r.ok, qPrintable(r.text));
        QVERIFY(approx(volumeOf(doc, 1), 3.14159265358979 * (36 * 20 + 100 * 20), 1e-4));
        // Oblong et hexagone (sur plats) en enlèvement.
        r = t.run("create_extrusion", J(R"({"plane":"Dessus","name":"Plaque","profiles":[{"type":"rectangle","x":100,"y":0,"width":80,"height":40},
            {"type":"slot","start":[115,20],"end":[135,20],"width":8},{"type":"regular_polygon","center":[160,20],"sides":6,"across_flats":10}],
            "end":{"type":"blind","distance":5}})"));
        QVERIFY2(r.ok, qPrintable(r.text));
        const double slot = (20 * 8 + 3.14159265358979 * 16) * 5, hexa = 6 * (10 / std::sqrt(3.0)) * (10 / std::sqrt(3.0)) * std::sqrt(3.0) / 4 * 5;
        QVERIFY(approx(volumeOf(doc, 2), 80 * 40 * 5 - slot - hexa, 1e-5));
        r = t.run("move_part", J(R"({"part":3,"dz":50})"));
        QVERIFY(r.ok && approx(geom::computeProps(doc.part(2).shape).zmin, 50, 1e-6));
        r = t.run("measure", J(R"({"a":{"part":3},"b":{"part":1}})"));
        QVERIFY2(r.ok && r.text.contains("mm"), qPrintable(r.text));
        r = t.run("modify_part", J(R"({"part":3,"delete":true})"));
        QVERIFY(r.ok && doc.count() == 2);
    }

    void axesPointsAndUpToFace() {
        geom::Document doc;
        AiTools t(doc);
        t.beginRequest();
        // Tube horizontal Ø 40 (axe X, z = 50), puis un pied carré qui monte du sol jusqu'à sa surface.
        AiTools::Result r = t.run("create_extrusion", J(R"({"plane":"Droite","name":"Tube","profiles":[{"type":"circle","center":[0,50],"diameter":40}],
            "end":{"type":"mid_plane","distance":60}})"));
        QVERIFY2(r.ok, qPrintable(r.text));
        r = t.run("describe_part", J(R"({"part":1,"detail":"faces"})"));
        int cyl = 0;
        for (const QString& line : r.text.split('\n')) {
            static const QRegularExpression re(R"(^\s*F(\d+) cylindrique)");
            if (const auto m = re.match(line); m.hasMatch()) cyl = m.captured(1).toInt();
        }
        QVERIFY(cyl > 0);
        r = t.run("create_extrusion", QJsonObject{{"plane", "Dessus"}, {"name", "Pied"},
            {"profiles", QJsonArray{J(R"({"type":"rectangle","center":[0,0],"width":10,"height":10})")}},
            {"end", QJsonObject{{"type", "up_to_face"}, {"part", 1}, {"face", cyl}}}});
        QVERIFY2(r.ok, qPrintable(r.text));
        auto F = [](double y) { return 0.5 * (y * std::sqrt(400 - y * y) + 400 * std::asin(y / 20)); };
        QVERIFY(approx(volumeOf(doc, 1), 10 * (50 * 10 - (F(5) - F(-5))), 1e-5));
        // Axe du tube, plan perpendiculaire à cet axe, point au centre d'une face.
        r = t.run("create_reference_axis", QJsonObject{{"method", "face"}, {"part", 1}, {"face", cyl}, {"name", "Axe tube"}});
        QVERIFY2(r.ok && (r.text.contains("direction (1 ; 0 ; 0)") || r.text.contains("direction (-1 ; 0 ; 0)")), qPrintable(r.text));
        r = t.run("create_reference_plane", J(R"({"method":"normal_to_axis","axis":"Axe tube","point":[12,0,0],"name":"Coupe"})"));
        QVERIFY2(r.ok, qPrintable(r.text));
        QVERIFY(approx(std::abs(doc.refPlanes().back().frame.nx), 1) && approx(doc.refPlanes().back().frame.ox, 12));
        r = t.run("create_reference_plane", J(R"({"method":"angle","base":"Dessus","axis":"Axe tube","angle":90})"));
        QVERIFY2(r.ok, qPrintable(r.text));
        r = t.run("create_reference_axis", J(R"({"method":"two_planes","base":"Face","base2":"Droite"})"));
        QVERIFY(r.ok && r.text.contains("Axe 1"));
        r = t.run("create_reference_point", J(R"({"method":"coordinates","position":[1,2,3]})"));
        QVERIFY(r.ok && doc.refPoints().size() == 1);
        r = t.run("create_reference_point", QJsonObject{{"method", "face_center"}, {"part", 1}, {"face", cyl}});
        QVERIFY2(r.ok, qPrintable(r.text));
        QVERIFY(t.documentSummary().contains("Axes de référence") && t.documentSummary().contains("Points de référence"));
        QVERIFY(doc.undo());   // une seule annulation pour toute la demande
        QCOMPARE(doc.count(), 0);
        QVERIFY(doc.refAxes().empty() && doc.refPoints().empty() && doc.refPlanes().empty());
    }

    void patternsMirrorAndShell() {
        geom::Document doc;
        AiTools t(doc);
        t.beginRequest();
        const double pi = 3.14159265358979323846;
        // Plaque 100 x 60 x 10 et un trou Ø 8 en (15, 15) : fonctions 1 et 2.
        QVERIFY(t.run("create_extrusion", J(R"({"plane":"Dessus","name":"Plaque","operation":"new",
            "profiles":[{"type":"rectangle","x":0,"y":0,"width":100,"height":60}],"end":{"type":"blind","distance":10}})")).ok);
        AiTools::Result r = t.run("create_extrusion", J(R"({"plane":{"name":"Dessus","offset":10},"operation":"cut","part":1,
            "profiles":[{"type":"circle","center":[15,15],"diameter":8}],"end":{"type":"through_all"}})"));
        QVERIFY2(r.ok, qPrintable(r.text));
        const double hole = pi * 16 * 10;
        // 4 x 2 trous (pas 20 en X, 30 en Y).
        r = t.run("linear_pattern", J(R"({"part":1,"features":[2],"direction":"X","spacing":20,"count":4,"direction2":"Y","spacing2":30,"count2":2})"));
        QVERIFY2(r.ok && r.changed, qPrintable(r.text));
        QVERIFY(approx(volumeOf(doc, 0), 60000 - 8 * hole, 1e-5));
        // Mauvais sens : toutes les copies hors de la pièce -> refusé, pièce inchangée.
        r = t.run("linear_pattern", J(R"({"part":1,"features":[2],"direction":"X","reverse":true,"spacing":20,"count":3})"));
        QVERIFY(!r.ok);
        QVERIFY(r.text.contains("hors de la pièce"));
        QVERIFY(approx(volumeOf(doc, 0), 60000 - 8 * hole, 1e-5));
        // Une boîte n'est pas une fonction 99 ; un congé n'est pas reproductible.
        QVERIFY(t.run("circular_pattern", J(R"({"part":1,"features":[99],"axis":"Z","count":4})")).text.contains("99"));
        // Symétrie de toute la pièce par rapport au plan Droite : 200 x 60, volume doublé.
        r = t.run("mirror", J(R"({"part":1,"whole_part":true,"plane":"Droite"})"));
        QVERIFY2(r.ok, qPrintable(r.text));
        QVERIFY(approx(volumeOf(doc, 0), 2 * (60000 - 8 * hole), 1e-5));
        // Coque fermée de 2 mm, puis modifiée à 1,5 mm par edit_feature.
        r = t.run("shell", J(R"({"part":1,"thickness":2})"));
        QVERIFY2(r.ok, qPrintable(r.text));
        const auto& h = doc.part(0).history;
        QCOMPARE(int(h.back().kind), int(geom::FeatureKind::Shell));
        const QString shellNo = QString::number(h.size());
        r = t.run("edit_feature", J(QStringLiteral(R"({"part":1,"feature":%1,"thickness":1.5})").arg(shellNo).toUtf8().constData()));
        QVERIFY2(r.ok, qPrintable(r.text));
        QCOMPARE(doc.part(0).history.back().distance, 1.5);
        QVERIFY(t.documentSummary().contains(QStringLiteral("Coque")));
    }

    void sweepAndNamedDimensions() {
        geom::Document doc;
        AiTools t(doc);
        t.beginRequest();
        const double pi = 3.14159265358979323846;
        // Cotes nommées : ep = 3, largeur = ep * 12.
        AiTools::Result r = t.run("set_named_dimensions", J(R"({"set":[{"name":"ep","expression":"3"},{"name":"largeur","expression":"ep * 12"}]})"));
        QVERIFY2(r.ok && r.text.contains("36"), qPrintable(r.text));
        QCOMPARE(int(doc.variables().size()), 2);
        QVERIFY(t.documentSummary().contains(QStringLiteral("Cotes nommées")));
        // Plaque 100 x 60 dont l'épaisseur est liée : ep * 2 = 6 mm.
        QVERIFY(t.run("create_extrusion", J(R"({"plane":"Dessus","name":"Plaque","operation":"new",
            "profiles":[{"type":"rectangle","x":0,"y":0,"width":100,"height":60}],"end":{"type":"blind","distance":10}})")).ok);
        r = t.run("edit_feature", J(R"({"part":1,"feature":1,"distance":"ep * 2"})"));
        QVERIFY2(r.ok, qPrintable(r.text));
        QVERIFY(approx(volumeOf(doc, 0), 100 * 60 * 6, 1e-6));
        QCOMPARE(QString::fromStdString(doc.part(0).history[0].exprs.at("distance")), QStringLiteral("ep * 2"));
        QVERIFY(t.documentSummary().contains(QStringLiteral("liés : distance = ep * 2")));
        // La cote change : la plaque suit (8 mm).
        r = t.run("set_named_dimensions", J(R"({"set":[{"name":"ep","expression":4}]})"));
        QVERIFY2(r.ok && r.text.contains("Recalculée"), qPrintable(r.text));
        QVERIFY(approx(volumeOf(doc, 0), 100 * 60 * 8, 1e-6));
        // Refus sans rien changer : cote utilisée supprimée, boucle, nom invalide, cote inconnue.
        QVERIFY(!t.run("set_named_dimensions", J(R"({"remove":["ep"]})")).ok);
        QVERIFY(t.run("set_named_dimensions", J(R"({"set":[{"name":"ep","expression":"largeur / 2"}]})")).text.contains("boucle"));
        QVERIFY(!t.run("set_named_dimensions", J(R"({"set":[{"name":"2a","expression":"1"}]})")).ok);
        QVERIFY(t.run("edit_feature", J(R"({"part":1,"feature":1,"distance":"jeu + 1"})")).text.contains("jeu"));
        QCOMPARE(int(doc.variables().size()), 2);
        QVERIFY(approx(volumeOf(doc, 0), 100 * 60 * 8, 1e-6));
        // Valeur fixe : le lien est retiré.
        QVERIFY(t.run("edit_feature", J(R"({"part":1,"feature":1,"distance":5})")).ok);
        QVERIFY(doc.part(0).history[0].exprs.empty());

        // Balayage : tube Ø 10 x 1 le long de 50 + quart de cercle R 30 + 50, dans le plan Face.
        const char* tube = R"({"plane":"Face","name":"Tube","operation":"new",
            "path":[{"type":"line","from":[0,0],"to":[0,50]},{"type":"arc","center":[30,50],"radius":30,"start_angle":90,"end_angle":180},
                    {"type":"line","from":[30,80],"to":[80,80]}],
            "profiles":[{"type":"circle","center":[0,0],"radius":5},{"type":"circle","center":[0,0],"radius":4}]})";
        r = t.run("create_sweep", J(tube));
        QVERIFY2(r.ok && r.text.contains("Plan du profil"), qPrintable(r.text));
        QCOMPARE(doc.count(), 2);
        QCOMPARE(int(doc.part(1).history[0].kind), int(geom::FeatureKind::Sweep));
        QVERIFY(approx(volumeOf(doc, 1), pi * (25 - 16) * (100 + 15 * pi), 1e-4));
        // Profil trop grand pour l'arc R 30 : refusé avec la raison.
        r = t.run("create_sweep", J(R"({"plane":"Face","path":[{"type":"line","from":[0,0],"to":[0,50]},
            {"type":"arc","center":[30,50],"radius":30,"start_angle":90,"end_angle":180}],"profiles":[{"type":"circle","center":[0,0],"radius":35}]})"));
        QVERIFY(!r.ok && r.text.contains("plus petit arc"));
        // Chemin en deux morceaux séparés : refusé.
        r = t.run("create_sweep", J(R"({"plane":"Dessus","path":[{"type":"line","from":[0,0],"to":[10,0]},{"type":"line","from":[20,0],"to":[30,0]}],
            "profiles":[{"type":"circle","center":[0,0],"radius":2}]})"));
        QVERIFY(!r.ok && r.text.contains("2"));
        // Enlèvement balayé : rainure circulaire dans la plaque (cercle R 20 au centre, profil carré 4 x 4 à cheval sur le dessus).
        r = t.run("create_sweep", J(R"({"plane":{"name":"Dessus","offset":5},"operation":"cut","part":1,
            "path":[{"type":"circle","center":[50,30],"radius":20}],"profiles":[{"type":"rectangle","center":[0,0],"width":4,"height":4}]})"));
        QVERIFY2(r.ok, qPrintable(r.text));
        QVERIFY(approx(volumeOf(doc, 0), 100 * 60 * 5 - 2 * pi * 20 * 4 * 2, 1e-4));
        QVERIFY(doc.part(0).history.back().name.find("Enlèvement balayé") == 0);
        // Tout s'annule d'un coup.
        QVERIFY(doc.undo());
        QCOMPARE(doc.count(), 0);
        QVERIFY(doc.variables().empty());
    }

    void interferences() {
        geom::Document doc;
        AiTools t(doc);
        t.beginRequest();
        QVERIFY(AiTools::isReadOnly("check_interferences"));
        QVERIFY(!t.run("check_interferences", J("{}")).ok);   // moins de deux pièces
        // Deux plaques 40 x 20 x 10 décalées de 30 : 10 x 20 x 10 en commun ; une 3e posée contre la 2e.
        for (const char* x : {"0", "30", "70"})
            QVERIFY(t.run("create_extrusion", J(QStringLiteral(R"({"plane":"Dessus","operation":"new","profiles":[{"type":"rectangle","x":%1,"y":0,"width":%2,"height":20}],"end":{"type":"blind","distance":10}})")
                                                     .arg(x, QString(x) == "70" ? "10" : "40").toUtf8().constData())).ok);
        AiTools::Result r = t.run("check_interferences", J("{}"));
        QVERIFY2(r.ok, qPrintable(r.text));
        QVERIFY2(r.text.contains("[1]") && r.text.contains("[2]") && r.text.contains("2000"), qPrintable(r.text));
        QVERIFY2(r.text.contains("En contact") && r.text.contains("[3]"), qPrintable(r.text));
        r = t.run("check_interferences", J(R"({"parts":[1,3]})"));
        QVERIFY(r.ok && r.text.contains("Aucune interférence"));
        QVERIFY(!t.run("check_interferences", J(R"({"parts":[1,9]})")).ok);
    }

    void billOfMaterials() {
        // Nomenclature (bêta 0.4) : deux plaques identiques en acier regroupées, une troisième plus épaisse à part.
        geom::Document doc;
        AiTools t(doc);
        t.beginRequest();
        QVERIFY(AiTools::isReadOnly("bill_of_materials"));
        QVERIFY(!t.run("bill_of_materials", J("{}")).ok);   // document vide
        for (const char* spec : {"0,10", "50,10", "100,12"}) {
            const QStringList v = QString::fromLatin1(spec).split(QLatin1Char(','));
            QVERIFY(t.run("create_extrusion", J(QStringLiteral(R"({"plane":"Dessus","operation":"new","profiles":[{"type":"rectangle","x":%1,"y":0,"width":40,"height":20}],"end":{"type":"blind","distance":%2}})")
                                                     .arg(v[0], v[1]).toUtf8().constData())).ok);
        }
        for (int p : {1, 2}) QVERIFY(t.run("set_material", J(QStringLiteral(R"({"part":%1,"material":"Acier S235JR"})").arg(p).toUtf8().constData())).ok);
        AiTools::Result r = t.run("bill_of_materials", J("{}"));
        QVERIFY2(r.ok, qPrintable(r.text));
        QVERIFY2(r.text.contains("2 ligne(s)") && r.text.contains("× 2 — Acier S235JR") && r.text.contains("0.0628 kg l'unité") &&
                     r.text.contains("0.1256 kg au total") && r.text.contains("40 × 20 × 10 mm") && r.text.contains("(pièce(s) 1, 2)") &&
                     r.text.contains("sans matériau") && r.text.contains("Total : 3 pièce(s), 0.1256 kg"),
                 qPrintable(r.text));
        r = t.run("bill_of_materials", J(R"({"group":false})"));
        QVERIFY2(r.ok && r.text.contains("3 ligne(s)"), qPrintable(r.text));
    }

    void createThread() {
        // Taraudage modélisé (bêta 0.5) : plaque 30 × 30 × 12 percée Ø 6,8 → M8 proposé, sur toute la longueur.
        geom::Document doc;
        AiTools t(doc);
        t.beginRequest();
        QVERIFY(!AiTools::isReadOnly("create_thread"));
        QVERIFY(t.run("create_extrusion", J(R"({"plane":"Dessus","operation":"new","profiles":[{"type":"rectangle","x":0,"y":0,"width":30,"height":30},{"type":"circle","center":[15,15],"diameter":6.8}],"end":{"type":"blind","distance":12}})")).ok);
        int hole = 0, top = 0, k = 0;
        for (TopExp_Explorer ex(doc.part(0).shape, TopAbs_FACE); ex.More(); ex.Next()) {
            ++k;
            const geom::FaceRef r = geom::faceRef(TopoDS::Face(ex.Current()));
            if (r.type == 1 && r.dir.Z() > 0.9) top = k;
            if (r.type != 1) hole = k;
        }
        QVERIFY(hole > 0 && top > 0);
        const double before = geom::computeProps(doc.part(0).shape).volume;
        AiTools::Result r = t.run("create_thread", J(QStringLiteral(R"({"part":1,"face":%1})").arg(top).toUtf8().constData()));
        QVERIFY2(!r.ok && r.text.contains("cylindrique"), qPrintable(r.text));
        r = t.run("create_thread", J(QStringLiteral(R"({"part":1,"face":%1,"length":20})").arg(hole).toUtf8().constData()));
        QVERIFY2(!r.ok && r.text.contains("dépasse"), qPrintable(r.text));
        r = t.run("create_thread", J(QStringLiteral(R"({"part":1,"face":%1,"diameter":10})").arg(hole).toUtf8().constData()));
        QVERIFY2(!r.ok && r.text.contains("trop petit"), qPrintable(r.text));
        r = t.run("create_thread", J(QStringLiteral(R"({"part":1,"face":%1})").arg(hole).toUtf8().constData()));
        QVERIFY2(r.ok && r.text.contains("Taraudage 1"), qPrintable(r.text));
        const geom::Feature& f = doc.part(0).history.back();
        QCOMPARE(int(f.kind), int(geom::FeatureKind::Thread));
        QVERIFY(f.thread.internal);
        QCOMPARE(f.thread.diameter, 8.0);
        QCOMPARE(f.thread.pitch, 1.25);
        QCOMPARE(int(f.end), int(geom::ExtrudeEnd::ThroughAll));
        QVERIFY(std::abs(f.thread.length - (12 + 1.25)) < 1e-9);
        const double removed = before - geom::computeProps(doc.part(0).shape).volume;
        const double perMm = geom::threadToolVolume(f.thread, 3.4, 100, 1);
        QVERIFY2(std::abs(removed - perMm * 12) < 0.02 * perMm * 12, qPrintable(QString::number(removed)));
    }

    void matesInSummaryAndMove() {
        // Contraintes d'assemblage (bêta 0.2) : décrites par describe_document, suivies par move_part.
        geom::Document doc;
        AiTools t(doc);
        t.beginRequest();
        for (const char* x : {"0", "60"})
            QVERIFY(t.run("create_extrusion", J(QStringLiteral(R"({"plane":"Dessus","operation":"new","profiles":[{"type":"rectangle","x":%1,"y":0,"width":20,"height":20}],"end":{"type":"blind","distance":10}})")
                                                     .arg(x).toUtf8().constData())).ok);
        // Dessus de la 1re (z = 10, normale +Z) contre le dessous de la 2e (z = 0, normale -Z) : 10 mm d'écart.
        geom::FaceRef top, bottom;
        for (TopExp_Explorer ex(doc.part(0).shape, TopAbs_FACE); ex.More(); ex.Next()) {
            const geom::FaceRef r = geom::faceRef(TopoDS::Face(ex.Current()));
            if (r.type == 1 && r.dir.Z() > 0.9) top = r;
        }
        for (TopExp_Explorer ex(doc.part(1).shape, TopAbs_FACE); ex.More(); ex.Next()) {
            const geom::FaceRef r = geom::faceRef(TopoDS::Face(ex.Current()));
            if (r.type == 1 && r.dir.Z() < -0.9) bottom = r;
        }
        geom::Mate m;
        m.type = geom::MateType::Coincident;
        m.a = {doc.part(0).id, top};
        m.b = {doc.part(1).id, bottom};
        m.name = "Coïncidence 1";
        doc.setMates({m});
        QString s = t.run("describe_document", J("{}")).text;
        QVERIFY2(s.contains("Contraintes d'assemblage") && s.contains("Coïncidence 1") && s.contains("non satisfaite (écart 10"), qPrintable(s));
        QVERIFY(t.run("move_part", J(R"({"part":2,"dz":10})")).ok);   // la 2e se pose : la référence suit
        s = t.run("describe_document", J("{}")).text;
        QVERIFY2(s.contains("Coïncidence 1") && !s.contains("non satisfaite") && !s.contains("introuvable"), qPrintable(s));
    }

    // Bêta 0.14 : mise en plan demandée à l'assistant (feuille, vues, cotes, tolérances, annotations).
    void drawingTools() {
        geom::Document doc;
        AiTools t(doc);
        t.beginRequest();
        QVERIFY(t.run("create_extrusion", J(R"({"plane":"Dessus","name":"Platine","operation":"new",
            "profiles":[{"type":"rectangle","x":0,"y":0,"width":120,"height":80},
                        {"type":"circle","center":[10,10],"diameter":6.5},{"type":"circle","center":[110,70],"diameter":6.5}],
            "end":{"type":"blind","distance":8}})")).ok);
        QVERIFY(t.run("describe_drawing", {}).text.contains("Aucune mise en plan"));
        QVERIFY(!t.run("add_drawing_view", J(R"({"direction":"front"})")).ok);   // pas encore de feuille
        t.beginRequest();
        AiTools::Result r = t.run("create_drawing_sheet", J(R"({"title":{"author":"L. Laplace","number":"PL-01"}})"));
        QVERIFY2(r.ok && r.changed && r.drawing, qPrintable(r.text));
        QCOMPARE(int(doc.drawing().sheets.size()), 1);
        const geom::DSheet& sh = doc.drawing().sheets[0];
        QCOMPARE(int(sh.views.size()), 3);
        QCOMPARE(QString::fromStdString(sh.title.title), QStringLiteral("Platine"));
        QCOMPARE(QString::fromStdString(sh.title.author), QStringLiteral("L. Laplace"));
        QVERIFY(!r.text.contains("ATTENTION"));
        // Points du dessus (vue 2) : sommets et centres des trous.
        r = t.run("drawing_view_points", J(R"({"view":2,"kind":"center"})"));
        QVERIFY2(r.ok && r.text.contains(QString::fromUtf8("centre Ø 6.5")), qPrintable(r.text));
        // Cotes : longueur hors tout, Ø du trou avec ajustement, entraxe des trous.
        r = t.run("add_drawing_dimension", J(R"({"view":2,"kind":"horizontal","points":[[0,0,8],[120,0,8]]})"));
        QVERIFY2(r.ok && r.text.contains(" 120 mm"), qPrintable(r.text));
        r = t.run("add_drawing_dimension", J(R"({"view":2,"kind":"diameter","points":[[10,10,8]],"tolerance":{"type":"fit","fit":"H7"}})"));
        QVERIFY2(r.ok && r.text.contains("6.5 mm H7"), qPrintable(r.text));
        r = t.run("add_drawing_dimension", J(R"({"view":2,"kind":"aligned","points":[[10,10,8],[110,70,8]]})"));
        QVERIFY2(r.ok && r.text.contains(QString::number(std::hypot(100.0, 60.0), 'f', 3).left(6)), qPrintable(r.text));
        // Refus clairs.
        QVERIFY(!t.run("add_drawing_dimension", J(R"({"view":2,"kind":"horizontal","points":[[0,0,8]]})")).ok);
        r = t.run("add_drawing_dimension", J(R"({"view":2,"kind":"horizontal","points":[[0,0,8],[55,33,8]]})"));
        QVERIFY(!r.ok && r.text.contains("drawing_view_points"));
        QVERIFY(!t.run("add_drawing_dimension", J(R"({"view":2,"kind":"diameter","points":[[0,0,8]]})")).ok);   // pas un cercle
        // Vues : coupe à travers le premier trou, détail autour du second.
        r = t.run("add_drawing_view", J(R"({"kind":"section","parent":2,"orientation":"horizontal","through":[10,10,8]})"));
        QVERIFY2(r.ok && r.text.contains("A-A"), qPrintable(r.text));
        r = t.run("add_drawing_view", J(R"({"kind":"detail","parent":2,"center":[110,70,8],"radius":8,"magnify":4})"));
        QVERIFY2(r.ok && r.text.contains("4:1"), qPrintable(r.text));
        QCOMPARE(int(doc.drawing().sheets[0].views.size()), 5);
        // Les vues ajoutées ne chevauchent pas les autres.
        {
            geom::DSheet sh5 = doc.drawing().sheets[0];
            std::vector<geom::DrawPart> parts{{doc.part(0).name, doc.part(0).shape, doc.part(0).history}};
            geom::DrawingCache cache;
            const geom::ComposedSheet c = geom::composeSheet(sh5, parts, {}, cache);
            QCOMPARE(int(c.views.size()), 5);
            for (int i = 0; i < 5; ++i) QVERIFY2(c.views[size_t(i)].ok, c.views[size_t(i)].message.c_str());
            for (int i = 3; i < 5; ++i)
                for (int j = 0; j < i; ++j) {
                    const geom::Bounds2D &p = c.views[size_t(i)].rect, &q = c.views[size_t(j)].rect;
                    const bool apart = p.xmin >= q.xmax || q.xmin >= p.xmax || p.ymin >= q.ymax || q.ymin >= p.ymax;
                    QVERIFY2(apart, qPrintable(QStringLiteral("vues %1 et %2 se chevauchent").arg(i + 1).arg(j + 1)));
                }
            const geom::PaperFormat& f = geom::paperFormat(sh5.paper);
            for (const geom::DViewBox& b : c.views)
                QVERIFY(b.rect.xmin >= 0 && b.rect.ymin >= 0 && b.rect.xmax <= f.width && b.rect.ymax <= f.height);
        }
        // Annotations.
        QVERIFY2(t.run("add_drawing_annotation", J(R"({"kind":"datum","view":1,"point":[0,0,0]})")).ok, "datum");
        r = t.run("add_drawing_annotation", J(R"({"kind":"gdt","view":2,"point":[10,10,8],"symbol":"position","text":"0,1","diameter":true,"datums":"A"})"));
        QVERIFY2(r.ok, qPrintable(r.text));
        QVERIFY(!t.run("add_drawing_annotation", J(R"({"kind":"gdt","view":2,"point":[10,10,8],"symbol":"parallelism","text":"0,1"})")).ok);
        QVERIFY(!t.run("add_drawing_annotation", J(R"({"kind":"gdt","view":2,"point":[10,10,8],"symbol":"rondeur","text":"0,1"})")).ok);
        QVERIFY(t.run("add_drawing_annotation", J(R"({"kind":"surface","view":1,"point":[120,0,8],"text":"Ra 1,6"})")).ok);
        QVERIFY(t.run("add_drawing_annotation", J(R"({"kind":"weld","view":1,"point":[0,0,0],"symbol":"fillet","text":"a3","all_around":true})")).ok);
        QVERIFY(t.run("add_drawing_annotation", J(R"({"kind":"text","text":"Arêtes cassées 0,5 × 45°"})")).ok);
        QVERIFY(!t.run("add_drawing_annotation", J(R"({"kind":"surface","text":"Ra 1,6"})")).ok);   // sans point montré
        const geom::DSheet& s2 = doc.drawing().sheets[0];
        QCOMPARE(int(s2.notes.size()), 5);
        QCOMPARE(QString::fromStdString(s2.notes[0].text), QStringLiteral("A"));
        QVERIFY(s2.notes[1].kind == geom::DNoteKind::Gdt && s2.notes[1].diameter && s2.notes[1].datums == "A");
        // Modifications : tolérance symétrique sur la longueur, suppression de la coupe (vue 4).
        QVERIFY(t.run("edit_drawing", J(R"({"item":"dimension","index":1,"tolerance":{"type":"symmetric","value":0.1}})")).ok);
        QCOMPARE(doc.drawing().sheets[0].dims[0].tol.kind, 1);
        QVERIFY(t.run("edit_drawing", J(R"({"item":"view","index":4,"delete":true})")).ok);
        QCOMPARE(int(doc.drawing().sheets[0].views.size()), 4);
        const QString desc = t.run("describe_drawing", {}).text;
        QVERIFY2(desc.contains(QString::fromUtf8("= 120 mm ±0.1")) && desc.contains("H7") && desc.contains("N5"), qPrintable(desc));
        // Format et échelle imposés ; échelle trop grande : signalé.
        r = t.run("create_drawing_sheet", J(R"({"paper":"A3","scale":"1:2","three_views":false})"));
        QVERIFY2(r.ok && r.text.contains("A3") && r.text.contains("1:2"), qPrintable(r.text));
        QCOMPARE(int(doc.drawing().sheets[1].views.size()), 1);
        r = t.run("create_drawing_sheet", J(R"({"paper":"A4","scale":"10:1"})"));
        QVERIFY(r.ok && r.text.contains("ATTENTION"));
        QVERIFY(t.run("edit_drawing", J(R"({"item":"sheet","sheet":3,"delete":true})")).ok);
        QCOMPARE(int(doc.drawing().sheets.size()), 2);
        // Bêta 0.15 : cote entre arêtes parallèles (milieux des arêtes avant et arrière), coupe oblique.
        r = t.run("add_drawing_dimension", J(R"({"sheet":1,"view":2,"kind":"parallel","points":[[60,0,8],[60,80,8]]})"));
        QVERIFY2(r.ok && r.text.contains(" 80 mm") && r.text.contains(QString::fromUtf8("entre arêtes")), qPrintable(r.text));
        r = t.run("add_drawing_dimension", J(R"({"sheet":1,"view":2,"kind":"parallel","points":[[0,0,8],[120,0,8]]})"));
        QVERIFY(!r.ok && r.text.contains(QString::fromUtf8("milieu d'arête")));
        // Bêta 0.16 : cote d'un point à une arête, feuille de nomenclature.
        r = t.run("add_drawing_dimension", J(R"({"sheet":1,"view":2,"kind":"edge_point","points":[[60,0,8],[0,80,8]]})"));
        QVERIFY2(r.ok && r.text.contains(" 80 mm") && r.text.contains(QString::fromUtf8("arête-point")), qPrintable(r.text));
        r = t.run("create_drawing_sheet", J(R"({"bom_sheet":true})"));
        QVERIFY2(r.ok && r.text.contains(QString::fromUtf8("nomenclature")) && r.text.contains("1 colonne"), qPrintable(r.text));
        QVERIFY(doc.drawing().sheets.back().bomSheet);
        r = t.run("add_drawing_view", J(R"({"sheet":1,"kind":"section","parent":2,"angle":30,"through":[10,10,8]})"));
        QVERIFY2(r.ok, qPrintable(r.text));
        QVERIFY(std::abs(doc.drawing().sheets[0].views.back().angle - 30) < 1e-9);
        QVERIFY(t.run("describe_drawing", J(R"({"sheet":1})")).text.contains(QString::fromUtf8("oblique, trait à 30°")));
        // Toute la demande s'annule d'un Ctrl+Z ; la pièce reste.
        QVERIFY(doc.undo());
        QVERIFY(doc.drawing().empty());
        QCOMPARE(doc.count(), 1);
    }

    // Bêta 0.15 : répétition de composants par l'assistant.
    void componentPatternTool() {
        geom::Document doc;
        AiTools t(doc);
        t.beginRequest();
        QVERIFY(t.run("create_extrusion", J(R"({"plane":"Dessus","name":"Vis","operation":"new",
            "profiles":[{"type":"circle","center":[30,0],"diameter":6}],"end":{"type":"blind","distance":20}})")).ok);
        AiTools::Result r = t.run("pattern_components", J(R"({"parts":[1],"type":"circular","axis":"Z","count":6})"));
        QVERIFY2(r.ok && r.changed && r.text.contains("5 copie(s)") && r.text.contains("Vis (6)"), qPrintable(r.text));
        QCOMPARE(doc.count(), 6);
        QVERIFY(t.run("describe_document", J("{}")).text.contains(QString::fromUtf8("Répétitions de composants")));
        // Bêta 0.16 : la répétition se modifie (3 positions au lieu de 6).
        r = t.run("pattern_components", J(R"({"pattern":1,"parts":[1],"type":"circular","axis":"Z","count":3})"));
        QVERIFY2(r.ok && r.text.contains(QString::fromUtf8("modifiée")), qPrintable(r.text));
        QCOMPARE(doc.count(), 3);
        QVERIFY(!t.run("pattern_components", J(R"({"pattern":4,"parts":[1],"type":"circular","axis":"Z","count":3})")).ok);
        QVERIFY(!t.run("pattern_components", J(R"({"parts":[2],"direction":"X","spacing":10,"count":2})")).ok);   // copie
        r = t.run("pattern_components", J(R"({"pattern":1,"parts":[1],"type":"circular","axis":"Z","count":6})"));
        QCOMPARE(doc.count(), 6);
        r = t.run("pattern_components", J(R"({"parts":[1],"direction":"X","spacing":100,"count":2})"));
        QVERIFY2(r.ok && r.text.contains("Vis (7)"), qPrintable(r.text));
        QCOMPARE(doc.count(), 7);
        QVERIFY(!t.run("pattern_components", J(R"({"parts":[1],"direction":"X","spacing":0,"count":3})")).ok);
        QVERIFY(!t.run("pattern_components", J(R"({"parts":[1],"direction":"X","spacing":5,"count":1})")).ok);
        QVERIFY(!t.run("pattern_components", J(R"({"parts":[9],"direction":"X","spacing":5,"count":3})")).ok);
        QVERIFY(doc.undo());   // une seule étape pour toute la demande
        QCOMPARE(doc.count(), 0);
    }

    void anthropicRequestAndReply() {
        ProviderConfig cfg;
        cfg.provider = Provider::Anthropic;
        cfg.model = "claude-test";
        cfg.apiKey = "sk-test";
        std::vector<ChatMessage> msgs(3);
        msgs[0].text = "Fais un cube";
        msgs[1].role = ChatMessage::Role::Assistant;
        msgs[1].calls.push_back({"toolu_1", "describe_document", {}});
        msgs[2].role = ChatMessage::Role::Tool;
        msgs[2].toolCallId = "toolu_1";
        msgs[2].text = "Document vide";
        const HttpRequest r = buildChatRequest(cfg, "NOTICE", msgs, AiTools::schemas());
        QCOMPARE(r.url.toString(), QStringLiteral("https://api.anthropic.com/v1/messages"));
        bool key = false;
        for (const auto& h : r.headers) key = key || (h.first == "x-api-key" && h.second == "sk-test");
        QVERIFY(key);
        const QJsonObject b = QJsonDocument::fromJson(r.body).object();
        QCOMPARE(b.value("system").toArray().first().toObject().value("cache_control").toObject().value("type").toString(), QStringLiteral("ephemeral"));
        QVERIFY(b.value("tools").toArray().last().toObject().contains("cache_control"));
        const QJsonArray m = b.value("messages").toArray();
        QCOMPARE(m.size(), 3);
        QCOMPARE(m[2].toObject().value("content").toArray().first().toObject().value("type").toString(), QStringLiteral("tool_result"));
        const ChatReply rep = parseChatReply(Provider::Anthropic, 200, R"({"content":[{"type":"text","text":"Je regarde."},
            {"type":"tool_use","id":"toolu_2","name":"describe_part","input":{"part":1}}],"stop_reason":"tool_use",
            "usage":{"input_tokens":10,"cache_read_input_tokens":5000,"output_tokens":20}})");
        QVERIFY(rep.ok);
        QCOMPARE(rep.text, QStringLiteral("Je regarde."));
        QCOMPARE(int(rep.calls.size()), 1);
        QCOMPARE(rep.calls[0].args.value("part").toInt(), 1);
        QCOMPARE(rep.cachedTokens, 5000);
        const ChatReply bad = parseChatReply(Provider::Anthropic, 401, R"({"type":"error","error":{"message":"invalid x-api-key"}})");
        QVERIFY(!bad.ok && bad.error.contains("clé API refusée") && bad.error.contains("invalid x-api-key"));
    }

    void openAiAndOllamaRequestAndReply() {
        ProviderConfig cfg;
        cfg.provider = Provider::OpenAI;
        cfg.model = "gpt-test";
        cfg.apiKey = "sk-o";
        std::vector<ChatMessage> msgs(3);
        msgs[0].text = "Bonjour";
        msgs[1].role = ChatMessage::Role::Assistant;
        msgs[1].calls.push_back({"call_9", "describe_part", QJsonObject{{"part", 2}}});
        msgs[2].role = ChatMessage::Role::Tool;
        msgs[2].toolCallId = "call_9";
        msgs[2].toolName = "describe_part";
        msgs[2].text = "ok";
        HttpRequest r = buildChatRequest(cfg, "NOTICE", msgs, AiTools::schemas());
        QCOMPARE(r.url.toString(), QStringLiteral("https://api.openai.com/v1/chat/completions"));
        QJsonObject b = QJsonDocument::fromJson(r.body).object();
        QCOMPARE(b.value("messages").toArray().first().toObject().value("role").toString(), QStringLiteral("system"));
        const QJsonObject call = b.value("messages").toArray()[2].toObject().value("tool_calls").toArray().first().toObject();
        QVERIFY(call.value("function").toObject().value("arguments").isString());   // OpenAI : arguments en texte JSON
        QCOMPARE(b.value("tools").toArray().first().toObject().value("type").toString(), QStringLiteral("function"));
        ChatReply rep = parseChatReply(Provider::OpenAI, 200, R"({"choices":[{"message":{"content":null,"tool_calls":[
            {"id":"call_1","type":"function","function":{"name":"describe_document","arguments":"{}"}}]},"finish_reason":"tool_calls"}],
            "usage":{"prompt_tokens":100,"completion_tokens":5}})");
        QVERIFY(rep.ok && rep.calls.size() == 1 && rep.calls[0].name == "describe_document");

        cfg.provider = Provider::Ollama;
        cfg.baseUrl = "http://192.168.1.20:11434/";
        cfg.apiKey.clear();
        cfg.user = "luigi";
        cfg.password = "secret";
        cfg.contextTokens = 32768;
        r = buildChatRequest(cfg, "NOTICE", msgs, AiTools::schemas());
        QCOMPARE(r.url.toString(), QStringLiteral("http://192.168.1.20:11434/api/chat"));
        bool basic = false;
        for (const auto& h : r.headers) basic = basic || (h.first == "Authorization" && h.second == "Basic " + QByteArray("luigi:secret").toBase64());
        QVERIFY(basic);
        b = QJsonDocument::fromJson(r.body).object();
        QCOMPARE(b.value("options").toObject().value("num_ctx").toInt(), 32768);
        QCOMPARE(b.value("stream").toBool(true), false);
        QVERIFY(b.value("messages").toArray()[2].toObject().value("tool_calls").toArray().first().toObject()
                    .value("function").toObject().value("arguments").isObject());
        QCOMPARE(b.value("messages").toArray()[3].toObject().value("tool_name").toString(), QStringLiteral("describe_part"));
        rep = parseChatReply(Provider::Ollama, 200, R"({"message":{"role":"assistant","content":"","tool_calls":[
            {"function":{"name":"create_extrusion","arguments":{"plane":"Dessus"}}}]},"done":true,"prompt_eval_count":900,"eval_count":40})");
        QVERIFY(rep.ok && rep.calls.size() == 1 && !rep.calls[0].id.isEmpty());
        QCOMPARE(rep.calls[0].args.value("plane").toString(), QStringLiteral("Dessus"));
        QCOMPARE(rep.inputTokens, 900);
        QStringList models = parseModels(Provider::Ollama, 200, R"({"models":[{"name":"qwen3:8b"},{"name":"gpt-oss:20b"}]})");
        QCOMPARE(models, (QStringList{"gpt-oss:20b", "qwen3:8b"}));
        models = parseModels(Provider::OpenAI, 200, R"({"data":[{"id":"gpt-x"},{"id":"text-embedding-3"},{"id":"gpt-x-audio"}]})");
        QCOMPARE(models, QStringList{"gpt-x"});
        QCOMPARE(buildModelsRequest(cfg).url.toString(), QStringLiteral("http://192.168.1.20:11434/api/tags"));
    }

    void secretsRoundTrip() {
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
        // Coffre du système (Gestionnaire d'identification, Trousseau) : pas sur les machines de compilation sans
        // session ouverte ; vérifié à la main.
        QSKIP("coffre du système non testé en intégration continue");
#endif
        QVERIFY(storeSecret("test_key", "valeur-é"));
        QCOMPARE(loadSecret("test_key"), QStringLiteral("valeur-é"));
        deleteSecret("test_key");
        QVERIFY(loadSecret("test_key").isEmpty());
        QVERIFY(!secretBackendName().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestAi)
#include "test_ai.moc"
