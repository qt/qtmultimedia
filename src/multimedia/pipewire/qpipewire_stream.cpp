// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#include <QtMultimedia/private/qpipewire_stream_p.h>

#include <cassert>

QT_BEGIN_NAMESPACE

namespace QtPipeWire {

QPipeWireStream::QPipeWireStream(QPipeWireStreamContext &context) : m_context{ context } { }

QPipeWireStream::~QPipeWireStream()
{
    Q_ASSERT(!m_stream && "derived class has to call destroyStream()");
}

bool QPipeWireStream::createStream(const char *name, PwPropertiesHandle properties)
{
    if (!m_context.isConnected())
        return false;

    return m_context.runWithEventLoopLock([&] {
        m_stream = PwStreamHandle{
            pw_stream_new(m_context.coreConnection().get(), name, properties.release()),
        };
        if (!m_stream)
            return false;

        m_listener = {};
        pw_stream_add_listener(m_stream.get(), &m_listener, &streamEvents(), this);
        return true;
    });
}

int QPipeWireStream::destroyStream()
{
    if (!m_stream)
        return 0;

    return m_context.runWithEventLoopLock([&] {
        const int status = pw_stream_disconnect(m_stream.get());
        spa_hook_remove(&m_listener);
        m_stream = {};
        return status;
    });
}

const pw_stream_events &QPipeWireStream::streamEvents()
{
    static constexpr pw_stream_events events = [] {
        pw_stream_events e{};
        e.version = PW_VERSION_STREAM_EVENTS;
        e.state_changed = [](void *data, pw_stream_state oldState, pw_stream_state state,
                             const char *error) {
            static_cast<QPipeWireStream *>(data)->onStateChanged(oldState, state, error);
        };
        e.param_changed = [](void *data, uint32_t id, const spa_pod *param) {
            static_cast<QPipeWireStream *>(data)->onParamChanged(spa_param_type(id), param);
        };
        e.add_buffer = [](void *data, pw_buffer *buffer) {
            static_cast<QPipeWireStream *>(data)->onAddBuffer(buffer);
        };
        e.remove_buffer = [](void *data, pw_buffer *buffer) {
            static_cast<QPipeWireStream *>(data)->onRemoveBuffer(buffer);
        };
        e.process = [](void *data) {
            static_cast<QPipeWireStream *>(data)->onProcess();
        };
        return e;
    }();
    return events;
}

void QPipeWireStream::onStateChanged(pw_stream_state, pw_stream_state, const char *) { }

void QPipeWireStream::onParamChanged(spa_param_type, const spa_pod *) { }

void QPipeWireStream::onProcess() { }

void QPipeWireStream::onAddBuffer(pw_buffer *) { }

void QPipeWireStream::onRemoveBuffer(pw_buffer *) { }

} // namespace QtPipeWire

QT_END_NAMESPACE
