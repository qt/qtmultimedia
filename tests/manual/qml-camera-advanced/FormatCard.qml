// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

Frame {
    id: top

    // The index of the format in QCameraDevice::videoFormats.
    required property int formatIndex
    required property var format
    required property CameraHelper camera

    readonly property var details: QtMultimediaPrivate.cameraFormatDetails(format)

    readonly property var members: [
        {
            name: "Resolution",
            value: format.resolution.width + "x" + format.resolution.height
        },
        {
            name: "Pixel format",
            value: camera.pixelFormatToString(format.pixelFormat)
        },
        {
            name: "Frame rate",
            value: format.minFrameRate.toFixed(2) + "-" + format.maxFrameRate.toFixed(2) + " fps"
        },
        { name: "Color range", value: details.colorRange },
        { name: "YUV matrix", value: details.yuvMatrix },
        { name: "Primaries", value: details.colorPrimaries },
        { name: "Transfer function", value: details.transferFunction },
        { name: "Compression", value: details.compression }
    ]

    ColumnLayout {
        anchors.fill: parent
        spacing: 6

        Label {
            text: "Format " + top.formatIndex
            font.bold: true
        }

        Flow {
            Layout.fillWidth: true
            spacing: 16

            Repeater {
                model: top.members

                delegate: Column {
                    id: member

                    required property var modelData

                    Label {
                        text: member.modelData.name
                        font.pixelSize: 11
                        opacity: 0.7
                    }

                    Label {
                        text: member.modelData.value
                    }
                }
            }
        }
    }
}
