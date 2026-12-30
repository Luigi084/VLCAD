#include "Blend.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>

#include "BlendFile.h"
#include "Text.h"

namespace blend {
namespace {

using View = BlendFile::View;
using Block = BlendFile::Block;
using Matrix = std::array<std::array<double, 4>, 4>;   // [ligne][colonne], p' = M · p

constexpr uint32_t code(const char (&s)[3]) { return uint32_t(s[0]) << 24 | uint32_t(s[1]) << 16; }

Matrix identity() {
    Matrix m{};
    for (size_t i = 0; i < 4; ++i) m[i][i] = 1;
    return m;
}

Matrix operator*(const Matrix& a, const Matrix& b) {
    Matrix c{};
    for (size_t i = 0; i < 4; ++i)
        for (size_t j = 0; j < 4; ++j)
            for (size_t k = 0; k < 4; ++k) c[i][j] += a[i][k] * b[k][j];
    return c;
}

Point operator*(const Matrix& m, const Point& p) {
    Point r{};
    for (size_t i = 0; i < 3; ++i) r[i] = m[i][0] * p[0] + m[i][1] * p[1] + m[i][2] * p[2] + m[i][3];
    return r;
}

double determinant(const Matrix& m) {
    return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
           m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
}

Matrix inverse(const Matrix& m) {   // affine ; identité si non inversible
    const double d = determinant(m);
    if (std::abs(d) < 1e-300) return identity();
    Matrix r = identity();
    for (size_t i = 0; i < 3; ++i)
        for (size_t j = 0; j < 3; ++j) {
            const size_t a = (j + 1) % 3, b = (j + 2) % 3, c = (i + 1) % 3, e = (i + 2) % 3;
            r[i][j] = (m[a][c] * m[b][e] - m[a][e] * m[b][c]) / d;
        }
    for (size_t i = 0; i < 3; ++i) r[i][3] = -(r[i][0] * m[0][3] + r[i][1] * m[1][3] + r[i][2] * m[2][3]);
    return r;
}

Matrix readMatrix(const View& v, const std::string& field) {   // Blender range les matrices par colonnes
    Matrix m{};
    for (size_t c = 0; c < 4; ++c)
        for (size_t r = 0; r < 4; ++r) m[r][c] = v.number(field, c * 4 + r);
    return m;
}

Matrix rotation(int axis, double angle) {
    Matrix m = identity();
    const size_t a = size_t(axis + 1) % 3, b = size_t(axis + 2) % 3;
    m[a][a] = m[b][b] = std::cos(angle);
    m[b][a] = std::sin(angle);
    m[a][b] = -m[b][a];
    return m;
}

Matrix fromQuaternion(double w, double x, double y, double z) {
    const double n = w * w + x * x + y * y + z * z;
    if (n < 1e-20) return identity();
    const double s = 2 / n;
    Matrix m = identity();
    m[0] = {1 - s * (y * y + z * z), s * (x * y - w * z), s * (x * z + w * y), 0};
    m[1] = {s * (x * y + w * z), 1 - s * (x * x + z * z), s * (y * z - w * x), 0};
    m[2] = {s * (x * z - w * y), s * (y * z + w * x), 1 - s * (x * x + y * y), 0};
    return m;
}

Matrix fromAxisAngle(double x, double y, double z, double angle) {
    const double n = std::sqrt(x * x + y * y + z * z);
    if (n < 1e-12) return identity();
    const double s = std::sin(angle / 2) / n;
    return fromQuaternion(std::cos(angle / 2), x * s, y * s, z * s);
}

Matrix objectRotation(const View& o) {
    const auto euler = [&](const std::string& f, int mode) {
        static constexpr int kOrder[6][3] = {{0, 1, 2}, {0, 2, 1}, {1, 0, 2}, {1, 2, 0}, {2, 0, 1}, {2, 1, 0}};   // XYZ, XZY, YXZ…
        const auto& k = kOrder[mode >= 1 && mode <= 6 ? mode - 1 : 0];
        Matrix m = identity();
        for (const int axis : k) m = rotation(axis, o.number(f, size_t(axis))) * m;
        return m;
    };
    const bool modes = o.has("rotmode");   // depuis Blender 2.5
    const int mode = modes ? int(o.integer("rotmode")) : 1;
    if (mode == 0)
        return fromQuaternion(o.number("dquat", 0), o.number("dquat", 1), o.number("dquat", 2), o.number("dquat", 3)) *
               fromQuaternion(o.number("quat", 0), o.number("quat", 1), o.number("quat", 2), o.number("quat", 3));
    if (mode == -1)
        return fromAxisAngle(o.number("drotAxis", 0), o.number("drotAxis", 1), o.number("drotAxis", 2), o.number("drotAngle")) *
               fromAxisAngle(o.number("rotAxis", 0), o.number("rotAxis", 1), o.number("rotAxis", 2), o.number("rotAngle"));
    return euler("drot", mode) * euler("rot", mode);
}

std::string nameOf(const View& id) {   // « OBCube » -> « Cube »
    const std::string n = id.sub("id").text("name");
    return n.size() > 2 ? n.substr(2) : n;
}

// Polygone découpé en triangles par retrait d'oreilles, dans son plan moyen (les faces concaves sont courantes).
void triangulate(const std::vector<int>& poly, const std::vector<Point>& pts, std::vector<std::array<int, 3>>& out) {
    const size_t n = poly.size();
    if (n < 3) return;
    if (n == 3) { out.push_back({poly[0], poly[1], poly[2]}); return; }
    Point normal{};
    for (size_t i = 0; i < n; ++i) {
        const Point &a = pts[size_t(poly[i])], &b = pts[size_t(poly[(i + 1) % n])];
        for (size_t k = 0; k < 3; ++k) normal[k] += (a[(k + 1) % 3] - b[(k + 1) % 3]) * (a[(k + 2) % 3] + b[(k + 2) % 3]);
    }
    size_t drop = 0;
    for (size_t k = 1; k < 3; ++k) if (std::abs(normal[k]) > std::abs(normal[drop])) drop = k;
    const size_t u = (drop + 1) % 3, v = (drop + 2) % 3;
    const double sign = normal[drop] < 0 ? -1 : 1;
    const auto cross = [&](int a, int b, int c) {
        const Point &p = pts[size_t(a)], &q = pts[size_t(b)], &r = pts[size_t(c)];
        return sign * ((q[u] - p[u]) * (r[v] - p[v]) - (q[v] - p[v]) * (r[u] - p[u]));
    };
    std::vector<int> left = poly;
    while (left.size() > 3) {
        const size_t m = left.size();
        size_t best = m;
        double quality = -1;
        for (size_t i = 0; i < m; ++i) {
            const int a = left[(i + m - 1) % m], b = left[i], c = left[(i + 1) % m];
            const double area = cross(a, b, c);
            if (area <= 0) continue;
            const bool inside = std::any_of(left.begin(), left.end(), [&](int p) {
                return p != a && p != b && p != c && cross(a, b, p) >= 0 && cross(b, c, p) >= 0 && cross(c, a, p) >= 0;
            });
            if (inside) continue;
            // L'oreille la mieux proportionnée d'abord : évite les triangles très allongés.
            double longest = 0;
            for (const auto& [p, q] : {std::pair{a, b}, std::pair{b, c}, std::pair{c, a}}) {
                double l = 0;
                for (size_t k = 0; k < 3; ++k) l += std::pow(pts[size_t(p)][k] - pts[size_t(q)][k], 2);
                longest = std::max(longest, l);
            }
            if (const double g = area / longest; g > quality) { quality = g; best = i; }
            if (m > 64) break;   // très grands polygones : la première convient
        }
        if (best == m) {   // polygone aplati ou qui se recoupe : éventail
            for (size_t i = 1; i + 1 < m; ++i) out.push_back({left[0], left[i], left[i + 1]});
            return;
        }
        out.push_back({left[(best + m - 1) % m], left[best], left[(best + 1) % m]});
        left.erase(left.begin() + std::ptrdiff_t(best));
    }
    out.push_back({left[0], left[1], left[2]});
}

struct MeshData {
    std::vector<Point> points;
    std::vector<std::array<int, 3>> triangles;
};

class Importer {
public:
    explicit Importer(std::string data) : f(std::move(data)) {}

