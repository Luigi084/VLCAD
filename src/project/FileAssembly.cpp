#include "FileAssembly.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <cstdio>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopLoc_Location.hxx>

#include "core/I18n.h"
#include "geom/Feature.h"
#include "geom/MeshIO.h"
#include "geom/ShapeIO.h"

namespace cao::project {

namespace {

constexpr int kAssemblyVersion = 3;   // 2 : contraintes sur arêtes et sommets, bornes min / max (bêta 0.14)
                                      // 3 : répétitions de composants paramétriques (bêta 0.16)
constexpr const char* kAssemblyFormat = "VLCAD-assembly";

ProjectResult fail(const QString& msg) {
    ProjectResult r;
    r.message = msg;
    return r;
}

ProjectResult ok() {
    ProjectResult r;
    r.ok = true;
    return r;
}

QString key(const QString& absPath) {   // comparaison de chemins (Windows : sans casse)
#ifdef Q_OS_WIN
    return QDir::cleanPath(absPath).toLower();
#else
    return QDir::cleanPath(absPath);
#endif
}

long long fileTime(const QString& path) {
    const QFileInfo fi(path);
    return fi.exists() ? fi.lastModified().toMSecsSinceEpoch() : 0;
}

bool isIdentity(const gp_Trsf& t) {
    const gp_XYZ v = t.TranslationPart();
    if (v.Modulus() > 1e-12) return false;
    for (int r = 1; r <= 3; ++r)
        for (int c = 1; c <= 3; ++c)
            if (std::abs(t.Value(r, c) - (r == c ? 1.0 : 0.0)) > 1e-12) return false;
    return true;
}

QJsonArray trsfToJson(const gp_Trsf& t) {
    QJsonArray a;
    for (int r = 1; r <= 3; ++r)
        for (int c = 1; c <= 4; ++c) a.append(t.Value(r, c));
    return a;
}

bool trsfFromJson(const QJsonValue& v, gp_Trsf& t) {
    t = gp_Trsf();
    if (v.isUndefined() || v.isNull()) return true;
    const QJsonArray a = v.toArray();
    if (a.size() != 12) return false;
    double m[12];
    for (int i = 0; i < 12; ++i) {
        if (!a[i].isDouble()) return false;
        m[i] = a[i].toDouble();
    }
    try {
        t.SetValues(m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10], m[11]);
    } catch (...) {
        return false;   // matrice non orthogonale
    }
    return true;
}

// Contenu du fichier d'une pièce : la pièce sans sa position dans l'assemblage (P). Position : l'emplacement d'une
// pièce sans historique, la fonction « Déplacement » finale d'une pièce paramétrique.
geom::Part contentOf(const geom::Part& p, gp_Trsf& P) {
    geom::Part c = p;
    P = gp_Trsf();
    if (p.history.empty()) {
        if (!p.shape.IsNull()) {
            P = p.shape.Location().Transformation();
            c.shape = p.shape.Located(TopLoc_Location());
        }
    } else if (p.history.back().kind == geom::FeatureKind::Move) {
        P = geom::moveTransform(p.history.back());
        c.history.pop_back();
        c.shape = geom::rigidMoved(p.shape, P.Inverted());
    }
    c.name = p.product.empty() ? p.name : p.product;
    c.product.clear();
    c.assembly.clear();
    c.id = 1;
    c.visible = true;
    c.fixed = false;
    c.file.clear();
    c.fileSig.clear();
    c.fileTime = 0;
    return c;
}

// Exemplaire d'un contenu à la position P.
geom::Part instanceOf(const geom::Part& content, const gp_Trsf& P) {
    geom::Part p = content;
    if (isIdentity(P)) return p;
    if (p.history.empty()) {
        p.shape = content.shape.Moved(TopLoc_Location(P));
    } else {
        geom::Feature mv;
        mv.kind = geom::FeatureKind::Move;
        mv.op = geom::FeatureOp::Add;
        mv.name = vt("Position dans l'assemblage").toStdString();
        geom::setMoveTransform(mv, P);
        p.history.push_back(mv);   // fonction à part : la dernière fonction de la pièce reste la sienne
        p.shape = geom::rigidMoved(content.shape, P);
    }
    return p;
}

QJsonObject withoutStamps(QJsonObject o) {
    o.remove("savedAt");
    o.remove("createdBy");
    return o;
}

bool writeBytes(const QString& path, const QByteArray& bytes, QString& err) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);   // écriture atomique
    if (!f.open(QIODevice::WriteOnly)) {
        err = vt("Impossible d'écrire « %1 » : %2").arg(path, f.errorString());
        return false;
    }
    if (f.write(bytes) != bytes.size() || !f.commit()) {
        err = vt("Écriture de « %1 » incomplète : %2").arg(path, f.errorString());
        return false;
    }
    return true;
}

QString sanitize(const std::string& name, const QString& fallback) {
    QString s = QString::fromStdString(name).trimmed();
    for (QChar& ch : s)
        if (ch.unicode() < 32 || QStringLiteral("\\/:*?\"<>|").contains(ch)) ch = QLatin1Char('_');
    while (s.endsWith(QLatin1Char('.')) || s.endsWith(QLatin1Char(' '))) s.chop(1);
    return s.isEmpty() ? fallback : s;
}

QString stepPathOf(const QString& partPath) {
    const QFileInfo fi(partPath);
    return fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(".step");
}

