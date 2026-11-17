# Copyright (C) 2026 The Qt Company Ltd.
# SPDX-License-Identifier: BSD-3-Clause

if(NOT QT_BUILD_STANDALONE_TESTS AND NOT QT_BUILDING_QT)
    cmake_minimum_required(VERSION 3.16)
    project(tst_qsamplecachebackend LANGUAGES CXX)
    find_package(Qt6BuildInternals REQUIRED COMPONENTS STANDALONE_TEST)
endif()

qt_internal_multimedia_add_test(tst_qsamplecachebackend
    NEEDS_MEDIA_BACKEND_PLUGINS
    SOURCES
        tst_qsamplecachebackend.cpp
    LIBRARIES
        Qt::Core
        Qt::Multimedia
        Qt::MultimediaPrivate
        Qt::MultimediaTestLibPrivate
    TESTDATA
        testdata/nokia-tune.mp3
        testdata/test.wav
    LABELS
        gstreamer-ci-nightly
)