    Result run(std::vector<Part>& out) {
        const View scene = currentScene();
        double unit = 1;
        std::string note;
        // Avec un système d'unités, 1 unité = scale_length mètres. Sans (réglage d'origine jusqu'à la 2.79) : 1 mm,
        // comme à l'export STL.
        if (const View u = scene.sub("unit"); u.integer("system") != 0) unit = 1000 * (u.number("scale_length") > 0 ? u.number("scale_length") : 1);
        else note = tr("Fichier sans unité : 1 unité Blender = 1 mm.");
        m_unit = identity();
        for (size_t i = 0; i < 3; ++i) m_unit[i][i] = unit;

        collectCollections(scene.follow("master_collection"), {}, 0);
        std::vector<const Block*> objects;
        bool listed = false;
        const auto addBase = [&](const View& base, bool visible) {
            listed = true;
            const Block* o = base.target("object");
            if (!o) return;
            if (visible) objects.push_back(o);
            else if (f.view(*o).integer("type") == 1) m_hidden.insert(nameOf(f.view(*o)));
        };
        if (scene.has("view_layers")) {   // depuis Blender 2.8
            View layer = globals().follow("cur_view_layer");
            if (!layer.has("object_bases")) layer = first(scene.sub("view_layers"));
            each(layer.sub("object_bases"), [&](const View& b) {
                const View o = b.follow("object");
                addBase(b, !(b.integer("flag") & kBaseHidden) && !(o.integer("restrictflag") & 1) && !m_hiddenByCollection.count(o ? b.pointer("object") : 0));
            });
        }
        if (!listed) {
            const int64_t layers = scene.integer("lay");
            each(scene.sub("base"), [&](const View& b) {
                addBase(b, (!layers || (b.integer("lay") & layers)) && !(b.follow("object").integer("restrictflag") & 1));
            });
        }
        if (!listed)   // scène introuvable : tous les objets
            for (const Block& b : f.blocks()) if (b.code == code("OB")) objects.push_back(&b);

        for (const Block* o : objects) addObject(*o, m_unit, {}, 0, out);

        const auto warn = [&](const char* text, const std::set<std::string>& names) {
            if (names.empty()) return;
            std::string l;
            size_t n = 0;
            for (const std::string& s : names) {
                if (n++ == 6) { l += "… (" + std::to_string(names.size()) + ")"; break; }
                l += (l.empty() ? "" : ", ") + s;
            }
            note += (note.empty() ? "" : " ") + trf(text, {l});
        };
        warn("Modificateurs non appliqués (appliquez-les dans Blender pour les voir) : %1.", m_modifiers);
        warn("Objets masqués ignorés : %1.", m_hidden);
        warn("Courbes, textes et surfaces non convertis (à convertir en maillage dans Blender) : %1.", m_curves);
        warn("Position approximative (contrainte ou parent spécial) : %1.", m_approximate);
        warn("Maillages illisibles ignorés : %1.", m_unreadable);
        if (out.empty()) return {false, tr("Aucun objet maillé visible dans ce fichier Blender.") + (note.empty() ? "" : " " + note)};
        return {true, note};
    }

private:
    static constexpr int64_t kBaseHidden = 1 << 8;
    BlendFile f;
    Matrix m_unit{};
    std::set<std::string> m_hidden, m_modifiers, m_curves, m_approximate, m_unreadable;
    std::map<uint64_t, std::vector<std::string>> m_collections;   // adresse de l'objet -> collections
    std::set<uint64_t> m_hiddenByCollection, m_shownByCollection;
    std::map<uint64_t, Matrix> m_world;
    std::map<const Block*, MeshData> m_meshes;