QByteArray partFileJson(const geom::Part& content, const std::vector<geom::NamedValue>& vars, const QString& createdBy) {
    ProjectData pd;
    pd.parts = {content};
    pd.variables = vars;
    QJsonObject root = QJsonDocument::fromJson(projectToJson(pd, createdBy)).object();
    root["kind"] = QStringLiteral("part");
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

bool writePart(const QString& path, const geom::Part& content, const std::vector<geom::NamedValue>& vars,
               const QString& createdBy, QString& err) {
    if (!writeBytes(path, partFileJson(content, vars, createdBy), err)) return false;
    if (geom::containsMesh(content.shape)) return true;   // maillage importé : pas de STEP possible
    // STEP à côté, pour les autres logiciels (SolidWorks…) : géométrie seule, au nom de la pièce.
    const geom::IoResult r = geom::writeStepParts(stepPathOf(path).toStdString(), {{content.name, content.shape}});
    if (!r.ok) {
        err = vt("Pièce enregistrée, mais son STEP n'a pas pu l'être : %1").arg(QString::fromStdString(r.message));
        return false;
    }
    return true;
}

// Chemin libre pour un nouveau fichier : « base.ext », sinon « base (2).ext »… (ni déjà pris dans cet enregistrement,
// ni un fichier existant qui n'appartient pas au document).
QString freePath(const QString& dir, const QString& base, const char* ext, const std::set<QString>& ours, std::set<QString>& used) {
    for (int n = 1;; ++n) {
        const QString name = n == 1 ? base : QStringLiteral("%1 (%2)").arg(base).arg(n);
        const QString p = QDir::cleanPath(dir + QLatin1Char('/') + name + QLatin1Char('.') + QLatin1String(ext));
        const QString k = key(p);
        if (used.count(k)) continue;
        if (QFileInfo::exists(p) && !ours.count(k)) continue;
        used.insert(k);
        return p;
    }
}

bool hasPrefix(const std::vector<std::string>& path, const std::vector<std::string>& prefix) {
    return path.size() >= prefix.size() && std::equal(prefix.begin(), prefix.end(), path.begin());
}

// Exemplaire décrit par un composant de .vlasm, à partir du contenu de son fichier.
bool partFromComponent(const QJsonObject& c, const ProjectData& fileData, const QString& file, const std::vector<std::string>& group,
                       geom::Part& p, const gp_Trsf& T = gp_Trsf()) {
    gp_Trsf P;
    if (fileData.parts.size() != 1 || !trsfFromJson(c.value("placement"), P)) return false;
    P = T.Multiplied(P);   // sous-ensemble placé : sa position s'ajoute
    const geom::Part& content = fileData.parts.front();
    p = instanceOf(content, P);
    const std::string name = c.value("name").toString().trimmed().toStdString();
    p.name = name.empty() ? content.name : name;
    p.product = content.name;
    p.assembly = group;
    p.visible = c.value("visible").toBool(true);
    if (c.contains("color")) {
        bool okc = false;
        const int rgb = c.value("color").toString().mid(1).toInt(&okc, 16);
        p.color = okc ? rgb : -1;
    }
    p.fixed = c.value("fixed").toBool(false);
    p.file = file.toStdString();
    p.fileTime = fileTime(file);
    p.fileSig = partSignature(p);
    return true;
}

// Arbre lu : pièce (index dans out.parts) ou sous-ensemble ; -1 sans enfant : composant manquant.
struct Node {
    int part = -1;
    int missing = -1;   // composant introuvable : indice dans FileLinks::missing
    std::vector<Node> kids;
};

struct Loader {
    ProjectData& out;
    FileLinks& links;
    AssemblyReport& report;
    const LocateFile& locate;
    std::map<QString, ProjectData> cache;   // fichier pièce -> contenu (exemplaires : géométrie partagée)
    std::vector<QString> stack;             // assemblages en cours de lecture (boucles)
    std::map<QString, QString> decided;     // fichier introuvable -> réponse déjà donnée (une question par fichier)

    QString resolve(const QJsonObject& c, const QString& dir) {
        const QString rel = c.value("file").toString().replace(QLatin1Char('\\'), QLatin1Char('/'));
        const QString abs = c.value("absolute").toString();
        const QString first = rel.isEmpty() ? abs : QDir::cleanPath(QDir(dir).absoluteFilePath(rel));
        if (!first.isEmpty() && QFileInfo(first).isFile()) return first;
        const QString shown = QFileInfo(rel.isEmpty() ? abs : rel).fileName();
        if (!abs.isEmpty() && QFileInfo(abs).isFile()) {
            report.relocated << vt("%1 : retrouvé par son chemin absolu (%2)").arg(shown, abs);
            return QDir::cleanPath(abs);
        }
        const QString here = QDir::cleanPath(dir + QLatin1Char('/') + shown);
        if (!shown.isEmpty() && QFileInfo(here).isFile()) {
            report.relocated << vt("%1 : retrouvé dans le dossier de l'assemblage").arg(shown);
            return here;
        }
        const QString wanted = first.isEmpty() ? shown : first;
        if (const auto d = decided.find(key(wanted)); d != decided.end()) return d->second;   // autre exemplaire
        QString found;
        if (locate) {
            const QString chosen = locate(wanted);
            if (!chosen.isEmpty() && QFileInfo(chosen).isFile()) {
                report.relocated << vt("%1 : relocalisé (%2)").arg(shown, chosen);
                found = QDir::cleanPath(QFileInfo(chosen).absoluteFilePath());
            }
        }
        if (found.isEmpty()) report.missing << wanted;
        decided[key(wanted)] = found;
        return found;
    }

    bool partFile(const QString& path, ProjectData*& pd, QString& err) {
        const QString k = key(path);
        auto it = cache.find(k);
        if (it == cache.end()) {
            ProjectData d;
            const ProjectResult r = loadProject(path, d);
            if (!r.ok) {
                err = r.message;
                return false;
            }
            if (d.parts.size() != 1) {
                err = vt("« %1 » contient %2 pièces : ce n'est pas un fichier pièce.").arg(path).arg(d.parts.size());
                return false;
            }
            ++report.filesRead;
            it = cache.emplace(k, std::move(d)).first;
        }
        pd = &it->second;
        return true;
    }

    ProjectResult load(const QString& path, const std::vector<std::string>& group, bool top, Node& node, const gp_Trsf& T = gp_Trsf()) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) return fail(vt("Impossible de lire « %1 » : %2").arg(path, f.errorString()));
        QJsonParseError perr;
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &perr);
        const QJsonObject root = doc.object();
        if (doc.isNull() || root.value("format").toString() != QLatin1String(kAssemblyFormat))
            return fail(vt("« %1 » n'est pas un assemblage VLCAD.").arg(path));
        if (root.value("version").toInt(0) > kAssemblyVersion)
            return fail(vt("L'assemblage « %1 » a été créé par une version plus récente de VLCAD. Mettez VLCAD à jour.").arg(path));
        ++report.filesRead;
        stack.push_back(key(path));
        const QString dir = QFileInfo(path).absolutePath();
        const QJsonArray comps = root.value("components").toArray();
        for (const QJsonValue& v : comps) {
            const QJsonObject c = v.toObject();
            Node n;
            const bool isAsm = c.value("type").toString() == QLatin1String("assembly");
            const QString file = resolve(c, dir);
            if (file.isEmpty()) {
                links.missing.push_back({group, c});
                n.missing = static_cast<int>(links.missing.size()) - 1;
                node.kids.push_back(n);
                continue;
            }
            if (isAsm) {
                if (std::find(stack.begin(), stack.end(), key(file)) != stack.end()) {
                    report.warnings << vt("« %1 » se contient lui-même : ignoré.").arg(file);
                    links.missing.push_back({group, c});
                    n.missing = static_cast<int>(links.missing.size()) - 1;
                    node.kids.push_back(n);
                    continue;
                }
                std::string name = c.value("name").toString().trimmed().toStdString();
                if (name.empty()) name = QFileInfo(file).completeBaseName().toStdString();
                std::vector<std::string> sub = group;
                sub.push_back(name);
                links.groupFiles[sub] = file;
                gp_Trsf Tc;   // exemplaire de sous-ensemble placé ailleurs
                if (!trsfFromJson(c.value("placement"), Tc)) {
                    report.warnings << vt("« %1 » : position illisible.").arg(file);
                    links.missing.push_back({group, c});
                    n.missing = static_cast<int>(links.missing.size()) - 1;
                    node.kids.push_back(n);
                    continue;
                }
                const ProjectResult r = load(file, sub, false, n, T.Multiplied(Tc));
                if (!r.ok) {
                    report.warnings << r.message;
                    links.missing.push_back({group, c});
                    n.missing = static_cast<int>(links.missing.size()) - 1;
                    n.kids.clear();
                } else if (n.kids.empty()) {
                    out.emptyGroups.push_back(sub);   // sous-ensemble vide (bêta 0.11)
                }
                node.kids.push_back(std::move(n));
                continue;
            }
            ProjectData* pd = nullptr;
            QString err;
            geom::Part p;
            if (!partFile(file, pd, err) || !partFromComponent(c, *pd, file, group, p, T)) {
                report.warnings << (err.isEmpty() ? vt("« %1 » : position illisible.").arg(file) : err);
                links.missing.push_back({group, c});
                n.missing = static_cast<int>(links.missing.size()) - 1;
                node.kids.push_back(n);
                continue;
            }
            p.id = static_cast<unsigned>(out.parts.size() + 1);
            for (const geom::NamedValue& nv : pd->variables)   // cotes nommées de la pièce : si l'assemblage ne les a pas
                if (std::none_of(out.variables.begin(), out.variables.end(), [&nv](const geom::NamedValue& x) { return x.name == nv.name; }))
                    out.variables.push_back(nv);
            n.part = static_cast<int>(out.parts.size());
            out.parts.push_back(std::move(p));
            node.kids.push_back(n);
        }
        if (top) {
            // Contraintes : pièces désignées par leur chemin dans l'arbre (indices des composants).
            // Bout d'une contrainte : pièce présente, ou pièce d'un composant introuvable (bêta 0.11 : contrainte
            // gardée en attente au lieu d'être écartée).
            auto endOf = [&](const QJsonValue& r, MateEnd& e) {
                const Node* cur = &node;
                const QJsonArray path = r.toArray();
                if (path.isEmpty()) return false;
                for (int j = 0; j < path.size(); ++j) {
                    const int k = path[j].toInt(-1);
                    if (k < 0 || k >= static_cast<int>(cur->kids.size())) return false;
                    cur = &cur->kids[static_cast<size_t>(k)];
                    if (cur->missing >= 0) {
                        e.missing = cur->missing;
                        for (int q = j + 1; q < path.size(); ++q) e.sub.push_back(path[q].toInt(-1));
                        return true;
                    }
                }
                if (cur->part < 0) return false;
                e.part = out.parts[static_cast<size_t>(cur->part)].id;
                return true;
            };
            for (const QJsonValue& v : root.value("mates").toArray()) {
                const QJsonObject mo = v.toObject();
                PendingMate pm;
                pm.mate = mo;
                if (!endOf(mo.value("a").toObject().value("component"), pm.a) || !endOf(mo.value("b").toObject().value("component"), pm.b)) {
                    ++out.matesDropped;
                    continue;
                }
                if (pm.a.missing >= 0 || pm.b.missing >= 0) {
                    links.pendingMates.push_back(std::move(pm));
                    ++report.matesPending;
                    continue;
                }
                geom::Mate m;
                if (pendingToMate(pm, m)) out.mates.push_back(std::move(m));
                else ++out.matesDropped;
            }
            for (const QJsonValue& v : root.value("patterns").toArray()) {   // bêta 0.16
                geom::ComponentPattern pt;
                if (patternFromJson(v.toObject(), [&](const QJsonValue& r, unsigned& id) {
                        MateEnd e;
                        if (!r.isArray() || !endOf(r, e) || e.missing >= 0) return false;
                        id = e.part;
                        return true;
                    }, pt))
                    out.patterns.push_back(std::move(pt));
                else
                    report.warnings << vt("Répétition de composants illisible ou pièce répétée introuvable : ignorée.");
            }
            if (root.contains("document")) {   // plans, axes, points, cotes nommées, esquisse
                ProjectData extras;
                const ProjectResult r = projectFromJson(QJsonDocument(root.value("document").toObject()).toJson(), extras);
                if (!r.ok) {
                    report.warnings << r.message;
                } else {
                    out.refPlanes = extras.refPlanes;
                    out.refAxes = extras.refAxes;
                    out.refPoints = extras.refPoints;
                    for (const geom::NamedValue& nv : extras.variables) {   // celles de l'assemblage priment
                        auto it = std::find_if(out.variables.begin(), out.variables.end(), [&nv](const geom::NamedValue& x) { return x.name == nv.name; });
                        if (it != out.variables.end()) *it = nv;
                        else out.variables.push_back(nv);
                    }
                    out.sketch = extras.sketch;
                    out.drawing = extras.drawing;   // mise en plan (bêta 0.11)
                    if (out.sketch.target >= static_cast<int>(out.parts.size())) out.sketch.target = -1;
                }
            }
            out.createdBy = root.value("createdBy").toString();
        }
        stack.pop_back();
        return ok();
    }
};

} // namespace

