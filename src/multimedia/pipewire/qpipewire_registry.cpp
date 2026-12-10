// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#include "qpipewire_registry_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qloggingcategory.h>

#include <pipewire/extensions/metadata.h>

QT_BEGIN_NAMESPACE

namespace QtPipeWire {

Q_STATIC_LOGGING_CATEGORY(lcPipewireRegistry, "qt.multimedia.pipewire.registry")

QPipewireRegistryObserver::~QPipewireRegistryObserver() = default;

QPipewireRegistry::QPipewireRegistry(pw_core *core)
    : m_registry{
          pw_core_get_registry(core, PW_VERSION_REGISTRY, /*user_data_size=*/0),
      }
{
    if (!m_registry) {
        qFatal() << "Failed to create pipewire registry" << make_error_code().message();
        return;
    }

    static constexpr pw_registry_events registry_events = {
        .version = PW_VERSION_REGISTRY_EVENTS,
        .global = QPipewireRegistry::objectAddedCb,
        .global_remove = QPipewireRegistry::objectRemovedCb,
    };
    int status =
            pw_registry_add_listener(m_registry.get(), &m_registryListener, &registry_events, this);
    if (status < 0)
        qFatal() << "Failed to add listener" << make_error_code(-status).message();
}

QPipewireRegistry::~QPipewireRegistry()
{
    spa_hook_remove(&m_registryListener);
}

void QPipewireRegistry::addObserver(QPipewireRegistryObserver &observer)
{
    m_observers.push_back(&observer);
}

void QPipewireRegistry::removeObserver(QPipewireRegistryObserver &observer)
{
    m_observers.removeOne(&observer);
}

PwNodeHandle QPipewireRegistry::bindNode(ObjectId id)
{
    return PwNodeHandle{
        reinterpret_cast<pw_node *>(pw_registry_bind(m_registry.get(), id.value,
                                                     PW_TYPE_INTERFACE_Node, PW_VERSION_NODE,
                                                     sizeof(void *))),
    };
}

PwMetadataHandle QPipewireRegistry::bindMetadata(ObjectId id)
{
    return PwMetadataHandle{
        reinterpret_cast<pw_metadata *>(pw_registry_bind(m_registry.get(), id.value,
                                                         PW_TYPE_INTERFACE_Metadata,
                                                         PW_VERSION_METADATA, sizeof(void *))),
    };
}

void QPipewireRegistry::objectAddedCb(void *data, uint32_t id, uint32_t permissions,
                                      const char *type, uint32_t version, const spa_dict *props)
{
    if (!props) {
        qCritical() << "null property received";
        return;
    }

    qCDebug(lcPipewireRegistry) << "objectAdded" << id << QString::number(permissions, 8) << type
                                << version << *props;

    std::optional<PipewireRegistryType> objectType = parsePipewireRegistryType(type);
    if (!objectType) {
        qCritical() << "object type cannot be parsed:" << type;
        return;
    }

    const RegistryObject object{
        ObjectId{ id }, permissions, *objectType, version, *props,
    };
    auto *self = reinterpret_cast<QPipewireRegistry *>(data);
    for (QPipewireRegistryObserver *observer : self->m_observers)
        observer->objectAdded(object);
}

void QPipewireRegistry::objectRemovedCb(void *data, uint32_t id)
{
    qCDebug(lcPipewireRegistry) << "objectRemoved" << id;

    auto *self = reinterpret_cast<QPipewireRegistry *>(data);
    for (QPipewireRegistryObserver *observer : self->m_observers)
        observer->objectRemoved(ObjectId{ id });
}

} // namespace QtPipeWire

QT_END_NAMESPACE