    View globals() const {
        for (const Block& b : f.blocks()) if (b.code == 0x474C4F42) return f.view(b);   // GLOB
        return {};
    }

    View currentScene() const {
        if (const View s = globals().follow("curscene"); s.has("r")) return s;
        for (const Block& b : f.blocks()) if (b.code == code("SC")) return f.view(b);
        return {};
    }

    static View first(const View& list) { return list.follow("first"); }

    // Parcourt une liste chaînée de Blender.
    template <typename F>
    static void each(const View& list, F&& fn) {
        std::set<uint64_t> seen;
        if (!list) return;
        uint64_t at = list.pointer("first");
        for (View v = first(list); v && seen.insert(at).second; at = v.pointer("next"), v = v.follow("next")) fn(v);
    }

    void collectCollections(const View& c, std::vector<std::string> path, int depth) {
        if (!c || depth > 32) return;
        if (depth > 0) path.push_back(nameOf(c));
        const bool hidden = depth > 0 && (c.integer("flag") & 1);   // désactivée dans les vues
        each(c.sub("gobject"), [&](const View& o) {
            const uint64_t at = o.pointer("ob");
            m_collections.emplace(at, path);
            (hidden ? m_hiddenByCollection : m_shownByCollection).insert(at);
        });
        each(c.sub("children"), [&](const View& k) { collectCollections(k.follow("collection"), path, depth + 1); });
        if (depth == 0)
            for (const uint64_t at : m_shownByCollection) m_hiddenByCollection.erase(at);   // visible par une autre collection
    }

