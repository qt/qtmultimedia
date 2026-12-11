// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#include "qpipewire_cameraportalclient_p.h"

#include <QtMultimedia/private/qpipewire_portal_p.h>
#include <QtCore/qloggingcategory.h>
#include <QtCore/qscopeguard.h>
#include <QtCore/qthread.h>
#include <QtCore/quuid.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusinterface.h>
#include <QtDBus/qdbusreply.h>
#include <QtDBus/qdbusunixfiledescriptor.h>

QT_BEGIN_NAMESPACE

namespace QtPipeWire {

using namespace Qt::StringLiterals;

Q_STATIC_LOGGING_CATEGORY(lcCameraPortal, "qt.multimedia.pipewire.camera.portal")

namespace {

q23::expected<QDBusUnixFileDescriptor, QString> accessCamera(std::chrono::milliseconds timeout)
{
    const QString connectionName = u"qt_pipewire_camera_portal_%1"_s.arg(
            QUuid::createUuid().toString(QUuid::WithoutBraces));
    QDBusConnection bus =
            QDBusConnection::connectToBus(QDBusConnection::SessionBus, connectionName);
    const auto disconnectFromBus = qScopeGuard([&] {
        QDBusConnection::disconnectFromBus(connectionName);
    });
    if (!bus.isConnected())
        return q23::unexpected(u"could not open a private session bus connection"_s);

    auto access = callPortalRequest(bus, u"org.freedesktop.portal.Camera"_s, u"AccessCamera"_s, {},
                                    {}, timeout);
    if (!access)
        return q23::unexpected(std::move(access.error()));

    QDBusInterface cameraInterface(u"org.freedesktop.portal.Desktop"_s,
                                   u"/org/freedesktop/portal/desktop"_s,
                                   u"org.freedesktop.portal.Camera"_s, bus);
    QDBusReply<QDBusUnixFileDescriptor> fdReply =
            cameraInterface.call(u"OpenPipeWireRemote"_s, QVariantMap{});
    if (!fdReply.isValid())
        return q23::unexpected(u"OpenPipeWireRemote failed: "_s + fdReply.error().message());

    return fdReply.value();
}

} // namespace

q23::expected<QDBusUnixFileDescriptor, QString>
requestCameraPortalFd(std::chrono::milliseconds timeout)
{
    // marshall request through a different thread so that we can block the calling thread until
    // the portal request has completed
    QThread thread;
    thread.start();

    QObject context;
    context.moveToThread(&thread);

    q23::expected<QDBusUnixFileDescriptor, QString> result =
            q23::unexpected(u"the camera portal worker did not run"_s);
    QMetaObject::invokeMethod(&context, [&] {
        result = accessCamera(timeout);
    }, Qt::BlockingQueuedConnection);

    thread.quit();
    thread.wait();

    if (!result)
        qCDebug(lcCameraPortal) << "requestCameraPortalFd failed:" << result.error();

    return result;
}

} // namespace QtPipeWire

QT_END_NAMESPACE
