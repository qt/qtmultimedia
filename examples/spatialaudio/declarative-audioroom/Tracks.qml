// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR BSD-3-Clause
import QtQuick
import QtQuick3D

Node {
    PrincipledMaterial {
        id: wood_material
        baseColor: "#ff371c0b"
        roughness: 0.886973
        cullMode: Material.NoCulling
        alphaMode: PrincipledMaterial.Opaque
    }
    PrincipledMaterial {
        id: metal_material
        baseColor: "#ffd0d0d0"
        metalness: 1
        roughness: 0.377395
        cullMode: Material.NoCulling
        alphaMode: PrincipledMaterial.Opaque
    }

    Repeater3D {
        model: 4
        Node {
            z: -50 + index*50
            Model {
                x: -trackWidth/2
                source: "meshes/straightRail.mesh"
                materials: [
                    metal_material
                ]
            }
            Model {
                x: -trackWidth/2 + 8
                source: "meshes/straightRail.mesh"
                materials: [
                    metal_material
                ]
            }
            Model {
                x: trackWidth/2
                source: "meshes/straightRail.mesh"
                materials: [
                    metal_material
                ]
            }
            Model {
                x: trackWidth/2 - 8
                source: "meshes/straightRail.mesh"
                materials: [
                    metal_material
                ]
            }

        }
    }

    Repeater3D {
        model: 40
        Model {
            x: - trackWidth/2 + 4
            z: index * 5 - trackLength/2
            source: "meshes/sleeper.mesh"
            materials: [
                wood_material
            ]
        }
    }
    Repeater3D {
        model: 40
        Model {
            x: trackWidth/2 - 4
            z: (1 + index) * 5 - trackLength/2
            source: "meshes/sleeper.mesh"
            materials: [
                wood_material
            ]
        }
    }

    Repeater3D {
        model: 8 * 7
        z: -trackLength / 2
        Node {
            eulerRotation.y: -(22.5/7.0) * (index + 1)
            Model {
                x: - trackWidth/2 + 4
                source: "meshes/sleeper.mesh"
                materials: [
                    wood_material
                ]
            }
        }
    }

    Repeater3D {
        model: 8 * 7
        z: trackLength / 2
        Node {
            eulerRotation.y: (22.5/7.0) * (index)
            Model {
                x: - trackWidth/2 + 4
                source: "meshes/sleeper.mesh"
                materials: [
                    wood_material
                ]
            }
        }
    }

    Repeater3D {
        model: 8
        Node {
            z: -100
            eulerRotation.y: -22.5 * index
            Model {
                x: -trackWidth/2
                source: "meshes/curvedRails.mesh"
                materials: [
                    metal_material
                ]
            }
        }
    }

    Repeater3D {
        model: 8
        Node {
            z: 100
            eulerRotation.y: 22.5 * (index+1)
            Model {
                x: -trackWidth/2
                source: "meshes/curvedRails.mesh"
                materials: [
                    metal_material
                ]
            }
        }
    }
}
