// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#ifndef QPIPEWIRE_PORTAL_P_H
#define QPIPEWIRE_PORTAL_P_H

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

#include <QtMultimedia/private/qtmultimediaglobal_p.h>
#include <QtDBus/qdbusconnection.h>
#include <QtCore/qlatin1stringview.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringview.h>
#include <QtCore/qthread.h>
#include <QtCore/qvariant.h>
#include <QtCore/private/qexpected_p.h>

#include <chrono>
#include <optional>
#include <utility>

QT_BEGIN_NAMESPACE

namespace QtPipeWire {

using namespace Qt::Literals::StringLiterals;

Q_MULTIMEDIA_EXPORT std::optional<unsigned> portalInterfaceVersion(QLatin1StringView interface);

Q_MULTIMEDIA_EXPORT QString allocatePortalRequestToken();
Q_MULTIMEDIA_EXPORT QString portalRequestPath(const QString &uniqueName, const QString &token);
Q_MULTIMEDIA_EXPORT QString portalRequestPath(const QDBusConnection &, const QString &token);
Q_MULTIMEDIA_EXPORT QString portalParentWindowIdentifier();

// Calls 'method' of the portal 'interface' on 'bus' with 'arguments' followed by 'options'.
// Blocks until the org.freedesktop.portal.Request it started responds or 'timeout' elapses.
Q_MULTIMEDIA_EXPORT q23::expected<QVariantMap, QString>
callPortalRequest(QDBusConnection &, const QString &interface, const QString &method,
                  QVariantList arguments, QVariantMap options, std::chrono::milliseconds timeout);

class Q_MULTIMEDIA_EXPORT PortalExecutor
{
public:
    PortalExecutor();
    ~PortalExecutor();

    Q_DISABLE_COPY_MOVE(PortalExecutor)

    bool isConnected() const;

    template <typename Closure>
    auto run(Closure &&closure)
    {
        Q_ASSERT(isConnected());

        using Result = decltype(closure(std::declval<QDBusConnection &>()));
        std::optional<Result> result;
        [[maybe_unused]] const bool invoked = QMetaObject::invokeMethod(&m_context, [&] {
            result.emplace(closure(m_connection));
        }, Qt::BlockingQueuedConnection);

        Q_ASSERT(invoked && result);
        return std::move(*result);
    }

private:
    QDBusConnection m_connection;
    QThread m_thread;
    QObject m_context;
};

// Runs 'closure', which takes the QDBusConnection& and returns a q23::expected<T, QString>, on a
// temporary PortalExecutor. Blocks the caller.
template <typename Closure>
auto runOnPortalExecutor(Closure &&closure) -> decltype(closure(std::declval<QDBusConnection &>()))
{
    PortalExecutor executor;
    if (!executor.isConnected())
        return q23::unexpected(u"could not open a private session bus connection"_s);
    return executor.run(std::forward<Closure>(closure));
}

} // namespace QtPipeWire

QT_END_NAMESPACE

#endif // QPIPEWIRE_PORTAL_P_H
