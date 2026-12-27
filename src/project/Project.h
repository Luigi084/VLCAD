#pragma once
#include <functional>
#include <string>
#include <QJsonObject>
#include <QJsonValue>
#include <vector>
#include <QString>
#include <QStringList>

#include "geom/Document.h"
#include "geom/DrawingModel.h"
#include "geom/Entity2D.h"

namespace cao::project {

// Fichier projet natif VLCAD (.vlcad) : un document JSON lisible, la géométrie exacte de toutes les pièces
// (B-Rep binaire OpenCASCADE, compressé, en base64) et l'esquisse en cours.
// Version du format : 2 (alpha 0.27 : conditions de fin d'extrusion « plan milieu », « jusqu'au plan », 2 directions).
// Un projet qui n'utilise pas ces options est encore écrit en version 1 (lisible par les versions précédentes).
// Un fichier d'une version plus récente est refusé avec un message clair.
// Version 3 (alpha 0.30) : extrusion « jusqu'à une face » (la face visée est enregistrée avec la géométrie).
constexpr int kFormatVersion = 15;   // 4 : coque, répétitions, symétrie (alpha 0.34) ; 5 : balayage, cotes nommées (0.35) ;
                                    // 6 : perçages, contraintes d'assemblage (bêta 0.2) ;
                                    // 7 : parallélisme, angle, tangence (bêta 0.3) ;
                                    // 8 : filetages et taraudages modélisés (bêta 0.5)
                                    // 9 : arborescence d'assemblage, sous-ensembles (bêta 0.8)
                                    // 10 : mise en plan éditable, sous-ensembles vides (bêta 0.11)
                                    // 11 : tôlerie, annotations et vues avancées de la mise en plan (bêta 0.12)
                                    // 12 : rayon par pli, tolérances géométriques, références, soudures, développé et
                                    //      nomenclature déplacée dans la mise en plan (bêta 0.13)
                                    // 13 : contraintes d'assemblage sur arêtes et sommets, bornes min / max, tôle : rabats en retrait et
                                    //      dégagements (bêta 0.14)
                                    // 14 : rabats sur un rabat, cotes entre arêtes, coupes obliques (bêta 0.15)
                                    // 15 : répétitions de composants paramétriques (bêta 0.16)
inline const char* kExtension = "vlcad";

struct SketchState {
    bool exists = false;
    geom::Drawing drawing;
    geom::Drawing reference;     // contour de référence (face d'appui), non modifiable
    geom::Frame3 frame;
    std::string label;
    bool placed = true;          // repère connu (plan de base ou face) : l'esquisse est affichée en 3D
    bool onFace = false;
    int target = -1;             // pièce visée par l'extrusion (ajout / coupe), -1 si aucune
};

struct ProjectData {
    std::vector<geom::Part> parts;   // avec leur historique de construction (Part::history)
    std::vector<geom::RefPlane> refPlanes;   // plans de référence (alpha 0.27)
    std::vector<geom::RefAxis> refAxes;      // axes et points de référence (alpha 0.30)
    std::vector<geom::RefPoint> refPoints;
    std::vector<geom::NamedValue> variables;   // cotes nommées (alpha 0.35)
    std::vector<geom::Mate> mates;             // contraintes d'assemblage (bêta 0.2)
    std::vector<geom::ComponentPattern> patterns;   // répétitions de composants paramétriques (bêta 0.16)
    int matesDropped = 0;            // lecture : contraintes illisibles ou citant une pièce absente (ignorées)
    SketchState sketch;
    geom::DrawingModel drawing;      // mise en plan (bêta 0.11)
    std::vector<std::vector<std::string>> emptyGroups;   // sous-ensembles sans pièce (bêta 0.11), chemin complet
    int historyDropped = 0;          // lecture : pièces dont l'historique était illisible (formes conservées)
    QString createdBy;               // lecture : « VLCAD beta 0.5 »… (vide si le fichier ne le dit pas)
};

struct ProjectResult {
    bool ok = false;
    QString message;             // erreur lisible si !ok
};

ProjectResult saveProject(const QString& path, const ProjectData& data, const QString& createdBy = QString());
ProjectResult loadProject(const QString& path, ProjectData& out);

// Variantes en mémoire (tests, sauvegarde automatique).
QByteArray projectToJson(const ProjectData& data, const QString& createdBy = QString());
// Contrainte d'assemblage <-> JSON (bêta 0.9 : aussi dans les .vlasm, où une pièce est désignée autrement que par
// son identifiant) : refKey = clé de la référence de pièce, partRef / resolve = conversion identifiant <-> valeur.
QJsonObject mateToJson(const geom::Mate& m, const QString& refKey, const std::function<QJsonValue(unsigned)>& partRef);
// Répétition de composants (bêta 0.16) : pièces répétées et copies écrites par « partRef » (identifiant dans un projet,
// chemin de composant dans un .vlasm) ; lecture : false si illisible ou si une pièce répétée est introuvable (une
// copie introuvable devient une place vide, refaite… ou non : 0).
QJsonObject patternToJson(const geom::ComponentPattern& p, const std::function<QJsonValue(unsigned)>& partRef);
bool patternFromJson(const QJsonObject& o, const std::function<bool(const QJsonValue&, unsigned&)>& resolve, geom::ComponentPattern& out);
bool mateFromJson(const QJsonObject& o, const QString& refKey, const std::function<bool(const QJsonValue&, unsigned&)>& resolve,
                  geom::Mate& m);
ProjectResult projectFromJson(const QByteArray& json, ProjectData& out);
// Mise en plan <-> JSON (bêta 0.11).
QJsonObject drawingModelToJson(const geom::DrawingModel& m);
void drawingModelFromJson(const QJsonObject& o, geom::DrawingModel& m);

} // namespace cao::project
