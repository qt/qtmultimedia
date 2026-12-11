// Copyright (C) 2025 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#ifndef QPIPEWIRE_AUDIOCONTEXTMANAGER_P_H
#define QPIPEWIRE_AUDIOCONTEXTMANAGER_P_H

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

#include <QtMultimedia/private/qpipewire_audiodevicemonitor_p.h>
#include <QtMultimedia/private/qpipewire_metadatamonitor_p.h>
#include <QtMultimedia/private/qpipewire_registry_support_p.h>
#include <QtMultimedia/private/qpipewire_registry_p.h>
#include <QtMultimedia/private/qpipewire_support_p.h>
#include <QtMultimedia/private/qpipewire_instance_p.h>
#include <QtCore/qglobal.h>

#include <pipewire/pipewire.h>

#include <optional>

QT_BEGIN_NAMESPACE

namespace QtPipeWire {

struct QPipewireAudioStream;

class QAudioContextManager final : private QPipewireRegistryObserver,
                                   private QPipewireDefaultDeviceObserver
{
public:
    QAudioContextManager();
    ~QAudioContextManager();

    static bool minimumRequirementMet();

    static QAudioContextManager *instance();
    bool isConnected() const;

    template <typename Closure>
    static auto withEventLoopLock(Closure &&c)
    {
        QAudioContextManager *self = instance();
        return self->m_pwInstance->runWithEventLoopLock(std::forward<Closure>(c));
    }

    static QAudioDeviceMonitor &deviceMonitor();

    static bool isInPwThreadLoop();
    static pw_loop *getEventLoop();

    PwNodeHandle bindNode(ObjectId);

    void syncRegistry();

    void registerStreamReference(std::shared_ptr<QPipewireAudioStream>);
    void unregisterStreamReference(const std::shared_ptr<QPipewireAudioStream> &);

    const PwCoreConnectionHandle &coreConnection() const;

private:
    const std::shared_ptr<QPipeWireInstance> m_pwInstance;

    // pw_core connection
    PwCoreConnectionHandle m_coreConnection;

    // device monitor
    std::optional<QPipewireRegistry> m_registry;
    QPipewireDefaultDeviceTracker m_defaultDeviceTracker{ *this };
    std::optional<QPipewireMetadataMonitor> m_defaultMetadataMonitor;
    std::optional<QAudioDeviceMonitor> m_deviceMonitor;

    void startDeviceMonitor();
    void stopDeviceMonitor();
    void objectAdded(const RegistryObject &) override;
    void objectRemoved(ObjectId) override;

    void defaultDeviceChanged(DefaultDeviceKind, std::optional<QByteArray> name) override;

    QMutex m_activeStreamMutex;
    std::set<std::shared_ptr<QPipewireAudioStream>> m_activeStreams;
    void stopActiveStreams();
};

} // namespace QtPipeWire

QT_END_NAMESPACE

#endif // QPIPEWIRE_AUDIOCONTEXTMANAGER_P_H
