#include "MeshIO.h"
#include "geom/Text.h"
#include "NumParse.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <string_view>
#include <unordered_map>

#include <BRepBuilderAPI_Copy.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopLoc_Location.hxx>
#include <Poly_Triangle.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Face.hxx>
#include <zlib.h>

namespace cao::geom {
namespace {

IoResult ok() { return {true, {}}; }
IoResult fail(std::string m) { return {false, std::move(m)}; }

std::filesystem::path utf8Path(const std::string& s) {
    return std::filesystem::path(reinterpret_cast<const char8_t*>(s.c_str()));
}

bool readWholeFile(const std::string& path, std::string& out) {
    std::ifstream f(utf8Path(path), std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end);
    const std::streamoff size = f.tellg();
    if (size < 0) return false;
    out.resize(static_cast<size_t>(size));
    f.seekg(0);
    f.read(out.data(), size);
    return static_cast<std::streamoff>(f.gcount()) == size;
}

bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v'; }

// Nombre décimal indépendant de la langue du système (pas de virgule décimale).
bool parseDouble(std::string_view s, double& v) {
    if (!s.empty() && s.front() == '+') s.remove_prefix(1);
    if (s.empty() || isSpace(s.front())) return false;
    return parseDecimal(s.data(), s.data() + s.size(), v) == s.data() + s.size();
}

bool parseLong(std::string_view s, long& v) {
    if (!s.empty() && s.front() == '+') s.remove_prefix(1);
    const auto r = std::from_chars(s.data(), s.data() + s.size(), v);
    return r.ec == std::errc() && r.ptr == s.data() + s.size();
}

std::string_view trim(std::string_view s) {
    while (!s.empty() && isSpace(s.front())) s.remove_prefix(1);
    while (!s.empty() && isSpace(s.back())) s.remove_suffix(1);
    return s;
}

// Découpe sur les blancs.
template <typename F>
void forEachToken(std::string_view s, F&& f) {
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && isSpace(s[i])) ++i;
        const size_t b = i;
        while (i < s.size() && !isSpace(s[i])) ++i;
        if (i > b) f(s.substr(b, i - b));
    }
}

std::vector<NamedShape> toParts(const std::vector<TriMesh>& meshes) {
    std::vector<NamedShape> parts;
    for (const TriMesh& m : meshes) {
        TopoDS_Shape s = meshToShape(m);
        if (!s.IsNull()) parts.push_back({m.name, s});
    }
    return parts;
}

// ---------------------------------------------------------------- 3MF : transformations

