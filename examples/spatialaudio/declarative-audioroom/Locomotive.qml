// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR BSD-3-Clause
import QtQuick
import QtQuick3D

Node {
    // Materials
    PrincipledMaterial {
        id: black_material
        baseColor: "#ff010006"
        roughness: 0.5
        //cullMode: Material.NoCulling
        alphaMode: PrincipledMaterial.Opaque
    }
    PrincipledMaterial {
        id: red_material
        baseColor: "#ffcc0001"
        roughness: 0.5
        //cullMode: Material.NoCulling
        alphaMode: PrincipledMaterial.Opaque
    }
    PrincipledMaterial {
        id: green_material
        baseColor: "#ff086301"
        roughness: 0.5
        //cullMode: Material.NoCulling
        alphaMode: PrincipledMaterial.Opaque
    }
    PrincipledMaterial {
        id: _material
        metalness: 1
        roughness: 1
        alphaMode: PrincipledMaterial.Opaque
    }
    // end of Materials

    Model {
        id: locomotive
        source: "meshes/locomotive.mesh"
        materials: [
            black_material,
            red_material,
            green_material
        ]
    }
}
