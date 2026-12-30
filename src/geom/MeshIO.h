#pragma once
#include <array>
#include <string>
#include <vector>
#include <gp_Pnt.hxx>
#include <TopoDS_Face.hxx>
#include "IoResult.h"
#include "ShapeIO.h"

namespace cao::geom {

// Maillage triangulé simple (indices à partir de 0).
struct TriMesh {
    std::string name;
    std::vector<gp_Pnt> nodes;
    std::vector<std::array<int, 3>> triangles;
};

// Face OpenCASCADE portant la triangulation (même représentation qu'un STL importé : affichage, mesures
// sur les triangles, export STL / STEP maillé). Triangles dégénérés ignorés. Forme nulle si rien d'utilisable.
TopoDS_Shape meshToShape(const TriMesh& mesh);

// Face portant seulement une triangulation (maillage importé), sans surface exacte : mesures exactes,
// esquisse sur face et édition directe impossibles (les fonctions concernées le vérifient). Faux si nulle.
bool isMeshFace(const TopoDS_Face& face);
// Vrai si la forme contient au moins une telle face.
bool containsMesh(const TopoDS_Shape& shape);

// Copie profonde d'une forme pour un calcul en arrière-plan. Les maillages importés gardent leurs triangles (leur seule
// géométrie) ; les faces exactes sont copiées sans leur maillage d'affichage, refait à la précision voulue.
TopoDS_Shape copyForExport(const TopoDS_Shape& shape);

// Dédouble les sommets aux arêtes vives (angle entre normales > creaseDeg) pour un affichage net des faces
// planes ; tris est renuméroté vers outNodes. Géométrie inchangée.
void splitCreases(const std::vector<gp_Pnt>& nodes, std::vector<std::array<int, 3>>& tris,
                  std::vector<gp_Pnt>& outNodes, double creaseDeg);

// OBJ (Wavefront) : sommets « v » et faces « f » (polygones découpés en triangles, indices négatifs acceptés).
// Une pièce par objet « o » (ou par groupe « g » s'il n'y a pas d'objet). Unité : mm (OBJ n'en définit pas).
IoResult readObjMeshes(const std::string& path, std::vector<TriMesh>& out);
IoResult readObjParts(const std::string& path, std::vector<NamedShape>& out);

// 3MF (archive zip + XML) : une pièce par élément de construction (<build><item>), composants et fichiers
// d'objets séparés (extension « production », fichiers de Bambu / Orca / Prusa) aplatis avec leurs
// transformations, unité du fichier convertie en mm.
IoResult read3mfMeshes(const std::string& path, std::vector<TriMesh>& out);
IoResult read3mfParts(const std::string& path, std::vector<NamedShape>& out);

// Lecture d'une archive zip (méthodes « stockée » et « deflate », sans zip64). Exposé pour les tests.
class ZipArchive {
public:
    IoResult open(const std::string& path);
    IoResult openData(std::string data);
    bool contains(const std::string& name) const;
    IoResult read(const std::string& name, std::string& out) const;
    std::vector<std::string> names() const;

private:
    struct Entry {
        std::string name;
        unsigned method = 0;
        unsigned long long compSize = 0, size = 0, localOffset = 0;
    };
    const Entry* find(const std::string& name) const;
    std::string m_data;
    std::vector<Entry> m_entries;
};

} // namespace cao::geom