// Matrice 3MF « m00 m01 m02 m10 m11 m12 m20 m21 m22 m30 m31 m32 » (vecteur ligne : p' = p · M).
struct Xform {
    double m[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
    gp_Pnt apply(const gp_Pnt& p) const {
        return {p.X() * m[0] + p.Y() * m[3] + p.Z() * m[6] + m[9],
                p.X() * m[1] + p.Y() * m[4] + p.Z() * m[7] + m[10],
                p.X() * m[2] + p.Y() * m[5] + p.Z() * m[8] + m[11]};
    }
    // Applique d'abord *this, puis b.
    Xform then(const Xform& b) const {
        Xform c;
        for (int r = 0; r < 4; ++r)
            for (int col = 0; col < 3; ++col) {
                double v = r < 3 ? 0.0 : b.m[9 + col];
                for (int k = 0; k < 3; ++k) v += m[r * 3 + k] * b.m[k * 3 + col];
                c.m[r * 3 + col] = v;
            }
        return c;
    }
};

bool parseXform(std::string_view s, Xform& x) {
    double v[12];
    int n = 0;
    bool good = true;
    forEachToken(s, [&](std::string_view t) {
        if (n < 12 && parseDouble(t, v[n])) ++n;
        else good = false;
    });
    if (!good || n != 12) return false;
    std::copy(v, v + 12, x.m);
    return true;
}

// ---------------------------------------------------------------- 3MF : lecture XML en flux

struct Attr {
    std::string_view key, value;   // clé sans préfixe d'espace de noms
};

// Parcourt les balises d'un document XML sans construire d'arbre (fichiers de plusieurs millions de sommets).
// f(nom local, attributs, fermante, autofermante).
template <typename F>
void scanXml(std::string_view s, F&& f) {
    std::vector<Attr> attrs;
    size_t i = 0;
    const size_t n = s.size();
    while (true) {
        i = s.find('<', i);
        if (i == std::string_view::npos || i + 1 >= n) return;
        if (s.compare(i, 4, "<!--") == 0) {
            const size_t e = s.find("-->", i + 4);
            if (e == std::string_view::npos) return;
            i = e + 3;
            continue;
        }
        if (s[i + 1] == '?' || s[i + 1] == '!') {
            const size_t e = s.find('>', i + 2);
            if (e == std::string_view::npos) return;
            i = e + 1;
            continue;
        }
        const bool closing = s[i + 1] == '/';
        size_t j = i + (closing ? 2 : 1);
        const size_t nb = j;
        while (j < n && !isSpace(s[j]) && s[j] != '>' && s[j] != '/') ++j;
        std::string_view name = s.substr(nb, j - nb);
        if (const auto c = name.rfind(':'); c != std::string_view::npos) name.remove_prefix(c + 1);
        attrs.clear();
        bool selfClosing = false;
        while (j < n) {
            while (j < n && isSpace(s[j])) ++j;
            if (j >= n) break;
            if (s[j] == '>') { ++j; break; }
            if (s[j] == '/') { selfClosing = true; ++j; continue; }
            const size_t k0 = j;
            while (j < n && s[j] != '=' && s[j] != '>' && !isSpace(s[j])) ++j;
            std::string_view key = s.substr(k0, j - k0);
            if (const auto c = key.rfind(':'); c != std::string_view::npos) key.remove_prefix(c + 1);
            while (j < n && isSpace(s[j])) ++j;
            std::string_view value;
            if (j < n && s[j] == '=') {
                ++j;
                while (j < n && isSpace(s[j])) ++j;
                if (j < n && (s[j] == '"' || s[j] == '\'')) {
                    const char q = s[j++];
                    const size_t e = s.find(q, j);
                    if (e == std::string_view::npos) return;
                    value = s.substr(j, e - j);
                    j = e + 1;
                }
            }
            if (!key.empty()) attrs.push_back({key, value});
            else ++j;
        }
        f(name, attrs, closing, selfClosing);
        i = j;
    }
}

std::string_view attrOf(const std::vector<Attr>& attrs, std::string_view key) {
    for (const Attr& a : attrs)
        if (a.key == key) return a.value;
    return {};
}

std::string decodeXml(std::string_view s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '&') { out += s[i]; continue; }
        const size_t semi = s.find(';', i);
        if (semi == std::string_view::npos) { out += s[i]; continue; }
        const std::string_view e = s.substr(i + 1, semi - i - 1);
        if (e == "amp") out += '&';
        else if (e == "lt") out += '<';
        else if (e == "gt") out += '>';
        else if (e == "quot") out += '"';
        else if (e == "apos") out += '\'';
        else if (!e.empty() && e[0] == '#') {
            long code = 0;
            const bool hex = e.size() > 1 && (e[1] == 'x' || e[1] == 'X');
            const std::string_view digits = e.substr(hex ? 2 : 1);
            std::from_chars(digits.data(), digits.data() + digits.size(), code, hex ? 16 : 10);
            // UTF-8
            if (code < 0x80) out += static_cast<char>(code > 0 ? code : ' ');
            else if (code < 0x800) { out += char(0xC0 | (code >> 6)); out += char(0x80 | (code & 0x3F)); }
            else if (code < 0x10000) {
                out += char(0xE0 | (code >> 12)); out += char(0x80 | ((code >> 6) & 0x3F)); out += char(0x80 | (code & 0x3F));
            } else {
                out += char(0xF0 | (code >> 18)); out += char(0x80 | ((code >> 12) & 0x3F));
                out += char(0x80 | ((code >> 6) & 0x3F)); out += char(0x80 | (code & 0x3F));
            }
        } else { out.append(s.substr(i, semi - i + 1)); }
        i = semi;
    }
    return out;
}

