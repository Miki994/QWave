cmake_minimum_required(VERSION 3.16)
project(qwave LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Core Gui Concurrent)

find_package(PkgConfig REQUIRED)

pkg_check_modules(MPV REQUIRED IMPORTED_TARGET mpv)

add_executable(qwave
    main.cpp
    MainWindow.h MainWindow.cpp
    MpvWidget.h MpvWidget.cpp
    SettingsDialog.h SettingsDialog.cpp
    EpgDialog.h EpgDialog.cpp
    FmWindow.h FmWindow.cpp
    RdsDecoder.h RdsDecoder.cpp
    ChannelModel.h ChannelModel.cpp
)

target_link_libraries(qwave PRIVATE Qt6::Widgets Qt6::Core Qt6::Gui Qt6::Concurrent mpv dvbv5)

