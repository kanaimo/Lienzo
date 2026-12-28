cmake_minimum_required(VERSION 3.21)
project(p3_brush_bench VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_SUPPRESS_REGENERATION ON)
set(QT_NO_PRIVATE_MODULE_WARNING ON)

find_package(Qt6 6.7 REQUIRED COMPONENTS Core Gui Quick ShaderTools OPTIONAL_COMPONENTS GuiPrivate)

qt_standard_project_setup()

# Núcleo C++20 puro (0 dependencias de Qt / GPL)
add_library(p3_core STATIC
    src/core/BrushTypes.hpp
    src/core/TiledSurface.hpp
    src/core/TiledSurface.cpp
    src/core/BrushEngine.hpp
    src/core/BrushEngine.cpp
    src/core/BrushBenchSuite.hpp
    src/core/BrushBenchSuite.cpp
)
target_include_directories(p3_core PUBLIC src)

qt_add_executable(p3_brush_bench
    src/main.cpp
    src/platform/SystemMemoryProbe.hpp
    src/platform/SystemMemoryProbe.cpp
    src/platform/Win32StylusFeeder.hpp
    src/platform/Win32StylusFeeder.cpp
    src/render_qt/BrushCanvasItem.hpp
    src/render_qt/BrushCanvasItem.cpp
)

qt_add_resources(p3_brush_bench "p3_qml"
    PREFIX "/"
    FILES
        qml/Main.qml
)

qt_add_shaders(p3_brush_bench "p3_shaders"
    PREFIX "/"
    FILES
        shaders/canvas.vert
        shaders/canvas.frag
)

target_link_libraries(p3_brush_bench PRIVATE
    p3_core
    Qt6::Core
    Qt6::Gui
    Qt6::GuiPrivate # Aislado únicamente en BrushCanvasItem (QSGRenderNode + QRhi)
    Qt6::Quick
    Qt6::ShaderTools
)

if(WIN32)
    target_link_libraries(p3_brush_bench PRIVATE user32 psapi dxgi)
endif()
