// Copyright (C) 2016 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

#include "qmockintegration.h"

#include <QtTest/qtest.h>
#include <QtMultimedia/qcamera.h>
#include <QtMultimedia/qcameradevice.h>
#include <QtMultimedia/qmediadevices.h>
#include <QtMultimedia/private/qcameradevice_p.h>
#include <QtCore/qdebug.h>

// NOLINTBEGIN(readability-convert-member-functions-to-static)

Q_ENABLE_MOCK_MULTIMEDIA_PLUGIN

using namespace Qt::Literals;

class tst_QCameraDevice: public QObject
{
    Q_OBJECT

private slots:
    void constructor();
    void defaultCamera();
    void availableCameras();
    void equality_operators();
    void basicComparison_data();
    void basicComparison();
    void cameraFormatComparison_data();
    void cameraFormatComparison();
    void qDebug_operator();
};

void tst_QCameraDevice::constructor()
{
    {
        // default camera
        QCamera camera;
        QCameraDevice info(camera.cameraDevice());
        QVERIFY(!info.isNull());
        QCOMPARE(info.id(), u"default"_s);
        QCOMPARE(info.description(), u"defaultCamera"_s);
        QCOMPARE(info.position(), QCameraDevice::UnspecifiedPosition);
    }

    auto cameras = QMediaDevices::videoInputs();
    QCameraDevice info;
    for (const auto &c : cameras) {
        if (c.position() == QCameraDevice::BackFace)
            info = c;
    }
    QVERIFY(!info.isNull());

    QCamera camera(info);
    QCOMPARE(info, camera.cameraDevice());
    QVERIFY(!info.isNull());
    QCOMPARE(info.id(), u"back"_s);
    QCOMPARE(info.description(), u"backCamera"_s);
    QCOMPARE(info.position(), QCameraDevice::BackFace);

    QCameraDevice info2(info);
    QVERIFY(!info2.isNull());
    QCOMPARE(info2.id(), u"back"_s);
    QCOMPARE(info2.description(), u"backCamera"_s);
    QCOMPARE(info2.position(), QCameraDevice::BackFace);
}

void tst_QCameraDevice::defaultCamera()
{
    QCameraDevice info = QMediaDevices::defaultVideoInput();

    QVERIFY(!info.isNull());
    QCOMPARE(info.id(), u"default"_s);
    QCOMPARE(info.description(), u"defaultCamera"_s);
    QCOMPARE(info.position(), QCameraDevice::UnspecifiedPosition);

    QCamera camera(info);
    QCOMPARE(camera.cameraDevice(), info);
}

void tst_QCameraDevice::availableCameras()
{
    QList<QCameraDevice> cameras = QMediaDevices::videoInputs();
    QCOMPARE(cameras.size(), 3);

    QCameraDevice info = cameras.at(0);
    QVERIFY(!info.isNull());
    QCOMPARE(info.id(), u"default"_s);
    QCOMPARE(info.description(), u"defaultCamera"_s);
    QCOMPARE(info.position(), QCameraDevice::UnspecifiedPosition);

    info = cameras.at(1);
    QVERIFY(!info.isNull());
    QCOMPARE(info.id(), QStringLiteral("front"));
    QCOMPARE(info.description(), QStringLiteral("frontCamera"));
    QCOMPARE(info.position(), QCameraDevice::FrontFace);

    QCOMPARE(cameras.size(), 3);
    info = cameras.at(2);
    QVERIFY(!info.isNull());
    QCOMPARE(info.id(), u"back"_s);
    QCOMPARE(info.description(), u"backCamera"_s);
    QCOMPARE(info.position(), QCameraDevice::BackFace);
}

void tst_QCameraDevice::equality_operators()
{
    QCameraDevice defaultCamera = QMediaDevices::defaultVideoInput();
    QList<QCameraDevice> cameras = QMediaDevices::videoInputs();

    QVERIFY(defaultCamera == cameras.at(0));
    QVERIFY(defaultCamera != cameras.at(1));
    QVERIFY(cameras.at(0) != cameras.at(1));

    {
        QCamera camera(defaultCamera);
        QVERIFY(camera.cameraDevice() == defaultCamera);
        QVERIFY(camera.cameraDevice() == cameras.at(0));
    }

    {
        QCamera camera(cameras.at(1));
        QVERIFY(camera.cameraDevice() == cameras.at(1));
    }
}

