// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#include "qpipewire_cameracontextmanager_p.h"

#include <QtMultimedia/private/qpipewire_async_support_p.h>
#include <QtMultimedia/private/qpipewire_instance_p.h>
#include <QtCore/qapplicationstatic.h>
#include <QtCore/qloggingcategory.h>

#if QT_CONFIG(dbus)
#  include <QtMultimedia/private/qpipewire_cameraportalclient_p.h>
#  include <QtMultimedia/private/qpipewire_portal_p.h>
#  include <QtDBus/qdbusunixfiledescriptor.h>
#endif

#include <pipewire/pipewire.h>

#if !PW_CHECK_VERSION(0, 3, 75)
extern "C" {
bool pw_check_library_version(int major, int minor, int micro);
}
#endif

QT_BEGIN_NAMESPACE

namespace QtPipeWire {

Q_APPLICATION_STATIC(QCameraContextManager, s_cameraContextInstance)
Q_STATIC_LOGGING_CATEGORY(lcPipewireCameraRegistry, "qt.multimedia.pipewire.camera.registry")

QCameraContextManager::QCameraContextManager()
    : m_pwInstance{
          QPipeWireInstance::instance(),
      },
      m_deviceMonitor{
          std::in_place,
      }
{
    static const bool forcePortal =
            qEnvironmentVariableIntValue("QT_PIPEWIRE_CAMERA_FORCE_PORTAL") != 0;

    if (!forcePortal) {
        bool daemonConnected = connectToDaemon();
        if (daemonConnected)
            return;
    }

#if QT_CONFIG(dbus)
    connectViaPortal();
#else
    qCWarning(lcPipewireCameraRegistry)
            << "Cannot fall back to the camera portal: built without D-Bus support";
#endif
}

bool QCameraContextManager::connectToDaemon()
{
    return m_pwInstance->runWithEventLoopLock([&] {
        auto connection = m_pwInstance->connectToDaemon();
        if (!connection) {
            qCDebug(lcPipewireCameraRegistry) << "Failed to connect to pipewire instance directly:"
                                              << connection.error().message();
            return false;
        }
        m_coreConnection = std::move(*connection);
        startDeviceMonitor();
        return true;
    });
}

#if QT_CONFIG(dbus)
bool QCameraContextManager::connectViaPortal()
{
    using namespace std::chrono_literals;

    if (!portalInterfaceVersion(QLatin1StringView("org.freedesktop.portal.Camera"))) {
        qCWarning(lcPipewireCameraRegistry) << "No camera portal available either";
        return false;
    }

    // brings up a dialog for the user to approve camera access
    auto fd = requestCameraPortalFd(20s);
    if (!fd) {
        qCWarning(lcPipewireCameraRegistry)
                << "Failed to obtain a camera file descriptor from the portal:" << fd.error();
        return false;
    }

    return m_pwInstance->runWithEventLoopLock([&] {
        auto connection = m_pwInstance->connectToPortal(fd->takeFileDescriptor());
        if (!connection) {
            qCWarning(lcPipewireCameraRegistry)
                    << "Failed to connect via the camera portal" << connection.error().message();
            return false;
        }
        m_coreConnection = std::move(*connection);
        startDeviceMonitor();
        return true;
    });
}
#endif

QCameraContextManager::~QCameraContextManager()
{
    m_pwInstance->runWithEventLoopLock([&] {
        m_deviceMonitor.reset();
        m_defaultMetadataMonitor.reset();
        m_registry.reset();
        m_coreConnection.reset();
    });
}

QCameraContextManager *QCameraContextManager::instance()
{
    return s_cameraContextInstance;
}

bool QCameraContextManager::isSupported()
{
    if (!QPipeWireInstance::isLoaded())
        return false;

    if (!pw_check_library_version(0, 3, 44))
        return false;

    QCameraContextManager *self = instance();
    return self && self->isConnected();
}

QCameraDeviceMonitor &QCameraContextManager::deviceMonitor()
{
    return *instance()->m_deviceMonitor;
}

bool QCameraContextManager::isInPwThreadLoop()
{
    return instance()->m_pwInstance->isInPwThreadLoop();
}

PwNodeHandle QCameraContextManager::bindNode(ObjectId id)
{
    return m_registry->bindNode(id);
}

void QCameraContextManager::syncRegistry()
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

void QCameraContextManager::objectAdded(const RegistryObject &object)
{
    m_deviceMonitor->objectAdded(object.id, object.type, object.props);
}

void QCameraContextManager::objectRemoved(ObjectId id)
{
    m_deviceMonitor->objectRemoved(id);
}

void QCameraContextManager::defaultDeviceChanged(DefaultDeviceKind kind,
                                                 std::optional<QByteArray> name)
{
    if (kind == DefaultDeviceKind::VideoSource)
        m_deviceMonitor->setDefaultVideoSource(std::move(name));
}

void QCameraContextManager::startDeviceMonitor()
{
    m_registry.emplace(m_coreConnection.get());
    m_registry->addObserver(*this);

    // the "default" metadata informs us about the "default" devices
    m_defaultMetadataMonitor.emplace(*m_registry, "default", m_defaultDeviceTracker);
}

} // namespace QtPipeWire

QT_END_NAMESPACE
