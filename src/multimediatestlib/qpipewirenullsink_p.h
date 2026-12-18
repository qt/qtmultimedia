// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

#ifndef QPIPEWIRENULLSINK_P_H
#define QPIPEWIRENULLSINK_P_H

//
//  W A R N I N G
//  -------------
//
// This file is not part of the Qt API. It exists purely as an
// implementation detail. This header file may change from version to
// version without notice, or even be removed.
//
// We mean it.
//

#include <QtMultimedia/qaudiodevice.h>
#include <QtCore/qbytearray.h>
#include <QtCore/qstring.h>

#include <chrono>
#include <memory>
#include <optional>

QT_BEGIN_NAMESPACE

// Test helper: creates a PipeWire null sink via "pactl", and removes it on request. Removing the
// null sink looks like an unplugged device to QtMultimedia, without needing any hardware to be
// unplugged.
class QPipewireNullSink
{
public:
    // Nullptr if "pactl" is missing or no PipeWire session answers.
    static std::unique_ptr<QPipewireNullSink> create();

    Q_DISABLE_COPY_MOVE(QPipewireNullSink)
    ~QPipewireNullSink();

    // Polls QMediaDevices until the null sink shows up. Nullopt on timeout.
    std::optional<QAudioDevice> waitForQtDevice(std::chrono::milliseconds timeout) const;

    // Removes the null sink. Returns false if "pactl" fails.
    bool remove();

    // The number of PipeWire stream nodes owned by this process, queried via "pw-dump".
    // Nullopt if "pw-dump" is missing or fails.
    static std::optional<int> countOwnStreams();

private:
    QPipewireNullSink(QString name, QByteArray moduleId);

    QString m_name;
    QByteArray m_moduleId; // empty once removed
};

QT_END_NAMESPACE

#endif // QPIPEWIRENULLSINK_P_H