void tst_QCameraDevice::basicComparison_data()
{
    QTest::addColumn<QByteArray>("idA");
    QTest::addColumn<QString>("descriptionA");
    QTest::addColumn<QByteArray>("idB");
    QTest::addColumn<QString>("descriptionB");
    QTest::addColumn<bool>("expected");

    const QByteArray idA = "ABC";
    const QString descrA = "Camera A";
    const QByteArray idB = "DEF";
    const QString descrB = "Camera B";

    QTest::newRow("Equal ID, equal description")
        << idA << descrA
        << idA << descrA
        << true;

    QTest::newRow("Equal ID, inequal description")
        << idA << descrA
        << idA << descrB
        << true;

    QTest::newRow("Inequal ID, equal description")
        << idA << descrA
        << idB << descrA
        << false;

    QTest::newRow("Inequal ID, inequal description")
        << idA << descrA
        << idB << descrB
        << false;

    QTest::newRow("Both are null-devices")
        << QByteArray() << ""
        << QByteArray() << ""
        << true;
}

void tst_QCameraDevice::basicComparison()
{
    QFETCH(QByteArray, idA);
    QFETCH(QString, descriptionA);
    QFETCH(QByteArray, idB);
    QFETCH(QString, descriptionB);
    QFETCH(bool, expected);

    QCameraDevicePrivate *privA = new QCameraDevicePrivate;
    privA->id = idA;
    privA->description = descriptionA;
    const QCameraDevice a = privA->create();

    QCameraDevicePrivate *privB = new QCameraDevicePrivate;
    privB->id = idB;
    privB->description = descriptionB;
    const QCameraDevice b = privB->create();

    QCOMPARE(a == b, expected);
}

static QCameraFormat makeCameraFormat(
    QVideoFrameFormat::PixelFormat pixelFormat,
    QSize resolution,
    float minFrameRate,
    float maxFrameRate)
{
    return (new QCameraFormatPrivate{
                QSharedData(),
                pixelFormat,
                resolution,
                minFrameRate,
                maxFrameRate,
            })
        ->create();
}

void tst_QCameraDevice::cameraFormatComparison_data()
{
    QTest::addColumn<QCameraFormat>("a");
    QTest::addColumn<QCameraFormat>("b");
    QTest::addColumn<bool>("expected");

    constexpr QSize resolution{ 1920, 1080 };
    constexpr QVideoFrameFormat::PixelFormat pixelFormat = QVideoFrameFormat::Format_NV12;
    const QCameraFormat format = makeCameraFormat(pixelFormat, resolution, 30.f, 30.f);

    QTest::newRow("Equal formats")
        << format << makeCameraFormat(pixelFormat, resolution, 30.f, 30.f) << true;

    QTest::newRow("Frame rates differ by rounding error")
        << format << makeCameraFormat(pixelFormat, resolution, 30.00003f, 30.00003f) << true;

    QTest::newRow("Zero frame rates")
        << makeCameraFormat(pixelFormat, resolution, 0.f, 0.f)
        << makeCameraFormat(pixelFormat, resolution, 0.f, 0.f) << true;

    QTest::newRow("Zero and non-zero frame rate")
        << makeCameraFormat(pixelFormat, resolution, 0.f, 30.f) << format << false;

    QTest::newRow("Different min frame rate")
        << format << makeCameraFormat(pixelFormat, resolution, 15.f, 30.f) << false;

    QTest::newRow("Different max frame rate")
        << format << makeCameraFormat(pixelFormat, resolution, 30.f, 29.97f) << false;

    QTest::newRow("Different resolution")
        << format << makeCameraFormat(pixelFormat, { 1280, 720 }, 30.f, 30.f) << false;

    QTest::newRow("Different pixel format")
        << format << makeCameraFormat(QVideoFrameFormat::Format_YUYV, resolution, 30.f, 30.f)
        << false;

    QTest::newRow("Null and non-null format") << QCameraFormat() << format << false;

    QTest::newRow("Both are null-formats") << QCameraFormat() << QCameraFormat() << true;
}

void tst_QCameraDevice::cameraFormatComparison()
{
    QFETCH(const QCameraFormat, a);
    QFETCH(const QCameraFormat, b);
    QFETCH(const bool, expected);

    QCOMPARE(a == b, expected);
    QCOMPARE(b == a, expected);
    QCOMPARE(a != b, !expected);
}

void tst_QCameraDevice::qDebug_operator()
{
    QString outputString;
    QDebug debug(&outputString);
    debug.nospace();

    QCameraDevice defaultCamera = QMediaDevices::defaultVideoInput();
    debug << defaultCamera;

    QCOMPARE(outputString,
             u"\"QCameraDevice(name=defaultCamera, id=default, position=UnspecifiedPosition)\" "_s);
}

QTEST_MAIN(tst_QCameraDevice)

#include "tst_qcameradevice.moc"
