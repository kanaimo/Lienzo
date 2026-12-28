cmake_minimum_required(VERSION 3.21)
project(p2_stylus_probe VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_SUPPRESS_REGENERATION ON)
set(QT_NO_PRIVATE_MODULE_WARNING ON)

find_package(Qt6 6.7 REQUIRED COMPONENTS Core Gui Quick)

qt_standard_project_setup()

# Núcleo C++20 puro (0 dependencias de Qt)
add_library(p2_core STATIC
    src/core/RawInputSample.hpp
    src/core/InputSessionLogger.hpp
    src/core/InputSessionLogger.cpp
)
target_include_directories(p2_core PUBLIC src)

qt_add_executable(p2_stylus_probe
    src/main.cpp
    src/QtStylusProbeItem.hpp
    src/QtStylusProbeItem.cpp
    src/platform/Win32RawProbe.hpp
    src/platform/Win32RawProbe.cpp
)

qt_add_resources(p2_stylus_probe "p2_qml"
    PREFIX "/"
    FILES
        qml/Main.qml
)

target_link_libraries(p2_stylus_probe PRIVATE
    p2_core
    Qt6::Core
    Qt6::Gui
    Qt6::Quick
)

if(WIN32)
    target_link_libraries(p2_stylus_probe PRIVATE user32)
endif()
