// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR BSD-3-Clause

import QtQuick
import QtQuick3D
import QtQuick3D.Helpers
import QtQuick3D.SpatialAudio
import QtQuick.Layouts
import QtQuick.Controls

ApplicationWindow {
    id: window
    width: 1280
    height: 720
    visible: true


    View3D {
        id: view
        anchors.fill: parent

        environment: SceneEnvironment {
            clearColor: "skyblue"
            backgroundMode: SceneEnvironment.Color
            lightProbe: Texture {
                textureData: ProceduralSkyTextureData{}
            }
        }

        //! [listener]
        PerspectiveCamera {
            id: camera
            readonly property vector3d startPosition: Qt.vector3d(0, 160, 150)
            readonly property vector3d startRotation: Qt.vector3d(-15, 0, 0)
            position: startPosition
            eulerRotation: startRotation
            AudioListener {}
        }

        AudioEngine {
            id: ae
            outputMode: headphoneButton.checked ? AudioEngine.Headphone : AudioEngine.Surround
        }
        //! [listener]


        Room {
            id: theRoom
            roomDimensions.x: widthSlider.sliderValue * 100
            roomDimensions.y: heightSlider.sliderValue * 100
            roomDimensions.z: lengthSlider.sliderValue * 100
            wallMaterialIndex: wallCombo.currentIndex
            floorMaterialIndex: floorCombo.currentIndex
            ceilingMaterialIndex: ceilingCombo.currentIndex
        }
    }

    WalkController {
        id: walkController
        cameraNode: camera
    }
    Pane {
        id: frame
        ColumnLayout {
            GridLayout {
                columns: 2
                Label {
                    text: "Room height:"
                }
                MySlider {
                    id: heightSlider
                    sliderValue: 2.50
                    fromValue: 2.00
                    toValue: 10.00
                }
                Label {
                    text: "Room width:"
                }
                MySlider {
                    id: widthSlider
                    sliderValue: 4.00
                    fromValue: 3.00
                    toValue: 10.00
                }
                Label {
                    text: "Room length:"
                }
                MySlider {
                    id: lengthSlider
                    sliderValue: 6.00
                    fromValue: 5.00
                    toValue: 10.00
                }
            }
            GridLayout {
                columns: 2
                Label { text: "Wall material:" }
                ComboBox {
                    id: wallCombo
                    model: theRoom.audioMaterialTexts
                    focusPolicy: Qt.NoFocus
                }
                Label { text: "Floor material:" }
                ComboBox {
                    id: floorCombo
                    model: theRoom.audioMaterialTexts
                }
                Label { text: "Ceiling material:" }
                ComboBox {
                    id: ceilingCombo
                    model: theRoom.audioMaterialTexts
                    focusPolicy: Qt.NoFocus
                }
            }
            ColumnLayout {
                RadioButton {
                    id: headphoneButton
                    checked: true
                    text: qsTr("Headphone mode")
                }
                RadioButton {
                    id: surroundButton
                    text: qsTr("Surround speaker mode")
                }
            }
            RowLayout {
                Button {
                    text: "Crouch"
                    onClicked: camera.y = 60
                    enabled: camera.y !== 60
                    focusPolicy: Qt.NoFocus
                }
                Button {
                    text: "Stand up"
                    onClicked: camera.y = 160
                    enabled: camera.y !== 160
                    focusPolicy: Qt.NoFocus
                }
                Button {
                    text: qsTr("Reset position")
                    onClicked: walkController.resetPose(camera.startPosition, camera.startRotation)
                    focusPolicy: Qt.NoFocus
                }
            }
        }
    }
}