    Matrix local(const View& o) const {
        Matrix s = identity(), t = identity();
        for (size_t i = 0; i < 3; ++i) {
            t[i][3] = o.number("loc", i) + o.number("dloc", i);
            s[i][i] = o.has("dscale") ? o.number("size", i) * o.number("dscale", i) : o.number("size", i) + o.number("dsize", i);
        }
        return t * objectRotation(o) * s;
    }

    Matrix world(const Block& b, int depth = 0) {
        if (const auto it = m_world.find(b.address); it != m_world.end()) return it->second;
        const View o = f.view(b);
        Matrix m;
        if (o.has("obmat")) {   // jusqu'à Blender 4.0 : la matrice calculée, contraintes comprises, est dans le fichier
            m = readMatrix(o, "obmat");
        } else {
            m = local(o);
            bool approximate = first(o.sub("constraints")) || o.integer("trackflag") < 0;
            if (const Block* p = o.target("parent"); p && depth < 64) {
                m = world(*p, depth + 1) * readMatrix(o, "parentinv") * m;
                approximate = approximate || (o.integer("partype") & 15) != 0 || m_approximate.count(nameOf(f.view(*p)));
            }
            if (approximate) m_approximate.insert(nameOf(o));
        }
        return m_world[b.address] = m;
    }

    void addObject(const Block& b, const Matrix& outer, const std::vector<std::string>& group, int depth, std::vector<Part>& out) {
        const View o = f.view(b);
        if (!o || out.size() > 200000) return;   // instances en cascade d'un fichier piégé
        const std::string name = nameOf(o);
        const Matrix m = outer * world(b);
        const int64_t type = o.integer("type");
        // Objet vide qui montre une collection (assemblage réutilisé) ; « groupe » avant Blender 2.8.
        if (type == 0 && (o.integer("transflag") & (1 << 8)) && depth < 8) {
            const View c = o.follow(o.has("instance_collection") ? "instance_collection" : "dup_group");
            if (!c) return;
            Matrix shift = identity();
            for (size_t i = 0; i < 3; ++i) shift[i][3] = -c.number("dupli_ofs", i);
            std::vector<std::string> g = group.empty() ? collection(b) : group;
            g.push_back(name);
            instance(c, m * shift, g, depth + 1, out, 0);
            return;
        }
        if (type >= 2 && type <= 5) { m_curves.insert(name); return; }
        if (type != 1) return;
        if (const int64_t dt = o.integer("dt"); dt == 1 || dt == 2) {   // affiché en boîte ou en fil de fer : outil de découpe
            m_hidden.insert(name);
            return;
        }
        const Block* me = o.target("data");
        if (!me) { m_unreadable.insert(name); return; }
        MeshData mesh;
        try {
            auto it = m_meshes.find(me);
            if (it == m_meshes.end()) it = m_meshes.emplace(me, readMesh(*me)).first;
            mesh = it->second;
        } catch (const FormatError&) {
            m_unreadable.insert(name);
            return;
        }
        applyModifiers(o, b, mesh, name);
        if (mesh.triangles.empty()) return;
        Part p;
        p.name = name;
        p.assembly = group.empty() ? collection(b) : group;
        p.nodes.reserve(mesh.points.size());
        for (const Point& q : mesh.points) {
            p.nodes.push_back(m * q);
            for (const double c : p.nodes.back()) if (!std::isfinite(c)) { m_unreadable.insert(name); return; }
        }
        if (determinant(m) < 0) for (auto& t : mesh.triangles) std::swap(t[1], t[2]);
        p.triangles = std::move(mesh.triangles);
        out.push_back(std::move(p));
    }

    void instance(const View& c, const Matrix& m, const std::vector<std::string>& group, int depth, std::vector<Part>& out, int nested) {
        if (nested > 16) return;
        each(c.sub("gobject"), [&](const View& k) {
            const Block* o = k.target("ob");
            if (o && !(f.view(*o).integer("restrictflag") & 1)) addObject(*o, m, group, depth, out);
        });
        each(c.sub("children"), [&](const View& k) {
            const View child = k.follow("collection");
            if (child && !(child.integer("flag") & 1)) instance(child, m, group, depth, out, nested + 1);
        });
    }

