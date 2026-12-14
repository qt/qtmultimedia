// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#ifndef QPIPEWIRE_STREAM_P_H
#define QPIPEWIRE_STREAM_P_H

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

#include <QtMultimedia/private/qpipewire_streamcontext_p.h>
#include <QtMultimedia/private/qpipewire_support_p.h>
#include <QtMultimedia/private/qtmultimediaglobal_p.h>

#include <pipewire/stream.h>
#include <spa/param/param.h>
#include <spa/utils/hook.h>

QT_BEGIN_NAMESPACE

namespace QtPipeWire {

class Q_MULTIMEDIA_EXPORT QPipeWireStream
{
public:
    // Derived class has to call destroyStream() before it is destroyed itself
    virtual ~QPipeWireStream();

    Q_DISABLE_COPY_MOVE(QPipeWireStream)

protected:
    explicit QPipeWireStream(QPipeWireStreamContext &);

    bool createStream(const char *name, PwPropertiesHandle properties);
    int destroyStream();

    pw_stream *pwStream() const { return m_stream.get(); }
    QPipeWireStreamContext &context() const { return m_context; }

    virtual void onStateChanged(pw_stream_state oldState, pw_stream_state state, const char *error);
    virtual void onParamChanged(spa_param_type id, const spa_pod *param);
    virtual void onProcess();
    virtual void onAddBuffer(pw_buffer *);
    virtual void onRemoveBuffer(pw_buffer *);

private:
    static const pw_stream_events &streamEvents();

    QPipeWireStreamContext &m_context;
    spa_hook m_listener{};
    PwStreamHandle m_stream;
};

} // namespace QtPipeWire

QT_END_NAMESPACE

#endif // QPIPEWIRE_STREAM_P_H
