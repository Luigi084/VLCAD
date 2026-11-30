#pragma once
// Alias des collections OpenCASCADE.
// OCCT 8 déclare obsolètes les en-têtes TopTools_ListOfShape.hxx,
// TopTools_IndexedMapOfShape.hxx, TDF_LabelSequence.hxx, etc. Les types
// NCollection ci-dessous sont strictement identiques à ces typedefs
// (OCCT 7.6 à 8.x), ils restent donc compatibles avec l'API OCCT
// (TopExp::MapShapes, XCAFDoc_ShapeTool::GetFreeShapes...).
#include <NCollection_IndexedDataMap.hxx>
#include <NCollection_IndexedMap.hxx>
#include <NCollection_List.hxx>
#include <NCollection_Sequence.hxx>
#include <TDF_Label.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <TopoDS_Shape.hxx>

namespace vlc::occ {
using ShapeList = NCollection_List<TopoDS_Shape>;
using ShapeIndexedMap = NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher>;
using ShapeListMap = NCollection_IndexedDataMap<TopoDS_Shape, ShapeList, TopTools_ShapeMapHasher>;
using LabelSequence = NCollection_Sequence<TDF_Label>;
} // namespace vlc::occ
