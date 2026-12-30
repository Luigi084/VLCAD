#include "ShapeIO.h"
#include "geom/Text.h"
#include "MeshFacet.h"
#include "MeshIO.h"
#include "OcctAliases.h"

#include <algorithm>
#include <cctype>

#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Builder.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <Poly_Triangulation.hxx>
#include <RWStl.hxx>
#include <TopoDS_Face.hxx>
#include <IFSelect_ReturnStatus.hxx>
#include <Interface_Static.hxx>
#include <STEPControl_Controller.hxx>
#include <STEPControl_Reader.hxx>
#include <STEPControl_Writer.hxx>
#include <Standard_Failure.hxx>
#include <StlAPI_Writer.hxx>
#include <STEPCAFControl_Reader.hxx>
#include <STEPCAFControl_Writer.hxx>
#include <TCollection_ExtendedString.hxx>
#include <TDF_Label.hxx>
#include <TDataStd_Name.hxx>
#include <TDocStd_Document.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <XCAFApp_Application.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>

#include <cstring>
#include <functional>
#include <map>
#include <mutex>

namespace cao::geom {

namespace {
IoResult fail(const std::string& m) { return {false, m}; }
IoResult success() { return {true, {}}; }
IoResult occtError(const Standard_Failure& e) {
    const char* msg = e.GetMessageString();
    return fail(trf("Erreur OpenCASCADE : %1", {msg ? std::string(msg) : tr("inconnue")}));
}
std::string extensionOf(const std::string& path) {
    const auto dot = path.find_last_of('.');
    if (dot == std::string::npos) return {};
    std::string ext = path.substr(dot + 1);
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return std::tolower(c); });
    return ext;
}
std::string toUtf8(const TCollection_ExtendedString& e) {
    std::string s(static_cast<size_t>(e.LengthOfCString()) + 1, '\0');
    Standard_PCharacter buf = s.data();
    e.ToUTF8CString(buf);
    s.resize(std::strlen(s.c_str()));
    return s;
}

std::string labelName(const TDF_Label& label) {
    Handle(TDataStd_Name) n;
    if (!label.FindAttribute(TDataStd_Name::GetID(), n)) return {};
    std::string s = toUtf8(n->Get());
    if (s.rfind("=>[", 0) == 0) return {};   // nom automatique d'instance XCAF, sans intérêt
    return s;
}

// L'application XCAF est un singleton partagé : on sérialise la création / fermeture des documents.
std::mutex& xcafMutex() {
    static std::mutex m;
    return m;
}

struct XcafDoc {
    Handle(XCAFApp_Application) app;
    Handle(TDocStd_Document) doc;
    XcafDoc() {
        std::lock_guard<std::mutex> lock(xcafMutex());
        app = XCAFApp_Application::GetApplication();
        app->NewDocument("MDTV-XCAF", doc);
    }
    ~XcafDoc() {
        std::lock_guard<std::mutex> lock(xcafMutex());
        if (!doc.IsNull() && app->CanClose(doc) == CDM_CCS_OK) app->Close(doc);
    }
};

// Nom d'exemplaire utile : ni vide, ni automatique (« NAUO12 » des écrivains STEP sans nom d'exemplaire).
std::string instanceName(const TDF_Label& comp) {
    std::string s = labelName(comp);
    if (s.size() > 4 && s.compare(0, 4, "NAUO") == 0 && s.find_first_not_of("0123456789", 4) == std::string::npos) return {};
    return s;
}

