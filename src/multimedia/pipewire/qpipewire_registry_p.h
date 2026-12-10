// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#ifndef QPIPEWIRE_REGISTRY_P_H
#define QPIPEWIRE_REGISTRY_P_H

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

#include <QtMultimedia/private/qpipewire_registry_support_p.h>
#include <QtMultimedia/private/qpipewire_support_p.h>
#include <QtMultimedia/private/qtmultimediaglobal_p.h>
#include <QtCore/qvarlengtharray.h>

#include <pipewire/pipewire.h>

QT_BEGIN_NAMESPACE

namespace QtPipeWire {

struct RegistryObject
{
    ObjectId id;
    uint32_t permissions;
    PipewireRegistryType type;
    uint32_t version;
    const spa_dict &props;
};

class Q_MULTIMEDIA_EXPORT QPipewireRegistryObserver
{
public:
    virtual ~QPipewireRegistryObserver();

    // Called on the PipeWire event loop thread.
    virtual void objectAdded(const RegistryObject &) = 0;
    virtual void objectRemoved(ObjectId) = 0;
};

class Q_MULTIMEDIA_EXPORT QPipewireRegistry
{
public:
    explicit QPipewireRegistry(pw_core *);
    ~QPipewireRegistry();

    QPipewireRegistry(const QPipewireRegistry &) = delete;
    QPipewireRegistry &operator=(const QPipewireRegistry &) = delete;

    void addObserver(QPipewireRegistryObserver &);
    void removeObserver(QPipewireRegistryObserver &);

    PwNodeHandle bindNode(ObjectId);
    PwMetadataHandle bindMetadata(ObjectId);

private:
    static void objectAddedCb(void *data, uint32_t id, uint32_t permissions, const char *type,
                              uint32_t version, const spa_dict *props);
    static void objectRemovedCb(void *data, uint32_t id);

    PwRegistryHandle m_registry;
    spa_hook m_registryListener{};
    QVarLengthArray<QPipewireRegistryObserver *, 2> m_observers;
};

} // namespace QtPipeWire

QT_END_NAMESPACE

#endif // QPIPEWIRE_REGISTRY_P_H
