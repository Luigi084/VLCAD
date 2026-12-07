#include "BinaryShape.h"
#include "geom/Text.h"

#include <sstream>

#include <BinTools.hxx>
#include <Standard_Failure.hxx>

namespace cao::geom {

std::string shapeToBytes(const TopoDS_Shape& shape) {
    std::ostringstream os(std::ios::out | std::ios::binary);
    BinTools::Write(shape, os, Standard_True, Standard_False, BinTools_FormatVersion_VERSION_4);
    return os.str();
}

bool shapeFromBytes(const std::string& bytes, TopoDS_Shape& out, std::string* error) {
    try {
        std::istringstream is(bytes, std::ios::in | std::ios::binary);
        TopoDS_Shape s;
        BinTools::Read(s, is);
        if (s.IsNull()) {
            if (error) *error = tr("géométrie vide ou illisible");
            return false;
        }
        out = s;
        return true;
    } catch (const Standard_Failure& e) {
        if (error) *error = trf("géométrie illisible : %1", {e.GetMessageString() ? std::string(e.GetMessageString()) : tr("erreur OpenCASCADE")});
    } catch (const std::exception& e) {
        if (error) *error = trf("géométrie illisible : %1", {e.what()});
    }
    return false;
}

} // namespace cao::geom