std::string partSignature(const geom::Part& p) {
    gp_Trsf P;
    geom::Part c = contentOf(p, P);
    c.color = -1;   // couleur : propre à chaque exemplaire
    // Géométrie à part : identité de la forme (l'objet partagé par les exemplaires, remplacé par toute modification)
    // et nombre de faces, arêtes, sommets. Le contenu binaire ne convient pas : le maillage d'affichage et les
    // contrôles d'OpenCASCADE changent des indicateurs internes de la forme sans la modifier.
    std::string geo;
    auto fingerprint = [&geo](const TopoDS_Shape& sh) {
        if (sh.IsNull()) return;
        TopTools_IndexedMapOfShape f, e, v;
        TopExp::MapShapes(sh, TopAbs_FACE, f);
        TopExp::MapShapes(sh, TopAbs_EDGE, e);
        TopExp::MapShapes(sh, TopAbs_VERTEX, v);
        char buf[96];
        std::snprintf(buf, sizeof buf, "%p/%d/%d/%d/%d;", static_cast<const void*>(sh.TShape().get()), static_cast<int>(sh.Orientation()),
                      f.Extent(), e.Extent(), v.Extent());
        geo += buf;
    };
    if (c.history.empty()) fingerprint(c.shape);
    for (geom::Feature& f : c.history) {
        fingerprint(f.shape);
        f.shape = TopoDS_Shape();
    }
    c.shape = TopoDS_Shape();
    ProjectData pd;
    pd.parts = {c};
    QJsonObject o = withoutStamps(QJsonDocument::fromJson(projectToJson(pd)).object());
    o.remove("geometry");
    o.remove("historyGeometry");
    QCryptographicHash h(QCryptographicHash::Sha1);
    h.addData(QJsonDocument(o).toJson(QJsonDocument::Compact));
    h.addData(QByteArray::fromStdString(geo));
    return h.result().toHex().toStdString();
}

