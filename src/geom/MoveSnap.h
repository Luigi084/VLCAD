#pragma once
#include <string>
#include <vector>
#include <TopoDS_Shape.hxx>
#include <gp_Dir.hxx>

namespace cao::geom {

// Accroches pour le déplacement d'une pièce à la souris le long d'un axe (assemblage).
// Toutes les positions sont des courses t (mm) le long de « dir » depuis la position de départ.
//
// Accroches calculées :
//  - contact avec une autre pièce, dans les deux sens (premier obstacle rencontré, voir Contact.h) ;
//  - faces planes perpendiculaires à l'axe mises dans le même plan (appui face contre face, ou alignement) ;
//  - axes de cylindres parallèles mis en coïncidence (un axe perpendiculaire au déplacement passe par l'axe d'un alésage…) ;
//  - centres des boîtes englobantes alignés ;
//  - position de départ.
// En dehors des accroches, la course est arrondie à un pas « rond » qui dépend du zoom.

enum class MoveSnapKind { None, Start, Contact, FaceOnFace, FaceAligned, Axis, Centre };

struct MoveSnapTarget {
    double t = 0;            // course le long de dir
    MoveSnapKind kind = MoveSnapKind::None;
    int obstacle = -1;       // index dans la liste d'obstacles (-1 : aucun)
};

struct MoveSnapResult {
    double t = 0;
    MoveSnapKind kind = MoveSnapKind::None;
    int obstacle = -1;
};

class MoveSnapper {
public:
    // Accroches géométriques (rapide : faces planes, cylindres et boîtes). Le contact se calcule à part.
    void prepare(const TopoDS_Shape& moving, const std::vector<TopoDS_Shape>& obstacles, const gp_Dir& dir);

    // Contact dans le sens +dir et -dir (distances positives ; < 0 : pas d'obstacle).
    void setContacts(double plus, int plusObstacle, double minus, int minusObstacle);
    bool hasContacts() const { return m_contactsSet; }
    // Calcul complet du contact (peut prendre quelques secondes sur un gros assemblage).
    static void computeContacts(const TopoDS_Shape& moving, const std::vector<TopoDS_Shape>& obstacles, const gp_Dir& dir,
                                double& plus, int& plusObstacle, double& minus, int& minusObstacle);

    // raw : course brute sous la souris ; tolerance : rayon d'attraction (mm) ; step : pas d'arrondi hors accroche
    // (0 : pas d'arrondi). Le contact « colle » : on le dépasse seulement en tirant de plus de 3 × tolerance au-delà.
    MoveSnapResult snap(double raw, double tolerance, double step) const;

    const std::vector<MoveSnapTarget>& targets() const { return m_targets; }

private:
    std::vector<MoveSnapTarget> m_targets;
    double m_contactPlus = -1, m_contactMinus = -1;
    int m_plusObstacle = -1, m_minusObstacle = -1;
    bool m_contactsSet = false;
};

// Pas d'arrondi « rond » (0,01 / 0,05 / 0,1 / 0,5 / 1 / 5 / 10…) d'au moins minStep mm.
double niceStep(double minStep);

const char* snapKindLabel(MoveSnapKind k);   // « contact », « appui face contre face »…

} // namespace cao::geom
