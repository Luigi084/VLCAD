#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include <memory>

#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include "geom/Document.h"
#include "geom/ShapeIO.h"

namespace cao::ai {

// Outils que l'assistant IA appelle pour lire et modifier le document (sans interface graphique ni réseau).
// Chaque outil prend des arguments JSON et rend un texte court (ce que l'IA lit) : l'état de la pièce après une
// construction, une erreur claire sinon. Les faces et arêtes sont désignées par leur numéro (F1, E7…) dans la pièce
// telle qu'elle est au moment de l'appel ; ils changent après une modification de la pièce.
class AiTools {
public:
    explicit AiTools(geom::Document& doc) : m_doc(doc) {}

    // Schémas des outils (nom, description, input_schema au format JSON Schema), communs aux fournisseurs.
    static QJsonArray schemas();

    struct Result {
        QString text;           // réponse pour l'IA
        bool ok = true;
        bool changed = false;   // le document a été modifié (rafraîchir la vue)
        bool drawing = false;   // la mise en plan a été modifiée (montrer l'éditeur de plan)
    };
    Result run(const QString& name, const QJsonObject& args);
    // Outil qui ne modifie pas le document (lecture, mesure).
    static bool isReadOnly(const QString& name);

    // À appeler au début de chaque demande : la première modification posera un point d'annulation, de sorte
    // qu'un seul Ctrl+Z défasse toute la demande.
    void beginRequest() { m_checkpointed = false; }

    // Ajoute des pièces lues dans un fichier (import_file de l'IA personnalisée), avec le même point d'annulation que
    // les autres modifications de la demande.
    Result importParts(const std::vector<geom::NamedShape>& parts, const QString& fileName);

    // État résumé du document (pièces, fonctions, plans), joint à chaque message de l'utilisateur.
    QString documentSummary() const;

private:
    Result describePart(const QJsonObject& a) const;
    Result planeInfo(const QJsonObject& a) const;
    Result createExtrusion(const QJsonObject& a);
    Result createRevolution(const QJsonObject& a);
    Result createSweep(const QJsonObject& a);
    Result checkInterferences(const QJsonObject& a) const;
    Result billOfMaterials(const QJsonObject& a) const;   // bêta 0.4
    Result setNamedDimensions(const QJsonObject& a);
    Result edgeFeature(const QJsonObject& a, bool chamfer);
    Result shell(const QJsonObject& a);
    Result createThread(const QJsonObject& a);   // bêta 0.5
    Result pattern(const QJsonObject& a, geom::FeatureKind kind);
    Result patternComponents(const QJsonObject& a);   // bêta 0.15
    bool readAxisArg(const QJsonValue& v, gp_Pnt& p, gp_Dir& d, QString& label, QString& err) const;
    Result createRefPlane(const QJsonObject& a);
    Result createRefAxis(const QJsonObject& a);
    Result createRefPoint(const QJsonObject& a);
    Result editFeature(const QJsonObject& a);
    Result setMaterial(const QJsonObject& a);
    Result listMaterials(const QJsonObject& a) const;
    Result modifyPart(const QJsonObject& a);
    Result movePart(const QJsonObject& a);
    Result measure(const QJsonObject& a) const;
    Result massProperties(const QJsonObject& a) const;
    // Mise en plan (bêta 0.14).
    Result describeDrawing(const QJsonObject& a) const;
    Result drawingViewPoints(const QJsonObject& a) const;
    Result createDrawingSheet(const QJsonObject& a);
    Result addDrawingView(const QJsonObject& a);
    Result addDrawingDimension(const QJsonObject& a);
    Result addDrawingAnnotation(const QJsonObject& a);
    Result editDrawing(const QJsonObject& a);
    // Feuille « sheet » composée (vues projetées, points d'accroche) ; « prepared » : la feuille telle que composée
    // (centres effectifs des vues alignées).
    geom::ComposedSheet composeDrawingSheet(int sheet, geom::DSheet& prepared) const;
    geom::ComposedSheet composeDrawingSheet(const geom::DSheet& sheet, geom::DSheet& prepared) const;
    void setDrawingModel(geom::DrawingModel m);

    void checkpoint();
    // Ajoute un solide : nouvelle pièce (op NewBody), ou ajout / enlèvement sur la pièce « part ».
    Result applySolid(geom::Feature f, int part, const QString& newName);
    QString partReport(int part) const;
    QString featureName(int part, geom::FeatureKind kind, geom::FeatureOp op) const;

    geom::Document& m_doc;
    bool m_checkpointed = false;
    mutable std::shared_ptr<geom::DrawingCache> m_drawCache = std::make_shared<geom::DrawingCache>();
};

// Notice complète envoyée à l'IA une fois par conversation (rôle, repères, outils, méthode de travail).
QString aiNotice();

} // namespace cao::ai
