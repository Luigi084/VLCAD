#include "Boolean.h"
#include "geom/Text.h"

#include "ShapeProps.h"

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>

namespace cao::geom {

namespace {
IoResult fail(const std::string& m) { return {false, m}; }
bool hasSolid(const TopoDS_Shape& s) { return TopExp_Explorer(s, TopAbs_SOLID).More(); }
}

IoResult combine(const TopoDS_Shape& base, const TopoDS_Shape& tool, BoolOp op, TopoDS_Shape& out) {
    try {
        if (base.IsNull() || tool.IsNull()) return fail(tr("Operation impossible : forme manquante."));
        TopoDS_Shape result;
        if (op == BoolOp::Fuse) {
            BRepAlgoAPI_Fuse fuse(base, tool);
            if (!fuse.IsDone() || fuse.HasErrors()) return fail(tr("L'ajout de matiere a echoue (formes incompatibles)."));
            result = fuse.Shape();
        } else {
            BRepAlgoAPI_Cut cut(base, tool);
            if (!cut.IsDone() || cut.HasErrors()) return fail(tr("La coupe a echoue (formes incompatibles)."));
            result = cut.Shape();
        }
        if (result.IsNull() || !hasSolid(result))
            return fail(tr("L'operation n'a produit aucun solide : le profil est peut-etre hors de la piece."));
        // Refonte des faces coplanaires (confort). Pas en présence de faces gauches (filets hélicoïdaux, B-splines) :
        // sur un taraudage débouchant, ShapeUpgrade_UnifySameDomain ne se termine pas (OpenCASCADE 7.6, bêta 0.5).
        if (!hasFreeformFaces(result)) {
            try {
                ShapeUpgrade_UnifySameDomain unify(result, true, true, true);
                unify.Build();
                if (!unify.Shape().IsNull() && hasSolid(unify.Shape())) result = unify.Shape();
            } catch (const Standard_Failure&) {
                // la refonte des faces est un confort : on garde le resultat brut
            }
        }
        out = result;
        return {true, {}};
    } catch (const Standard_Failure& e) {
        const char* m = e.GetMessageString();
        return fail(trf("Erreur OpenCASCADE : %1", {m ? std::string(m) : tr("inconnue")}));
    }
}

} // namespace cao::geom
