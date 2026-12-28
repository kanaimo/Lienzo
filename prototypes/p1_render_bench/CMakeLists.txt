cmake_minimum_required(VERSION 3.21)
project(p1_render_bench VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_SUPPRESS_REGENERATION ON)
set(QT_NO_PRIVATE_MODULE_WARNING ON)

find_package(Qt6 6.7 REQUIRED COMPONENTS Core Gui Quick ShaderTools OPTIONAL_COMPONENTS GuiPrivate)

qt_standard_project_setup()

# Núcleo C++20 puro (0 dependencias de Qt)
add_library(p1_core STATIC
    src/core/TileTypes.hpp
    src/core/SyntheticTileGrid.hpp
    src/core/SyntheticTileGrid.cpp
    src/core/BenchmarkMetrics.hpp
    src/core/BenchmarkMetrics.cpp
)
target_include_directories(p1_core PUBLIC src)

qt_add_executable(p1_render_bench
    src/main.cpp
    src/BenchmarkController.hpp
    src/BenchmarkController.cpp
    src/platform/SystemMemoryProbe.hpp
    src/platform/SystemMemoryProbe.cpp
    src/render_qt/RhiTileAtlasEngine.hpp
    src/render_qt/RhiTileAtlasEngine.cpp
    src/render_qt/TileRhiItem.hpp
    src/render_qt/TileRhiItem.cpp
    src/render_qt/TileRenderNodeItem.hpp
    src/render_qt/TileRenderNodeItem.cpp
)

qt_add_resources(p1_render_bench "p1_qml"
    PREFIX "/"
    FILES
        qml/Main.qml
)

# qsb se ejecuta únicamente en build time (GPLv3 con Qt-GPL-exception-1.0);
# en runtime solo carga QShader desde QtGui (LGPLv3).
qt_add_shaders(p1_render_bench "p1_shaders"
    PREFIX "/"
    FILES
        shaders/tile.vert
        shaders/tile.frag
)

target_link_libraries(p1_render_bench PRIVATE
    p1_core
    Qt6::Core
    Qt6::Gui
    Qt6::GuiPrivate # Aislado únicamente para RhiTileAtlasEngine / TileRhiItem / TileRenderNodeItem
    Qt6::Quick
    Qt6::ShaderTools
)

if(WIN32)
    target_link_libraries(p1_render_bench PRIVATE psapi dxgi)
endif()