struct Component {
    long objectId = 0;
    std::string path;   // fichier modèle (vide = même fichier)
    Xform xform;
};

struct Object3mf {
    std::string name;
    std::vector<gp_Pnt> nodes;
    std::vector<std::array<int, 3>> triangles;
    std::vector<Component> components;
};

struct Item {
    long objectId = 0;
    std::string path;
    Xform xform;
};

struct ModelFile {
    double unit = 1.0;   // facteur vers mm
    std::map<long, Object3mf> objects;
    std::vector<Item> items;
};

double unitFactor(std::string_view u) {
    if (u == "micron") return 0.001;
    if (u == "centimeter") return 10.0;
    if (u == "inch") return 25.4;
    if (u == "foot") return 304.8;
    if (u == "meter") return 1000.0;
    return 1.0;   // millimeter (défaut)
}

std::string normPath(std::string p) {
    while (!p.empty() && p.front() == '/') p.erase(0, 1);
    return p;
}

IoResult parseModel(const std::string& xml, ModelFile& mf) {
    Object3mf* cur = nullptr;
    long curId = 0;
    bool inBuild = false;
    std::string error;
    scanXml(xml, [&](std::string_view name, const std::vector<Attr>& a, bool closing, bool selfClosing) {
        if (!error.empty()) return;
        if (closing) {
            if (name == "object") cur = nullptr;
            else if (name == "build") inBuild = false;
            return;
        }
        if (name == "vertex" && cur) {
            double x = 0, y = 0, z = 0;
            if (!parseDouble(attrOf(a, "x"), x) || !parseDouble(attrOf(a, "y"), y) || !parseDouble(attrOf(a, "z"), z)) {
                error = trf("sommet illisible dans l'objet %1", {std::to_string(curId)});
                return;
            }
            cur->nodes.emplace_back(x, y, z);
        } else if (name == "triangle" && cur) {
            long v1 = 0, v2 = 0, v3 = 0;
            if (!parseLong(attrOf(a, "v1"), v1) || !parseLong(attrOf(a, "v2"), v2) || !parseLong(attrOf(a, "v3"), v3)) {
                error = trf("triangle illisible dans l'objet %1", {std::to_string(curId)});
                return;
            }
            cur->triangles.push_back({int(v1), int(v2), int(v3)});
        } else if (name == "component" && cur) {
            Component c;
            if (!parseLong(attrOf(a, "objectid"), c.objectId)) { error = tr("composant sans objet"); return; }
            c.path = normPath(decodeXml(attrOf(a, "path")));
            if (const auto t = attrOf(a, "transform"); !t.empty() && !parseXform(t, c.xform)) {
                error = tr("transformation de composant illisible"); return;
            }
            cur->components.push_back(std::move(c));
        } else if (name == "object") {
            long id = 0;
            if (!parseLong(attrOf(a, "id"), id)) { error = tr("objet sans identifiant"); return; }
            curId = id;
            cur = &mf.objects[id];
            cur->name = decodeXml(attrOf(a, "name"));
            if (selfClosing) cur = nullptr;
        } else if (name == "model") {
            mf.unit = unitFactor(attrOf(a, "unit"));
        } else if (name == "build") {
            inBuild = !selfClosing;
        } else if (name == "item" && inBuild) {
            Item it;
            if (!parseLong(attrOf(a, "objectid"), it.objectId)) { error = tr("élément de construction sans objet"); return; }
            it.path = normPath(decodeXml(attrOf(a, "path")));
            if (const auto t = attrOf(a, "transform"); !t.empty() && !parseXform(t, it.xform)) {
                error = tr("transformation illisible"); return;
            }
            mf.items.push_back(std::move(it));
        }
    });
    if (!error.empty()) return fail(error);
    return ok();
}

struct Package {
    const ZipArchive& zip;
    std::string rootPath;
    std::map<std::string, ModelFile> files;
    std::string error;

