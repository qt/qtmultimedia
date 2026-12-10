// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

#include <QtTest/qtest.h>

#include <private/qpipewire_metadatamonitor_p.h>

#include <vector>

// NOLINTBEGIN(readability-convert-member-functions-to-static)

using namespace QtPipeWire;
using namespace Qt::StringLiterals;

namespace {

const ObjectId core{ PW_ID_CORE };
const ObjectId otherSubject{ 42 };

struct DefaultDeviceChange
{
    DefaultDeviceKind kind;
    std::optional<QByteArray> name;

    friend bool operator==(const DefaultDeviceChange &lhs, const DefaultDeviceChange &rhs)
    {
        return lhs.kind == rhs.kind && lhs.name == rhs.name;
    }
};

class RecordingObserver final : public QPipewireDefaultDeviceObserver
{
public:
    void defaultDeviceChanged(DefaultDeviceKind kind, std::optional<QByteArray> name) override
    {
        changes.push_back({ kind, std::move(name) });
    }

    std::vector<DefaultDeviceChange> changes;
};

constexpr std::string_view jsonType = "Spa:String:JSON";

} // namespace

class tst_QPipeWireMetadataMonitor : public QObject
{
    Q_OBJECT

private slots:

    void tracker_reportsDefaultDevice_forEachKey_data();
    void tracker_reportsDefaultDevice_forEachKey();
    void tracker_reportsNoDefault_whenKeyIsRemoved();
    void tracker_reportsNoDefault_forEveryKind_whenCoreIsCleared();
    void tracker_reportsNoDefault_forEveryKind_whenProviderIsLost();
    void tracker_ignoresOtherSubjects();
    void tracker_ignoresOtherKeys();
    void tracker_ignoresValues_thatAreNotJsonNames();
};

void tst_QPipeWireMetadataMonitor::tracker_reportsDefaultDevice_forEachKey_data()
{
    QTest::addColumn<std::string_view>("key");
    QTest::addColumn<DefaultDeviceKind>("kind");

    QTest::newRow("audio source") << std::string_view{ "default.audio.source" }
                                  << DefaultDeviceKind::AudioSource;
    QTest::newRow("audio sink") << std::string_view{ "default.audio.sink" }
                                << DefaultDeviceKind::AudioSink;
    QTest::newRow("video source") << std::string_view{ "default.video.source" }
                                  << DefaultDeviceKind::VideoSource;
}

void tst_QPipeWireMetadataMonitor::tracker_reportsDefaultDevice_forEachKey()
{
    QFETCH(const std::string_view, key);
    QFETCH(const DefaultDeviceKind, kind);

    RecordingObserver observer;
    QPipewireDefaultDeviceTracker tracker{ observer };

    tracker.propertySet(core, key, jsonType, R"({ "name": "device_a" })");

    QCOMPARE(observer.changes, (std::vector<DefaultDeviceChange>{ { kind, "device_a"_ba } }));
}

void tst_QPipeWireMetadataMonitor::tracker_reportsNoDefault_whenKeyIsRemoved()
{
    RecordingObserver observer;
    QPipewireDefaultDeviceTracker tracker{ observer };

    tracker.propertyRemoved(core, "default.video.source");

    QCOMPARE(observer.changes,
             (std::vector<DefaultDeviceChange>{
                     { DefaultDeviceKind::VideoSource, std::nullopt },
             }));
}

void tst_QPipeWireMetadataMonitor::tracker_reportsNoDefault_forEveryKind_whenCoreIsCleared()
{
    RecordingObserver observer;
    QPipewireDefaultDeviceTracker tracker{ observer };

    tracker.propertiesCleared(core);

    QCOMPARE(observer.changes,
             (std::vector<DefaultDeviceChange>{
                     { DefaultDeviceKind::AudioSource, std::nullopt },
                     { DefaultDeviceKind::AudioSink, std::nullopt },
                     { DefaultDeviceKind::VideoSource, std::nullopt },
             }));
}

void tst_QPipeWireMetadataMonitor::tracker_reportsNoDefault_forEveryKind_whenProviderIsLost()
{
    RecordingObserver observer;
    QPipewireDefaultDeviceTracker tracker{ observer };

    tracker.providerLost();

    QCOMPARE(observer.changes.size(), size_t(3));
    for (const DefaultDeviceChange &change : observer.changes)
        QCOMPARE(change.name.has_value(), false);
}

void tst_QPipeWireMetadataMonitor::tracker_ignoresOtherSubjects()
{
    RecordingObserver observer;
    QPipewireDefaultDeviceTracker tracker{ observer };

    tracker.propertySet(otherSubject, "default.video.source", jsonType, R"({ "name": "a" })");
    tracker.propertyRemoved(otherSubject, "default.video.source");
    tracker.propertiesCleared(otherSubject);

    QCOMPARE(observer.changes.size(), size_t(0));
}

void tst_QPipeWireMetadataMonitor::tracker_ignoresOtherKeys()
{
    RecordingObserver observer;
    QPipewireDefaultDeviceTracker tracker{ observer };

    tracker.propertySet(core, "default.configured.video.source", jsonType, R"({ "name": "a" })");
    tracker.propertyRemoved(core, "default.configured.video.source");

    QCOMPARE(observer.changes.size(), size_t(0));
}

void tst_QPipeWireMetadataMonitor::tracker_ignoresValues_thatAreNotJsonNames()
{
    RecordingObserver observer;
    QPipewireDefaultDeviceTracker tracker{ observer };

    tracker.propertySet(core, "default.video.source", "Spa:String", R"({ "name": "a" })");
    tracker.propertySet(core, "default.video.source", "", R"({ "name": "a" })");
    tracker.propertySet(core, "default.video.source", jsonType, "not json");
    tracker.propertySet(core, "default.video.source", jsonType, R"({ "other": "a" })");

    QCOMPARE(observer.changes.size(), size_t(0));
}

QTEST_GUILESS_MAIN(tst_QPipeWireMetadataMonitor)
#include "tst_qpipewire_metadatamonitor.moc"
