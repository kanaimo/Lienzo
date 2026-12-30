cmake_minimum_required(VERSION 3.21)
project(art_studio VERSION 0.4.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_SUPPRESS_REGENERATION ON)
set(QT_NO_PRIVATE_MODULE_WARNING ON)

# 1. Dependencias permisivas verificadas (sin código GPL):
#    - SQLite 3.55.0 Amalgamation (Dominio Público)
#    - LZ4 1.10.0 (BSD 2-Clause, únicamente lib/lz4.c y lib/lz4.h)
#    - miniz 3.0.2 (MIT, únicamente miniz.c y miniz.h para OpenRaster .ora / PNG)
set(STUDIO_DEPS_DIR "${CMAKE_BINARY_DIR}/_deps")
set(SQLITE_ZIP "${STUDIO_DEPS_DIR}/sqlite-amalgamation-3550000.zip")
set(SQLITE_SRC_DIR "${STUDIO_DEPS_DIR}/sqlite/sqlite-amalgamation-3550000")

if(NOT EXISTS "${SQLITE_SRC_DIR}/sqlite3.c")
    file(MAKE_DIRECTORY "${STUDIO_DEPS_DIR}/sqlite")
    message(STATUS "Descargando SQLite 3.55.0 Amalgamation (Dominio Publico)...")
    file(DOWNLOAD
        "https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip"
        "${SQLITE_ZIP}"
        EXPECTED_HASH SHA256=c3408626159420e3096ff78825648787eb92e3e1250ecbae1ea096cfeb1fd782
        SHOW_PROGRESS
    )
    file(ARCHIVE_EXTRACT INPUT "${SQLITE_ZIP}" DESTINATION "${STUDIO_DEPS_DIR}/sqlite")
endif()

set(LZ4_TGZ "${STUDIO_DEPS_DIR}/lz4-1.10.0.tar.gz")
set(LZ4_LIB_DIR "${STUDIO_DEPS_DIR}/lz4/lz4-1.10.0/lib")

if(NOT EXISTS "${LZ4_LIB_DIR}/lz4.c")
    file(MAKE_DIRECTORY "${STUDIO_DEPS_DIR}/lz4")
    message(STATUS "Descargando LZ4 1.10.0 (BSD 2-Clause, solo lib/lz4.*)...")
    file(DOWNLOAD
        "https://github.com/lz4/lz4/archive/refs/tags/v1.10.0.tar.gz"
        "${LZ4_TGZ}"
        EXPECTED_HASH SHA256=537512904744b35e232912055ccf8ec66d768639ff3abe5788d90d792ec5f48b
        SHOW_PROGRESS
    )
    file(ARCHIVE_EXTRACT INPUT "${LZ4_TGZ}" DESTINATION "${STUDIO_DEPS_DIR}/lz4")
endif()

set(MINIZ_ZIP "${STUDIO_DEPS_DIR}/miniz-3.0.2.zip")
set(MINIZ_SRC_DIR "${STUDIO_DEPS_DIR}/miniz")

if(NOT EXISTS "${MINIZ_SRC_DIR}/miniz.c")
    file(MAKE_DIRECTORY "${MINIZ_SRC_DIR}")
    message(STATUS "Descargando miniz 3.0.2 (MIT, para OpenRaster .ora y PNG)...")
    file(DOWNLOAD
        "https://github.com/richgel999/miniz/releases/download/3.0.2/miniz-3.0.2.zip"
        "${MINIZ_ZIP}"
        EXPECTED_HASH SHA256=ada38db0b703a56d3dd6d57bf84a9c5d664921d870d8fea4db153979fb5332c5
        SHOW_PROGRESS
    )
    file(ARCHIVE_EXTRACT INPUT "${MINIZ_ZIP}" DESTINATION "${MINIZ_SRC_DIR}")
endif()

add_library(studio_deps STATIC
    "${SQLITE_SRC_DIR}/sqlite3.c"
    "${LZ4_LIB_DIR}/lz4.c"
    "${MINIZ_SRC_DIR}/miniz.c"
)
target_include_directories(studio_deps PUBLIC "${SQLITE_SRC_DIR}" "${LZ4_LIB_DIR}" "${MINIZ_SRC_DIR}")
target_compile_definitions(studio_deps PRIVATE SQLITE_THREADSAFE=1 SQLITE_OMIT_LOAD_EXTENSION=1)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set_source_files_properties(
        "${SQLITE_SRC_DIR}/sqlite3.c"
        "${LZ4_LIB_DIR}/lz4.c"
        "${MINIZ_SRC_DIR}/miniz.c"
        PROPERTIES COMPILE_OPTIONS "-w")
endif()