    std::vector<std::string> collection(const Block& o) const {
        const auto it = m_collections.find(o.address);
        return it == m_collections.end() ? std::vector<std::string>() : it->second;
    }

    void applyModifiers(const View& o, const Block& b, MeshData& mesh, const std::string& name) {
        each(o.sub("modifiers"), [&](const View& any) {
            // Une liste chaînée pointe vers des structures différentes, qui commencent toutes par ModifierData.
            const View md = any.has("modifier") ? any.sub("modifier") : any;
            if (!(md.integer("mode") & 1)) return;   // désactivé dans les vues
            const int64_t type = md.integer("type");
            const bool bisect = any.integer("flag") & (7 << 8);
            if (type == 5 && !bisect) { mirror(any, b, mesh); return; }
            // Sans effet sur la forme : arêtes vives, normales, UV, collision, triangulation, groupes de sommets.
            for (const int64_t harmless : {13, 15, 23, 44, 36, 37, 38, 45, 49, 50, 51, 54}) if (type == harmless) return;
            m_modifiers.insert(name + " (" + md.text("name") + ")");
        });
    }

    void mirror(const View& md, const Block& b, MeshData& mesh) {
        Matrix in = identity();
        if (const Block* other = md.target("mirror_ob")) in = inverse(world(*other)) * world(b);
        const int64_t flag = md.integer("flag");
        for (int axis = 0; axis < 3; ++axis) {
            if (!(flag & (1 << (3 + axis)))) {
                // Avant Blender 2.5 : un seul axe, dans « axis ».
                if ((flag & (7 << 3)) || md.integer("axis") != axis) continue;
            }
            Matrix s = identity();
            s[size_t(axis)][size_t(axis)] = -1;
            const Matrix m = inverse(in) * s * in;
            const int n = int(mesh.points.size());
            const size_t t = mesh.triangles.size();
            for (int i = 0; i < n; ++i) mesh.points.push_back(m * mesh.points[size_t(i)]);
            for (size_t i = 0; i < t; ++i) {
                const auto k = mesh.triangles[i];
                mesh.triangles.push_back({k[0] + n, k[2] + n, k[1] + n});
            }
            // Sommets du plan de symétrie réunis avec leur image.
            const double tol = md.number("tolerance");
            if (!(flag & (1 << 7))) {
                std::vector<int> to(mesh.points.size());
                for (int i = 0; i < n; ++i) {
                    const Point &p = mesh.points[size_t(i)], &q = mesh.points[size_t(i + n)];
                    const double d = std::hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]);
                    to[size_t(i)] = i;
                    to[size_t(i + n)] = d <= tol ? i : i + n;
                    if (d <= tol) for (size_t k = 0; k < 3; ++k) mesh.points[size_t(i)][k] = (p[k] + q[k]) / 2;
                }
                for (auto& k : mesh.triangles) for (int& i : k) i = to[size_t(i)];
            }
        }
    }

    // Tableau d'un maillage : attribut (Blender 5), sinon couche « CustomData ».
    struct Array {
        const Block* data = nullptr;
        bool single = false;
    };

    Array attribute(const View& mesh, const std::string& layers, const std::string& name) const {
        if (const View store = mesh.sub("attribute_storage")) {
            if (const Block* list = store.target("dna_attributes")) {
                for (int64_t i = 0; i < store.integer("dna_attributes_num"); ++i) {
                    const View a = f.viewAs(*list, "Attribute", size_t(i));
                    if (!a) break;
                    const Block* n = a.target("name");
                    if (!n || n->data.substr(0, n->data.find('\0')) != name) continue;
                    const Block* d = a.target("data");
                    if (!d) return {};
                    const bool one = a.integer("storage_type") == 1;
                    const View v = f.viewAs(*d, one ? "AttributeSingle" : "AttributeArray");
                    return {v.target("data"), one || v.integer("is_single") != 0};
                }
            }
        }
        const View cd = mesh.sub(layers);
        if (const Block* list = cd ? cd.target("layers") : nullptr)
            for (int64_t i = 0; i < cd.integer("totlayer"); ++i) {
                const View l = f.viewAs(*list, "CustomDataLayer", size_t(i));
                if (!l) break;
                if (l.text("name") == name) return {l.target("data"), false};
            }
        return {};
    }

