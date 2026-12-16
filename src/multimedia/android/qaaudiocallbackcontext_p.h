// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#ifndef QAAUDIOCALLBACKCONTEXT_P_H
#define QAAUDIOCALLBACKCONTEXT_P_H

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

#include <QtCore/qscopeguard.h>
#include <QtCore/qtclasshelpermacros.h>

#include <atomic>
#include <thread>
#include <type_traits>

QT_BEGIN_NAMESPACE

namespace QtAAudio {

// User data of the AAudio callbacks. AAudio can call back until AAudioStream_close() joins its
// callback thread, which can be after the stream is destroyed.
template <typename StreamType>
struct CallbackContext
{
    std::atomic<StreamType *> stream;
    std::atomic<int> cbsInFlight{ 0 };
    std::atomic<int> bytesPerFrame{ 0 };

    explicit CallbackContext(StreamType *stream) : stream(stream) { }

    // Waits for running callbacks, later ones see no stream
    void detach()
    {
        stream = nullptr;
        while (cbsInFlight > 0)
            std::this_thread::yield();
    }

    // Runs onStream if the stream is alive, otherwise onDetached. Non-blocking if both are
    template <typename OnStream, typename OnDetached>
    static auto dispatch(void *userData, OnStream &&onStream, OnDetached &&onDetached)
            -> std::invoke_result_t<OnStream, StreamType &>
    {
        auto &context = *static_cast<CallbackContext *>(userData);

        ++context.cbsInFlight;
        const auto release = qScopeGuard([&] { --context.cbsInFlight; });

        if (StreamType *stream = context.stream)
            return onStream(*stream);
        return onDetached(context);
    }
};

} // namespace QtAAudio

QT_END_NAMESPACE

#endif // QAAUDIOCALLBACKCONTEXT_P_H