# 2. Módulos C++20 puros del núcleo (0 dependencias de Qt)
add_library(studio_input STATIC
    modules/core/Types.hpp
    modules/core/ColorSpace.hpp
    modules/input/InputTypes.hpp
    modules/input/InputNormalizer.hpp
    modules/input/InputNormalizer.cpp
)
target_include_directories(studio_input PUBLIC modules)

add_library(studio_geometry STATIC
    modules/geometry/RulerSystem.hpp
    modules/geometry/RulerSystem.cpp
)
target_include_directories(studio_geometry PUBLIC modules)

add_library(studio_surface STATIC
    modules/surface/SurfaceSystem.hpp
    modules/surface/SurfaceSystem.cpp
    modules/surface/MaterialInteraction.hpp
    modules/surface/MaterialInteraction.cpp
)
target_include_directories(studio_surface PUBLIC modules)
target_link_libraries(studio_surface PUBLIC studio_input)

add_library(studio_tiles STATIC
    modules/tiles/TiledLayerSurface.hpp
    modules/tiles/TiledLayerSurface.cpp
)
target_include_directories(studio_tiles PUBLIC modules)
target_link_libraries(studio_tiles PUBLIC studio_input)

add_library(studio_brush STATIC
    modules/brush/BrushModel.hpp
    modules/brush/BrushPreset.hpp
    modules/brush/BrushEngine.hpp
    modules/brush/BrushEngine.cpp
    modules/brush/BrushImporter.hpp
    modules/brush/BrushImporter.cpp
)
target_include_directories(studio_brush PUBLIC modules)
target_link_libraries(studio_brush PUBLIC studio_tiles studio_geometry studio_surface studio_deps)

add_library(studio_document STATIC
    modules/document/DocumentModel.hpp
    modules/document/CanvasStore.hpp
    modules/document/CanvasStore.cpp
    modules/document/UndoHistory.hpp
    modules/document/UndoHistory.cpp
    modules/document/CanvasDocument.hpp
    modules/document/CanvasDocument.cpp
)
target_include_directories(studio_document PUBLIC modules)
target_link_libraries(studio_document PUBLIC studio_brush studio_tiles studio_geometry studio_surface studio_deps)

add_library(studio_io STATIC
    modules/io/ImageExchange.hpp
    modules/io/ImageExchange.cpp
)
target_include_directories(studio_io PUBLIC modules)
target_link_libraries(studio_io PUBLIC studio_document studio_deps)

add_library(studio_core INTERFACE)
target_link_libraries(studio_core INTERFACE studio_io studio_document studio_brush studio_tiles studio_geometry studio_surface studio_input studio_deps)

# 3. Batería automatizada del núcleo puro (Windows, Linux y CI sin Qt)
add_executable(studio_core_tests tests/core_tests.cpp)
target_link_libraries(studio_core_tests PRIVATE studio_core)

# 4. Aplicación Qt Quick completa
find_package(Qt6 6.7 COMPONENTS Core Gui Quick ShaderTools OPTIONAL_COMPONENTS GuiPrivate QUIET)
if(Qt6_FOUND)
    qt_standard_project_setup()

    qt_add_executable(art_studio
        src/main.cpp
        modules/platform/SystemMemoryProbe.hpp
        modules/platform/SystemMemoryProbe.cpp
        modules/platform/NativeFileDialogs.hpp
        modules/platform/NativeFileDialogs.cpp
        modules/platform/Win32StylusFeeder.hpp
        modules/platform/Win32StylusFeeder.cpp
        modules/render/BrushPreviewItem.hpp
        modules/render/BrushPreviewItem.cpp
        modules/render/CanvasViewportItem.hpp
        modules/render/CanvasViewportItem.cpp
        modules/render/MixingPadItem.hpp
        modules/render/MixingPadItem.cpp
        modules/render/LayerThumbnailProvider.hpp
        modules/render/LayerThumbnailProvider.cpp
    )
    target_include_directories(art_studio PRIVATE modules)

    qt_add_resources(art_studio "studio_qml"
        PREFIX "/"
        FILES
            modules/ui/Main.qml
    )

    qt_add_shaders(art_studio "studio_shaders"
        PREFIX "/"
        FILES
            modules/ui/shaders/canvas.vert
            modules/ui/shaders/canvas.frag
    )

    target_link_libraries(art_studio PRIVATE
        studio_core
        Qt6::Core
        Qt6::Gui
        Qt6::GuiPrivate
        Qt6::Quick
        Qt6::ShaderTools
    )

    if(WIN32)
        target_link_libraries(art_studio PRIVATE user32 psapi dxgi comdlg32 shell32 ole32)
    endif()
endif()
