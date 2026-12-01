#pragma once
#include <string>
#include <vector>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Shape.hxx>
#include "Feature.h"

namespace cao::geom {

struct Part {
    std::string name;
    TopoDS_Shape shape;
    bool visible = true;
    std::string material;   // nom de la matière (bibliothèque des tarifs), vide si non affectée
    std::vector<Feature> history;   // arbre de construction (vide : pièce importée sans historique)
    int color = -1;                 // couleur d'affichage 0xRRGGBB, -1 : couleur par défaut
};

// Document : liste de pièces, avec annulation / rétablissement des modifications.
// Les formes OpenCASCADE étant partagées par référence, un instantané ne copie pas la géométrie.
class Document {
public:
    int add(std::string name, TopoDS_Shape shape);
    const Part& part(int index) const { return m_parts.at(static_cast<size_t>(index)); }
    const std::vector<Part>& parts() const { return m_parts; }
    int count() const { return static_cast<int>(m_parts.size()); }
    bool empty() const { return m_parts.empty(); }
    void replace(int index, TopoDS_Shape shape) { m_parts.at(static_cast<size_t>(index)).shape = std::move(shape); ++m_rev; }
    void rename(int index, std::string name) { m_parts.at(static_cast<size_t>(index)).name = std::move(name); ++m_rev; }
    void setVisible(int index, bool on) { m_parts.at(static_cast<size_t>(index)).visible = on; ++m_rev; }
    void setMaterial(int index, std::string m) { m_parts.at(static_cast<size_t>(index)).material = std::move(m); ++m_rev; }
    void setColor(int index, int rgb) { m_parts.at(static_cast<size_t>(index)).color = rgb; ++m_rev; }
    void setHistory(int index, std::vector<Feature> h) { m_parts.at(static_cast<size_t>(index)).history = std::move(h); ++m_rev; }
    void remove(int index);
    void insert(int index, Part part);
    void clear();
    // Remplace tout le contenu (ouverture d'un projet) ; vide l'historique.
    void setParts(std::vector<Part> parts);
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
    std::vector<Part> m_parts;
    std::vector<std::vector<Part>> m_undo, m_redo;
    unsigned long long m_rev = 0;
    static constexpr size_t kMaxHistory = 100;
};

} // namespace cao::geom