ProjectResult loadPartFile(const QString& path, ProjectData& out) {
    ProjectData d;
    const ProjectResult r = loadProject(path, d);
    if (!r.ok) return r;
    if (d.parts.size() != 1)
        return fail(vt("« %1 » contient %2 pièces : ce n'est pas un fichier pièce.").arg(path).arg(d.parts.size()));
    geom::Part& p = d.parts.front();
    const QString abs = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    p.file = abs.toStdString();
    p.fileTime = fileTime(abs);
    p.fileSig = partSignature(p);
    out = std::move(d);
    return ok();
}

ProjectResult savePartFile(const QString& path, ProjectData& data, const QString& createdBy) {
    if (data.parts.size() != 1) return fail(vt("Un fichier pièce contient une seule pièce (ici : %1).").arg(data.parts.size()));
    const QString abs = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    geom::Part c = data.parts.front();
    c.assembly.clear();
    c.product.clear();
    c.id = 1;
    c.file.clear();
    c.fileSig.clear();
    QString err;
    if (!writePart(abs, c, data.variables, createdBy, err)) return fail(err);
    geom::Part& p = data.parts.front();
    p.file = abs.toStdString();
    p.fileTime = fileTime(abs);
    p.fileSig = partSignature(p);
    return ok();
}

ProjectResult loadFileAssembly(const QString& path, ProjectData& out, FileLinks& links, AssemblyReport& report, const LocateFile& locate) {
    ProjectData data;
    FileLinks l;
    Loader ld{data, l, report, locate, {}, {}, {}};
    Node root;
    const ProjectResult r = ld.load(QDir::cleanPath(QFileInfo(path).absoluteFilePath()), {}, true, root);
    if (!r.ok) return r;
    if (report.matesPending > 0)
        report.warnings << vt("%1 contrainte(s) citant un composant introuvable : gardée(s), elle(s) reviendra(ont) quand il sera "
                              "retrouvé.").arg(report.matesPending);
    out = std::move(data);
    links = std::move(l);
    return ok();
}

bool pendingToMate(const PendingMate& pm, geom::Mate& out) {
    if (pm.a.missing >= 0 || pm.b.missing >= 0 || !pm.a.part || !pm.b.part) return false;
    QJsonObject o = pm.mate;
    for (const char* side : {"a", "b"}) {
        QJsonObject r = o.value(QLatin1String(side)).toObject();
        r["component"] = static_cast<qint64>(side[0] == 'a' ? pm.a.part : pm.b.part);
        o[QLatin1String(side)] = r;
    }
    return mateFromJson(o, QStringLiteral("component"), [](const QJsonValue& v, unsigned& id) {
        id = static_cast<unsigned>(v.toInteger(0));
        return id != 0;
    }, out);
}

std::vector<PendingMate> takePendingMates(FileLinks& links, int k) {
    std::vector<PendingMate> taken, kept;
    for (PendingMate& pm : links.pendingMates) {
        const bool cites = pm.a.missing == k || pm.b.missing == k;
        for (MateEnd* e : {&pm.a, &pm.b})
            if (e->missing > k) --e->missing;
        (cites ? taken : kept).push_back(std::move(pm));
    }
    links.pendingMates = std::move(kept);
    return taken;
}

QString componentLabel(const MissingComponent& m) {
    QString n = m.component.value("name").toString().trimmed();
    if (n.isEmpty()) n = QFileInfo(m.component.value("file").toString().replace(QLatin1Char('\\'), QLatin1Char('/'))).completeBaseName();
    return n;
}