    ModelFile* model(const std::string& path) {
        auto it = files.find(path);
        if (it != files.end()) return &it->second;
        std::string xml;
        if (IoResult r = zip.read(path, xml); !r.ok) { error = r.message; return nullptr; }
        ModelFile mf;
        if (IoResult r = parseModel(xml, mf); !r.ok) { error = r.message + " (" + path + ")"; return nullptr; }
        return &files.emplace(path, std::move(mf)).first->second;
    }

    // Ajoute l'objet (maillage + composants, récursivement) au maillage de sortie.
    bool flatten(const std::string& path, long id, const Xform& x, TriMesh& out, int depth) {
        if (depth > 32) { error = tr("composants imbriqués trop profondément (boucle ?)"); return false; }
        ModelFile* mf = model(path);
        if (!mf) return false;
        auto it = mf->objects.find(id);
        if (it == mf->objects.end()) {
            error = trf("objet %1 introuvable dans %2", {std::to_string(id), path});
            return false;
        }
        const Object3mf& o = it->second;
        const int base = static_cast<int>(out.nodes.size());
        const int nb = static_cast<int>(o.nodes.size());
        for (const gp_Pnt& p : o.nodes) out.nodes.push_back(x.apply(p));
        for (const auto& t : o.triangles) {
            if (t[0] < 0 || t[1] < 0 || t[2] < 0 || t[0] >= nb || t[1] >= nb || t[2] >= nb) {
                error = trf("indice de sommet hors limites dans l'objet %1", {std::to_string(id)});
                return false;
            }
            out.triangles.push_back({base + t[0], base + t[1], base + t[2]});
        }
        for (const Component& c : o.components)
            if (!flatten(c.path.empty() ? path : c.path, c.objectId, c.xform.then(x), out, depth + 1)) return false;
        return true;
    }
};

uint32_t le32(const std::string& d, size_t p) {
    return uint32_t(uint8_t(d[p])) | uint32_t(uint8_t(d[p + 1])) << 8 | uint32_t(uint8_t(d[p + 2])) << 16 |
           uint32_t(uint8_t(d[p + 3])) << 24;
}
uint16_t le16(const std::string& d, size_t p) { return uint16_t(uint8_t(d[p]) | uint8_t(d[p + 1]) << 8); }

} // namespace

// ---------------------------------------------------------------- maillage -> forme

void splitCreases(const std::vector<gp_Pnt>& nodes, std::vector<std::array<int, 3>>& tris,
                  std::vector<gp_Pnt>& outNodes, double creaseDeg) {
    const double cosMax = std::cos(creaseDeg * 3.14159265358979323846 / 180.0);
    std::vector<gp_XYZ> normal(tris.size());
    for (size_t t = 0; t < tris.size(); ++t) {
        const gp_XYZ a = nodes[size_t(tris[t][0])].XYZ(), b = nodes[size_t(tris[t][1])].XYZ(), c = nodes[size_t(tris[t][2])].XYZ();
        gp_XYZ n = (b - a).Crossed(c - a);
        const double len = n.Modulus();
        normal[t] = len > 1e-300 ? n / len : gp_XYZ(0, 0, 0);
    }
    // Triangles incidents à chaque sommet (tableau compact).
    std::vector<int> start(nodes.size() + 1, 0);
    for (const auto& t : tris)
        for (int k : t) ++start[size_t(k) + 1];
    for (size_t i = 0; i < nodes.size(); ++i) start[i + 1] += start[i];
    std::vector<int> fill(start.begin(), start.end() - 1), inc(size_t(start.back()));
    for (size_t t = 0; t < tris.size(); ++t)
        for (int k : tris[t]) inc[size_t(fill[size_t(k)]++)] = static_cast<int>(t);

    outNodes.clear();
    outNodes.reserve(nodes.size());
    struct Cluster { gp_XYZ n; int node; };
    std::vector<Cluster> clusters;
    for (size_t v = 0; v < nodes.size(); ++v) {
        clusters.clear();
        for (int j = start[v]; j < start[v + 1]; ++j) {
            const int t = inc[size_t(j)];
            const gp_XYZ& n = normal[size_t(t)];
            int chosen = -1;
            for (size_t c = 0; c < clusters.size(); ++c) {
                const double m = clusters[c].n.Modulus();
                if (m < 1e-300 || n.Modulus() < 1e-300 || clusters[c].n.Dot(n) / m >= cosMax) { chosen = int(c); break; }
            }
            if (chosen < 0) {
                clusters.push_back({gp_XYZ(0, 0, 0), static_cast<int>(outNodes.size())});
                outNodes.push_back(nodes[v]);
                chosen = int(clusters.size()) - 1;
            }
            clusters[size_t(chosen)].n += n;
            for (int& k : tris[size_t(t)])
                if (k == static_cast<int>(v)) { k = -1 - clusters[size_t(chosen)].node; break; }
        }
    }
    // Indices provisoires négatifs (évite de confondre ancien et nouveau numéro) -> définitifs.
    for (auto& t : tris)
        for (int& k : t) k = -1 - k;
}


