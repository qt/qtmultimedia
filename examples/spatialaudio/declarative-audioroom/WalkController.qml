// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR BSD-3-Clause
import QtQuick
import QtQuick3D
import QtQuick3D.Helpers

// WasdController that walks: W/A/S/D stay level whatever the camera looks at, R/F move
// straight up and down, and looking up or down stops at minPitch/maxPitch.
WasdController {
    id: root

    property Node cameraNode
    property real minPitch: -85
    property real maxPitch: 85

    // The base scales by frame time in 10 ms units; 0.625 gives the per-16 ms rates
    // (5 units, 0.1 degree per pixel) this example was tuned for.
    speed: 0.625
    shiftSpeed: 3 * 0.625
    xSpeed: 0.1 * 0.625
    ySpeed: 0.1 * 0.625

    // The base controller drives this level node; the camera copies it and adds the pitch.
    // Pitch the base applies to the rig is moved into 'pitch' straight away, so the rig's
    // forward and right vectors never tilt.
    property real pitch: 0
    controlledObject: Node {
        id: rig
        onEulerRotationChanged: {
            if (eulerRotation.x === 0)
                return
            root.pitch = Math.max(root.minPitch, Math.min(root.maxPitch, root.pitch + eulerRotation.x))
            eulerRotation = Qt.vector3d(0, eulerRotation.y, 0)
        }
    }

    // False until the rig has taken the camera's starting pose, so the bindings below cannot
    // overwrite the camera with the rig's defaults first.
    property bool _tracking: false

    Binding {
        target: root.cameraNode
        property: "position"
        value: rig.position
        when: root._tracking
    }
    Binding {
        target: root.cameraNode
        property: "eulerRotation"
        value: Qt.vector3d(root.pitch, rig.eulerRotation.y, 0)
        when: root._tracking
    }

    // Something else moved the camera (such as the crouch button): carry the rig along.
    Connections {
        target: root.cameraNode
        enabled: root._tracking
        function onPositionChanged() {
            if (!root.cameraNode.position.fuzzyEquals(rig.position))
                rig.position = root.cameraNode.position
        }
    }

    // Moves the camera to the pose given; setting the camera directly would be undone by the
    // rotation binding above.
    function resetPose(position, eulerRotation) {
        rig.position = position
        rig.eulerRotation = Qt.vector3d(0, eulerRotation.y, 0)
        pitch = eulerRotation.x
    }

    onCameraNodeChanged: {
        _tracking = false
        if (!cameraNode)
            return
        resetPose(cameraNode.position, cameraNode.eulerRotation)
        _tracking = true
    }
}