ProjectResult loadMissingComponent(const MissingComponent& mc, const QString& file, ProjectData& out, FileLinks& links,
                                   AssemblyReport& report, const LocateFile& locate, std::map<std::vector<int>, unsigned>* partBySub) {
    const QString abs = QDir::cleanPath(QFileInfo(file).absoluteFilePath());
    ProjectData data;
    FileLinks l;
    if (mc.component.value("type").toString() == QLatin1String("assembly")) {
        gp_Trsf Tc;   // exemplaire de sous-ensemble placé ailleurs
        if (!trsfFromJson(mc.component.value("placement"), Tc)) return fail(vt("« %1 » : position illisible.").arg(abs));
        Loader ld{data, l, report, locate, {}, {}, {}};
        Node root;
        const ProjectResult r = ld.load(abs, {}, true, root, Tc);
        if (!r.ok) return r;
        if (partBySub) {   // chemin dans le composant -> pièce lue (contraintes en attente)
            std::function<void(const Node&, std::vector<int>&)> walk = [&](const Node& n, std::vector<int>& path) {
                if (n.part >= 0) (*partBySub)[path] = data.parts[static_cast<size_t>(n.part)].id;
                for (size_t k = 0; k < n.kids.size(); ++k) {
                    path.push_back(static_cast<int>(k));
                    walk(n.kids[k], path);
                    path.pop_back();
                }
            };
            std::vector<int> path;
            walk(root, path);
        }
        std::vector<std::string> prefix = mc.group;
        prefix.push_back(componentLabel(mc).toStdString());
        for (geom::Part& p : data.parts) p.assembly.insert(p.assembly.begin(), prefix.begin(), prefix.end());
        FileLinks shifted;
        for (const auto& [g, f] : l.groupFiles) {
            std::vector<std::string> a = prefix;
            a.insert(a.end(), g.begin(), g.end());
            shifted.groupFiles[a] = f;
        }
        shifted.groupFiles[prefix] = abs;
        for (MissingComponent m : l.missing) {
            m.group.insert(m.group.begin(), prefix.begin(), prefix.end());
            shifted.missing.push_back(m);
        }
        data.refPlanes.clear();   // seul l'assemblage principal porte plans, axes, points, esquisse
        data.refAxes.clear();
        data.refPoints.clear();
        data.sketch = {};
        out = std::move(data);
        links = std::move(shifted);
        return ok();
    }
    ProjectData fileData;
    const ProjectResult r = loadProject(abs, fileData);
    if (!r.ok) return r;
    geom::Part p;
    if (!partFromComponent(mc.component, fileData, abs, mc.group, p))
        return fail(fileData.parts.size() != 1 ? vt("« %1 » contient %2 pièces : ce n'est pas un fichier pièce.").arg(abs).arg(fileData.parts.size())
                                               : vt("« %1 » : position illisible.").arg(abs));
    p.id = 1;
    data.parts.push_back(std::move(p));
    data.variables = fileData.variables;
    if (partBySub) (*partBySub)[{}] = 1;
    out = std::move(data);
    links = {};
    return ok();
}

ProjectResult packAndGo(const QString& folder, const QString& name, const ProjectData& data, const FileLinks& links,
                        AssemblyReport& report, const QString& createdBy, QString* topPath) {
    const QString dir = QDir::cleanPath(QFileInfo(folder).absoluteFilePath());
    if (!QDir().mkpath(dir)) return fail(vt("Impossible de créer le dossier « %1 ».").arg(dir));
    // Copie : aucune pièce ni aucun sous-ensemble lié, tout est écrit dans le dossier (bibliothèque comprise).
    ProjectData copy = data;
    for (geom::Part& p : copy.parts) {
        p.file.clear();
        p.fileSig.clear();
        p.fileTime = 0;
    }
    FileLinks l;
    l.missing = links.missing;   // introuvables : gardés tels quels (leur chemin absolu reste valable s'ils réapparaissent)
    l.pendingMates = links.pendingMates;
    std::set<QString> none, used;
    const QString top = freePath(dir, sanitize(name.toStdString(), QStringLiteral("Assemblage")), kAssemblyExtension, none, used);
    if (topPath) *topPath = top;
    const ProjectResult r = saveFileAssembly(top, copy, l, report, createdBy);
    if (r.ok && !links.missing.empty())
        report.warnings << vt("%1 composant(s) introuvable(s) non copié(s) : leur référence est gardée dans la copie.").arg(links.missing.size());
    return r;
}

