cmake_minimum_required(VERSION 3.21)
project(p4_canvas_bench VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_SUPPRESS_REGENERATION ON)

# 1. Descarga y verificación criptográfica oficial (sin código GPL):
#    - SQLite 3.55.0 Amalgamation (Dominio Público)
#    - LZ4 1.10.0 (BSD 2-Clause, únicamente lib/lz4.c y lib/lz4.h)
set(P4_DEPS_DIR "${CMAKE_BINARY_DIR}/_deps")
set(SQLITE_ZIP "${P4_DEPS_DIR}/sqlite-amalgamation-3550000.zip")
set(SQLITE_SRC_DIR "${P4_DEPS_DIR}/sqlite/sqlite-amalgamation-3550000")

if(NOT EXISTS "${SQLITE_SRC_DIR}/sqlite3.c")
    file(MAKE_DIRECTORY "${P4_DEPS_DIR}/sqlite")
    message(STATUS "Descargando SQLite 3.55.0 Amalgamation (Dominio Publico)...")
    file(DOWNLOAD
        "https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip"
        "${SQLITE_ZIP}"
        EXPECTED_HASH SHA256=c3408626159420e3096ff78825648787eb92e3e1250ecbae1ea096cfeb1fd782
        SHOW_PROGRESS
    )
    file(ARCHIVE_EXTRACT INPUT "${SQLITE_ZIP}" DESTINATION "${P4_DEPS_DIR}/sqlite")
endif()

set(LZ4_TGZ "${P4_DEPS_DIR}/lz4-1.10.0.tar.gz")
set(LZ4_LIB_DIR "${P4_DEPS_DIR}/lz4/lz4-1.10.0/lib")

if(NOT EXISTS "${LZ4_LIB_DIR}/lz4.c")
    file(MAKE_DIRECTORY "${P4_DEPS_DIR}/lz4")
    message(STATUS "Descargando LZ4 1.10.0 (BSD 2-Clause, solo lib/lz4.*)...")
    file(DOWNLOAD
        "https://github.com/lz4/lz4/archive/refs/tags/v1.10.0.tar.gz"
        "${LZ4_TGZ}"
        EXPECTED_HASH SHA256=537512904744b35e232912055ccf8ec66d768639ff3abe5788d90d792ec5f48b
        SHOW_PROGRESS
    )
    file(ARCHIVE_EXTRACT INPUT "${LZ4_TGZ}" DESTINATION "${P4_DEPS_DIR}/lz4")
endif()

add_library(p4_deps STATIC
    "${SQLITE_SRC_DIR}/sqlite3.c"
    "${LZ4_LIB_DIR}/lz4.c"
)
target_include_directories(p4_deps PUBLIC "${SQLITE_SRC_DIR}" "${LZ4_LIB_DIR}")
target_compile_definitions(p4_deps PRIVATE SQLITE_THREADSAFE=1 SQLITE_OMIT_LOAD_EXTENSION=1)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set_source_files_properties("${SQLITE_SRC_DIR}/sqlite3.c" "${LZ4_LIB_DIR}/lz4.c"
        PROPERTIES COMPILE_OPTIONS "-w")
endif()

# 2. Núcleo C++20 puro (0 dependencias de Qt)
add_library(p4_core STATIC
    src/core/DocumentTypes.hpp
    src/core/CanvasSqliteStore.hpp
    src/core/CanvasSqliteStore.cpp
    src/core/CanvasBenchSuite.hpp
    src/core/CanvasBenchSuite.cpp
)
target_include_directories(p4_core PUBLIC src)
target_link_libraries(p4_core PUBLIC p4_deps)
if(WIN32)
    target_link_libraries(p4_core PUBLIC psapi)
endif()

# 3. Ejecutable CLI puro (funciona sin GUI en Linux/CI y Windows)
add_executable(p4_cli_bench src/cli_main.cpp)
target_link_libraries(p4_cli_bench PRIVATE p4_core)

# 4. Aplicación Qt Quick interactiva (si Qt 6 está disponible)
find_package(Qt6 6.7 COMPONENTS Core Gui Quick QUIET)
if(Qt6_FOUND)
    qt_standard_project_setup()
    qt_add_executable(p4_canvas_bench src/main.cpp)
    qt_add_resources(p4_canvas_bench "p4_qml"
        PREFIX "/"
        FILES
            qml/Main.qml
    )
    target_link_libraries(p4_canvas_bench PRIVATE
        p4_core
        Qt6::Core
        Qt6::Gui
        Qt6::Quick
    )
endif()
