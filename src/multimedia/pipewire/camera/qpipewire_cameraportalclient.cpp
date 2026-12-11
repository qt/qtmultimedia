// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#include "qpipewire_cameraportalclient_p.h"

#include <QtMultimedia/private/qpipewire_portal_p.h>
#include <QtCore/qloggingcategory.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusinterface.h>
#include <QtDBus/qdbusreply.h>
#include <QtDBus/qdbusunixfiledescriptor.h>

QT_BEGIN_NAMESPACE

namespace QtPipeWire {

using namespace Qt::StringLiterals;

Q_STATIC_LOGGING_CATEGORY(lcCameraPortal, "qt.multimedia.pipewire.camera.portal")

namespace {

q23::expected<QDBusUnixFileDescriptor, QString> accessCamera(QDBusConnection &bus,
                                                             std::chrono::milliseconds timeout)
{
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
    auto result = runOnPortalExecutor([&](QDBusConnection &bus) {
        return accessCamera(bus, timeout);
    });

    if (!result)
        qCDebug(lcCameraPortal) << "requestCameraPortalFd failed:" << result.error();

    return result;
}

} // namespace QtPipeWire

QT_END_NAMESPACE
