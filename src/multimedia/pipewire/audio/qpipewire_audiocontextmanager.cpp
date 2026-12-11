// Copyright (C) 2025 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#include "qpipewire_audiocontextmanager_p.h"

#include <QtMultimedia/private/qpipewire_audiostream_p.h>
#include <QtMultimedia/private/qpipewire_instance_p.h>
#include <QtMultimedia/private/qpipewire_support_p.h>
#include <QtCore/qapplicationstatic.h>
#include <QtCore/qdebug.h>
#include <QtCore/qsemaphore.h>

#include <system_error>

#if !PW_CHECK_VERSION(0, 3, 75)
extern "C" {
bool pw_check_library_version(int major, int minor, int micro);
}
#endif

QT_BEGIN_NAMESPACE

namespace QtPipeWire {

Q_APPLICATION_STATIC(QAudioContextManager, s_audioContextInstance)
Q_STATIC_LOGGING_CATEGORY(lcPipewireRegistry, "qt.multimedia.pipewire.registry")

QAudioContextManager::QAudioContextManager()
    : m_pwInstance{
          QPipeWireInstance::instance(),
      },
      m_deviceMonitor{
          std::in_place,
      }
{
    m_pwInstance->runWithEventLoopLock([&] {
        auto connection = m_pwInstance->connectToDaemon();
        if (!connection) {
            qCWarning(lcPipewireRegistry)
                    << "Failed to connect to pipewire instance" << connection.error().message();
            return;
        }
        m_coreConnection = std::move(*connection);
        startDeviceMonitor();
    });
}

QAudioContextManager::~QAudioContextManager()
{
    if (isConnected()) {
        stopDeviceMonitor();
        stopActiveStreams();
    }

    m_pwInstance->runWithEventLoopLock([&] {
        m_deviceMonitor.reset();
        m_defaultMetadataMonitor.reset();
        m_registry.reset();
        m_coreConnection.reset();
    });
}

bool QAudioContextManager::minimumRequirementMet()
{
    return pw_check_library_version(0, 3, 44); // we require PW_KEY_OBJECT_SERIAL
}

QAudioContextManager *QAudioContextManager::instance()
{
    return s_audioContextInstance;
}

bool QAudioContextManager::isConnected() const
{
    return bool(m_coreConnection);
}

QAudioDeviceMonitor &QAudioContextManager::deviceMonitor()
{
    return *instance()->m_deviceMonitor;
}

bool QAudioContextManager::isInPwThreadLoop()
{
    return instance()->m_pwInstance->isInPwThreadLoop();
}

pw_loop *QAudioContextManager::getEventLoop()
{
    return instance()->m_pwInstance->eventLoop();
}

PwNodeHandle QAudioContextManager::bindNode(ObjectId id)
{
    return m_registry->bindNode(id);
}

void QAudioContextManager::syncRegistry()
{
    using namespace std::chrono_literals;
    CoreEventSyncHelper syncHelper;

    auto syncOrErr = syncHelper.sync(m_coreConnection.get(), 3s);
    if (syncOrErr == true)
        return;
    if (syncOrErr == false)
        qWarning() << "pw_core_sync timed out";
    else if (syncOrErr.error()) {
        int err = syncOrErr.error();
        qWarning() << "CoreEventSyncHelper::sync failed:" << make_error_code(err).message();
    }
}

void QAudioContextManager::registerStreamReference(std::shared_ptr<QPipewireAudioStream> stream)
{
    std::lock_guard guard{ m_activeStreamMutex };
    m_activeStreams.emplace(std::move(stream));
}

void QAudioContextManager::unregisterStreamReference(
        const std::shared_ptr<QPipewireAudioStream> &stream)
{
    std::lock_guard guard{ m_activeStreamMutex };
    m_activeStreams.erase(stream);
}

const PwCoreConnectionHandle &QAudioContextManager::coreConnection() const
{
    return m_coreConnection;
}

void QAudioContextManager::objectAdded(const RegistryObject &object)
{
    switch (object.type) {
    case PipewireRegistryType::Device:
    case PipewireRegistryType::Node:
        return m_deviceMonitor->objectAdded(object.id, object.permissions, object.type,
                                            object.version, object.props);

    default:
        return;
    }
}

void QAudioContextManager::objectRemoved(ObjectId id)
{
    m_deviceMonitor->objectRemoved(id);
}

void QAudioContextManager::defaultDeviceChanged(DefaultDeviceKind kind,
                                                std::optional<QByteArray> name)
{
    std::variant<QByteArray, QAudioDeviceMonitor::NoDefaultDeviceType> device =
            QAudioDeviceMonitor::NoDefaultDevice;
    if (name)
        device = std::move(*name);

    switch (kind) {
    case DefaultDeviceKind::AudioSource:
        return m_deviceMonitor->setDefaultAudioSource(std::move(device));
    case DefaultDeviceKind::AudioSink:
        return m_deviceMonitor->setDefaultAudioSink(std::move(device));
    case DefaultDeviceKind::VideoSource:
        return;
    }
    Q_UNREACHABLE();
}

void QAudioContextManager::stopActiveStreams()
{
    auto streams = std::exchange(m_activeStreams, {});

    for (const auto &stream : streams) {
        stream->disconnectStream();
        stream->resetStream();
    }
}

void QAudioContextManager::startDeviceMonitor()
{
    m_registry.emplace(m_coreConnection.get());
    m_registry->addObserver(*this);

    // the "default" metadata informs us about the "default" devices
    m_defaultMetadataMonitor.emplace(*m_registry, "default", m_defaultDeviceTracker);
}

void QAudioContextManager::stopDeviceMonitor()
{
    if (!m_registry)
        return;

    m_pwInstance->runWithEventLoopLock([&] {
        m_deviceMonitor->clearAllObservers();
        m_defaultMetadataMonitor.reset();
        m_registry.reset();
    });
}

} // namespace QtPipeWire

QT_END_NAMESPACE
