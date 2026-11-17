# Copyright (C) 2024 The Qt Company Ltd.
# SPDX-License-Identifier: BSD-3-Clause

if(NOT QT_BUILD_STANDALONE_TESTS AND NOT QT_BUILDING_QT)
    cmake_minimum_required(VERSION 3.16)
    project(tst_multiapp LANGUAGES CXX)
    find_package(Qt6BuildInternals REQUIRED COMPONENTS STANDALONE_TEST)
endif()

qt_internal_multimedia_add_test(tst_multiapp
    NEEDS_MEDIA_BACKEND_PLUGINS
    SOURCES
        tst_multiapp.cpp
    LIBRARIES
        Qt::Core
        Qt::MultimediaPrivate
    LABELS
        gstreamer-ci-nightly
)

set(resources_resource_files
    "double-drop.wav"
)

qt_add_resources(tst_multiapp "resources"
    PREFIX
        "/"
    FILES
        ${resources_resource_files}
)
