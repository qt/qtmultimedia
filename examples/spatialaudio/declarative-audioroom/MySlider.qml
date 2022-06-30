// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR BSD-3-Clause
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

RowLayout {
    required property real fromValue
    required property real toValue
    property real sliderValue
    Slider {
        id: slider
        from: fromValue
        to: toValue
        value: sliderValue
        stepSize: 0.01
        onValueChanged: sliderValue = value
        Layout.minimumWidth: 100
        Layout.maximumWidth: 200
    }
    Label {
        id: valueText
        text: slider.value.toFixed(2) + "m"
        Layout.minimumWidth: 40
        Layout.maximumWidth: 40
    }
}
