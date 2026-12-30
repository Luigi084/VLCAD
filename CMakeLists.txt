cmake_minimum_required(VERSION 3.25)
project(VLCAD VERSION 0.18.0 LANGUAGES CXX)
# Libellé affiché à l'utilisateur (titre, À propos, installateur).
set(VLCAD_VERSION_LABEL "beta 0.18")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
if(MSVC)
    # Sources en UTF-8 (accents, « Ø », « Δ » dans les messages) : sans /utf-8, MSVC les lit en Windows-1252.
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/utf-8>)   # pas pour rc.exe (icône), qui refuse /utf-8
endif()
set(CMAKE_AUTORCC ON)
if(WIN32)
    enable_language(RC)
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Widgets Network Test)
find_package(OpenCASCADE CONFIG REQUIRED)
find_package(ZLIB REQUIRED)   # décompression des fichiers 3MF (archives zip)
if(NOT OpenCASCADE_LIBRARIES)
    message(FATAL_ERROR "OpenCASCADE_LIBRARIES est vide : la configuration OpenCASCADE de vcpkg ne fournit pas la liste des bibliotheques.")
endif()
# Exclure les modules de l'outil de test "Draw" d'OpenCASCADE : inutiles pour VLCAD
# et absents des paquets Linux (Fedora, Ubuntu).
list(FILTER OpenCASCADE_LIBRARIES EXCLUDE REGEX "DRAW|Draw|Test$|^TKDCAF$|^TKIVtk")

# --- Noyau applicatif (sans GUI, sans OpenCASCADE) ---
add_library(cao_core STATIC
    src/core/TaskScheduler.cpp src/core/TaskScheduler.h
    src/core/CommandRegistry.cpp src/core/CommandRegistry.h
    src/core/Expression.cpp src/core/Expression.h
    src/core/I18n.cpp src/core/I18n.h
    src/core/UpdateInfo.cpp src/core/UpdateInfo.h
    src/core/Plugins.cpp src/core/Plugins.h)
configure_file(src/core/Version.h.in ${CMAKE_BINARY_DIR}/generated/core/Version.h @ONLY)
target_include_directories(cao_core PUBLIC src ${CMAKE_BINARY_DIR}/generated)
target_link_libraries(cao_core PUBLIC Qt6::Core)

# --- Geometrie : documents, import/export, proprietes (OpenCASCADE, sans GUI) ---
add_library(cao_geom STATIC
    src/geom/Text.cpp src/geom/Text.h
    src/geom/ShapeIO.cpp src/geom/ShapeIO.h
    src/geom/MeshIO.cpp src/geom/MeshIO.h
    src/geom/MeshFile.cpp src/geom/MeshFile.h
    src/geom/MeshExport.cpp src/geom/MeshExport.h
    src/geom/Surface.cpp src/geom/Surface.h
    src/geom/MeshFacet.cpp src/geom/MeshFacet.h
    src/geom/meshoptimizer/simplifier.cpp src/geom/meshoptimizer/meshoptimizer.h
    src/geom/ShapeProps.cpp src/geom/ShapeProps.h
    src/geom/Document.cpp src/geom/Document.h
    src/geom/IoResult.h
    src/geom/Entity2D.cpp src/geom/Entity2D.h
    src/geom/Chaining.cpp src/geom/Chaining.h
    src/geom/SketchModel.cpp src/geom/SketchModel.h
    src/geom/Dxf.cpp src/geom/Dxf.h
    src/geom/Profile.cpp src/geom/Profile.h
    src/geom/FaceOutline.cpp src/geom/FaceOutline.h
    src/geom/Boolean.cpp src/geom/Boolean.h
    src/geom/Hole.cpp src/geom/Hole.h
    src/geom/HoleWizard.cpp src/geom/HoleWizard.h
    src/geom/Measure.cpp src/geom/Measure.h
    src/geom/EdgeConvert.cpp src/geom/EdgeConvert.h
    src/geom/Projection.cpp src/geom/Projection.h
    src/geom/SketchEdit.cpp src/geom/SketchEdit.h
    src/geom/SketchSolver.cpp src/geom/SketchSolver.h
    src/geom/Feature.cpp src/geom/Feature.h
    src/geom/Contact.cpp src/geom/Contact.h
    src/geom/MoveSnap.cpp src/geom/MoveSnap.h
    src/geom/PartColors.cpp src/geom/PartColors.h
    src/geom/EdgeFeatures.cpp src/geom/EdgeFeatures.h
    src/geom/Pattern.cpp src/geom/Pattern.h
    src/geom/Sweep.cpp src/geom/Sweep.h
    src/geom/Curvature.cpp src/geom/Curvature.h
    src/geom/Interference.cpp src/geom/Interference.h
    src/geom/Assembly.cpp src/geom/Assembly.h
    src/geom/Bom.cpp src/geom/Bom.h
    src/geom/Thread.cpp src/geom/Thread.h
    src/geom/Drafting.cpp src/geom/Drafting.h
    src/geom/DrawingModel.cpp src/geom/DrawingModel.h
    src/geom/SheetMetal.cpp src/geom/SheetMetal.h src/geom/SheetMetalFlat.cpp
    src/geom/Sheet.cpp src/geom/Sheet.h
    src/geom/Section.cpp src/geom/Section.h
    src/geom/RefGeometry.cpp src/geom/RefGeometry.h
    src/geom/Materials.cpp src/geom/Materials.h
    src/geom/SketchClipboard.cpp src/geom/SketchClipboard.h
    src/geom/Parallel.h
    src/geom/OcctAliases.h
    src/geom/NumFormat.h
    src/geom/Svg.cpp src/geom/Svg.h
    src/geom/BinaryShape.cpp src/geom/BinaryShape.h
    src/geom/DirectEdit.cpp src/geom/DirectEdit.h
    src/geom/CurveFit.cpp src/geom/CurveFit.h
    src/geom/DisplayMesh.cpp src/geom/DisplayMesh.h
    src/geom/QuoteMetrics.cpp src/geom/QuoteMetrics.h)