ProjectResult saveFileAssembly(const QString& path, ProjectData& data, FileLinks& links, AssemblyReport& report, const QString& createdBy) {
    const QString top = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    const QString dir = QFileInfo(top).absolutePath();
    std::vector<geom::Part>& parts = data.parts;
    const size_t n = parts.size();

    std::set<QString> ours, used;   // fichiers du document ; fichiers attribués par cet enregistrement
    for (const geom::Part& p : parts)
        if (!p.file.empty()) ours.insert(key(QString::fromStdString(p.file)));
    for (const auto& [g, f] : links.groupFiles) ours.insert(key(f));
    ours.insert(key(top));
    used.insert(key(top));
    for (const auto& [g, f] : links.groupFiles) used.insert(key(f));
    for (const geom::Part& p : parts)
        if (!p.file.empty()) used.insert(key(QString::fromStdString(p.file)));

    std::vector<std::string> sigs(n);
    for (size_t i = 0; i < n; ++i) sigs[i] = partSignature(parts[i]);
    QString err;
    auto link = [&](size_t i, const QString& file) {
        parts[i].file = file.toStdString();
        parts[i].fileSig = partSignature(parts[i]);
        parts[i].fileTime = fileTime(file);
    };

    // 1. Pièces liées à un fichier : réécrit seulement si un exemplaire a changé.
    std::vector<QString> fileOrder;
    std::map<QString, std::vector<size_t>> byFile;
    std::vector<size_t> unlinked;
    for (size_t i = 0; i < n; ++i) {
        if (parts[i].file.empty()) {
            unlinked.push_back(i);
            continue;
        }
        const QString k = key(QString::fromStdString(parts[i].file));
        if (!byFile.count(k)) fileOrder.push_back(k);
        byFile[k].push_back(i);
    }
    for (const QString& k : fileOrder) {
        const std::vector<size_t>& members = byFile[k];
        const QString file = QString::fromStdString(parts[members.front()].file);
        std::vector<std::string> changed;   // empreintes modifiées, dans l'ordre
        for (size_t i : members)
            if (sigs[i] != parts[i].fileSig && std::find(changed.begin(), changed.end(), sigs[i]) == changed.end()) changed.push_back(sigs[i]);
        if (changed.empty()) {
            if (!QFileInfo::exists(file)) changed.push_back(sigs[members.front()]);   // fichier effacé entre-temps : réécrit
            else {
                ++report.unchanged;
                if (!QFileInfo::exists(stepPathOf(file)) && !geom::containsMesh(parts[members.front()].shape)) {   // STEP effacé : refait
                    gp_Trsf P;
                    const geom::Part c = contentOf(parts[members.front()], P);
                    if (geom::writeStepParts(stepPathOf(file).toStdString(), {{c.name, c.shape}}).ok) report.written << stepPathOf(file);
                }
                continue;
            }
        }
        // Le premier contenu modifié garde le fichier ; les exemplaires inchangés le reprennent.
        size_t winner = members.front();
        for (size_t i : members)
            if (sigs[i] == changed.front()) {
                winner = i;
                break;
            }
        gp_Trsf Pw;
        const geom::Part content = contentOf(parts[winner], Pw);
        const long long disk = fileTime(file);
        if (disk && parts[winner].fileTime && disk != parts[winner].fileTime)
            report.warnings << vt("« %1 » avait été modifié par ailleurs depuis l'ouverture : remplacé par la version de cet assemblage.").arg(file);
        if (!writePart(file, content, data.variables, createdBy, err)) return fail(err);
        report.written << file << stepPathOf(file);
        for (size_t i : members) {
            if (sigs[i] == changed.front()) {
                link(i, file);
            } else if (sigs[i] == parts[i].fileSig) {   // exemplaire inchangé : prend le nouveau contenu, à sa position
                gp_Trsf P;
                contentOf(parts[i], P);
                geom::Part u = instanceOf(content, P);
                u.name = parts[i].name;
                u.product = content.name;
                u.assembly = parts[i].assembly;
                u.visible = parts[i].visible;
                u.color = parts[i].color;
                u.fixed = parts[i].fixed;
                u.id = parts[i].id;
                parts[i] = std::move(u);
                link(i, file);
                report.updated.push_back(static_cast<int>(i));
            }
        }
        // Autres contenus modifiés : chacun dans un nouveau fichier.
        for (size_t c = 1; c < changed.size(); ++c) {
            size_t first = members.front();
            for (size_t i : members)
                if (sigs[i] == changed[c]) {
                    first = i;
                    break;
                }
            gp_Trsf P;
            const geom::Part cc = contentOf(parts[first], P);
            const QString nf = freePath(QFileInfo(file).absolutePath(), QFileInfo(file).completeBaseName(), kPartExtension, ours, used);
            if (!writePart(nf, cc, data.variables, createdBy, err)) return fail(err);
            report.written << nf << stepPathOf(nf);
            QStringList names;
            for (size_t i : members)
                if (sigs[i] == changed[c]) {
                    link(i, nf);
                    names << QString::fromStdString(parts[i].name);
                }
            report.warnings << vt("%1 : exemplaires de « %2 » modifiés autrement que les autres, enregistrés dans « %3 ».")
                                   .arg(names.join(QStringLiteral(", ")), QFileInfo(file).fileName(), QFileInfo(nf).fileName());
        }
    }
    // 2. Pièces sans fichier : un fichier par contenu (les exemplaires identiques partagent le leur).
    std::vector<std::string> newSigs;
    std::map<std::string, QString> newFiles;
    for (size_t i : unlinked) {
        auto it = newFiles.find(sigs[i]);
        if (it == newFiles.end()) {
            gp_Trsf P;
            const geom::Part c = contentOf(parts[i], P);
            const QString f = freePath(dir, sanitize(c.name, vt("Pièce")), kPartExtension, ours, used);
            if (!writePart(f, c, data.variables, createdBy, err)) return fail(err);
            report.written << f << stepPathOf(f);
            it = newFiles.emplace(sigs[i], f).first;
        }
        link(i, it->second);
    }

    // 3. Sous-ensembles : un .vlasm chacun ; leurs composants dans l'ordre du document.
    std::vector<std::vector<std::string>> levels{{}};
    auto addLevels = [&levels](const std::vector<std::string>& path) {
        for (size_t d = 1; d <= path.size(); ++d) {
            std::vector<std::string> l(path.begin(), path.begin() + static_cast<std::ptrdiff_t>(d));
            if (std::find(levels.begin(), levels.end(), l) == levels.end()) levels.push_back(l);
        }
    };
    for (const geom::Part& p : parts) addLevels(p.assembly);
    for (const MissingComponent& m : links.missing) addLevels(m.group);
    for (const auto& g : data.emptyGroups) addLevels(g);   // sous-ensembles vides (bêta 0.11) : un .vlasm sans composant
    struct Entry {
        int part = -1;                     // pièce, ou
        std::vector<std::string> group;    // sous-ensemble
    };
    std::map<std::vector<std::string>, std::vector<Entry>> entries;
    for (size_t i = 0; i < n; ++i) {
        const auto& a = parts[i].assembly;
        for (size_t d = 0; d <= a.size(); ++d) {
            const std::vector<std::string> l(a.begin(), a.begin() + static_cast<std::ptrdiff_t>(d));
            auto& list = entries[l];
            if (d == a.size()) {
                list.push_back({static_cast<int>(i), {}});
            } else {
                const std::vector<std::string> g(a.begin(), a.begin() + static_cast<std::ptrdiff_t>(d + 1));
                if (std::none_of(list.begin(), list.end(), [&g](const Entry& e) { return e.part < 0 && e.group == g; })) list.push_back({-1, g});
            }
        }
    }
    std::vector<std::vector<std::string>> groupsOnly;   // sous-ensembles qui n'ont plus que des composants manquants, vides
    for (const MissingComponent& m : links.missing) groupsOnly.push_back(m.group);
    for (const auto& g : data.emptyGroups) {
        groupsOnly.push_back(g);
        entries[g];   // niveau présent, sans composant
    }
    for (const auto& gpath : groupsOnly)
        for (size_t d = 0; d < gpath.size(); ++d) {
            const std::vector<std::string> l(gpath.begin(), gpath.begin() + static_cast<std::ptrdiff_t>(d));
            const std::vector<std::string> g(gpath.begin(), gpath.begin() + static_cast<std::ptrdiff_t>(d + 1));
            auto& list = entries[l];
            if (std::none_of(list.begin(), list.end(), [&g](const Entry& e) { return e.part < 0 && e.group == g; })) list.push_back({-1, g});
        }
    // Exemplaires d'un sous-ensemble (« Roue (1) », « Roue (2) ») : même composition, chaque pièce avec la même
    // empreinte, et une seule transformation T qui amène les pièces du premier sur celles du second. Le second est
    // alors écrit comme le même .vlasm placé en T. Pris en compte : deux sous-ensembles liés au même fichier, ou deux
    // sous-ensembles sans fichier de même nom (au numéro près).
    std::set<std::vector<std::string>> withMissing;   // sous-ensembles contenant un composant introuvable
    for (const MissingComponent& m : links.missing)
        for (size_t d = 1; d <= m.group.size(); ++d) withMissing.insert({m.group.begin(), m.group.begin() + static_cast<std::ptrdiff_t>(d)});
    std::function<bool(const std::vector<std::string>&, const std::vector<std::string>&, gp_Trsf&, bool&)> sameGroup =
        [&](const std::vector<std::string>& a, const std::vector<std::string>& b, gp_Trsf& T, bool& haveT) {
            if (withMissing.count(a) || withMissing.count(b)) return false;
            const auto& ea = entries[a];
            const auto& eb = entries[b];
            if (ea.size() != eb.size()) return false;
            for (size_t k = 0; k < ea.size(); ++k) {
                if ((ea[k].part < 0) != (eb[k].part < 0)) return false;
                if (ea[k].part < 0) {
                    if (!sameGroup(ea[k].group, eb[k].group, T, haveT)) return false;
                    continue;
                }
                const size_t ia = static_cast<size_t>(ea[k].part), ib = static_cast<size_t>(eb[k].part);
                if (parts[ia].file != parts[ib].file || sigs[ia] != sigs[ib]) return false;
                gp_Trsf Pa, Pb;
                contentOf(parts[ia], Pa);
                contentOf(parts[ib], Pb);
                if (!haveT) {
                    T = Pb.Multiplied(Pa.Inverted());
                    haveT = true;
                }
                const gp_Trsf Q = T.Multiplied(Pa);
                for (int r = 1; r <= 3; ++r)
                    for (int c = 1; c <= 4; ++c)
                        if (std::abs(Q.Value(r, c) - Pb.Value(r, c)) > 1e-6) return false;
            }
            return haveT;
        };
    auto baseName = [](const std::string& name) {   // « Roue (2) » -> « Roue »
        const QString q = QString::fromStdString(name);
        static const QRegularExpression rx(QStringLiteral("^(.*\\S)\\s+\\(\\d+\\)$"));
        const auto m = rx.match(q);
        return (m.hasMatch() ? m.captured(1) : q).toStdString();
    };
    std::map<std::vector<std::string>, std::pair<std::vector<std::string>, gp_Trsf>> instanceOfGroup;   // L -> (L0, T)
    std::vector<std::vector<std::string>> written;   // sous-ensembles écrits (premiers exemplaires)
    for (const auto& l : levels) {
        if (l.empty()) continue;
        bool under = false;   // à l'intérieur d'un exemplaire : écrit par le premier
        for (const auto& [inst, ref] : instanceOfGroup) under = under || (hasPrefix(l, inst) && l != inst);
        if (under) continue;
        const auto fl = links.groupFiles.find(l);
        for (const auto& l0 : written) {
            if (hasPrefix(l, l0) || hasPrefix(l0, l)) continue;
            const auto f0 = links.groupFiles.find(l0);
            const bool linkedSame = fl != links.groupFiles.end() && f0 != links.groupFiles.end() && key(fl->second) == key(f0->second);
            const bool bothNew = fl == links.groupFiles.end() && f0 == links.groupFiles.end() && baseName(l.back()) == baseName(l0.back());
            if (!linkedSame && !bothNew) continue;
            gp_Trsf T;
            bool haveT = false;
            if (sameGroup(l0, l, T, haveT)) {
                instanceOfGroup[l] = {l0, T};
                break;
            }
        }
        if (!instanceOfGroup.count(l)) written.push_back(l);
    }
    // Fichiers : celui du lien, sauf s'il est déjà pris par un autre sous-ensemble écrit (exemplaire devenu différent).
    std::map<std::vector<std::string>, QString> files;
    files[{}] = top;
    std::set<QString> groupTaken;
    for (const auto& l : written) {
        const auto it = links.groupFiles.find(l);
        if (it != links.groupFiles.end() && !groupTaken.count(key(it->second))) {
            files[l] = it->second;
        } else {
            bool shared = false;   // a des exemplaires : nom sans numéro
            for (const auto& [inst, ref] : instanceOfGroup) shared = shared || ref.first == l;
            files[l] = freePath(dir, sanitize(shared ? baseName(l.back()) : l.back(), vt("Sous-ensemble")), kAssemblyExtension, ours, used);
        }
        groupTaken.insert(key(files[l]));
    }
    for (const auto& l : levels) {   // exemplaires et leur contenu : fichiers du premier
        if (l.empty() || files.count(l)) continue;
        for (const auto& [inst, ref] : instanceOfGroup)
            if (hasPrefix(l, inst)) {
                std::vector<std::string> same = ref.first;
                same.insert(same.end(), l.begin() + static_cast<std::ptrdiff_t>(inst.size()), l.end());
                files[l] = files.count(same) ? files[same] : QString();
            }
    }
    // Chemin d'une pièce dans l'arbre d'un niveau (indices des composants).
    std::function<bool(const std::vector<std::string>&, int, QJsonArray&)> indexPath = [&](const std::vector<std::string>& l, int part, QJsonArray& out) {
        const auto& list = entries[l];
        for (size_t k = 0; k < list.size(); ++k) {
            if (list[k].part == part) {
                out.append(static_cast<int>(k));
                return true;
            }
            if (list[k].part < 0 && hasPrefix(parts[static_cast<size_t>(part)].assembly, list[k].group)) {
                out.append(static_cast<int>(k));
                return indexPath(list[k].group, part, out);
            }
        }
        return false;
    };
    // Ordre de lecture (profondeur d'abord) : esquisse de l'assemblage principal rattachée à sa pièce.
    std::vector<int> readOrder;
    std::function<void(const std::vector<std::string>&)> walk = [&](const std::vector<std::string>& l) {
        for (const Entry& e : entries[l]) {
            if (e.part >= 0) readOrder.push_back(e.part);
            else walk(e.group);
        }
    };
    walk({});

    for (auto lit = levels.rbegin(); lit != levels.rend(); ++lit) {   // les sous-ensembles avant leurs parents
        const std::vector<std::string>& l = *lit;
        if (!l.empty() && std::find(written.begin(), written.end(), l) == written.end()) continue;   // exemplaire : déjà écrit
        const QString file = files[l];
        const QDir here(QFileInfo(file).absolutePath());
        QJsonArray comps;
        for (const Entry& e : entries[l]) {
            QJsonObject c;
            if (e.part >= 0) {
                const geom::Part& p = parts[static_cast<size_t>(e.part)];
                gp_Trsf P;
                contentOf(p, P);
                const QString pf = QString::fromStdString(p.file);
                c["type"] = QStringLiteral("part");
                c["name"] = QString::fromStdString(p.name);
                c["file"] = here.relativeFilePath(pf);
                c["absolute"] = pf;
                if (!isIdentity(P)) c["placement"] = trsfToJson(P);
                if (!p.visible) c["visible"] = false;
                if (p.color >= 0) c["color"] = QStringLiteral("#%1").arg(p.color & 0xFFFFFF, 6, 16, QLatin1Char('0'));
                if (p.fixed) c["fixed"] = true;
            } else {
                const QString gf = files[e.group];
                c["type"] = QStringLiteral("assembly");
                c["name"] = QString::fromStdString(e.group.back());
                c["file"] = here.relativeFilePath(gf);
                c["absolute"] = gf;
                if (const auto in = instanceOfGroup.find(e.group); in != instanceOfGroup.end() && !isIdentity(in->second.second))
                    c["placement"] = trsfToJson(in->second.second);
            }
            comps.append(c);
        }
        for (const MissingComponent& m : links.missing)
            if (m.group == l) comps.append(m.component);
        QJsonObject root;
        root["format"] = QString::fromLatin1(kAssemblyFormat);
        root["version"] = (l.empty() && !data.patterns.empty()) || geom::usesMatesBeta16(data.mates) ? 3 : geom::usesMatesBeta14(data.mates) ? 2 : 1;   // 1 : lisible par les versions antérieures
        if (!createdBy.isEmpty()) root["createdBy"] = createdBy;
        root["savedAt"] = QDateTime::currentDateTime().toString(Qt::ISODate);
        root["name"] = l.empty() ? QFileInfo(top).completeBaseName() : QString::fromStdString(l.back());
        root["components"] = comps;
        QJsonArray mates;   // contraintes entre deux pièces de ce sous-ensemble
        for (const geom::Mate& m : data.mates) {
            int ia = -1, ib = -1;
            for (size_t i = 0; i < n; ++i) {
                if (parts[i].id == m.a.part) ia = static_cast<int>(i);
                if (parts[i].id == m.b.part) ib = static_cast<int>(i);
            }
            if (ia < 0 || ib < 0 || !hasPrefix(parts[static_cast<size_t>(ia)].assembly, l) || !hasPrefix(parts[static_cast<size_t>(ib)].assembly, l))
                continue;
            mates.append(mateToJson(m, QStringLiteral("component"), [&](unsigned id) {
                QJsonArray a;
                for (size_t i = 0; i < n; ++i)
                    if (parts[i].id == id) indexPath(l, static_cast<int>(i), a);
                return QJsonValue(a);
            }));
        }
        if (l.empty()) {
            // Contraintes en attente (composant introuvable) : réécrites avec les chemins de ce nouvel enregistrement.
            // Un composant introuvable est écrit après les composants présents de son niveau, dans l'ordre de « missing ».
            auto groupPath = [&](const std::vector<std::string>& g, QJsonArray& out) {
                for (size_t d = 0; d < g.size(); ++d) {
                    const std::vector<std::string> lv(g.begin(), g.begin() + static_cast<std::ptrdiff_t>(d));
                    const std::vector<std::string> sub(g.begin(), g.begin() + static_cast<std::ptrdiff_t>(d + 1));
                    const auto& list = entries[lv];
                    const auto it = std::find_if(list.begin(), list.end(), [&sub](const Entry& e) { return e.part < 0 && e.group == sub; });
                    if (it == list.end()) return false;
                    out.append(static_cast<int>(it - list.begin()));
                }
                return true;
            };
            auto endPath = [&](const MateEnd& e, QJsonArray& out) {
                if (e.missing < 0) {
                    for (size_t i = 0; i < n; ++i)
                        if (parts[i].id == e.part) return indexPath({}, static_cast<int>(i), out);
                    return false;
                }
                if (e.missing >= static_cast<int>(links.missing.size())) return false;
                const MissingComponent& mc = links.missing[static_cast<size_t>(e.missing)];
                if (!groupPath(mc.group, out)) return false;
                int rank = 0;
                for (int k = 0; k < e.missing; ++k) rank += links.missing[static_cast<size_t>(k)].group == mc.group;
                out.append(static_cast<int>(entries[mc.group].size()) + rank);
                for (int q : e.sub) out.append(q);
                return true;
            };
            for (const PendingMate& pm : links.pendingMates) {
                QJsonArray pa, pb;
                if (!endPath(pm.a, pa) || !endPath(pm.b, pb)) continue;
                QJsonObject o = pm.mate, ra = o.value("a").toObject(), rb = o.value("b").toObject();
                ra["component"] = pa;
                rb["component"] = pb;
                o["a"] = ra;
                o["b"] = rb;
                mates.append(o);
            }
        }
        if (!mates.isEmpty()) root["mates"] = mates;
        if (l.empty() && !data.patterns.empty()) {   // répétitions de composants (bêta 0.16), chemins depuis l'assemblage principal
            QJsonArray pats;
            for (const geom::ComponentPattern& pt : data.patterns)
                pats.append(patternToJson(pt, [&](unsigned id) {
                    QJsonArray a;
                    for (size_t i = 0; i < n; ++i)
                        if (parts[i].id == id) indexPath({}, static_cast<int>(i), a);
                    return a.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(a);
                }));
            root["patterns"] = pats;
        }
        if (l.empty()) {   // assemblage principal : plans, axes, points, cotes nommées, esquisse
            ProjectData extras;
            extras.refPlanes = data.refPlanes;
            extras.refAxes = data.refAxes;
            extras.refPoints = data.refPoints;
            extras.variables = data.variables;
            extras.sketch = data.sketch;
            extras.drawing = data.drawing;
            const auto pos = std::find(readOrder.begin(), readOrder.end(), data.sketch.target);
            extras.sketch.target = data.sketch.target < 0 || pos == readOrder.end() ? -1 : static_cast<int>(pos - readOrder.begin());
            root["document"] = withoutStamps(QJsonDocument::fromJson(projectToJson(extras)).object());
        }
        // Inchangé (hors date) : le fichier n'est pas réécrit.
        QFile old(file);
        if (old.open(QIODevice::ReadOnly)) {
            const QJsonObject before = QJsonDocument::fromJson(old.readAll()).object();
            old.close();
            if (withoutStamps(before) == withoutStamps(root)) {
                ++report.unchanged;
                continue;
            }
        }
        if (!writeBytes(file, QJsonDocument(root).toJson(QJsonDocument::Indented), err)) return fail(err);
        report.written << file;
    }
    links.groupFiles.clear();
    for (const auto& [l, f] : files)
        if (!l.empty()) links.groupFiles[l] = f;
    return ok();
}

} // namespace cao::project
