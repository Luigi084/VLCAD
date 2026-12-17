#pragma once
// Assemblage de fichiers (bêta 0.9), comme SolidWorks : un assemblage (.vlasm) désigne ses pièces (.vlpart) et ses
// sous-ensembles (.vlasm) par leur chemin sur le disque.
//
// - Une pièce = un fichier .vlpart (projet VLCAD d'une seule pièce, arbre de construction compris), avec à côté un
//   .step du même nom, réécrit avec lui. Plusieurs exemplaires d'une pièce partagent son fichier ; leur position est
//   dans l'assemblage qui les contient.
// - Chemins : relatif au .vlasm (séparateur « / »), plus le chemin absolu au moment de l'enregistrement. À la lecture :
//   le relatif, puis l'absolu, puis le même nom dans le dossier du .vlasm, puis locate() (l'utilisateur cherche le
//   fichier). Un fichier introuvable est gardé tel quel (FileLinks::missing) et réécrit à l'enregistrement.
// - Enregistrement : seuls les fichiers modifiés depuis la lecture sont réécrits. Un exemplaire modifié réécrit le
//   fichier de sa pièce et met à jour les autres exemplaires ; deux exemplaires modifiés différemment : le second
//   part dans un nouveau fichier (« Vis (2).vlpart »), signalé.
#include <functional>
#include <map>
#include <string>
#include <vector>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include "Project.h"

namespace cao::project {

inline const char* kAssemblyExtension = "vlasm";
inline const char* kPartExtension = "vlpart";

struct MissingComponent {
    std::vector<std::string> group;   // sous-ensemble qui le contient (vide : l'assemblage principal)
    QJsonObject component;            // tel qu'il était dans le .vlasm (réécrit tel quel)
};

// Bout d'une contrainte en attente (bêta 0.11) : une pièce présente (identifiant), ou une pièce d'un composant
// introuvable (indice dans FileLinks::missing, puis chemin dans ce composant s'il est un sous-ensemble).
struct MateEnd {
    unsigned part = 0;
    int missing = -1;
    std::vector<int> sub;
};

// Contrainte qui cite un composant introuvable : gardée telle quelle, réécrite à l'enregistrement, rétablie quand le
// composant est retrouvé.
struct PendingMate {
    QJsonObject mate;   // JSON de la contrainte (références remplacées à l'écriture)
    MateEnd a, b;
};

// Ce que le document sait de ses fichiers, en plus des pièces (Part::file).
struct FileLinks {
    std::map<std::vector<std::string>, QString> groupFiles;   // sous-ensemble -> son .vlasm (chemin absolu)
    std::vector<MissingComponent> missing;
    std::vector<PendingMate> pendingMates;
};

// Composant introuvable retiré de FileLinks::missing (retrouvé ou supprimé) : indices des contraintes en attente
// décalés ; celles qui le citaient sont renvoyées (pour être rétablies) et retirées.
std::vector<PendingMate> takePendingMates(FileLinks& links, int missingIndex);

// Contrainte en attente dont tous les bouts sont des pièces présentes : contrainte du document.
bool pendingToMate(const PendingMate& pm, geom::Mate& out);

struct AssemblyReport {
    int filesRead = 0;
    QStringList relocated;   // lecture : « Vis.vlpart » retrouvé ailleurs (chemin absolu ou dossier de l'assemblage)
    QStringList missing;     // lecture : fichiers introuvables (gardés)
    QStringList written;     // écriture : fichiers réécrits
    int unchanged = 0;       // écriture : fichiers laissés tels quels
    QStringList warnings;    // conflits, fichiers modifiés ailleurs, contraintes ignorées…
    int matesPending = 0;    // lecture : contraintes citant un composant introuvable, gardées en attente
    std::vector<int> updated;   // écriture : pièces mises à jour depuis le fichier d'un autre exemplaire
};

// Fichier introuvable -> chemin choisi par l'utilisateur, ou vide pour le laisser manquant.
using LocateFile = std::function<QString(const QString& missingPath)>;

// Lit un assemblage : pièces de tous les niveaux à plat, avec leur sous-ensemble (Part::assembly), leur fichier
// (Part::file) et leur position ; contraintes de l'assemblage lu ; plans, cotes nommées, esquisse de l'assemblage
// principal. Les exemplaires d'un même fichier partagent la géométrie.
ProjectResult loadFileAssembly(const QString& path, ProjectData& out, FileLinks& links, AssemblyReport& report,
                               const LocateFile& locate = {});
// Lit une pièce seule (.vlpart), liée à son fichier.
ProjectResult loadPartFile(const QString& path, ProjectData& out);

// Écrit l'assemblage principal « path » et les fichiers de ses pièces et sous-ensembles (nouveaux : dans son dossier,
// au nom de la pièce ou du sous-ensemble). Met à jour data.parts (fichiers, empreintes, exemplaires mis à jour : voir
// report.updated) et links.
ProjectResult saveFileAssembly(const QString& path, ProjectData& data, FileLinks& links, AssemblyReport& report,
                               const QString& createdBy);
// « Pack and Go » : copie l'assemblage et tous les fichiers de ses pièces et sous-ensembles (bibliothèque comprise)
// dans « folder », assemblage principal « name.vlasm » (« name (2).vlasm » si le nom est pris) ; aucun fichier
// existant n'est remplacé. Le document et ses liens ne changent pas. topPath : chemin de la copie.
ProjectResult packAndGo(const QString& folder, const QString& name, const ProjectData& data, const FileLinks& links,
                        AssemblyReport& report, const QString& createdBy, QString* topPath = nullptr);
// Écrit une pièce seule (.vlpart, et .step à côté) ; data doit contenir une seule pièce.
ProjectResult savePartFile(const QString& path, ProjectData& data, const QString& createdBy);

// Composant introuvable retrouvé (« Rechercher… » dans l'arbre) : sa pièce, ou les pièces de son sous-ensemble, avec
// leur sous-ensemble complet (Part::assembly) ; liens des sous-ensembles lus. Les contraintes lues gardent les
// identifiants de out.parts.
ProjectResult loadMissingComponent(const MissingComponent& mc, const QString& file, ProjectData& out, FileLinks& links,
                                   AssemblyReport& report, const LocateFile& locate = {},
                                   std::map<std::vector<int>, unsigned>* partBySub = nullptr);
// Nom affiché d'un composant introuvable.
QString componentLabel(const MissingComponent& m);

// Empreinte du contenu d'une pièce tel qu'il serait écrit dans son fichier (sans sa position dans l'assemblage).
std::string partSignature(const geom::Part& p);

} // namespace cao::project