target_include_directories(cao_geom PUBLIC src)
target_include_directories(cao_geom PUBLIC ${OpenCASCADE_INCLUDE_DIR})
if(WIN32)
    target_compile_definitions(cao_geom PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)   # windows.h ne doit pas masquer std::min / std::max
endif()
target_link_libraries(cao_geom PUBLIC ${OpenCASCADE_LIBRARIES} ZLIB::ZLIB)

# --- Plan imprimable : PDF vectoriel de la mise en plan (Qt Gui : polices, QPdfWriter) ---
add_library(cao_print STATIC
    src/print/DrawingPdf.cpp src/print/DrawingPdf.h)
target_include_directories(cao_print PUBLIC src)
target_link_libraries(cao_print PUBLIC cao_geom Qt6::Gui)

# --- Devis : tarifs, matériaux, calcul (Qt Core, sans GUI) ---
add_library(cao_quote STATIC
    src/quote/Tariffs.cpp src/quote/Tariffs.h
    src/quote/Quote.cpp src/quote/Quote.h)
target_include_directories(cao_quote PUBLIC src)
target_link_libraries(cao_quote PUBLIC cao_geom cao_core Qt6::Core)

# --- Projet natif .vlcad (Qt Core + géométrie, sans GUI) ---
add_library(cao_project STATIC
    src/project/Project.cpp src/project/Project.h
    src/project/FileAssembly.cpp src/project/FileAssembly.h
    src/project/Equations.cpp src/project/Equations.h)
target_include_directories(cao_project PUBLIC src)
target_link_libraries(cao_project PUBLIC cao_geom cao_core Qt6::Core)

# Assistant IA : outils sur le document, formats des API (Anthropic, OpenAI, Ollama), coffre des clés,
# IA personnalisée (protocole « VLCAD ↔ IA locale » v1 sur WebSocket, client intégré). Sans GUI.
add_library(cao_ai STATIC
    src/ai/AiTools.cpp src/ai/AiTools.h
    src/ai/AiProtocol.cpp src/ai/AiProtocol.h
    src/ai/SecretStore.cpp src/ai/SecretStore.h
    src/ai/WsClient.cpp src/ai/WsClient.h
    src/ai/CustomAi.cpp src/ai/CustomAi.h)
target_include_directories(cao_ai PUBLIC src)
target_link_libraries(cao_ai PUBLIC cao_project cao_geom cao_core Qt6::Core Qt6::Network)
if(WIN32)
    target_link_libraries(cao_ai PRIVATE advapi32)
