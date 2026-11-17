# Copyright (C) 2026 The Qt Company Ltd.
# SPDX-License-Identifier: BSD-3-Clause

if(NOT QT_BUILD_STANDALONE_TESTS AND NOT QT_BUILDING_QT)
    cmake_minimum_required(VERSION 3.16)
    project(tst_multimedia_shutdown LANGUAGES CXX)
    find_package(Qt6BuildInternals REQUIRED COMPONENTS STANDALONE_TEST)
endif()

qt_internal_multimedia_add_test(tst_multimedia_shutdown
    NEEDS_MEDIA_BACKEND_PLUGINS
    SOURCES
        tst_shutdown.cpp
    LIBRARIES
        Qt::Core
        Qt::Gui
        Qt::MultimediaPrivate
    BUILTIN_TESTDATA
    TESTDATA
        testdata/test.mp4
        testdata/test.wav
    # Known to crash on GStreamer: QTBUG-152349
    # LABELS
    #     gstreamer-ci-nightly
)
