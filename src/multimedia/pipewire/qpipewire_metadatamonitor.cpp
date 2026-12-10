// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#include "qpipewire_metadatamonitor_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qloggingcategory.h>

#include <pipewire/extensions/metadata.h>

#include <array>

QT_BEGIN_NAMESPACE

namespace QtPipeWire {

using namespace std::string_view_literals;

Q_STATIC_LOGGING_CATEGORY(lcPipewireMetadata, "qt.multimedia.pipewire.metadata")

QPipewireMetadataObserver::~QPipewireMetadataObserver() = default;

QPipewireDefaultDeviceObserver::~QPipewireDefaultDeviceObserver() = default;

QPipewireMetadataMonitor::QPipewireMetadataMonitor(QPipewireRegistry &registry,
                                                   std::string metadataName,
                                                   QPipewireMetadataObserver &observer)
    : m_registry{
          registry,
      },
      m_metadataName{
          std::move(metadataName),
      },
      m_observer{
          observer,
      }
{
    m_registry.addObserver(*this);
}

QPipewireMetadataMonitor::~QPipewireMetadataMonitor()
{
    m_registry.removeObserver(*this);
    unbind();
}

void QPipewireMetadataMonitor::objectAdded(const RegistryObject &object)
{
    if (object.type != PipewireRegistryType::Metadata)
        return;

    const char *name = spa_dict_lookup(&object.props, PW_KEY_METADATA_NAME);
    if (!name || name != m_metadataName)
        return;

    if (object.version < PW_VERSION_METADATA) {
        qCWarning(lcPipewireMetadata) << "metadata version too old, cannot listen to"
                                      << m_metadataName.c_str() << "metadata object";
        return;
    }

    if (m_metadataObjectId) {
        qCWarning(lcPipewireMetadata)
                << "metadata" << m_metadataName.c_str() << "already registered";
        return;
    }

    bind(object.id);
}

void QPipewireMetadataMonitor::objectRemoved(ObjectId id)
{
    if (id != m_metadataObjectId)
        return;

    unbind();
    m_observer.providerLost();
}

void QPipewireMetadataMonitor::bind(ObjectId id)
{
    static constexpr pw_metadata_events metadata_events = {
        .version = PW_VERSION_METADATA_EVENTS,
        .property = [](void *data, uint32_t subject, const char *key, const char *type,
                       const char *value) -> int {
        auto *self = reinterpret_cast<QPipewireMetadataMonitor *>(data);

        qCDebug(lcPipewireMetadata) << "metadata for" << subject << " - " << key << type << value;

        // NULL clears all properties of the subject, and a NULL value the property
        if (!key)
            self->m_observer.propertiesCleared(ObjectId{ subject });
        else if (!value)
            self->m_observer.propertyRemoved(ObjectId{ subject }, key);
        else
            self->m_observer.propertySet(ObjectId{ subject }, key, type ? type : ""sv, value);
        return 0;
    },
    };

    m_metadataObjectId = id;
    m_metadata = m_registry.bindMetadata(id);
    if (!m_metadata) {
        qFatal() << "cannot bind to metadata";
        return;
    }

    int status =
            pw_metadata_add_listener(m_metadata.get(), &m_metadataListener, &metadata_events, this);
    if (status < 0)
        qFatal() << "Failed to add listener" << make_error_code(-status).message();
}

void QPipewireMetadataMonitor::unbind()
{
    if (!m_metadata)
        return;

    spa_hook_remove(&m_metadataListener);
    m_metadata.reset();
    m_metadataObjectId.reset();
}

namespace {

constexpr std::array allDefaultDeviceKinds{
    DefaultDeviceKind::AudioSource,
    DefaultDeviceKind::AudioSink,
    DefaultDeviceKind::VideoSource,
};

std::optional<DefaultDeviceKind> defaultDeviceKind(std::string_view key)
{
    if (key == "default.audio.source"sv)
        return DefaultDeviceKind::AudioSource;
    if (key == "default.audio.sink"sv)
        return DefaultDeviceKind::AudioSink;
    if (key == "default.video.source"sv)
        return DefaultDeviceKind::VideoSource;
    return std::nullopt;
}

} // namespace

QPipewireDefaultDeviceTracker::QPipewireDefaultDeviceTracker(
        QPipewireDefaultDeviceObserver &observer)
    : m_observer{
          observer,
      }
{
}

void QPipewireDefaultDeviceTracker::propertySet(ObjectId subject, std::string_view key,
                                                std::string_view type, std::string_view value)
{
    if (subject != ObjectId{ PW_ID_CORE })
        return;

    const std::optional<DefaultDeviceKind> kind = defaultDeviceKind(key);
    if (!kind || type != "Spa:String:JSON"sv)
        return;

    if (std::optional<QByteArray> name = jsonParseObjectName(value))
        m_observer.defaultDeviceChanged(*kind, std::move(name));
}

void QPipewireDefaultDeviceTracker::propertyRemoved(ObjectId subject, std::string_view key)
{
    if (subject != ObjectId{ PW_ID_CORE })
        return;

    if (const std::optional<DefaultDeviceKind> kind = defaultDeviceKind(key))
        m_observer.defaultDeviceChanged(*kind, std::nullopt);
}

void QPipewireDefaultDeviceTracker::propertiesCleared(ObjectId subject)
{
    if (subject == ObjectId{ PW_ID_CORE })
        clearAll();
}

void QPipewireDefaultDeviceTracker::providerLost()
{
    clearAll();
}

void QPipewireDefaultDeviceTracker::clearAll()
{
    for (DefaultDeviceKind kind : allDefaultDeviceKinds)
        m_observer.defaultDeviceChanged(kind, std::nullopt);
}

} // namespace QtPipeWire

QT_END_NAMESPACE
