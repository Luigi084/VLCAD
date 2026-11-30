// Lecture OBJ et 3MF (maillages), archive zip.
#include <QTemporaryDir>
#include <QtTest>

#include <BRep_Tool.hxx>
#include <Poly_Triangulation.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <zlib.h>

#include <fstream>

#include "geom/MeshIO.h"
#include "geom/NumFormat.h"
#include "geom/ShapeIO.h"
#include "geom/DirectEdit.h"
#include "geom/FaceOutline.h"
#include "geom/Hole.h"
#include "geom/Measure.h"

using namespace cao::geom;

namespace {

void writeFile(const std::string& path, const std::string& data) {
    std::ofstream f(path, std::ios::binary);
    f.write(data.data(), std::streamsize(data.size()));
}

void put16(std::string& s, unsigned v) { s += char(v & 0xFF); s += char((v >> 8) & 0xFF); }
void put32(std::string& s, unsigned long v) { for (int i = 0; i < 4; ++i) s += char((v >> (8 * i)) & 0xFF); }

// Petite archive zip (méthode stockée ou deflate) pour fabriquer des 3MF de test.
std::string makeZip(const std::vector<std::pair<std::string, std::string>>& files, bool deflateData) {
    std::string out, central;
    for (const auto& [name, data] : files) {
        std::string comp = data;
        unsigned method = 0;
        if (deflateData) {
            z_stream zs{};
            deflateInit2(&zs, 9, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
            comp.assign(deflateBound(&zs, uLong(data.size())), '\0');
            zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.data()));
            zs.avail_in = uInt(data.size());
            zs.next_out = reinterpret_cast<Bytef*>(comp.data());
            zs.avail_out = uInt(comp.size());
            deflate(&zs, Z_FINISH);
            comp.resize(zs.total_out);
            deflateEnd(&zs);
            method = 8;
        }
        const unsigned long crc = crc32(0, reinterpret_cast<const Bytef*>(data.data()), uInt(data.size()));
        const unsigned long offset = out.size();
        out += "PK\x03\x04";
        put16(out, 20); put16(out, 0); put16(out, method); put16(out, 0); put16(out, 0);
        put32(out, crc); put32(out, comp.size()); put32(out, data.size());
        put16(out, unsigned(name.size())); put16(out, 0);
        out += name;
        out += comp;
        central += "PK\x01\x02";
        put16(central, 20); put16(central, 20); put16(central, 0); put16(central, method); put16(central, 0); put16(central, 0);
        put32(central, crc); put32(central, comp.size()); put32(central, data.size());
        put16(central, unsigned(name.size())); put16(central, 0); put16(central, 0); put16(central, 0); put16(central, 0);
        put32(central, 0); put32(central, offset);
        central += name;
    }
    const unsigned long cdOff = out.size();
    out += central;
    out += "PK\x05\x06";
    put16(out, 0); put16(out, 0); put16(out, unsigned(files.size())); put16(out, unsigned(files.size()));
    put32(out, central.size()); put32(out, cdOff); put16(out, 0);
    return out;
}

const char* kRels =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
    "<Relationship Target=\"/3D/3dmodel.model\" Id=\"rel0\" "
    "Type=\"http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel\"/></Relationships>";

// Tétraèdre (4 sommets, 4 triangles) en XML 3MF.
std::string tetraMesh(double s) {
    const std::string v = fixedNumber(s, 6);   // indépendant de la langue (to_string donnerait « 2,000000 » en français)
    return "<mesh><vertices><vertex x=\"0\" y=\"0\" z=\"0\"/><vertex x=\"" + v + "\" y=\"0\" z=\"0\"/>"
           "<vertex x=\"0\" y=\"" + v + "\" z=\"0\"/><vertex x=\"0\" y=\"0\" z=\"" + v + "\"/></vertices>"
           "<triangles><triangle v1=\"0\" v2=\"2\" v3=\"1\"/><triangle v1=\"0\" v2=\"1\" v3=\"3\"/>"
           "<triangle v1=\"0\" v2=\"3\" v3=\"2\"/><triangle v1=\"1\" v2=\"2\" v3=\"3\"/></triangles></mesh>";
}

