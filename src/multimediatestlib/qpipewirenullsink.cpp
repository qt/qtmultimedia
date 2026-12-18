// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

#include "qpipewirenullsink_p.h"

#include <QtMultimedia/qmediadevices.h>
#include <QtMultimedia/private/qmultimedia_ranges_p.h>
#include <QtTest/qtest.h>
#include <QtCore/qcoreapplication.h>
#include <QtCore/qjsonarray.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qprocess.h>
#include <QtCore/qstandardpaths.h>
#include <QtCore/quuid.h>

#include <algorithm>
#include <vector>

QT_BEGIN_NAMESPACE

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;
namespace ranges = QtMultimediaPrivate::ranges;

namespace {

// Runs a tool, returning trimmed stdout on success or std::nullopt on any failure.
std::optional<QByteArray> runTool(const QString &tool, const QStringList &arguments)
{
    const QString executable = QStandardPaths::findExecutable(tool);
    if (executable.isEmpty())
        return std::nullopt;

    QProcess process;
    process.start(executable, arguments);
    if (!process.waitForFinished(std::chrono::milliseconds(5s).count()) || process.exitCode() != 0)
        return std::nullopt;

    return process.readAllStandardOutput().trimmed();
}

} // namespace

std::unique_ptr<QPipewireNullSink> QPipewireNullSink::create()
{
    const QString name = u"tst_null_sink_%1"_s.arg(QUuid::createUuid().toString(QUuid::Id128));

    const std::optional<QByteArray> moduleId = runTool(
            u"pactl"_s, { u"load-module"_s, u"module-null-sink"_s, u"sink_name=%1"_s.arg(name) });
    if (!moduleId || moduleId->isEmpty())
        return nullptr;

    return std::unique_ptr<QPipewireNullSink>(new QPipewireNullSink(name, *moduleId));
}

QPipewireNullSink::QPipewireNullSink(QString name, QByteArray moduleId)
    : m_name{ std::move(name) }, m_moduleId{ std::move(moduleId) }
{
}

QPipewireNullSink::~QPipewireNullSink()
{
    remove();
}

std::optional<QAudioDevice>
QPipewireNullSink::waitForQtDevice(std::chrono::milliseconds timeout) const
{
    std::optional<QAudioDevice> device;
    const bool found = QTest::qWaitFor([&] {
        const QList<QAudioDevice> outputs = QMediaDevices::audioOutputs();
        const auto it = ranges::find_if(outputs, [&](const QAudioDevice &d) {
            return QString::fromLatin1(d.id()) == m_name;
        });
        if (it == outputs.end())
            return false;
        device = *it;
        return true;
    }, timeout);
    if (!found)
        return std::nullopt;
    return device;
}

bool QPipewireNullSink::remove()
{
    if (m_moduleId.isEmpty())
        return true;

    const bool removed =
            runTool(u"pactl"_s, { u"unload-module"_s, QString::fromLatin1(m_moduleId) })
                    .has_value();
    m_moduleId.clear();
    return removed;
}

std::optional<int> QPipewireNullSink::countOwnStreams()
{
    const std::optional<QByteArray> dump = runTool(u"pw-dump"_s, {});
    if (!dump)
        return std::nullopt;

    const QJsonArray objects = QJsonDocument::fromJson(*dump).array();

    // stream nodes only carry the id of their client; the client carries the process id
    std::vector<int> ownClients;
    for (const QJsonValue &object : objects) {
        const QJsonObject props = object[u"info"][u"props"].toObject();
        if (object[u"type"].toString() == u"PipeWire:Interface:Client"
            && props[u"application.process.id"].toInt() == QCoreApplication::applicationPid())
            ownClients.push_back(object[u"id"].toInt());
    }

    int count = 0;
    for (const QJsonValue &object : objects) {
        const QJsonObject props = object[u"info"][u"props"].toObject();
        if (ranges::find(ownClients, props[u"client.id"].toInt()) != ownClients.end()
            && props[u"media.class"].toString().startsWith(u"Stream/"))
            ++count;
    }
    return count;
}

QT_END_NAMESPACE
