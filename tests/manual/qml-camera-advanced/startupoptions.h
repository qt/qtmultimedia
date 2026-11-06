// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

#ifndef STARTUPOPTIONS_H
#define STARTUPOPTIONS_H

#include <QtMultimedia/qcameradevice.h>
#include <QtMultimedia/qvideoframeformat.h>
#include <QtQml/qqmlregistration.h>
#include <QtCore/qobject.h>
#include <QtCore/qsize.h>
#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>

#include <chrono>
#include <optional>

// The options given on the command line that act on the camera once the app is running.
class StartupOptions : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // True if a camera device should be selected at startup, because --camera or
    // --camera-format was given.
    Q_PROPERTY(bool selectsCamera READ selectsCamera CONSTANT)
    Q_PROPERTY(QString camera READ camera CONSTANT)
    Q_PROPERTY(QString cameraFormat READ cameraFormat CONSTANT)
    Q_PROPERTY(bool record READ record CONSTANT)
    Q_PROPERTY(bool hasExitAfter READ hasExitAfter CONSTANT)
    // 0 if --exit-after was not given.
    Q_PROPERTY(int exitAfterMs READ exitAfterMs CONSTANT)
    Q_PROPERTY(bool noGui READ noGui CONSTANT)

public:
    struct CameraFormatSpec
    {
        QSize resolution;
        std::optional<float> frameRate;
        std::optional<QVideoFrameFormat::PixelFormat> pixelFormat;
    };

    // Parses "WxH[@fps][:pixelformat]", e.g. "1280x720@30:NV12".
    [[nodiscard]] static std::optional<CameraFormatSpec> parseCameraFormat(const QString &spec);

    [[nodiscard]] bool selectsCamera() const;
    [[nodiscard]] QString camera() const;
    [[nodiscard]] QString cameraFormat() const;
    [[nodiscard]] bool record() const;
    [[nodiscard]] bool hasExitAfter() const;
    [[nodiscard]] int exitAfterMs() const;
    [[nodiscard]] bool noGui() const;

    static void setCamera(const QString &selector);
    static void setCameraFormat(const QString &spec, const CameraFormatSpec &format);
    static void setRecord(bool record);
    static void setExitAfter(std::chrono::milliseconds duration);
    static void setNoGui(bool noGui);

    // The camera device selected by --camera ("default", an index into \a devices, or part of
    // a description), or undefined if there is no match yet.
    [[nodiscard]] Q_INVOKABLE QVariant findCamera(
        const QList<QCameraDevice> &devices,
        const QCameraDevice &defaultDevice) const;

    // The first format of \a device matching --camera-format, or undefined.
    [[nodiscard]] Q_INVOKABLE QVariant findCameraFormat(const QCameraDevice &device) const;

    [[nodiscard]] Q_INVOKABLE QString describeCameras(const QList<QCameraDevice> &devices) const;
    [[nodiscard]] Q_INVOKABLE QString describeCameraFormats(const QCameraDevice &device) const;

private:
    static QString s_camera;
    static QString s_cameraFormat;
    static std::optional<CameraFormatSpec> s_cameraFormatSpec;
    static bool s_record;
    static std::optional<std::chrono::milliseconds> s_exitAfter;
    static bool s_noGui;
};

#endif // STARTUPOPTIONS_H
