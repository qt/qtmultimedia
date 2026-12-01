# Copyright (C) 2026 The Qt Company Ltd.
# SPDX-License-Identifier: BSD-3-Clause

if(NOT QT_BUILD_STANDALONE_TESTS AND NOT QT_BUILDING_QT)
    cmake_minimum_required(VERSION 3.16)
    project(tst_qffmpegstreamdecoder LANGUAGES CXX)
    find_package(Qt6BuildInternals REQUIRED COMPONENTS STANDALONE_TEST)
endif()


qt_internal_multimedia_add_test(tst_qffmpegstreamdecoder
    LINK_FFMPEG_STUBS
    SOURCES
        tst_qffmpegstreamdecoder.cpp
    LIBRARIES
        Qt::FFmpegMediaPluginImplPrivate
        Qt::MultimediaPrivate
    BUILTIN_TESTDATA
    TESTDATA
        testdata/multiframe_packets_adpcm_ima.wav
        testdata/multiframe_packets_ape.ape
)
