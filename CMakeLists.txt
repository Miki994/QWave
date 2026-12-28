cmake_minimum_required(VERSION 3.21)
project(qwave VERSION 1.0 LANGUAGES CXX)

# Shown in the About window, with a link to the profile.
set(QWAVE_GITHUB_USER "Miki994")

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

# Without this an ordinary build is completely unoptimised.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets Concurrent OpenGLWidgets Network)
find_package(PkgConfig REQUIRED)
pkg_check_modules(MPV REQUIRED IMPORTED_TARGET mpv)
pkg_check_modules(DVBV5 REQUIRED IMPORTED_TARGET libdvbv5)

add_executable(qwave
    src/main.cpp
    src/AboutDialog.cpp
    src/ChannelModel.cpp
    src/DabWindow.cpp
    src/EpgDialog.cpp
    src/FmDsp.cpp
    src/FmWindow.cpp
    src/MainWindow.cpp
    src/MpvWidget.cpp
    src/RdsDecoder.cpp
    src/SettingsDialog.cpp
)

# Picked up if your Lang module has a source file.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/src/Lang.cpp)
    target_sources(qwave PRIVATE src/Lang.cpp)
endif()

target_compile_definitions(qwave PRIVATE
    QWAVE_VERSION="${PROJECT_VERSION}"
    QWAVE_GITHUB_USER="${QWAVE_GITHUB_USER}"
)

# The FM demodulator runs on every radio sample; let the compiler vectorise it.
set_source_files_properties(src/FmDsp.cpp PROPERTIES COMPILE_OPTIONS "-O3;-ffast-math")

set(QWAVE_RESOURCES resources/eu_dvbt2_muxes.json)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/resources/qwave.svg)
    list(APPEND QWAVE_RESOURCES resources/qwave.svg)
endif()
qt_add_resources(qwave "assets" PREFIX "/" BASE resources FILES ${QWAVE_RESOURCES})

# Loaded into welle-cli so that its web server listens on 127.0.0.1 only.
add_library(qwave_loopback MODULE src/loopback.cpp)
target_link_libraries(qwave_loopback PRIVATE ${CMAKE_DL_LIBS})
add_dependencies(qwave qwave_loopback)

target_link_libraries(qwave PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Concurrent
    Qt6::OpenGLWidgets
    Qt6::Network
    PkgConfig::MPV
    PkgConfig::DVBV5
)
