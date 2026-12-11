// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#include "qpipewire_portal_p.h"

#include <QtGui/private/qdesktopunixservices_p.h>
#include <QtGui/private/qguiapplication_p.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qpa/qplatformintegration.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qloggingcategory.h>
#include <QtCore/qscopeguard.h>
#include <QtCore/qtimer.h>
#include <QtCore/quuid.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusinterface.h>
#include <QtDBus/qdbusmessage.h>

#include <atomic>

QT_BEGIN_NAMESPACE

namespace QtPipeWire {

using namespace Qt::StringLiterals;

Q_STATIC_LOGGING_CATEGORY(lcPipewirePortal, "qt.multimedia.pipewire.portal")

std::optional<unsigned int> portalInterfaceVersion(QLatin1StringView interface)
{
    QDBusInterface properties(u"org.freedesktop.portal.Desktop"_s,
                              u"/org/freedesktop/portal/desktop"_s,
                              u"org.freedesktop.DBus.Properties"_s, QDBusConnection::sessionBus());

    QDBusMessage reply = properties.call(u"Get"_s, QString{ interface }, u"version"_s);

    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().size() != 1) {
        qCDebug(lcPipewirePortal) << interface << "not available:" << reply.errorName()
                                  << reply.errorMessage();
        return std::nullopt;
    }

    // The property is a variant, which arrives wrapped in a QDBusVariant.
    const uint version = reply.arguments().at(0).toUInt();
    qCDebug(lcPipewirePortal) << interface << "version" << version;
    return version;
}

QString allocatePortalRequestToken()
{
    static const QString prefix =
            u"qtmm%1_"_s.arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
    static std::atomic_int counter;

    return prefix + QString::number(counter.fetch_add(1, std::memory_order_relaxed));
}

QString portalRequestPath(const QString &uniqueName, const QString &token)
{
    // The portal derives the path from the caller's unique name with the
    // leading ':' dropped and every '.' turned into '_'.
    QString sender = uniqueName;
    if (sender.startsWith(u':'))
        sender.remove(0, 1);
    sender.replace(u'.', u'_');

    return u"/org/freedesktop/portal/desktop/request/%1/%2"_s.arg(sender, token);
}

QString portalRequestPath(const QDBusConnection &connection, const QString &token)
{
    return portalRequestPath(connection.baseService(), token);
}

namespace {

class PortalResponseListener : public QObject
{
    Q_OBJECT

public:
    explicit PortalResponseListener(QEventLoop &loop) : m_loop(loop) { }

    std::optional<uint> response;
    QVariantMap results;

private Q_SLOTS:
    void onResponse(uint code, const QVariantMap &map)
    {
        response = code;
        results = map;
        m_loop.quit();
    }

private:
    QEventLoop &m_loop;
};

QString describePortalResponse(uint code)
{
    switch (code) {
    case 1:
        return u"the request was cancelled by the user"_s;
    case 2:
        return u"the request ended without being granted"_s;
    default:
        return u"unexpected response code %1"_s.arg(code);
    }
}

} // namespace

q23::expected<QVariantMap, QString>
callPortalRequest(QDBusConnection &bus, const QString &interface, const QString &method,
                  QVariantList arguments, QVariantMap options, std::chrono::milliseconds timeout)
{
    const QString token = allocatePortalRequestToken();
    const QString requestPath = portalRequestPath(bus, token);
    options.insert(u"handle_token"_s, token);
    arguments.append(QVariantList{ options });

    QEventLoop loop;
    PortalResponseListener listener{ loop };

    if (!bus.connect(u"org.freedesktop.portal.Desktop"_s, requestPath,
                     u"org.freedesktop.portal.Request"_s, u"Response"_s, &listener,
                     SLOT(onResponse(uint, QVariantMap)))) {
        return q23::unexpected(
                u"%1: could not subscribe to the portal Request response"_s.arg(method));
    }
    const auto unsubscribe = qScopeGuard([&] {
        bus.disconnect(u"org.freedesktop.portal.Desktop"_s, requestPath,
                       u"org.freedesktop.portal.Request"_s, u"Response"_s, &listener,
                       SLOT(onResponse(uint, QVariantMap)));
    });

    QDBusMessage call =
            QDBusMessage::createMethodCall(u"org.freedesktop.portal.Desktop"_s,
                                           u"/org/freedesktop/portal/desktop"_s, interface, method);
    call.setArguments(arguments);

    const QDBusMessage reply = bus.call(call);
    if (reply.type() == QDBusMessage::ErrorMessage)
        return q23::unexpected(
                u"%1 failed: %2: %3"_s.arg(method, reply.errorName(), reply.errorMessage()));

    if (!listener.response) {
        QTimer::singleShot(timeout, &loop, &QEventLoop::quit);
        loop.exec();
    }

    if (!listener.response)
        return q23::unexpected(u"%1: timed out waiting for the portal response"_s.arg(method));

    if (*listener.response != 0)
        return q23::unexpected(u"%1: %2"_s.arg(method, describePortalResponse(*listener.response)));

    return listener.results;
}

PortalExecutor::PortalExecutor()
    : m_connection{
          QDBusConnection::connectToBus(QDBusConnection::SessionBus,
                                        u"qt_pipewire_portal_%1"_s.arg(QUuid::createUuid().toString(
                                                QUuid::WithoutBraces))),
      }
{
    m_context.moveToThread(&m_thread);
    m_thread.start();
}

PortalExecutor::~PortalExecutor()
{
    m_thread.quit();
    m_thread.wait();
    QDBusConnection::disconnectFromBus(m_connection.name());
}

bool PortalExecutor::isConnected() const
{
    return m_connection.isConnected();
}

QString portalParentWindowIdentifier()
{
    auto *unixServices = dynamic_cast<QDesktopUnixServices *>(
            QGuiApplicationPrivate::platformIntegration()->services());
    QWindow *focusWindow = QGuiApplication::focusWindow();
    if (!unixServices || !focusWindow)
        return {};

    return unixServices->portalWindowIdentifier(focusWindow);
}

} // namespace QtPipeWire

QT_END_NAMESPACE

#include "qpipewire_portal.moc"