bool containsMesh(const TopoDS_Shape& shape) {
    if (shape.IsNull()) return false;
    for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next())
        if (isMeshFace(TopoDS::Face(ex.Current()))) return true;
    return false;
}

TopoDS_Shape copyForExport(const TopoDS_Shape& shape) {
    const TopoDS_Shape copy = BRepBuilderAPI_Copy(shape, true, true).Shape();
    BRepTools::Clean(copy);   // ne touche pas aux faces sans surface
    return copy;
}

bool isMeshFace(const TopoDS_Face& face) {
    if (face.IsNull()) return false;
    TopLoc_Location loc;
    return BRep_Tool::Surface(face, loc).IsNull();
}

TopoDS_Shape meshToShape(const TriMesh& mesh) {
    try {
        const int nbNodes = static_cast<int>(mesh.nodes.size());
        std::vector<std::array<int, 3>> tris;
        tris.reserve(mesh.triangles.size());
        for (const auto& t : mesh.triangles) {
            if (t[0] == t[1] || t[1] == t[2] || t[0] == t[2]) continue;
            if (std::min({t[0], t[1], t[2]}) < 0 || std::max({t[0], t[1], t[2]}) >= nbNodes) continue;
            tris.push_back(t);
        }
        if (tris.empty() || nbNodes < 3) return {};
        // Arêtes vives : un sommet partagé par des triangles dont les normales diffèrent de plus de 30° est
        // dédoublé, sinon l'affichage lisse les normales à travers l'arête (faces planes « en éventail »).
        std::vector<gp_Pnt> nodes;
        splitCreases(mesh.nodes, tris, nodes, 30.0);
        const int nbOut = static_cast<int>(nodes.size());
        Handle(Poly_Triangulation) tri = new Poly_Triangulation(nbOut, static_cast<int>(tris.size()), Standard_False);
        for (int i = 0; i < nbOut; ++i) tri->SetNode(i + 1, nodes[size_t(i)]);
        for (int i = 0; i < static_cast<int>(tris.size()); ++i) {
            const auto& t = tris[size_t(i)];
            tri->SetTriangle(i + 1, Poly_Triangle(t[0] + 1, t[1] + 1, t[2] + 1));
        }
        TopoDS_Face face;
        BRep_Builder builder;
        builder.MakeFace(face, tri);
        return face;
    } catch (const Standard_Failure&) {
        return {};
    }
}

// ---------------------------------------------------------------- OBJ

