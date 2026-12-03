// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

#ifndef QTMULTIMEDIAPRIVATEQMLHELPER_H
#define QTMULTIMEDIAPRIVATEQMLHELPER_H

#include <QtMultimedia/qcameradevice.h>
#include <QtQml/qqmlregistration.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qvariant.h>

#include <optional>

class QtMultimediaPrivateQmlHelper : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(QtMultimediaPrivate)
    QML_SINGLETON

    Q_PROPERTY(QString mediaBackendName READ mediaBackendName CONSTANT)

    Q_PROPERTY(QStringList availableBackends READ availableBackends CONSTANT)

    // The backend to load on the next launch. Empty means default.
    Q_PROPERTY(QString preferredBackend READ preferredBackend NOTIFY preferredBackendChanged)

    // True if QT_MEDIA_BACKEND or --media-backend was set, in which case the saved preference
    // should be ignored.
    Q_PROPERTY(bool backendOverriddenByEnvironment READ backendOverriddenByEnvironment CONSTANT)

    // The camera backends the media backend can choose between, e.g. V4L2 and PipeWire with
    // FFmpeg on Linux. Empty if it offers no choice.
    Q_PROPERTY(QStringList knownCameraBackends READ knownCameraBackends CONSTANT)
    // Empty if the media backend offers no choice, or the requested camera backend is unknown.
    Q_PROPERTY(QString cameraBackendName READ cameraBackendName CONSTANT)
    // The camera backend to use on the next launch. Empty means default.
    Q_PROPERTY(QString preferredCameraBackend READ preferredCameraBackend
        NOTIFY preferredCameraBackendChanged)
    // True if QT_CAMERA_BACKEND or --camera-backend was set, in which case the saved preference
    // is ignored.
    Q_PROPERTY(bool cameraBackendOverriddenByEnvironment
        READ cameraBackendOverriddenByEnvironment CONSTANT)

    // Applied on the next launch. Empty means default.
    Q_PROPERTY(QStringList availableGraphicsApis READ availableGraphicsApis CONSTANT)
    Q_PROPERTY(QString preferredGraphicsApi READ preferredGraphicsApi NOTIFY preferredGraphicsApiChanged)
    // True if QSG_RHI_BACKEND, QT_QUICK_BACKEND, QMLSCENE_DEVICE or --graphics-api is set.
    Q_PROPERTY(bool graphicsApiOverriddenByEnvironment READ graphicsApiOverriddenByEnvironment CONSTANT)

public:
    [[nodiscard]] QString mediaBackendName() const;
    [[nodiscard]] QStringList availableBackends() const;
    [[nodiscard]] QString preferredBackend() const;
    [[nodiscard]] bool backendOverriddenByEnvironment() const;

    // Persists the chosen backend for the next launch. An empty string clears the preference.
    Q_INVOKABLE void setPreferredBackend(const QString &backend);

    [[nodiscard]] static QStringList knownCameraBackends();
    [[nodiscard]] static QString cameraBackendName();
    [[nodiscard]] QString preferredCameraBackend() const;
    [[nodiscard]] bool cameraBackendOverriddenByEnvironment() const;

    // An empty string clears the preference.
    Q_INVOKABLE void setPreferredCameraBackend(const QString &backend);

    [[nodiscard]] QStringList availableGraphicsApis() const;
    [[nodiscard]] QString preferredGraphicsApi() const;
    [[nodiscard]] bool graphicsApiOverriddenByEnvironment() const;

    // An empty string clears the preference.
    Q_INVOKABLE void setPreferredGraphicsApi(const QString &api);

    // Takes a GraphicsInfo.api value.
    [[nodiscard]] Q_INVOKABLE QString graphicsApiName(int api) const;

    // Takes a QVideoFrameFormat::PixelFormat value, which is not exposed to QML.
    [[nodiscard]] Q_INVOKABLE QString pixelFormatName(int pixelFormat) const;

    // The members of the QCameraFormat that its public API does not expose, as strings: colorRange,
    // yuvMatrix, colorPrimaries and transferFunction.
    [[nodiscard]] Q_INVOKABLE QVariantMap cameraFormatDetails(const QCameraFormat &format) const;

    // Whether the formats are equal in every member of QCameraFormatPrivate, unlike
    // QCameraFormat::operator==, which ignores the members that its public API does not expose.
    [[nodiscard]] Q_INVOKABLE bool cameraFormatsIdentical(
        const QCameraFormat &a,
        const QCameraFormat &b) const;

    [[nodiscard]] static QStringList graphicsApiNames();
    [[nodiscard]] static QString graphicsApiDisplayName(int api);

    // Matching ignores case, and for graphics APIs also spaces, so that "d3d11" matches
    // "Direct3D 11".
    [[nodiscard]] static std::optional<QString> canonicalMediaBackend(const QString &input);
    [[nodiscard]] static std::optional<QString> canonicalGraphicsApi(const QString &input);

    // Requested on the command line. These take precedence over the environment variables and
    // the saved preferences.
    static void setRequestedMediaBackend(const QString &backend);
    static void setRequestedCameraBackend(const QString &backend);
    static void setRequestedGraphicsApi(const QString &api);
    [[nodiscard]] static std::optional<QString> requestedGraphicsApi();

    // Must be called from main() before the media integration is first used and before the first
    // window is created. Environment variables take precedence over the saved preferences.
    static void applyPreferredBackends();

    // Loads the media backend if a media or camera backend was requested on the command line,
    // and returns an error if it is not exactly the requested one, or the requested camera
    // backend is unavailable.
    [[nodiscard]] static std::optional<QString> verifyRequestedBackends();

signals:
    void preferredBackendChanged();
    void preferredCameraBackendChanged();
    void preferredGraphicsApiChanged();

private:
    static bool s_environmentOverrideActive;
    static bool s_cameraBackendOverriddenByEnvironment;
    static bool s_graphicsApiOverriddenByEnvironment;
    static std::optional<QString> s_requestedMediaBackend;
    static std::optional<QString> s_requestedCameraBackend;
    static std::optional<QString> s_requestedGraphicsApi;
};

#endif // QTMULTIMEDIAPRIVATEQMLHELPER_H