elseif(APPLE)
    target_link_libraries(cao_ai PRIVATE "-framework Security" "-framework CoreFoundation")
endif()

# --- Application ---
add_executable(vlcad WIN32 MACOSX_BUNDLE
    src/main.cpp
    src/ui/MainWindow.cpp src/ui/MainWindow.h
    src/ui/PatternDialogs.cpp
    src/ui/EquationDialogs.cpp src/ui/InterferenceDialog.cpp src/ui/HoleDialog.cpp src/ui/AssemblyUi.cpp src/ui/BomDialog.cpp
    src/ui/ThreadDialog.cpp
    src/ui/SheetMetalUi.cpp
    src/ui/NoticeCapture.cpp
    src/ui/AiPanel.cpp src/ui/AiPanel.h
    src/ui/OcctViewport.cpp src/ui/OcctViewport.h
    src/ui/SketchCanvas.cpp src/ui/SketchCanvas.h
    src/ui/DrawingEditor.cpp src/ui/DrawingEditor.h
    src/ui/ExprSpinBox.cpp src/ui/ExprSpinBox.h
    src/ui/QuoteDialogs.cpp src/ui/QuoteDialogs.h
    src/ui/QtBaseTranslator.h
    src/ui/Updater.cpp src/ui/Updater.h
    src/ui/PluginDialog.cpp src/ui/PluginDialog.h
    src/ui/Ribbon.cpp src/ui/Ribbon.h
    src/resources/resources.qrc
    src/resources/icons.qrc
    src/resources/i18n.qrc)
if(WIN32)
    target_sources(vlcad PRIVATE src/resources/vlcad.rc)
