# Copyright (C) 2022 The Qt Company Ltd.
# SPDX-License-Identifier: LicenseRef-Qt-Commercial OR BSD-3-Clause

cmake_minimum_required(VERSION 3.16)
project(declarative-camera LANGUAGES CXX)

if(NOT DEFINED INSTALL_EXAMPLESDIR)
    set(INSTALL_EXAMPLESDIR "examples")
endif()

set(INSTALL_EXAMPLEDIR "${INSTALL_EXAMPLESDIR}/multimedia/declarative-camera")

find_package(Qt6 REQUIRED COMPONENTS Core Gui Multimedia Qml Quick)

qt_standard_project_setup()

qt_add_executable(declarative-camera
    qmlcamera.cpp
)

set_target_properties(declarative-camera PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in
)

qt_add_ios_ffmpeg_libraries(declarative-camera)

target_link_libraries(declarative-camera PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Multimedia
    Qt6::Qml
    Qt6::Quick
)

# Resources:
set(declarative-camera_resource_files
    "CameraButton.qml"
    "CameraListButton.qml"
    "CameraWhiteBalanceButton.qml"
    "FlashControl.qml"
    "PhotoCaptureControls.qml"
    "PhotoPreview.qml"
    "VideoCaptureControls.qml"
    "VideoPreview.qml"
    "ZoomControl.qml"
    "declarative-camera.qml"
    "images/camera_camera_setting.png"
    "images/camera_flash_auto.png"
    "images/camera_flash_fill.png"
    "images/camera_flash_off.png"
    "images/camera_flash_redeye.png"
    "images/toolbutton.png"
    "images/toolbutton.sci"
)

qt_add_resources(declarative-camera "declarative-camera"
    PREFIX
        "/"
    FILES
        ${declarative-camera_resource_files}
)

install(TARGETS declarative-camera
    RUNTIME DESTINATION "${INSTALL_EXAMPLEDIR}"
    BUNDLE DESTINATION "${INSTALL_EXAMPLEDIR}"
    LIBRARY DESTINATION "${INSTALL_EXAMPLEDIR}"
)
