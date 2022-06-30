# Copyright (C) 2026 The Qt Company Ltd.
# SPDX-License-Identifier: LicenseRef-Qt-Commercial OR BSD-3-Clause

cmake_minimum_required(VERSION 3.16)
project(declarative-audioroom LANGUAGES CXX)

set(CMAKE_AUTOMOC ON)

if(NOT DEFINED INSTALL_EXAMPLESDIR)
    set(INSTALL_EXAMPLESDIR "examples")
endif()

set(INSTALL_EXAMPLEDIR "${INSTALL_EXAMPLESDIR}/spatialaudio/declarative-audioroom")

find_package(Qt6 REQUIRED COMPONENTS Core Gui Multimedia Qml Quick SpatialAudio)

qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(declarative-audioroom
    main.cpp
)

qt_add_ios_ffmpeg_libraries(declarative-audioroom)

qt_add_qml_module(declarative-audioroom
    URI DeclarativeAudioRoom
    VERSION 1.0
    QML_FILES
        Blackbird.qml
        Locomotive.qml
        MySlider.qml
        Room.qml
        Tracks.qml
        WalkController.qml
        Main.qml
    RESOURCES
        meshes/curvedRails.mesh
        meshes/grandfatherclock.mesh
        meshes/locomotive.mesh
        meshes/object_4.mesh
        meshes/object_5.mesh
        meshes/object_6.mesh
        meshes/object_7.mesh
        meshes/sleeper.mesh
        meshes/straightRail.mesh
        sounds/bell.wav
        sounds/straget__antique-wall-clock.mp3
        sounds/straget__blackbird-2.mp3
        sounds/train.mp3
)

set_target_properties(declarative-audioroom PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
)

target_link_libraries(declarative-audioroom PRIVATE
    Qt::Core
    Qt::Gui
    Qt::SpatialAudio
    Qt::Qml
    Qt::Quick
)

install(TARGETS declarative-audioroom
    BUNDLE DESTINATION .
    RUNTIME DESTINATION "${INSTALL_EXAMPLEDIR}"
    LIBRARY DESTINATION "${INSTALL_EXAMPLEDIR}"
)

qt_generate_deploy_qml_app_script(
    TARGET declarative-audioroom
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)

install(SCRIPT ${deploy_script})
