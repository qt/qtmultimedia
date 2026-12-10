// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#ifndef QPIPEWIRE_METADATAMONITOR_P_H
#define QPIPEWIRE_METADATAMONITOR_P_H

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

#include <QtMultimedia/private/qpipewire_registry_p.h>
#include <QtMultimedia/private/qpipewire_support_p.h>
#include <QtMultimedia/private/qtmultimediaglobal_p.h>
#include <QtCore/qbytearray.h>

#include <pipewire/pipewire.h>

#include <optional>
#include <string>
#include <string_view>

QT_BEGIN_NAMESPACE

namespace QtPipeWire {

class Q_MULTIMEDIA_EXPORT QPipewireMetadataObserver
{
public:
    virtual ~QPipewireMetadataObserver();

    // Called on the PipeWire event loop thread.

    // an empty type means that the provider did not name one
    virtual void propertySet(ObjectId subject, std::string_view key, std::string_view type,
                             std::string_view value) = 0;
    virtual void propertyRemoved(ObjectId subject, std::string_view key) = 0;
    virtual void propertiesCleared(ObjectId subject) = 0;

    // the metadata object that delivered the properties is gone
    virtual void providerLost() = 0;
};

class Q_MULTIMEDIA_EXPORT QPipewireMetadataMonitor final : private QPipewireRegistryObserver
{
public:
    QPipewireMetadataMonitor(QPipewireRegistry &, std::string metadataName,
                             QPipewireMetadataObserver &);
    ~QPipewireMetadataMonitor();

    QPipewireMetadataMonitor(const QPipewireMetadataMonitor &) = delete;
    QPipewireMetadataMonitor &operator=(const QPipewireMetadataMonitor &) = delete;

private:
    void objectAdded(const RegistryObject &) override;
    void objectRemoved(ObjectId) override;

    void bind(ObjectId);
    void unbind();

    QPipewireRegistry &m_registry;
    const std::string m_metadataName;
    QPipewireMetadataObserver &m_observer;

    std::optional<ObjectId> m_metadataObjectId;
    PwMetadataHandle m_metadata;
    spa_hook m_metadataListener{};
};

enum class DefaultDeviceKind : uint8_t {
    AudioSource,
    AudioSink,
    VideoSource,
};

class Q_MULTIMEDIA_EXPORT QPipewireDefaultDeviceObserver
{
public:
    virtual ~QPipewireDefaultDeviceObserver();

    // Called on the PipeWire event loop thread.
    virtual void defaultDeviceChanged(DefaultDeviceKind, std::optional<QByteArray> name) = 0;
};

// Interprets the session's "default" metadata: the "default.audio.sink", "default.audio.source"
// and "default.video.source" keys on the core object.
class Q_MULTIMEDIA_EXPORT QPipewireDefaultDeviceTracker final : public QPipewireMetadataObserver
{
public:
    explicit QPipewireDefaultDeviceTracker(QPipewireDefaultDeviceObserver &);

    void propertySet(ObjectId subject, std::string_view key, std::string_view type,
                     std::string_view value) override;
    void propertyRemoved(ObjectId subject, std::string_view key) override;
    void propertiesCleared(ObjectId subject) override;
    void providerLost() override;

private:
    void clearAll();

    QPipewireDefaultDeviceObserver &m_observer;
};

} // namespace QtPipeWire

QT_END_NAMESPACE

#endif // QPIPEWIRE_METADATAMONITOR_P_H