    MeshData readMesh(const Block& b) const {
        const View me = f.view(b);
        MeshData out;
        const int64_t nv = me.integer("totvert");
        if (!me || nv < 0 || size_t(nv) > f.size() / 12) throw FormatError{"mesh"};
        out.points.resize(size_t(nv));
        if (const Array pos = attribute(me, "vdata", "position"); pos.data) {   // depuis 3.5
            for (size_t i = 0; i < size_t(nv); ++i)
                for (size_t k = 0; k < 3; ++k) out.points[i][k] = f.read(pos.data->data, (pos.single ? k : i * 3 + k) * 4, "float");
        } else if (const Block* v = me.target("mvert")) {
            for (size_t i = 0; i < size_t(nv); ++i) {
                const View co = f.viewAs(*v, "MVert", i);
                if (!co) throw FormatError{"mvert"};
                for (size_t k = 0; k < 3; ++k) out.points[i][k] = co.number("co", k);
            }
        } else if (nv > 0) {
            throw FormatError{"position"};
        }

        std::vector<int> poly;
        const auto close = [&] {
            for (const int i : poly) if (i < 0 || i >= nv) throw FormatError{"index"};
            triangulate(poly, out.points, out.triangles);
            poly.clear();
        };
        const int64_t faces = me.integer("totpoly"), corners = me.integer("totloop");
        if (faces > 0) {   // depuis 2.63 : polygones
            const Array vert = attribute(me, "ldata", ".corner_vert");   // depuis 3.6
            const Block *loops = me.target("mloop"), *polys = me.target("mpoly"), *offsets = me.target("poly_offset_indices");
            if ((!vert.data && !loops) || (!offsets && !polys)) throw FormatError{"loops"};
            const auto corner = [&](int64_t i) -> int {
                if (i < 0 || i >= corners) throw FormatError{"corner"};
                if (vert.data) return int(f.read(vert.data->data, vert.single ? 0 : size_t(i) * 4, "int"));
                const View l = f.viewAs(*loops, "MLoop", size_t(i));
                if (!l) throw FormatError{"mloop"};
                return int(l.integer("v"));
            };
            for (int64_t i = 0; i < faces; ++i) {
                int64_t from = 0, to = 0;
                if (offsets) {
                    from = int64_t(f.read(offsets->data, size_t(i) * 4, "int"));
                    to = int64_t(f.read(offsets->data, size_t(i + 1) * 4, "int"));
                } else {
                    const View p = f.viewAs(*polys, "MPoly", size_t(i));
                    if (!p) throw FormatError{"mpoly"};
                    from = p.integer("loopstart");
                    to = from + p.integer("totloop");
                }
                if (from < 0 || to > corners) throw FormatError{"poly"};
                for (int64_t k = from; k < to; ++k) poly.push_back(corner(k));
                close();
            }
        } else if (const Block* old = me.target("mface")) {   // jusqu'à 2.62 : triangles et quadrilatères
            for (int64_t i = 0; i < me.integer("totface"); ++i) {
                const View p = f.viewAs(*old, "MFace", size_t(i));
                if (!p) throw FormatError{"mface"};
                for (const char* k : {"v1", "v2", "v3", "v4"}) poly.push_back(int(p.integer(k)));
                if (poly[3] == 0) poly.pop_back();   // triangle
                close();
            }
        }
        return out;
    }
};

} // namespace

Result readBlendData(std::string data, std::vector<Part>& out) {
    out.clear();
    try {
        return Importer(std::move(data)).run(out);
    } catch (const FormatError& e) {
        out.clear();
        return {false, e.what};
    } catch (const std::exception& e) {
        out.clear();
        return {false, trf("Fichier Blender abîmé ou d'une version inconnue (%1).", {e.what()})};
    }
}

Result readBlend(const std::string& path, std::vector<Part>& out) {
    out.clear();
    std::ifstream f(std::filesystem::path(reinterpret_cast<const char8_t*>(path.c_str())), std::ios::binary | std::ios::ate);
    if (!f) return {false, trf("Impossible de lire le fichier : %1", {path})};
    std::string d(size_t(f.tellg()), '\0');
    f.seekg(0);
    if (!f.read(d.data(), std::streamsize(d.size()))) return {false, trf("Impossible de lire le fichier : %1", {path})};
    return readBlendData(std::move(d), out);
}

} // namespace blend
