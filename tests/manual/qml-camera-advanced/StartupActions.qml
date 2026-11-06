// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

import QtCore
import QtQuick
import QtMultimedia

// Carries out the options given on the command line that act on the running camera.
Item {
    id: root

    required property CameraHelper camera
    required property MediaDevicesHelper mediaDevices
    required property MediaRecorder recorder
    required property CameraPermission permission

    readonly property bool scripted: StartupOptions.hasExitAfter
    property int framesReceived: 0
    property bool cameraSelected: !StartupOptions.selectsCamera
    property bool recordingStarted: false
    // Main changes the output location once a recording has stopped, which also resets
    // the recorder's actualLocation.
    property url recordingLocation
    property bool stoppingRecording: false
    property bool exiting: false

    readonly property int cameraTimeoutMs: 5000
    readonly property int firstFrameTimeoutMs: 10000

    function fail(message) {
        if (exiting)
            return
        exiting = true
        console.error(message)
        // Qt.exit() has no effect before the event loop has started.
        Qt.callLater(() => Qt.exit(1))
    }

    function finish() {
        exiting = true
        console.log("Frames received: " + framesReceived)
        if (recordingStarted)
            console.log("Recorded to " + recordingLocation)
        Qt.exit(0)
    }

    function selectCamera() {
        if (cameraSelected || exiting)
            return
        let device = StartupOptions.findCamera(
            mediaDevices.videoInputs,
            mediaDevices.defaultVideoInput)
        if (device === undefined)
            return
        cameraSelectionTimer.stop()
        camera.cameraDevice = device
        console.log("Selected camera: " + device.description)

        if (StartupOptions.cameraFormat !== "") {
            let format = StartupOptions.findCameraFormat(device)
            if (format === undefined) {
                fail("No format of \"" + device.description + "\" matches --camera-format "
                    + StartupOptions.cameraFormat + ". Available: "
                    + StartupOptions.describeCameraFormats(device))
                return
            }
            camera.cameraFormat = format
            console.log("Selected camera format: " + camera.cameraFormatToString(format))
        }
        cameraSelected = true
        if (scripted)
            firstFrameTimer.start()
    }

    function startRecordingIfReady() {
        if (!StartupOptions.record || recordingStarted || !cameraSelected || framesReceived === 0)
            return
        recordingStarted = true
        recorder.record()
    }

    function handleFrame() {
        // Frames from the camera in use before the requested one is selected do not count.
        if (!cameraSelected || exiting)
            return
        framesReceived++
        if (framesReceived !== 1)
            return
        firstFrameTimer.stop()
        startRecordingIfReady()
        if (scripted)
            exitTimer.start()
    }

    Component.onCompleted: () => {
        if (StartupOptions.selectsCamera) {
            cameraSelectionTimer.start()
            selectCamera()
        } else if (scripted) {
            firstFrameTimer.start()
        }
    }

    Connections {
        target: root.mediaDevices
        function onVideoInputsChanged() {
            root.selectCamera()
        }
    }

    Connections {
        target: root.camera
        enabled: root.scripted
        function onErrorOccurred(error, message) {
            root.fail("Camera error: " + message)
        }
    }

    Connections {
        target: root.recorder
        function onErrorOccurred(error, message) {
            if (root.scripted)
                root.fail("Recorder error: " + message)
        }
        function onActualLocationChanged() {
            if (root.recordingStarted && root.recorder.actualLocation.toString() !== "")
                root.recordingLocation = root.recorder.actualLocation
        }
        function onRecorderStateChanged(state) {
            if (root.stoppingRecording && !root.exiting && state === MediaRecorder.StoppedState)
                root.finish()
        }
    }

    Timer {
        id: cameraSelectionTimer
        interval: root.cameraTimeoutMs
        onTriggered: () => {
            root.fail("No camera matches --camera " + StartupOptions.camera + ". Available: "
                + StartupOptions.describeCameras(root.mediaDevices.videoInputs))
        }
    }

    Timer {
        id: firstFrameTimer
        interval: root.firstFrameTimeoutMs
        onTriggered: () => {
            root.fail("No video frame received within " + (interval / 1000)
                + " seconds. Camera active: " + root.camera.active
                + ", camera permission granted: "
                + (root.permission.status === Qt.PermissionStatus.Granted))
        }
    }

    Timer {
        id: exitTimer
        interval: StartupOptions.exitAfterMs
        onTriggered: () => {
            if (root.recorder.recorderState === MediaRecorder.StoppedState) {
                root.finish()
                return
            }
            // Finishes once the recording has been written.
            root.stoppingRecording = true
            root.recorder.stop()
        }
    }
}
