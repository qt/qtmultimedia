// Copyright (C) 2025 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#include "qpipewire_audiocontextmanager_p.h"

#include <QtMultimedia/private/qpipewire_audiostream_p.h>
#include <QtMultimedia/private/qpipewire_instance_p.h>
#include <QtMultimedia/private/qpipewire_support_p.h>
#include <QtCore/qapplicationstatic.h>
#include <QtCore/qdebug.h>
#include <QtCore/qsemaphore.h>

#include <pipewire/extensions/metadata.h>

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
        stopListenDefaultMetadataObject();
        stopDeviceMonitor();
        stopActiveStreams();
    }

    m_pwInstance->runWithEventLoopLock([&] {
        m_deviceMonitor.reset();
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

PwMetadataHandle QAudioContextManager::bindMetadata(ObjectId id)
{
    return m_registry->bindMetadata(id);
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

    case PipewireRegistryType::Metadata: {
        const char *name = spa_dict_lookup(&object.props, PW_KEY_METADATA_NAME);
        if (name == std::string_view("default"))
            // the "default" metadata will inform us about the "default" device
            return startListenDefaultMetadataObject(object.id, object.version);
        return;
    }

    default:
        return;
    }
}

void QAudioContextManager::objectRemoved(ObjectId id)
{
    m_deviceMonitor->objectRemoved(id);
}

void QAudioContextManager::startListenDefaultMetadataObject(ObjectId id, uint32_t version)
{
    if (m_defaultMetadataObject) {
        qWarning(lcPipewireRegistry) << "metadata already registered";
        return;
    }

    if (version < PW_VERSION_METADATA) {
        Q_UNLIKELY_BRANCH;
        qWarning(lcPipewireRegistry)
                << "metadata version too old, cannot listen to default metadata object";
        return;
    }

    static constexpr pw_metadata_events metadata_events = {
        .version = PW_VERSION_METADATA_EVENTS,
        .property = [](void *data, uint32_t subject, const char *key, const char *type,
                       const char *value) -> int {
        auto *self = reinterpret_cast<QAudioContextManager *>(data);

        return self->handleDefaultMetadataObjectEvent(
                ObjectId{
                        subject,
                },
                MetadataRecord{
                        .key = key,
                        .type = type,
                        .value = value,
                });
    },
    };

    m_defaultMetadataObject = bindMetadata(id);
    if (!m_defaultMetadataObject) {
        qFatal() << "cannot bind to metadata";
        return;
    }

    int status = pw_metadata_add_listener(m_defaultMetadataObject.get(),
                                          &m_defaultMetadataObjectListener, &metadata_events, this);
    if (status < 0)
        qFatal() << "Failed to add listener" << make_error_code(-status).message();
}

void QAudioContextManager::stopListenDefaultMetadataObject()
{
    if (!m_defaultMetadataObject)
        return;

    m_pwInstance->runWithEventLoopLock([&] {
        spa_hook_remove(&m_defaultMetadataObjectListener);
        m_defaultMetadataObject.reset();
    });
}

int QAudioContextManager::handleDefaultMetadataObjectEvent(ObjectId subject,
                                                           const MetadataRecord &record)
{
    using namespace std::string_view_literals;

    qCDebug(lcPipewireRegistry) << "metadata for" << subject << " - " << record.key << record.type
                                << record.value;

    if (subject != ObjectId{ PW_ID_CORE })
        return 0;

    if (record.key == nullptr) {
        // "NULL clears all metadata for the subject"
        m_deviceMonitor->setDefaultAudioSource(QAudioDeviceMonitor::NoDefaultDevice);
        m_deviceMonitor->setDefaultAudioSink(QAudioDeviceMonitor::NoDefaultDevice);
        return 0;
    }

    auto extractName = [&]() -> std::optional<QByteArray> {
        if (record.type != "Spa:String:JSON"sv)
            return std::nullopt;
        return jsonParseObjectName(record.value);
    };

    if (record.key == "default.audio.source"sv) {
        if (record.value) {
            std::optional<QByteArray> name = extractName();
            if (name)
                m_deviceMonitor->setDefaultAudioSource(std::move(*name));
        } else {
            m_deviceMonitor->setDefaultAudioSource(QAudioDeviceMonitor::NoDefaultDevice);
        }

        return 0;
    }

    if (record.key == "default.audio.sink"sv) {
        if (record.value) {
            std::optional<QByteArray> name = extractName();
            if (name)
                m_deviceMonitor->setDefaultAudioSink(std::move(*name));
        } else {
            m_deviceMonitor->setDefaultAudioSink(QAudioDeviceMonitor::NoDefaultDevice);
        }
        return 0;
    }

    return 0;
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
}

void QAudioContextManager::stopDeviceMonitor()
{
    if (!m_registry)
        return;

    m_pwInstance->runWithEventLoopLock([&] {
        m_deviceMonitor->clearAllObservers();
        m_registry.reset();
    });
}

} // namespace QtPipeWire

QT_END_NAMESPACE