// Boîte englobante d'une liste de maillages.
void bbox(const TriMesh& m, gp_Pnt& lo, gp_Pnt& hi) {
    lo = gp_Pnt(1e300, 1e300, 1e300);
    hi = gp_Pnt(-1e300, -1e300, -1e300);
    for (const gp_Pnt& p : m.nodes) {
        lo.SetCoord(std::min(lo.X(), p.X()), std::min(lo.Y(), p.Y()), std::min(lo.Z(), p.Z()));
        hi.SetCoord(std::max(hi.X(), p.X()), std::max(hi.Y(), p.Y()), std::max(hi.Z(), p.Z()));
    }
}

int trianglesOf(const TopoDS_Shape& s) {
    int n = 0;
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) {
        TopLoc_Location loc;
        Handle(Poly_Triangulation) t = BRep_Tool::Triangulation(TopoDS::Face(ex.Current()), loc);
        if (!t.IsNull()) n += t->NbTriangles();
    }
    return n;
}

} // namespace

class TestMeshIO : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;
    std::string path(const char* n) { return m_dir.filePath(QString::fromUtf8(n)).toStdString(); }

private slots:
    void objQuadsAndObjects() {
        // Deux objets ; quadrilatère découpé en 2 triangles ; indices « v/vt/vn », « v//vn » et négatifs ;
        // lignes ignorées (vt, vn, usemtl, s) ; ligne continuée ; virgule jamais acceptée comme décimale.
        const std::string obj =
            "# cube partiel\r\nmtllib x.mtl\no Plaque\nv 0 0 0\nv 10 0 0\nv 10 20 0\nv 0 20 0\n"
            "vt 0 0\nvn 0 0 1\nusemtl acier\ns off\nf 1/1/1 2/1/1 3/1/1 4/1/1\n"
            "o Équerre\nv 0 0 5.5\nv 1e1 0 5.5\nv 0 +10 5.5\nf -3//1 -2//1 \\\n -1//1\n";
        writeFile(path("a.obj"), obj);
        std::vector<TriMesh> m;
        const IoResult r = readObjMeshes(path("a.obj"), m);
        QVERIFY2(r.ok, r.message.c_str());
        QCOMPARE(m.size(), size_t(2));
        QCOMPARE(m[0].name, std::string("Plaque"));
        QCOMPARE(m[0].triangles.size(), size_t(2));
        QCOMPARE(m[0].nodes.size(), size_t(4));
        QCOMPARE(m[1].name, std::string("Équerre"));
        QCOMPARE(m[1].triangles.size(), size_t(1));
        QCOMPARE(m[1].nodes.size(), size_t(3));
        QCOMPARE(m[1].nodes[1].X(), 10.0);
        QCOMPARE(m[1].nodes[2].Y(), 10.0);
        QCOMPARE(m[1].nodes[0].Z(), 5.5);

        std::vector<NamedShape> parts;
        QVERIFY(readFileParts(path("a.obj"), parts).ok);
        QCOMPARE(parts.size(), size_t(2));
        QCOMPARE(trianglesOf(parts[0].shape), 2);
        TopoDS_Shape all;
        QVERIFY(readFile(path("a.obj"), all).ok);
        QCOMPARE(trianglesOf(all), 3);
    }

    void objGroupsAndErrors() {
        // Groupes « g » sans « o » : une pièce par groupe.
        writeFile(path("g.obj"), "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 1\ng a\nf 1 2 3\ng b\nf 1 2 4\nf 2 3 4\n");
        std::vector<TriMesh> m;
        QVERIFY(readObjMeshes(path("g.obj"), m).ok);
        QCOMPARE(m.size(), size_t(2));
        QCOMPARE(m[1].name, std::string("b"));
        QCOMPARE(m[1].triangles.size(), size_t(2));
        // Un seul groupe sans nom d'objet : nom du fichier (nom vide).
        writeFile(path("one.obj"), "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
        QVERIFY(readObjMeshes(path("one.obj"), m).ok);
        QCOMPARE(m.size(), size_t(1));
        QVERIFY(m[0].name.empty());
        // Erreurs : pas de face, indice hors limites, nombre illisible (virgule), fichier absent.
        writeFile(path("e1.obj"), "v 0 0 0\n");
        QVERIFY(!readObjMeshes(path("e1.obj"), m).ok);
        writeFile(path("e2.obj"), "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 9\n");
        const IoResult r2 = readObjMeshes(path("e2.obj"), m);
        QVERIFY(!r2.ok);
        QVERIFY(r2.message.find("hors limites") != std::string::npos);
        writeFile(path("e3.obj"), "v 0,5 0 0\n");
        QVERIFY(!readObjMeshes(path("e3.obj"), m).ok);
        QVERIFY(!readObjMeshes(path("absent.obj"), m).ok);
    }

    void creasesSplitForDisplay() {
        // Cube : 8 sommets partagés, 12 triangles. Chaque coin touche 3 faces planes -> 3 sommets d'affichage.
        TriMesh cube;
        for (int i = 0; i < 8; ++i) cube.nodes.emplace_back(i & 1 ? 10 : 0, i & 2 ? 10 : 0, i & 4 ? 10 : 0);
        const int q[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
        for (const auto& f : q) {
            cube.triangles.push_back({f[0], f[1], f[2]});
            cube.triangles.push_back({f[0], f[2], f[3]});
        }
        const TopoDS_Shape s = meshToShape(cube);
        QVERIFY(!s.IsNull());
        TopLoc_Location loc;
        TopExp_Explorer ex(s, TopAbs_FACE);
        Handle(Poly_Triangulation) t = BRep_Tool::Triangulation(TopoDS::Face(ex.Current()), loc);
        QCOMPARE(t->NbTriangles(), 12);
        QCOMPARE(t->NbNodes(), 24);
        // Surface lisse (angles < 30°) : sommets non dédoublés.
        TriMesh fan;
        fan.nodes = {gp_Pnt(0, 0, 0), gp_Pnt(10, 0, 0.5), gp_Pnt(0, 10, 0.5), gp_Pnt(-10, 0, 0.5), gp_Pnt(0, -10, 0.5)};
        fan.triangles = {{0, 1, 2}, {0, 2, 3}, {0, 3, 4}, {0, 4, 1}};
        std::vector<gp_Pnt> out;
        auto tris = fan.triangles;
        splitCreases(fan.nodes, tris, out, 30.0);
        QCOMPARE(out.size(), size_t(5));
        // Géométrie conservée : chaque triangle garde ses positions.
        std::vector<gp_Pnt> out2;
        auto tris2 = cube.triangles;
        splitCreases(cube.nodes, tris2, out2, 30.0);
        for (size_t i = 0; i < tris2.size(); ++i)
            for (int k = 0; k < 3; ++k)
                QVERIFY(out2[size_t(tris2[i][size_t(k)])].Distance(cube.nodes[size_t(cube.triangles[i][size_t(k)])]) < 1e-12);
    }

    void meshFacesAreRefusedSafely() {
        // Face de maillage : mesure (aire exacte des triangles), refus propres de l'édition directe,
        // de l'esquisse sur face et de la mesure entre surfaces (avant : plantage sur surface nulle).
        TriMesh m;
        m.nodes = {gp_Pnt(0, 0, 0), gp_Pnt(10, 0, 0), gp_Pnt(10, 10, 0), gp_Pnt(0, 10, 0)};
        m.triangles = {{0, 1, 2}, {0, 2, 3}};
        const TopoDS_Shape s = meshToShape(m);
        TopExp_Explorer ex(s, TopAbs_FACE);
        const TopoDS_Face f = TopoDS::Face(ex.Current());
        QVERIFY(isMeshFace(f));
        const MeasureResult r = measureOne(f, gp_Pnt(5, 5, 0));
        QCOMPARE(r.title, std::string("Maillage (triangles)"));
        QVERIFY(r.find(MeasureKind::Area));
        QCOMPARE(r.find(MeasureKind::Area)->value, 100.0);
        const MeasureResult two = measureTwo(f, f, gp_Pnt(0, 0, 0), gp_Pnt(3, 4, 0));
        QVERIFY(two.find(MeasureKind::Distance));
        QCOMPARE(two.find(MeasureKind::Distance)->value, 5.0);
        StretchInfo si;
        HoleInfo hi;
        BlendInfo bi;
        Drawing d;
        QVERIFY(!analyseStretch(s, f, si).ok);
        QVERIFY(!analyseHole(s, f, hi).ok);
        QVERIFY(!analyseBlend(s, f, bi).ok);
        QVERIFY(!faceToDrawing(f, d).ok);
    }

    void zipStoredAndDeflated() {
        const std::string big(100000, 'x');
        for (bool def : {false, true}) {
            ZipArchive z;
            QVERIFY(z.openData(makeZip({{"a.txt", "bonjour"}, {"dir/B.bin", big}}, def)).ok);
            std::string out;
            QVERIFY(z.read("a.txt", out).ok);
            QCOMPARE(out, std::string("bonjour"));
            QVERIFY(z.read("/DIR/b.bin", out).ok);   // nom OPC : « / » initial et casse ignorés
            QCOMPARE(out, big);
            QVERIFY(!z.read("c.txt", out).ok);
        }
        ZipArchive bad;
        QVERIFY(!bad.openData("pas un zip du tout, vraiment pas").ok);
        // Données compressées corrompues : erreur, pas de plantage.
        std::string zip = makeZip({{"a.txt", std::string(5000, 'a') + "fin"}}, true);
        zip[40] = char(zip[40] ^ 0xFF);
        zip[41] = char(zip[41] ^ 0x55);
        ZipArchive c;
        QVERIFY(c.openData(zip).ok);
        std::string out;
        QVERIFY(!c.read("a.txt", out).ok);
    }

    void threeMfItemsTransformsUnits() {
        // 2 éléments de construction : le même objet placé deux fois (translation et rotation 90° autour de Z),
        // unité centimètre -> facteur 10.
        const std::string model =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<model unit=\"centimeter\" xml:lang=\"fr\" xmlns=\"http://schemas.microsoft.com/3dmanufacturing/core/2015/02\">"
            "<!-- commentaire <object> -->"
            "<resources><object id=\"1\" type=\"model\" name=\"Pied &amp; support\">" + tetraMesh(2) + "</object></resources>"
            "<build><item objectid=\"1\" transform=\"1 0 0 0 1 0 0 0 1 10 0 0\"/>"
            "<item objectid=\"1\" transform=\"0 1 0 -1 0 0 0 0 1 0 0 0\"/></build></model>";
        writeFile(path("a.3mf"), makeZip({{"[Content_Types].xml", "<Types/>"}, {"_rels/.rels", kRels},
                                          {"3D/3dmodel.model", model}}, true));
        std::vector<TriMesh> m;
        const IoResult r = read3mfMeshes(path("a.3mf"), m);
        QVERIFY2(r.ok, r.message.c_str());
        QCOMPARE(m.size(), size_t(2));
        QCOMPARE(m[0].name, std::string("Pied & support"));
        QCOMPARE(m[0].triangles.size(), size_t(4));
        gp_Pnt lo, hi;
        bbox(m[0], lo, hi);   // (0..2 cm) + 10 cm en X -> 100..120 mm
        QCOMPARE(lo.X(), 100.0);
        QCOMPARE(hi.X(), 120.0);
        QCOMPARE(hi.Z(), 20.0);
        bbox(m[1], lo, hi);   // rotation +90° : x -> y, y -> -x
        QVERIFY(std::abs(lo.X() + 20.0) < 1e-9);
        QVERIFY(std::abs(hi.Y() - 20.0) < 1e-9);
        std::vector<NamedShape> parts;
        QVERIFY(readFileParts(path("a.3mf"), parts).ok);
        QCOMPARE(parts.size(), size_t(2));
        QCOMPARE(trianglesOf(parts[1].shape), 4);
    }

    void threeMfComponentsAcrossFiles() {
        // Style Bambu / Orca : l'élément pointe vers un objet à composants, dont le maillage est dans
        // un autre fichier (attribut p:path). Composant décalé de 5 mm en Z, élément de 7 mm en Y.
        const std::string mainModel =
            "<model unit=\"millimeter\" xmlns=\"http://schemas.microsoft.com/3dmanufacturing/core/2015/02\" "
            "xmlns:p=\"http://schemas.microsoft.com/3dmanufacturing/production/2015/06\">"
            "<resources><object id=\"5\" name=\"Carter\"><components>"
            "<component p:path=\"/3D/Objects/object_1.model\" objectid=\"1\" transform=\"1 0 0 0 1 0 0 0 1 0 0 5\"/>"
            "<component p:path=\"/3D/Objects/object_1.model\" objectid=\"2\"/>"
            "</components></object></resources>"
            "<build><item objectid=\"5\" transform=\"1 0 0 0 1 0 0 0 1 0 7 0\" printable=\"1\"/></build></model>";
        const std::string sub =
            "<model unit=\"millimeter\"><resources><object id=\"1\" type=\"model\">" + tetraMesh(1) +
            "</object><object id=\"2\" type=\"model\">" + tetraMesh(3) + "</object></resources><build/></model>";
        writeFile(path("b.3mf"), makeZip({{"_rels/.rels", kRels}, {"3D/3dmodel.model", mainModel},
                                          {"3D/Objects/object_1.model", sub}}, false));
        std::vector<TriMesh> m;
        const IoResult r = read3mfMeshes(path("b.3mf"), m);
        QVERIFY2(r.ok, r.message.c_str());
        QCOMPARE(m.size(), size_t(1));
        QCOMPARE(m[0].name, std::string("Carter"));
        QCOMPARE(m[0].triangles.size(), size_t(8));
        QCOMPARE(m[0].nodes.size(), size_t(8));
        gp_Pnt lo, hi;
        bbox(m[0], lo, hi);
        QCOMPARE(lo.Y(), 7.0);
        QCOMPARE(hi.Y(), 10.0);   // tétraèdre de 3 mm décalé de 7
        QCOMPARE(hi.Z(), 6.0);    // tétraèdre de 1 mm monté de 5
    }

    void threeMfErrors() {
        std::vector<TriMesh> m;
        writeFile(path("notzip.3mf"), "<model/>");
        QVERIFY(!read3mfMeshes(path("notzip.3mf"), m).ok);
        writeFile(path("nomodel.3mf"), makeZip({{"_rels/.rels", kRels}}, false));
        QVERIFY(!read3mfMeshes(path("nomodel.3mf"), m).ok);
        // Indice de sommet hors limites, objet introuvable, composant qui se contient lui-même.
        auto model = [](const std::string& body) {
            return makeZip({{"_rels/.rels", kRels}, {"3D/3dmodel.model", "<model>" + body + "</model>"}}, false);
        };
        writeFile(path("e1.3mf"), model("<resources><object id=\"1\"><mesh><vertices><vertex x=\"0\" y=\"0\" z=\"0\"/>"
                                        "</vertices><triangles><triangle v1=\"0\" v2=\"1\" v3=\"2\"/></triangles>"
                                        "</mesh></object></resources><build><item objectid=\"1\"/></build>"));
        QVERIFY(!read3mfMeshes(path("e1.3mf"), m).ok);
        writeFile(path("e2.3mf"), model("<resources/><build><item objectid=\"9\"/></build>"));
        QVERIFY(!read3mfMeshes(path("e2.3mf"), m).ok);
        writeFile(path("e3.3mf"), model("<resources><object id=\"1\"><components><component objectid=\"1\"/>"
                                        "</components></object></resources><build><item objectid=\"1\"/></build>"));
        const IoResult r3 = read3mfMeshes(path("e3.3mf"), m);
        QVERIFY(!r3.ok);
        QVERIFY(r3.message.find("boucle") != std::string::npos);
    }
};

QTEST_GUILESS_MAIN(TestMeshIO)
#include "test_meshio.moc"
