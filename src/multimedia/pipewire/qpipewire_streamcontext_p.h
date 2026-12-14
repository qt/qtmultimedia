// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#ifndef QPIPEWIRE_STREAMCONTEXT_P_H
#define QPIPEWIRE_STREAMCONTEXT_P_H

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

#include <QtMultimedia/private/qpipewire_instance_p.h>
#include <QtMultimedia/private/qpipewire_support_p.h>
#include <QtMultimedia/private/qtmultimediaglobal_p.h>

#include <utility>

QT_BEGIN_NAMESPACE

namespace QtPipeWire {

// The PipeWire connection a stream is created on.
class Q_MULTIMEDIA_EXPORT QPipeWireStreamContext
{
public:
    virtual ~QPipeWireStreamContext();

    virtual QPipeWireInstance &pwInstance() const = 0;
    virtual const PwCoreConnectionHandle &coreConnection() const = 0;
    virtual bool isConnected() const = 0;

    template <typename Closure>
    auto runWithEventLoopLock(Closure &&c) const
    {
        return pwInstance().runWithEventLoopLock(std::forward<Closure>(c));
    }
};

} // namespace QtPipeWire

QT_END_NAMESPACE

#endif // QPIPEWIRE_STREAMCONTEXT_P_H
