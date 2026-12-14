// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#ifndef QPIPEWIRE_CAMERACONTEXTMANAGER_P_H
#define QPIPEWIRE_CAMERACONTEXTMANAGER_P_H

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

#include <QtMultimedia/private/qpipewire_cameradevicemonitor_p.h>
#include <QtMultimedia/private/qpipewire_instance_p.h>
#include <QtMultimedia/private/qpipewire_metadatamonitor_p.h>
#include <QtMultimedia/private/qpipewire_registry_support_p.h>
#include <QtMultimedia/private/qpipewire_registry_p.h>
#include <QtMultimedia/private/qpipewire_streamcontext_p.h>
#include <QtMultimedia/private/qpipewire_support_p.h>
#include <QtMultimedia/private/qtmultimediaglobal_p.h>
#include <QtCore/qglobal.h>

#include <pipewire/pipewire.h>

#include <memory>
#include <optional>

QT_BEGIN_NAMESPACE

namespace QtPipeWire {

class Q_MULTIMEDIA_EXPORT QCameraContextManager final : public QPipeWireStreamContext,
                                                        private QPipewireRegistryObserver,
                                                        private QPipewireDefaultDeviceObserver
{
public:
    QCameraContextManager();
    ~QCameraContextManager() override;

    static QCameraContextManager *instance();

    static bool isSupported();

    bool isConnected() const override { return bool(m_coreConnection); }

    static QCameraDeviceMonitor &deviceMonitor();

    QPipeWireInstance &pwInstance() const override { return *m_pwInstance; }
    const PwCoreConnectionHandle &coreConnection() const override { return m_coreConnection; }

    static bool isInPwThreadLoop();

    PwNodeHandle bindNode(ObjectId);

    void syncRegistry();

private:
    void objectAdded(const RegistryObject &) override;
    void objectRemoved(ObjectId) override;
    void defaultDeviceChanged(DefaultDeviceKind, std::optional<QByteArray> name) override;

    void startDeviceMonitor();

    bool connectToDaemon();

#if QT_CONFIG(dbus)
    bool connectViaPortal();
#endif

    const std::shared_ptr<QPipeWireInstance> m_pwInstance;

    PwCoreConnectionHandle m_coreConnection;
    std::optional<QPipewireRegistry> m_registry;
    QPipewireDefaultDeviceTracker m_defaultDeviceTracker{ *this };
    std::optional<QPipewireMetadataMonitor> m_defaultMetadataMonitor;

    std::optional<QCameraDeviceMonitor> m_deviceMonitor;
};

} // namespace QtPipeWire

QT_END_NAMESPACE

#endif // QPIPEWIRE_CAMERACONTEXTMANAGER_P_H