IoResult readObjMeshes(const std::string& path, std::vector<TriMesh>& out) {
    out.clear();
    std::string data;
    if (!readWholeFile(path, data)) return fail(trf("Impossible de lire le fichier : %1", {path}));

    std::vector<gp_Pnt> nodes;
    // Faces (indices globaux) avec leur objet « o » et leur groupe « g ».
    struct Tri { int a, b, c, obj, grp; };
    std::vector<Tri> tris;
    std::vector<std::string> objNames{""}, grpNames{""};
    int obj = 0, grp = 0;
    bool hasObj = false;
    size_t badFaces = 0;
    std::vector<int> poly;

    size_t pos = 0;
    std::string joined;
    while (pos < data.size()) {
        size_t e = data.find('\n', pos);
        if (e == std::string::npos) e = data.size();
        std::string_view line(data.data() + pos, e - pos);
        pos = e + 1;
        // ligne continuée par « \ »
        if (!line.empty() && trim(line).size() && trim(line).back() == '\\') {
            joined.assign(trim(line).substr(0, trim(line).size() - 1));
            while (pos < data.size()) {
                size_t e2 = data.find('\n', pos);
                if (e2 == std::string::npos) e2 = data.size();
                std::string_view next = trim(std::string_view(data.data() + pos, e2 - pos));
                pos = e2 + 1;
                joined += ' ';
                if (!next.empty() && next.back() == '\\') { joined.append(next.substr(0, next.size() - 1)); continue; }
                joined.append(next);
                break;
            }
            line = joined;
        }
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        size_t k = 0;
        while (k < line.size() && !isSpace(line[k])) ++k;
        const std::string_view key = line.substr(0, k);
        const std::string_view rest = trim(line.substr(k));
        if (key == "v") {
            double c[3];
            int n = 0;
            bool good = true;
            forEachToken(rest, [&](std::string_view t) {
                if (n < 3) { if (parseDouble(t, c[n])) ++n; else good = false; }
            });
            if (!good || n < 3) return fail(trf("Sommet illisible dans le fichier OBJ : « %1 ».", {std::string(line)}));
            nodes.emplace_back(c[0], c[1], c[2]);
        } else if (key == "f") {
            poly.clear();
            bool good = true;
            const long nv = static_cast<long>(nodes.size());
            forEachToken(rest, [&](std::string_view t) {
                const size_t slash = t.find('/');
                long idx = 0;
                if (!parseLong(t.substr(0, slash), idx) || idx == 0) { good = false; return; }
                idx = idx > 0 ? idx - 1 : nv + idx;
                if (idx < 0 || idx >= nv) { good = false; return; }
                poly.push_back(static_cast<int>(idx));
            });
            if (!good || poly.size() < 3) { ++badFaces; continue; }
            // Polygone découpé en éventail (faces OBJ convexes en pratique).
            for (size_t i = 1; i + 1 < poly.size(); ++i) tris.push_back({poly[0], poly[i], poly[i + 1], obj, grp});
        } else if (key == "o") {
            hasObj = true;
            objNames.emplace_back(rest);
            obj = static_cast<int>(objNames.size()) - 1;
        } else if (key == "g") {
            grpNames.emplace_back(rest);
            grp = static_cast<int>(grpNames.size()) - 1;
        }
        // vt, vn, usemtl, mtllib, s, l, p… : ignorés (texture, normales, matériaux, lignes).
    }
    if (tris.empty()) {
        return fail(badFaces ? tr("Les faces du fichier OBJ sont invalides (indices de sommets hors limites).")
                             : tr("Le fichier OBJ ne contient aucune face."));
    }

    const std::vector<std::string>& names = hasObj ? objNames : grpNames;
    std::vector<int> partOf(names.size(), -1);
    std::vector<int> remap(nodes.size(), -1), stamp(nodes.size(), -1);
    for (const Tri& t : tris) {
        const int key = hasObj ? t.obj : t.grp;
        if (partOf[size_t(key)] < 0) {
            partOf[size_t(key)] = static_cast<int>(out.size());
            out.push_back({});
            out.back().name = names[size_t(key)];
        }
        const int part = partOf[size_t(key)];
        TriMesh& m = out[size_t(part)];
        std::array<int, 3> local{};
        const int g[3] = {t.a, t.b, t.c};
        for (int i = 0; i < 3; ++i) {
            if (stamp[size_t(g[i])] != part) {
                stamp[size_t(g[i])] = part;
                remap[size_t(g[i])] = static_cast<int>(m.nodes.size());
                m.nodes.push_back(nodes[size_t(g[i])]);
            }
            local[size_t(i)] = remap[size_t(g[i])];
        }
        m.triangles.push_back(local);
    }
    // Une seule pièce : nom du fichier (nom vide) sauf si l'objet est nommé explicitement.
    if (out.size() == 1 && !hasObj) out.front().name.clear();
    return ok();
}