// path : sous-ensembles au-dessus de label ; name / product : nom de l'exemplaire et de la pièce-type.
void collectLeaves(const Handle(XCAFDoc_ShapeTool)& tool, const TDF_Label& label, const TopLoc_Location& loc,
                   const std::string& name, const std::string& product, std::vector<std::string>& path,
                   std::vector<NamedShape>& out) {
    if (tool->IsAssembly(label)) {
        path.push_back(name.empty() ? tr("Sous-ensemble") : name);
        vlc::occ::LabelSequence comps;
        tool->GetComponents(label, comps, false);
        // Deux exemplaires d'un même sous-ensemble dans le même parent : « Bras (1) », « Bras (2) ».
        std::vector<std::string> names(static_cast<size_t>(comps.Length()));
        std::map<std::string, int> total, seen;
        for (Standard_Integer i = 1; i <= comps.Length(); ++i) {
            TDF_Label ref;
            if (!tool->GetReferredShape(comps.Value(i), ref)) continue;
            std::string n = instanceName(comps.Value(i));
            if (n.empty()) n = labelName(ref);
            names[static_cast<size_t>(i - 1)] = n;
            if (tool->IsAssembly(ref)) ++total[n];
        }
        for (Standard_Integer i = 1; i <= comps.Length(); ++i) {
            const TDF_Label comp = comps.Value(i);
            TDF_Label ref;
            if (!tool->GetReferredShape(comp, ref)) continue;
            std::string childName = names[static_cast<size_t>(i - 1)];
            if (tool->IsAssembly(ref) && total[childName] > 1) childName += " (" + std::to_string(++seen[childName]) + ")";
            collectLeaves(tool, ref, loc * tool->GetLocation(comp), childName, labelName(ref), path, out);
        }
        path.pop_back();
        return;
    }
    TopoDS_Shape shape = tool->GetShape(label);
    if (shape.IsNull()) return;
    if (!loc.IsIdentity()) shape = shape.Moved(loc);
    const std::string base = name.empty() ? (product.empty() ? tr("Pièce") : product) : name;
    const std::vector<NamedShape> bodies = splitSolids(shape, base);
    for (NamedShape ns : bodies) {
        ns.assembly = path;
        // Pièce-type : celle du STEP (une seule) ; corps séparés : chacun est sa propre pièce-type.
        ns.product = bodies.size() == 1 && !product.empty() ? product : ns.name;
        out.push_back(std::move(ns));
    }
}

// Deux pièces portant le même nom reçoivent un suffixe " (2)", " (3)"…
void numberDuplicates(std::vector<NamedShape>& parts) {
    std::map<std::string, int> total, seen;
    for (const auto& p : parts) ++total[p.name];
    for (auto& p : parts) {
        if (total[p.name] < 2) continue;
        const int n = ++seen[p.name];
        p.name += " (" + std::to_string(n) + ")";
    }
}

// Réglage global d'OpenCASCADE, remis à sa valeur à la fin de l'écriture.
struct PcurveMode {
    int before = Interface_Static::IVal("write.surfacecurve.mode");
    explicit PcurveMode(int mode) { Interface_Static::SetIVal("write.surfacecurve.mode", mode); }
    ~PcurveMode() { Interface_Static::SetIVal("write.surfacecurve.mode", before); }
    PcurveMode(const PcurveMode&) = delete;
    PcurveMode& operator=(const PcurveMode&) = delete;
};

} // namespace

std::vector<NamedShape> splitSolids(const TopoDS_Shape& shape, const std::string& baseName) {
    std::vector<NamedShape> out;
    if (shape.IsNull()) return out;
    std::vector<TopoDS_Shape> solids;
    for (TopExp_Explorer ex(shape, TopAbs_SOLID); ex.More(); ex.Next()) solids.push_back(ex.Current());
    if (solids.size() <= 1) {
        out.push_back({baseName, shape});
        return out;
    }
    for (size_t i = 0; i < solids.size(); ++i)
        out.push_back({trf("%1 - corps %2", {baseName, std::to_string(i + 1)}), solids[i]});
    // Éléments non solides restants (surfaces libres, arêtes) : regroupés à part pour ne rien perdre.
    BRep_Builder b;
    TopoDS_Compound rest;
    b.MakeCompound(rest);
    bool hasRest = false;
    for (TopExp_Explorer ex(shape, TopAbs_SHELL, TopAbs_SOLID); ex.More(); ex.Next()) { b.Add(rest, ex.Current()); hasRest = true; }
    for (TopExp_Explorer ex(shape, TopAbs_FACE, TopAbs_SHELL); ex.More(); ex.Next()) { b.Add(rest, ex.Current()); hasRest = true; }
    if (hasRest) out.push_back({trf("%1 - surfaces", {baseName}), rest});
    return out;
}

IoResult readStep(const std::string& path, TopoDS_Shape& out) {
    try {
        STEPControl_Reader reader;
        if (reader.ReadFile(path.c_str()) != IFSelect_RetDone)
            return fail(trf("Fichier STEP illisible ou invalide : %1", {path}));
        if (reader.TransferRoots() <= 0)
            return fail(tr("Le fichier STEP ne contient aucune geometrie exploitable."));
        TopoDS_Shape s = reader.OneShape();
        if (s.IsNull())
            return fail(tr("Le fichier STEP ne contient aucune geometrie exploitable."));
        out = s;
        return success();
    } catch (const Standard_Failure& e) { return occtError(e); }
}

