// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR BSD-3-Clause
import QtQuick
import QtQuick3D
import QtQuick3D.Helpers
import QtQuick3D.SpatialAudio

Node {
    id: room

    property vector3d roomDimensions: "400, 250, 600"
    property real wallThickness: 2

    property int wallMaterialIndex: 0
    property int floorMaterialIndex: 0
    property int ceilingMaterialIndex: 0


    property var audioMaterialTexts: [ "Wood panel", "Marble", "Metal", "Fiberglass", "Heavy curtain", "Transparent" ]

    property var audioMaterialValues: [ AudioRoom.WoodPanel, AudioRoom.Marble, AudioRoom.Metal, AudioRoom.FiberGlassInsulation, AudioRoom.CurtainHeavy, AudioRoom.Transparent ]

    function isTransparent(materialIndex) {
        return materialIndex === 5
    }

    property list<PrincipledMaterial> materials3D: [
        //"Wood panel"
        PrincipledMaterial {
            baseColor: "#ccaa88"
            roughness: 0.8
        },
        //"Marble"
        PrincipledMaterial{
            baseColor: "white"
            roughness: 0.1
        },
        //"Metal"
        PrincipledMaterial{
            baseColor: "gray"
            roughness: 0.2
            metalness: 1
        },
        //"Fiberglass"
        PrincipledMaterial{
            baseColor: "yellow"
            roughness: 1
        },
        //"Heavy curtain"
        PrincipledMaterial{
            baseColor: "purple"
            roughness: 1
        },
        //"Transparent"
        PrincipledMaterial{}
    ]

    //! [room]
    AudioRoom {
        dimensions: roomDimensions
        y: roomDimensions.y / 2

        leftMaterial: audioMaterialValues[wallMaterialIndex]
        rightMaterial: audioMaterialValues[wallMaterialIndex]
        frontMaterial: audioMaterialValues[wallMaterialIndex]
        backMaterial: audioMaterialValues[wallMaterialIndex]
        ceilingMaterial: audioMaterialValues[ceilingMaterialIndex]
        floorMaterial: audioMaterialValues[floorMaterialIndex]
    }
    //! [room]



    property real wallOpacity: isTransparent(wallMaterialIndex) ? 0 : 1
    property real floorOpacity: isTransparent(floorMaterialIndex) ? 0 : 1
    property real ceilingOpacity: isTransparent(ceilingMaterialIndex)  ? 0 : 1



    DirectionalLight {
        eulerRotation.x: -30
        eulerRotation.y: -70
        ambientColor: "#555"
    }

    PrincipledMaterial {
        id: grayWallMaterial
        baseColor: "darkGray"
        roughness: 1
    }
    PrincipledMaterial {
        id: whiteWallMaterial
        baseColor: "white"
        roughness: 1
    }


    property PrincipledMaterial wallMaterial: materials3D[wallMaterialIndex]
    property PrincipledMaterial floorMaterial: materials3D[floorMaterialIndex]
    property PrincipledMaterial ceilingMaterial: materials3D[ceilingMaterialIndex]

    Model {
        id: floor
        source: "#Cube"
        y: -wallThickness/2
        scale: Qt.vector3d(roomDimensions.x/100, wallThickness/100, roomDimensions.z/100)
        materials: floorMaterial
        opacity: floorOpacity
    }
    Model {
        id: ceiling
        source: "#Cube"
        y: roomDimensions.y + wallThickness/2
        scale: Qt.vector3d(roomDimensions.x/100, wallThickness/100, roomDimensions.z/100)
        materials: ceilingMaterial
        opacity: ceilingOpacity
    }
    Model {
        id: leftWall
        source: "#Cube"
        y: roomDimensions.y/2
        x: -roomDimensions.x/2 - wallThickness/2
        scale: Qt.vector3d(wallThickness/100, roomDimensions.y/100, roomDimensions.z/100)
        materials: wallMaterial
        opacity: wallOpacity
    }
    Model {
        id: frontWall
        source: "#Cube"
        y: roomDimensions.y/2
        z: -roomDimensions.z/2 - wallThickness/2
        scale: Qt.vector3d(roomDimensions.x/100, roomDimensions.y/100, wallThickness/100 )
        materials: wallMaterial
        opacity: wallOpacity
    }
    Model {
        id: rightWall
        source: "#Cube"
        y: roomDimensions.y/2
        x: roomDimensions.x/2 + wallThickness/2
        scale: Qt.vector3d(wallThickness/100, roomDimensions.y/100, roomDimensions.z/100)
        materials: wallMaterial
        opacity: wallOpacity
    }
    Model {
        id: backWall
        source: "#Cube"
        y: roomDimensions.y/2
        z: roomDimensions.z/2 + wallThickness/2
        scale: Qt.vector3d(roomDimensions.x/100, roomDimensions.y/100, wallThickness/100 )
        materials: wallMaterial
        opacity: wallOpacity
    }



    property real trackWidth: 200
    property real trackLength: 200




    Tracks {
        id: tracks
    }

    PrincipledMaterial {
        id: roadMaterial
        baseColor: "#444"
        roughness: 0.8
    }
    Model {
        id: road
        x: -105
        source: "#Cube"
        scale: "2, 0.002, 0.1"
        materials: roadMaterial
    }



    Node {
        id: gates
        x: -120
        z:  0
        PrincipledMaterial {
            id: signpostMaterial
            baseColor: "white"
        }
        Node {
            scale: "0.05, 0.05, 0.05"
            z: 10
            y: 28
            Model {
                source: "#Cube"
                scale: "1, 2.5, 1"
                materials: PrincipledMaterial {
                    baseColor: "black"
                    roughness: 0.9
                }
            }
            Model {
                source: "#Sphere"
                scale: "1.25, 1.25, 1.25"
                y: -60
                materials: PrincipledMaterial {
                    id: lightMaterial
                    baseColor: "black"
                    roughness: 0.3
                    property real redLight: 0
                    emissiveFactor: Qt.vector3d(redLight, 0, 0)
                    Behavior on emissiveFactor {
                        PropertyAnimation { duration: 100 }
                    }
                }
            }
            Model {
                source: "#Sphere"
                scale: "1.25, 1.25, 1.25"
                y: 60
                materials: lightMaterial
            }
            Timer {
                id: flashingLights
                interval: 500
                running: false
                repeat: false
                onTriggered: {
                    lightMaterial.redLight = 1.0 - lightMaterial.redLight
                    loops--
                    if (loops > 0)
                        start()
                    else
                        lightMaterial.redLight = 0.0
                }
                property int loops
                function startAnimation() {
                    loops = 15
                    lightMaterial.redLight = 1.0
                    start()
                }
            }
            SpatialSound {
                id: bellSound
                source: "sounds/bell.wav"
                volume: 0.5
                loops: 15 // one 0.57 s strike; rings 15 times
                autoPlay: false
            }
        }
        Model {
            source: "#Cube"
            z: -10
            y: 15
            scale: "0.01, 0.3, 0.01"
            materials: signpostMaterial
        }
        Model {
            source: "#Cube"
            y: 28
            z: -10
            x: -1
            scale: "0.01, 0.02, 0.15"
            eulerRotation.x: 30
            materials: PrincipledMaterial { baseColor: "red" }
        }
        Model {
            source: "#Cube"
            y: 28
            z: -10
            x: -1
            scale: "0.01, 0.02, 0.15"
            eulerRotation.x: -30
            materials: PrincipledMaterial { baseColor: "red" }
        }
        Model {
            source: "#Cube"
            z: 10
            y: 15
            scale: "0.01, 0.3, 0.01"
            materials: signpostMaterial
        }
    }


    Node {
        id: trainNode
        z: -trackLength/2
        SequentialAnimation {
            NumberAnimation {
                target: trainNode
                property: "eulerRotation.y"
                from: -90
                to: 90
                duration: 31415/2
            }
            ScriptAction {
                script: { bellSound.play(); flashingLights.startAnimation() }
            }
            NumberAnimation {
                target: trainNode
                property: "z"
                from: -trackLength/2
                to: trackLength/2
                duration: 10000
            }
            NumberAnimation {
                target: trainNode
                property: "eulerRotation.y"
                from: 90
                to: 270
                duration: 31415/2
            }
            NumberAnimation {
                target: trainNode
                property: "z"
                from: trackLength/2
                to: -trackLength/2
                duration: 10000
            }
            loops: -1
            running: true
        }
        //! [train]
        Locomotive {
            z: -trackWidth/2 + 4
            eulerRotation.y: -90
            SpatialSound {
                id: trainSound
                source: "sounds/train.mp3"
                loops: -1
            }
        }
        //! [train]
    }

    Model {
        id: clock
        eulerRotation.y: -90
        x: -roomDimensions.x/2 + 30
        z: 200
        materials: PrincipledMaterial {
            baseColor: "#5c3317"
            roughness: 0.55
        }
        source: "meshes/grandfatherclock.mesh"
        SpatialSound {
            id: clockSound
            y: 100
            source: "sounds/straget__antique-wall-clock.mp3"
            volume: 0.6
            loops: -1
        }
    }

    Blackbird {
        id: bird
        position: "150, 50, -200"
        SpatialSound {
            id: musicSound
            source: "sounds/straget__blackbird-2.mp3"
            loops: -1
        }
        Behavior on position { PropertyAnimation { duration: 300 } }
        Behavior on eulerRotation { PropertyAnimation { duration: 500 } }
    }


    Timer {
        interval: 12000
        running: true
        repeat: true
        onTriggered: {
            bird.position = Qt.vector3d((Math.random() * 0.8 - 0.4) * roomDimensions.x,
                                        (Math.random() * 0.4 + 0.5) * roomDimensions.y,
                                        (Math.random() * 0.8 - 0.4) * roomDimensions.z)

            bird.eulerRotation.y = Math.random() * 360
        }
    }

}
