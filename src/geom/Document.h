#pragma once
#include <string>
#include <vector>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Shape.hxx>
#include "Feature.h"
#include "RefGeometry.h"
#include "Assembly.h"
#include "ShapeIO.h"
#include "DrawingModel.h"

namespace cao::geom {

struct Part {
    std::string name;
    TopoDS_Shape shape;
    bool visible = true;
    std::string material;   // nom de la matière (bibliothèque des tarifs), vide si non affectée
    std::vector<Feature> history;   // arbre de construction (vide : pièce importée sans historique)
    int color = -1;                 // couleur d'affichage 0xRRGGBB, -1 : couleur par défaut
    // bêta 0.2 : assemblage
    unsigned id = 0;                // identifiant stable dans le document (contraintes d'assemblage), 0 : à attribuer
    bool fixed = false;             // pièce fixe : les contraintes d'assemblage ne la déplacent pas
    // bêta 0.8 : arborescence d'assemblage. Chemin des sous-ensembles qui contiennent la pièce, de la racine vers
    // elle ({"Machine", "Bras"}) ; vide : à la racine du document.
    std::vector<std::string> assembly;
    // Nom de la pièce-type (produit STEP) dont celle-ci est un exemplaire (« Vis M6 » pour « Vis M6 (2) ») ; vide : name.
    std::string product;
    // bêta 0.9 : assemblage de fichiers. Fichier pièce (.vlpart, chemin absolu) dont la pièce est un exemplaire, vide si
    // elle n'est liée à aucun fichier ; empreinte de son contenu à la lecture ou au dernier enregistrement (une pièce
    // modifiée depuis a une autre empreinte) ; date du fichier à ce moment. Non enregistrés dans un .vlcad.
    std::string file;
    std::string fileSig;
    long long fileTime = 0;
    // bêta 0.18 : matières d'un maillage importé (verre, peinture, plastique…), une par face de shape. Une couleur
    // donnée à la pièce remplace leurs teintes, un matériau de la bibliothèque remplace tout.
    std::vector<Surface> surfaces;
};

// Document : liste de pièces, avec annulation / rétablissement des modifications.
// Les formes OpenCASCADE étant partagées par référence, un instantané ne copie pas la géométrie.
// Bêta 0.16 : répétition de composants paramétrique. Les copies sont des pièces du document « pilotées » : à chaque
// changement d'une pièce répétée (forme, historique, déplacement, matière, couleur), ses copies sont refaites à leur
// place ; le nombre, le pas et la direction se changent après coup.
struct ComponentPattern {
    unsigned id = 0;
    std::string name;
    std::vector<unsigned> sources;          // pièces répétées (identifiants)
    bool circular = false;
    double ox = 0, oy = 0, oz = 0;          // circulaire : point de l'axe
    double dx = 1, dy = 0, dz = 0;          // linéaire : direction ; circulaire : sens de l'axe
    std::string axisLabel;                  // libellé de la direction ou de l'axe (affichage)
    double step = 50;                       // linéaire : pas (mm) ; circulaire : angle (°)
    int count = 3;                          // positions, original compris
    bool equal = true;                      // circulaire : angle total réparti (sinon angle entre deux copies)
    // copies[k][s] : identifiant de la copie de sources[s] à la position k + 2 ; 0 : copie supprimée par l'utilisateur.
    std::vector<std::vector<unsigned>> copies;
};

// Déplacements des positions 2 … count d'une répétition (vide si elle est invalide).
std::vector<gp_Trsf> patternMoves(const ComponentPattern& p);
// Contrôle des valeurs (nombre 2 à 500, pas / angle non nuls, direction non nulle, au moins une pièce).
IoResult validatePattern(const ComponentPattern& p);

class Document {
public:
    int add(std::string name, TopoDS_Shape shape);
    const Part& part(int index) const { return m_parts.at(static_cast<size_t>(index)); }
    const std::vector<Part>& parts() const { return m_parts; }
    int count() const { return static_cast<int>(m_parts.size()); }
    bool empty() const { return m_parts.empty(); }
    void replace(int index, TopoDS_Shape shape) {
        m_parts.at(static_cast<size_t>(index)).shape = std::move(shape);
        ++m_rev;
        followPart(index);
    }
    void rename(int index, std::string name) { m_parts.at(static_cast<size_t>(index)).name = std::move(name); ++m_rev; }
    void setVisible(int index, bool on) { m_parts.at(static_cast<size_t>(index)).visible = on; ++m_rev; }
    void setMaterial(int index, std::string m) { m_parts.at(static_cast<size_t>(index)).material = std::move(m); ++m_rev; followPart(index); }
    void setColor(int index, int rgb) { m_parts.at(static_cast<size_t>(index)).color = rgb; ++m_rev; followPart(index); }
    void setSurfaces(int index, std::vector<Surface> s) { m_parts.at(static_cast<size_t>(index)).surfaces = std::move(s); ++m_rev; }
    void setFixed(int index, bool on) { m_parts.at(static_cast<size_t>(index)).fixed = on; ++m_rev; }
    void setAssembly(int index, std::vector<std::string> path) { m_parts.at(static_cast<size_t>(index)).assembly = std::move(path); ++m_rev; }
    void setProduct(int index, std::string product) { m_parts.at(static_cast<size_t>(index)).product = std::move(product); ++m_rev; }
    void setLink(int index, std::string file, std::string sig, long long time) {
        Part& p = m_parts.at(static_cast<size_t>(index));
        p.file = std::move(file);
        p.fileSig = std::move(sig);
        p.fileTime = time;
    }
    // Pièces au format d'échange (STEP) : nom, forme, sous-ensembles, pièce-type ; toutes, ou seulement les indices donnés.
    std::vector<NamedShape> namedShapes(const std::vector<int>& indices = {}) const;
    int indexOfId(unsigned id) const;
    // Contraintes d'assemblage (bêta 0.2), annulables comme les pièces. Une pièce supprimée emporte les siennes.
    const std::vector<Mate>& mates() const { return m_mates; }
    void setMates(std::vector<Mate> m) { m_mates = std::move(m); ++m_rev; }
    // Mise en plan (bêta 0.11), annulable comme les pièces.
    const DrawingModel& drawing() const { return m_drawing; }
    void setDrawing(DrawingModel d) { m_drawing = std::move(d); ++m_rev; }
    // Sous-ensembles sans pièce (bêta 0.11) : chemins complets ; ceux qui ont des pièces n'y sont pas.
    const std::vector<std::vector<std::string>>& emptyGroups() const { return m_groups; }
    void setEmptyGroups(std::vector<std::vector<std::string>> g) { m_groups = std::move(g); ++m_rev; }
    // Mouvement rigide d'une pièce (forme transformée, ou fonction « Déplacement » si elle a un historique) ;
    // ses références de contraintes suivent. Ne fait pas de point d'annulation (appeler checkpoint() avant).
    void moveRigid(int index, const gp_Trsf& t, const std::string& moveName);
    // Les fonctions sans identifiant en reçoivent un (désignation par les répétitions, alpha 0.34).
    void setHistory(int index, std::vector<Feature> h) {
        ensureFeatureIds(h);
        m_parts.at(static_cast<size_t>(index)).history = std::move(h);
        ++m_rev;
        followPart(index);
    }
    void remove(int index);
    void insert(int index, Part part);
    // Bêta 0.15 : répétition de composants. Pour chaque déplacement, une copie des pièces « parts » (géométrie partagée,
    // historique complété d'un déplacement « moveName » + numéro), nommée « nom (n) », ajoutée à la fin. Renvoie le nombre de
    // copies ajoutées.
    int addPatternCopies(const std::vector<int>& parts, const std::vector<gp_Trsf>& moves, const std::string& moveName);
    // Bêta 0.16 : répétitions paramétriques.
    const std::vector<ComponentPattern>& patterns() const { return m_patterns; }
    // Ajoute une répétition (identifiant et copies créés) ; renvoie le nombre de copies ajoutées, -1 si invalide.
    int addPattern(ComponentPattern p);
    // Change nombre, pas, direction… (pièces répétées comprises) : copies ajoutées, retirées ou replacées.
    IoResult updatePattern(int index, ComponentPattern p);
    // Supprime la répétition ; avec ses copies, ou en les gardant comme pièces indépendantes.
    void removePattern(int index, bool removeCopies);
    void setPatterns(std::vector<ComponentPattern> p);   // lecture d'un projet : copies refaites
    // Répétition dont la pièce est une copie (indice, -1 sinon) ; « source » : dont elle est une pièce répétée.
    int patternOfCopy(unsigned partId) const;
    int patternOfSource(unsigned partId) const;
    // Pièces refaites par une répétition depuis le dernier appel (à réafficher) ; « all » : pièces ajoutées ou retirées.
    std::vector<int> takeFollowed(bool& all);
    void clear();
    // Remplace tout le contenu (ouverture d'un projet) ; vide l'historique.
    void setParts(std::vector<Part> parts);
    // Plans de référence (annulables comme les pièces : appeler checkpoint() avant).
    const std::vector<RefPlane>& refPlanes() const { return m_planes; }
    int addRefPlane(RefPlane p) { m_planes.push_back(std::move(p)); ++m_rev; return int(m_planes.size()) - 1; }
    void removeRefPlane(int index) { m_planes.erase(m_planes.begin() + index); ++m_rev; }
    void renameRefPlane(int index, std::string name) { m_planes.at(size_t(index)).name = std::move(name); ++m_rev; }
    void setRefPlaneVisible(int index, bool on) { m_planes.at(size_t(index)).visible = on; ++m_rev; }
    void setRefPlanes(std::vector<RefPlane> planes) { m_planes = std::move(planes); ++m_rev; }
    // Axes et points de référence (alpha 0.30), même fonctionnement.
    const std::vector<RefAxis>& refAxes() const { return m_axes; }
    std::vector<RefAxis>& refAxesMut() { ++m_rev; return m_axes; }
    void setRefAxes(std::vector<RefAxis> a) { m_axes = std::move(a); ++m_rev; }
    const std::vector<RefPoint>& refPoints() const { return m_points; }
    std::vector<RefPoint>& refPointsMut() { ++m_rev; return m_points; }
    void setRefPoints(std::vector<RefPoint> p) { m_points = std::move(p); ++m_rev; }
    // Cotes nommées (alpha 0.35), annulables comme les pièces.
    const std::vector<NamedValue>& variables() const { return m_vars; }
    void setVariables(std::vector<NamedValue> v) { m_vars = std::move(v); ++m_rev; }
    // Compteur de modifications (sert à savoir si le projet doit être enregistré).
    unsigned long long revision() const { return m_rev; }
    // Compound des pièces (visibles seulement si visibleOnly).
    TopoDS_Compound asCompound(bool visibleOnly = false) const;

