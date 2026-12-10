// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

#include <QtTest/qtest.h>

#include <QtMultimedia/private/qaudiodevice_p.h>
#include <QtMultimedia/private/qcachedvalue_p.h>
#include <QtMultimedia/private/qcameradevice_p.h>
#include <QtMultimedia/private/qmultimediautils_p.h>

#include <memory>

using namespace Qt::StringLiterals;

namespace {

QCameraDevice makeCamera(const QByteArray &id, bool isDefault)
{
    auto device = std::make_unique<QCameraDevicePrivate>();
    device->id = id;
    device->isDefault = isDefault;
    return QCameraDevicePrivate::create(std::move(device));
}

QAudioDevice makeAudioDevice(const QByteArray &id, bool isDefault)
{
    return QAudioDevicePrivate::createQAudioDevice(std::make_unique<QAudioDevicePrivate>(
            id, QAudioDevice::Output, u"description"_s, isDefault,
            QAudioDevicePrivate::AudioDeviceFormat{}));
}

} // namespace

class tst_QCachedValue : public QObject
{
    Q_OBJECT

private slots:
    void update_reportsFirstValueAsChange();
    void update_comparesWithEqualityByDefault();
    void update_usesEqualityPredicate();
    void update_detectsDefaultCameraChange();
    void update_detectsDefaultAudioDeviceChange();
};

void tst_QCachedValue::update_reportsFirstValueAsChange()
{
    QCachedValue<QList<int>> cache;
    QCOMPARE_EQ(cache.update({}), true);
    QCOMPARE_EQ(cache.update({}), false);
}

void tst_QCachedValue::update_comparesWithEqualityByDefault()
{
    QCachedValue<int> cache;
    QCOMPARE_EQ(cache.update(1), true);
    QCOMPARE_EQ(cache.update(1), false);
    QCOMPARE_EQ(cache.update(2), true);
}

void tst_QCachedValue::update_usesEqualityPredicate()
{
    struct SameParity
    {
        bool operator()(int lhs, int rhs) const { return (lhs % 2) == (rhs % 2); }
    };

    QCachedValue<int, SameParity> cache;
    QCOMPARE_EQ(cache.update(1), true);
    QCOMPARE_EQ(cache.update(3), false);
    QCOMPARE_EQ(cache.update(2), true);
}

void tst_QCachedValue::update_detectsDefaultCameraChange()
{
    QCachedValue<QList<QCameraDevice>, QtMultimediaPrivate::DeviceListsEqual<QCameraDevice>> cache;
    QCOMPARE_EQ(cache.update({ makeCamera("a", true), makeCamera("b", false) }), true);
    QCOMPARE_EQ(cache.update({ makeCamera("a", true), makeCamera("b", false) }), false);
    QCOMPARE_EQ(cache.update({ makeCamera("a", false), makeCamera("b", true) }), true);
    QCOMPARE_EQ(cache.update({ makeCamera("a", false) }), true);
}

void tst_QCachedValue::update_detectsDefaultAudioDeviceChange()
{
    QCachedValue<QList<QAudioDevice>, QtMultimediaPrivate::DeviceListsEqual<QAudioDevice>> cache;
    QCOMPARE_EQ(cache.update({ makeAudioDevice("a", true), makeAudioDevice("b", false) }), true);
    QCOMPARE_EQ(cache.update({ makeAudioDevice("a", true), makeAudioDevice("b", false) }), false);
    QCOMPARE_EQ(cache.update({ makeAudioDevice("a", false), makeAudioDevice("b", true) }), true);
}

QTEST_GUILESS_MAIN(tst_QCachedValue)

#include "tst_qcachedvalue.moc"