IoResult writeStep(const std::string& path, const TopoDS_Shape& shape) {
    try {
        if (shape.IsNull()) return fail(tr("Aucune geometrie a exporter."));
        STEPControl_Writer writer;
        if (writer.Transfer(shape, STEPControl_AsIs) != IFSelect_RetDone)
            return fail(tr("Echec de la conversion de la geometrie en STEP."));
        if (writer.Write(path.c_str()) != IFSelect_RetDone)
            return fail(trf("Impossible d'écrire le fichier : %1", {path}));
        return success();
    } catch (const Standard_Failure& e) { return occtError(e); }
}

IoResult readStl(const std::string& path, TopoDS_Shape& out) {
    try {
        // RWStl lit directement le maillage (bien plus rapide que StlAPI_Reader sur les gros fichiers).
        Handle(Poly_Triangulation) tri = RWStl::ReadFile(path.c_str());
        if (tri.IsNull())
            return fail(trf("Fichier STL illisible ou invalide : %1", {path}));
        if (tri->NbTriangles() <= 0)
            return fail(tr("Le fichier STL ne contient aucun triangle."));
        // Même représentation que les OBJ / 3MF (arêtes vives nettes à l'affichage).
        TriMesh mesh;
        mesh.nodes.reserve(size_t(tri->NbNodes()));
        for (int i = 1; i <= tri->NbNodes(); ++i) mesh.nodes.push_back(tri->Node(i));
        mesh.triangles.reserve(size_t(tri->NbTriangles()));
        for (int i = 1; i <= tri->NbTriangles(); ++i) {
            int a = 0, b = 0, c = 0;
            tri->Triangle(i).Get(a, b, c);
            mesh.triangles.push_back({a - 1, b - 1, c - 1});
        }
        out = meshToShape(mesh);
        if (out.IsNull()) return fail(tr("Le fichier STL ne contient aucun triangle exploitable."));
        return success();
    } catch (const Standard_Failure& e) { return occtError(e); }
}

IoResult writeStl(const std::string& path, const TopoDS_Shape& shape, double lin, double ang) {
    try {
        if (shape.IsNull()) return fail(tr("Aucune geometrie a exporter."));
        BRepMesh_IncrementalMesh mesh(shape, lin, false, ang, true /* parallele */);
        if (!mesh.IsDone()) return fail(tr("Echec du maillage de la geometrie."));
        StlAPI_Writer writer;
        writer.ASCIIMode() = false;   // STL binaire
        if (!writer.Write(shape, path.c_str()))
            return fail(trf("Impossible d'écrire le fichier : %1", {path}));
        return success();
    } catch (const Standard_Failure& e) { return occtError(e); }
}

IoResult readStepParts(const std::string& path, std::vector<NamedShape>& out) {
    out.clear();
    try {
        XcafDoc x;
        STEPCAFControl_Reader reader;
        reader.SetNameMode(true);
        reader.SetColorMode(false);
        reader.SetLayerMode(false);
        if (reader.ReadFile(path.c_str()) != IFSelect_RetDone)
            return fail(trf("Fichier STEP illisible ou invalide : %1", {path}));
        if (!reader.Transfer(x.doc))
            return fail(tr("Le fichier STEP ne contient aucune geometrie exploitable."));
        Handle(XCAFDoc_ShapeTool) tool = XCAFDoc_DocumentTool::ShapeTool(x.doc->Main());
        vlc::occ::LabelSequence roots;
        tool->GetFreeShapes(roots);
        std::vector<std::string> path;
        for (Standard_Integer i = 1; i <= roots.Length(); ++i) {
            const std::string n = labelName(roots.Value(i));
            collectLeaves(tool, roots.Value(i), TopLoc_Location(), n, n, path, out);
        }
    } catch (const Standard_Failure& e) {
        out.clear();
        return occtError(e);
    }
    if (out.empty()) {
        // Repli : lecture simple, puis découpe en solides.
        TopoDS_Shape shape;
        const IoResult r = readStep(path, shape);
        if (!r.ok) return r;
        out = splitSolids(shape, tr("Pièce"));
    }
    numberDuplicates(out);
    return success();
}

IoResult readFileParts(const std::string& path, std::vector<NamedShape>& out) {
    out.clear();
    const std::string ext = extensionOf(path);
    if (ext == "step" || ext == "stp") return readStepParts(path, out);
    if (ext == "obj") return readObjParts(path, out);   // une pièce par objet / groupe
    if (ext == "3mf") return read3mfParts(path, out);   // une pièce par objet du plateau
    TopoDS_Shape shape;
    const IoResult r = readFile(path, shape);
    if (r.ok) out.push_back({{}, shape});
    return r;
}