    // Historique : appeler checkpoint() AVANT une modification annulable.
    void checkpoint();
    bool canUndo() const { return !m_undo.empty(); }
    bool canRedo() const { return !m_redo.empty(); }
    bool undo();
    bool redo();

private:
    struct Snapshot {
        std::vector<Part> parts;
        std::vector<RefPlane> planes;
        std::vector<RefAxis> axes;
        std::vector<RefPoint> points;
        std::vector<NamedValue> vars;
        std::vector<Mate> mates;
        DrawingModel drawing;
        std::vector<std::vector<std::string>> groups;
        std::vector<ComponentPattern> patterns;
    };
    void ensurePartIds();
    void followPart(int index);
    void syncPattern(size_t index);
    std::vector<ComponentPattern> m_patterns;
    std::vector<int> m_followed;
    bool m_followedAll = false;
    bool m_syncing = false;
    std::vector<Part> m_parts;
    std::vector<RefPlane> m_planes;
    std::vector<RefAxis> m_axes;
    std::vector<RefPoint> m_points;
    std::vector<NamedValue> m_vars;
    std::vector<Mate> m_mates;
    DrawingModel m_drawing;
    std::vector<std::vector<std::string>> m_groups;
    std::vector<Snapshot> m_undo, m_redo;
    unsigned long long m_rev = 0;
    static constexpr size_t kMaxHistory = 100;
};

} // namespace cao::geom