IoResult readObjParts(const std::string& path, std::vector<NamedShape>& out) {
    std::vector<TriMesh> meshes;
    IoResult r = readObjMeshes(path, meshes);
    if (!r.ok) return r;
    out = toParts(meshes);
    if (out.empty()) return fail(tr("Le fichier OBJ ne contient aucun triangle exploitable."));
    return ok();
}

// ---------------------------------------------------------------- zip

IoResult ZipArchive::open(const std::string& path) {
    std::string data;
    if (!readWholeFile(path, data)) return fail(trf("Impossible de lire le fichier : %1", {path}));
    return openData(std::move(data));
}

IoResult ZipArchive::openData(std::string data) {
    m_data = std::move(data);
    m_entries.clear();
    const std::string& d = m_data;
    if (d.size() < 22) return fail(tr("Archive zip invalide (fichier trop court)."));
    // Fin du répertoire central : cherchée depuis la fin (commentaire de 64 Ko au plus).
    size_t eocd = std::string::npos;
    const size_t lowest = d.size() > 22 + 65535 ? d.size() - 22 - 65535 : 0;
    for (size_t p = d.size() - 22 + 1; p-- > lowest;) {
        if (le32(d, p) == 0x06054b50) { eocd = p; break; }
    }
    if (eocd == std::string::npos) return fail(tr("Archive zip invalide (répertoire central introuvable)."));
    const unsigned count = le16(d, eocd + 10);
    const uint32_t cdSize = le32(d, eocd + 12), cdOff = le32(d, eocd + 16);
    if (count == 0xFFFF || cdOff == 0xFFFFFFFFu) return fail(tr("Archive zip64 non prise en charge."));
    if (uint64_t(cdOff) + cdSize > d.size()) return fail(tr("Archive zip invalide (répertoire central hors du fichier)."));
    size_t p = cdOff;
    for (unsigned i = 0; i < count; ++i) {
        if (p + 46 > d.size() || le32(d, p) != 0x02014b50) return fail(tr("Archive zip invalide (entrée corrompue)."));
        Entry e;
        e.method = le16(d, p + 10);
        e.compSize = le32(d, p + 20);
        e.size = le32(d, p + 24);
        const unsigned nameLen = le16(d, p + 28), extraLen = le16(d, p + 30), commentLen = le16(d, p + 32);
        e.localOffset = le32(d, p + 42);
        if (p + 46 + nameLen > d.size()) return fail(tr("Archive zip invalide (nom tronqué)."));
        e.name = d.substr(p + 46, nameLen);
        std::replace(e.name.begin(), e.name.end(), '\\', '/');
        m_entries.push_back(std::move(e));
        p += 46 + nameLen + extraLen + commentLen;
    }
    return ok();
}

const ZipArchive::Entry* ZipArchive::find(const std::string& name) const {
    const std::string n = normPath(name);
    for (const Entry& e : m_entries)
        if (e.name == n) return &e;
    // Les noms de parties OPC ne distinguent pas la casse.
    auto lower = [](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        return s;
    };
    const std::string ln = lower(n);
    for (const Entry& e : m_entries)
        if (lower(e.name) == ln) return &e;
    return nullptr;
}

bool ZipArchive::contains(const std::string& name) const { return find(name) != nullptr; }

std::vector<std::string> ZipArchive::names() const {
    std::vector<std::string> v;
    for (const Entry& e : m_entries) v.push_back(e.name);
    return v;
}

