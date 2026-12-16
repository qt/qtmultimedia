// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#ifndef QAAUDIOSINKSTATE_P_H
#define QAAUDIOSINKSTATE_P_H

//
//  W A R N I N G
//  -------------
//
// This file is not part of the Qt API.  It exists purely as an
// implementation detail.  This header file may change from version to
// version without notice, or even be removed.
//
// We mean it.
//

#include <QtCore/qglobal.h>

QT_BEGIN_NAMESPACE

namespace QtAAudio {

// Shutdown state of a sink stream. Only used on the thread of the stream, never by callbacks.
//
//   Running -> Suspended -> Running      suspend(), resume()
//   Running, Suspended -> Stopped        reset(): the stream is stopped, the owner drops it
//   Running -> Draining                  stop(): the stream owns itself until the ringbuffer is
//                                        played, because the owner has already dropped it
//   Draining -> Stopped                  drain finished, or the stream failed
enum class SinkState : uint8_t { Running, Suspended, Draining, Stopped };

constexpr bool isValidSinkTransition(SinkState from, SinkState to)
{
    switch (from) {
    case SinkState::Running:
        return to == SinkState::Suspended || to == SinkState::Draining || to == SinkState::Stopped;
    case SinkState::Suspended:
        return to == SinkState::Running || to == SinkState::Stopped;
    case SinkState::Draining:
        return to == SinkState::Stopped;
    case SinkState::Stopped:
        return false;
    }
    return false;
}

static_assert(isValidSinkTransition(SinkState::Running, SinkState::Suspended));
static_assert(isValidSinkTransition(SinkState::Suspended, SinkState::Running));
static_assert(isValidSinkTransition(SinkState::Running, SinkState::Draining));
static_assert(isValidSinkTransition(SinkState::Draining, SinkState::Stopped));
static_assert(!isValidSinkTransition(SinkState::Suspended, SinkState::Draining));
static_assert(!isValidSinkTransition(SinkState::Draining, SinkState::Running));
static_assert(!isValidSinkTransition(SinkState::Stopped, SinkState::Running));

} // namespace QtAAudio

QT_END_NAMESPACE

#endif // QAAUDIOSINKSTATE_P_H