endif()
if(APPLE)
    # macOS : application « VLCAD.app » (icône, version, identifiant, affichage Retina).
    set(VLCAD_ICNS ${CMAKE_SOURCE_DIR}/src/resources/icons/vlcad.icns)
    target_sources(vlcad PRIVATE ${VLCAD_ICNS})
    set_source_files_properties(${VLCAD_ICNS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(vlcad PROPERTIES
        OUTPUT_NAME VLCAD
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/cmake/MacOSXBundleInfo.plist.in
        MACOSX_BUNDLE_BUNDLE_NAME VLCAD
        MACOSX_BUNDLE_GUI_IDENTIFIER fr.crea-dictive.vlcad
        MACOSX_BUNDLE_ICON_FILE vlcad.icns
        MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
        MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
        MACOSX_BUNDLE_INFO_STRING "VLCAD ${VLCAD_VERSION_LABEL}"
        MACOSX_BUNDLE_COPYRIGHT "© 2026 Luigi Laplace et Vincent Belloy — GNU GPL v3 ou ultérieure")
endif()
target_compile_definitions(vlcad PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(vlcad PRIVATE cao_core cao_geom cao_print cao_quote cao_project cao_ai Qt6::Widgets Qt6::Network)

# Deploiement du plugin de plateforme Qt a cote de l'executable
if(WIN32)
    add_custom_command(TARGET vlcad POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:vlcad>/platforms"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:Qt6::QWindowsIntegrationPlugin>"
                "$<TARGET_FILE_DIR:vlcad>/platforms/")
endif()

# --- Tests ---
enable_testing()
add_executable(test_core tests/test_core.cpp)
target_link_libraries(test_core PRIVATE cao_core Qt6::Test)
add_test(NAME test_core COMMAND test_core)

add_executable(test_geom tests/test_geom.cpp)
target_link_libraries(test_geom PRIVATE cao_geom Qt6::Test)
add_test(NAME test_geom COMMAND test_geom)

add_executable(test_drawing tests/test_drawing.cpp)
target_link_libraries(test_drawing PRIVATE cao_geom Qt6::Test)
add_test(NAME test_drawing COMMAND test_drawing)

add_executable(test_editing tests/test_editing.cpp)
target_link_libraries(test_editing PRIVATE cao_geom Qt6::Test)
add_test(NAME test_editing COMMAND test_editing)

add_executable(test_projection tests/test_projection.cpp)
target_link_libraries(test_projection PRIVATE cao_geom Qt6::Test)
add_test(NAME test_projection COMMAND test_projection)

add_executable(test_svg tests/test_svg.cpp)
target_link_libraries(test_svg PRIVATE cao_geom Qt6::Test)
add_test(NAME test_svg COMMAND test_svg)

add_executable(test_directedit tests/test_directedit.cpp)
target_link_libraries(test_directedit PRIVATE cao_geom Qt6::Test)
add_test(NAME test_directedit COMMAND test_directedit)

add_executable(test_contact tests/test_contact.cpp)
target_link_libraries(test_contact PRIVATE cao_geom Qt6::Test)
add_test(NAME test_contact COMMAND test_contact)

add_executable(test_edgefeatures tests/test_edgefeatures.cpp)
target_link_libraries(test_edgefeatures PRIVATE cao_geom Qt6::Test)
add_test(NAME test_edgefeatures COMMAND test_edgefeatures)
add_executable(test_section tests/test_section.cpp)
target_link_libraries(test_section PRIVATE cao_geom Qt6::Test)
add_test(NAME test_section COMMAND test_section)
add_executable(test_materials tests/test_materials.cpp)
target_link_libraries(test_materials PRIVATE cao_geom cao_quote Qt6::Test)
add_test(NAME test_materials COMMAND test_materials)
add_executable(test_clipboard tests/test_clipboard.cpp)
target_link_libraries(test_clipboard PRIVATE cao_geom Qt6::Test)
add_test(NAME test_clipboard COMMAND test_clipboard)

add_executable(test_partcolors tests/test_partcolors.cpp)
target_link_libraries(test_partcolors PRIVATE cao_geom Qt6::Test)
add_test(NAME test_partcolors COMMAND test_partcolors)

add_executable(test_movesnap tests/test_movesnap.cpp)
target_link_libraries(test_movesnap PRIVATE cao_geom Qt6::Test)
add_test(NAME test_movesnap COMMAND test_movesnap)

add_executable(test_features tests/test_features.cpp)
target_link_libraries(test_features PRIVATE cao_geom Qt6::Test)
add_test(NAME test_features COMMAND test_features)
add_executable(test_pattern tests/test_pattern.cpp)
target_link_libraries(test_pattern PRIVATE cao_geom Qt6::Test)
add_test(NAME test_pattern COMMAND test_pattern)
add_executable(test_interference tests/test_interference.cpp)
target_link_libraries(test_interference PRIVATE cao_geom Qt6::Test)
add_test(NAME test_interference COMMAND test_interference)

add_executable(test_bom tests/test_bom.cpp)
target_link_libraries(test_bom PRIVATE cao_geom Qt6::Test)
add_test(NAME test_bom COMMAND test_bom)

add_executable(test_thread tests/test_thread.cpp)
target_link_libraries(test_thread PRIVATE cao_project cao_geom Qt6::Test)
add_test(NAME test_thread COMMAND test_thread)

add_executable(test_drafting tests/test_drafting.cpp)
target_link_libraries(test_drafting PRIVATE cao_geom Qt6::Test)
add_test(NAME test_drafting COMMAND test_drafting)

add_executable(test_drawingmodel tests/test_drawingmodel.cpp)
target_link_libraries(test_drawingmodel PRIVATE cao_geom Qt6::Test)
add_test(NAME test_drawingmodel COMMAND test_drawingmodel)

add_executable(test_sheetmetal tests/test_sheetmetal.cpp)
target_link_libraries(test_sheetmetal PRIVATE cao_geom Qt6::Test)
add_test(NAME test_sheetmetal COMMAND test_sheetmetal)

add_executable(test_fileassembly tests/test_fileassembly.cpp)
target_link_libraries(test_fileassembly PRIVATE cao_project cao_geom Qt6::Test)
add_test(NAME test_fileassembly COMMAND test_fileassembly)

add_executable(test_sheet tests/test_sheet.cpp)
target_link_libraries(test_sheet PRIVATE cao_print cao_geom Qt6::Gui Qt6::Test)
add_test(NAME test_sheet COMMAND test_sheet)
set_tests_properties(test_sheet PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
# Windows : le plugin de plateforme « offscreen » à côté des tests (sans lui, Qt s'arrête sur une boîte de dialogue
# d'erreur qui bloque le test indéfiniment : bêta 0.7 et 0.8, compilation Windows annulée au bout de 5 h).
if(WIN32)
    if(TARGET Qt6::QOffscreenIntegrationPlugin)
        add_custom_command(TARGET test_sheet POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:test_sheet>/platforms"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "$<TARGET_FILE:Qt6::QOffscreenIntegrationPlugin>"
                    "$<TARGET_FILE_DIR:test_sheet>/platforms/")
    else()
        # Pas de plugin « offscreen » dans ce Qt : plateforme Windows normale (le runner a une session de bureau).
        set_tests_properties(test_sheet PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=windows")
    endif()
endif()

add_executable(test_assembly tests/test_assembly.cpp)
target_link_libraries(test_assembly PRIVATE cao_project cao_geom Qt6::Test)
add_test(NAME test_assembly COMMAND test_assembly)

add_executable(test_holes tests/test_holes.cpp)
target_link_libraries(test_holes PRIVATE cao_project cao_geom Qt6::Test)
add_test(NAME test_holes COMMAND test_holes)

add_executable(test_curvature tests/test_curvature.cpp)
target_link_libraries(test_curvature PRIVATE cao_geom Qt6::Test)
add_test(NAME test_curvature COMMAND test_curvature)

add_executable(test_symmetry tests/test_symmetry.cpp)
target_link_libraries(test_symmetry PRIVATE cao_project Qt6::Test)
add_test(NAME test_symmetry COMMAND test_symmetry)

add_executable(test_sweep tests/test_sweep.cpp)
target_link_libraries(test_sweep PRIVATE cao_project Qt6::Test)
add_test(NAME test_sweep COMMAND test_sweep)
add_executable(test_equations tests/test_equations.cpp)
target_link_libraries(test_equations PRIVATE cao_project Qt6::Test)
add_test(NAME test_equations COMMAND test_equations)

add_executable(test_constraints tests/test_constraints.cpp)
target_link_libraries(test_constraints PRIVATE cao_geom Qt6::Test)
add_test(NAME test_constraints COMMAND test_constraints)

add_executable(test_meshio tests/test_meshio.cpp)
target_link_libraries(test_meshio PRIVATE cao_geom Qt6::Test)
add_test(NAME test_meshio COMMAND test_meshio)

add_executable(test_update tests/test_update.cpp)
target_link_libraries(test_update PRIVATE cao_core Qt6::Test)
add_test(NAME test_update COMMAND test_update)

add_executable(test_plugins tests/test_plugins.cpp)
target_link_libraries(test_plugins PRIVATE cao_core cao_geom Qt6::Test)
add_test(NAME test_plugins COMMAND test_plugins)

add_executable(test_project tests/test_project.cpp)
target_link_libraries(test_project PRIVATE cao_project Qt6::Test)
add_test(NAME test_project COMMAND test_project)
add_executable(test_refplanes tests/test_refplanes.cpp)
target_link_libraries(test_refplanes PRIVATE cao_project Qt6::Test)
add_test(NAME test_refplanes COMMAND test_refplanes)
add_executable(test_ai tests/test_ai.cpp)
target_link_libraries(test_ai PRIVATE cao_ai Qt6::Test)
add_test(NAME test_ai COMMAND test_ai)

add_executable(test_customai tests/test_customai.cpp)
target_link_libraries(test_customai PRIVATE cao_ai Qt6::Test Qt6::Network)
add_test(NAME test_customai COMMAND test_customai)

add_executable(test_quote tests/test_quote.cpp)
target_link_libraries(test_quote PRIVATE cao_quote Qt6::Test)
add_test(NAME test_quote COMMAND test_quote)

add_executable(test_i18n tests/test_i18n.cpp)
target_link_libraries(test_i18n PRIVATE cao_core cao_geom Qt6::Test)
target_compile_definitions(test_i18n PRIVATE VLCAD_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME test_i18n COMMAND test_i18n)
# Catalogues complets et cohérents avec les sources (textes manquants, %1…, balises) : nécessite Python 3.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME test_i18n_catalogs COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/i18n/i18n.py check)
endif()
add_executable(test_expression tests/test_expression.cpp)
target_link_libraries(test_expression PRIVATE cao_core Qt6::Test)
add_test(NAME test_expression COMMAND test_expression)