IoResult ZipArchive::read(const std::string& name, std::string& out) const {
    const Entry* e = find(name);
    if (!e) return fail(trf("Élément « %1 » absent de l'archive.", {name}));
    const std::string& d = m_data;
    const size_t lh = e->localOffset;
    if (lh + 30 > d.size() || le32(d, lh) != 0x04034b50) return fail(trf("Archive zip invalide (en-tête local de « %1 »).", {name}));
    const size_t start = lh + 30 + le16(d, lh + 26) + le16(d, lh + 28);
    if (start + e->compSize > d.size()) return fail(trf("Archive zip tronquée (« %1 »).", {name}));
    if (e->size > (uint64_t(1) << 31)) return fail(trf("Élément « %1 » trop volumineux.", {name}));
    if (e->method == 0) {
        out.assign(d, start, e->compSize);
        return ok();
    }
    if (e->method != 8) return fail(trf("Méthode de compression zip non prise en charge pour « %1 ».", {name}));
    out.assign(static_cast<size_t>(e->size), '\0');
    z_stream zs{};
    if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) return fail(tr("Décompression impossible (zlib)."));
    zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(d.data() + start));
    zs.avail_in = static_cast<uInt>(e->compSize);
    zs.next_out = reinterpret_cast<Bytef*>(out.data());
    zs.avail_out = static_cast<uInt>(out.size());
    const int rc = inflate(&zs, Z_FINISH);
    const uLong produced = zs.total_out;
    inflateEnd(&zs);
    if (rc != Z_STREAM_END || produced != e->size) return fail(trf("Données compressées invalides dans « %1 ».", {name}));
    return ok();
}

// ---------------------------------------------------------------- 3MF

IoResult read3mfMeshes(const std::string& path, std::vector<TriMesh>& out) {
    out.clear();
    ZipArchive zip;
    if (IoResult r = zip.open(path); !r.ok) return fail(r.message + tr(" Un fichier 3MF est une archive zip."));
    // Partie principale : relation « 3dmodel » de _rels/.rels, sinon emplacement habituel.
    std::string root = "3D/3dmodel.model";
    std::string rels;
    if (zip.read("_rels/.rels", rels).ok) {
        scanXml(rels, [&](std::string_view name, const std::vector<Attr>& a, bool closing, bool) {
            if (closing || name != "Relationship") return;
            const std::string_view type = attrOf(a, "Type");
            if (type.size() >= 8 && type.substr(type.size() - 8) == "/3dmodel") root = normPath(decodeXml(attrOf(a, "Target")));
        });
    }
    if (!zip.contains(root)) return fail(trf("Fichier 3MF invalide : modèle principal « %1 » absent.", {root}));

    Package pkg{zip, root, {}, {}};
    ModelFile* main = pkg.model(root);
    if (!main) return fail(trf("Fichier 3MF invalide : %1.", {pkg.error}));
    const double unit = main->unit;
    std::vector<Item> items = main->items;
    if (items.empty()) {
        // Pas de liste de construction : chaque objet maillé devient une pièce.
        for (const auto& [id, o] : main->objects)
            if (!o.triangles.empty()) items.push_back({id, {}, {}});
    }
    for (const Item& it : items) {
        const std::string file = it.path.empty() ? root : it.path;
        TriMesh m;
        if (!pkg.flatten(file, it.objectId, it.xform, m, 0)) return fail(trf("Fichier 3MF invalide : %1.", {pkg.error}));
        if (ModelFile* mf = pkg.model(file)) {
            auto o = mf->objects.find(it.objectId);
            if (o != mf->objects.end()) m.name = o->second.name;
        }
        if (m.name.empty()) m.name = trf("Objet %1", {std::to_string(out.size() + 1)});   // nom provisoire
        if (unit != 1.0)
            for (gp_Pnt& p : m.nodes) p.SetXYZ(p.XYZ() * unit);
        if (!m.triangles.empty()) out.push_back(std::move(m));
    }
    if (out.empty()) return fail(tr("Le fichier 3MF ne contient aucun triangle (les treillis de poutres et les tranches seules ne sont pas pris en charge)."));
    // Une seule pièce sans nom dans le fichier : elle prendra le nom du fichier.
    if (out.size() == 1 && out.front().name == trf("Objet %1", {"1"})) out.front().name.clear();
    return ok();
}

IoResult read3mfParts(const std::string& path, std::vector<NamedShape>& out) {
    std::vector<TriMesh> meshes;
    IoResult r = read3mfMeshes(path, meshes);
    if (!r.ok) return r;
    out = toParts(meshes);
    if (out.empty()) return fail(tr("Le fichier 3MF ne contient aucun triangle exploitable."));
    return ok();
}

} // namespace cao::geom