IoResult writeStepParts(const std::string& path, const std::vector<NamedShape>& all, double meshTolerance) {
    try {
        std::vector<NamedShape> parts = all;
        const bool meshes = std::any_of(parts.begin(), parts.end(), [](const NamedShape& p) { return containsMesh(p.shape); });
        if (meshes) facetMeshes(parts, meshTolerance < 0 ? facetTolerance(parts) : meshTolerance);
        if (parts.empty()) return fail(tr("Aucune geometrie a exporter."));
        XcafDoc x;
        Handle(XCAFDoc_ShapeTool) tool = XCAFDoc_DocumentTool::ShapeTool(x.doc->Main());
        auto setName = [](const TDF_Label& l, const std::string& n) {
            if (!n.empty()) TDataStd_Name::Set(l, TCollection_ExtendedString(n.c_str(), true));
        };
        // Pièces-types : une par géométrie partagée (même TShape, même orientation), posée à l'origine.
        std::map<std::pair<const void*, int>, TDF_Label> protos;
        auto proto = [&](const NamedShape& p) {
            const std::pair<const void*, int> key{p.shape.TShape().get(), static_cast<int>(p.shape.Orientation())};
            auto it = protos.find(key);
            if (it != protos.end()) return it->second;
            const TDF_Label l = tool->AddShape(p.shape.Located(TopLoc_Location()), false);
            setName(l, p.product.empty() ? p.name : p.product);
            return protos.emplace(key, l).first->second;
        };
        // Sous-ensembles, créés à la demande par chemin ; les pièces et sous-ensembles de la racine restent libres.
        std::map<std::vector<std::string>, TDF_Label> assemblies;
        std::function<TDF_Label(const std::vector<std::string>&)> assembly = [&](const std::vector<std::string>& path) {
            auto it = assemblies.find(path);
            if (it != assemblies.end()) return it->second;
            const TDF_Label l = tool->NewShape();
            setName(l, path.back());
            assemblies.emplace(path, l);
            // Placé dans son parent dès sa création : l'ordre du document est gardé.
            if (path.size() > 1) setName(tool->AddComponent(assembly({path.begin(), path.end() - 1}), l, TopLoc_Location()), path.back());
            return l;
        };
        // Pièces de la racine : formes libres à leur position et à leur nom (pas d'exemplaire à la racine du STEP).
        for (const NamedShape& p : parts) {
            if (p.shape.IsNull()) continue;
            if (p.assembly.empty()) {
                // Position appliquée à la géométrie : une forme placée deviendrait un assemblage d'un seul corps.
                TopoDS_Shape sh = p.shape;
                if (!sh.Location().IsIdentity())
                    sh = BRepBuilderAPI_Transform(sh.Located(TopLoc_Location()), sh.Location().Transformation(), true).Shape();
                setName(tool->AddShape(sh, false, false), p.name);
            }
            else setName(tool->AddComponent(assembly(p.assembly), proto(p), p.shape.Location()), p.name);
        }
        tool->UpdateAssemblies();
        // Milliers de facettes planes : sans les courbes en double sur chaque face (facultatives), fichier deux fois plus petit.
        STEPControl_Controller::Init();
        const PcurveMode pcurves(meshes ? 0 : Interface_Static::IVal("write.surfacecurve.mode"));
        STEPCAFControl_Writer writer;
        writer.SetNameMode(true);
        if (!writer.Transfer(x.doc, STEPControl_AsIs))
            return fail(tr("Echec de la conversion de la geometrie en STEP."));
        if (writer.Write(path.c_str()) != IFSelect_RetDone)
            return fail(trf("Impossible d'écrire le fichier : %1", {path}));
        return success();
    } catch (const Standard_Failure& e) { return occtError(e); }
}

IoResult readFile(const std::string& path, TopoDS_Shape& out) {
    const std::string ext = extensionOf(path);
    if (ext == "step" || ext == "stp") return readStep(path, out);
    if (ext == "stl") return readStl(path, out);
    if (ext == "obj" || ext == "3mf") {
        std::vector<NamedShape> parts;
        const IoResult r = ext == "obj" ? readObjParts(path, parts) : read3mfParts(path, parts);
        if (!r.ok) return r;
        if (parts.size() == 1) { out = parts.front().shape; return success(); }
        TopoDS_Compound c;
        BRep_Builder b;
        b.MakeCompound(c);
        for (const NamedShape& ns : parts) b.Add(c, ns.shape);
        out = c;
        return success();
    }
    return fail(trf("Format non pris en charge : .%1 (formats disponibles : STEP, STL, OBJ, 3MF).", {ext}));
}

} // namespace cao::geom
