# Copyright (C) 2022 The Qt Company Ltd.
# SPDX-License-Identifier: LicenseRef-Qt-Commercial OR BSD-3-Clause

cmake_minimum_required(VERSION 3.16)
project(audiosource LANGUAGES CXX)

if(NOT DEFINED INSTALL_EXAMPLESDIR)
    set(INSTALL_EXAMPLESDIR "examples")
endif()

set(INSTALL_EXAMPLEDIR "${INSTALL_EXAMPLESDIR}/multimedia/audiosource")

find_package(Qt6 REQUIRED COMPONENTS Core Gui Multimedia Widgets)

qt_standard_project_setup()

qt_add_executable(audiosource
    audiosource.cpp audiosource.h
    audiorecorder.cpp audiorecorder.h
    main.cpp
    3rdparty/dr_libs/dr_wav.h
)

target_include_directories(audiosource SYSTEM PRIVATE
    3rdparty
)

qt_add_ios_ffmpeg_libraries(audiosource)

set_target_properties(audiosource PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in
)

target_link_libraries(audiosource PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Multimedia
    Qt6::Widgets
)

install(TARGETS audiosource
    RUNTIME DESTINATION "${INSTALL_EXAMPLEDIR}"
    BUNDLE DESTINATION "${INSTALL_EXAMPLEDIR}"
    LIBRARY DESTINATION "${INSTALL_EXAMPLEDIR}"
)
