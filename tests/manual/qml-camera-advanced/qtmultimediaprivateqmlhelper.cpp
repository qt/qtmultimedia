// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

#include "qtmultimediaprivateqmlhelper.h"

#include <QtMultimedia/qvideoframeformat.h>
#include <QtMultimedia/private/qcameradevice_p.h>
#include <QtMultimedia/private/qplatformmediaintegration_p.h>
#include <QtCore/qsettings.h>
#include <QtQuick/qquickwindow.h>
#include <QtQuick/qsgrendererinterface.h>

#include <algorithm>
#include <array>

using namespace Qt::StringLiterals;

namespace {

QString colorRangeName(QVideoFrameFormat::ColorRange colorRange)
{
    switch (colorRange) {
    case QVideoFrameFormat::ColorRange::ColorRange_Video:
        return u"video"_s;
    case QVideoFrameFormat::ColorRange::ColorRange_Full:
        return u"full"_s;
    case QVideoFrameFormat::ColorRange::ColorRange_Unknown:
        break;
    }
    return u"unknown"_s;
}

QString yuvMatrixName(QCameraFormatPrivate::YuvMatrix yuvMatrix)
{
    switch (yuvMatrix) {
    case QCameraFormatPrivate::YuvMatrix::Bt601:
        return u"BT.601"_s;
    case QCameraFormatPrivate::YuvMatrix::Bt709:
        return u"BT.709"_s;
    case QCameraFormatPrivate::YuvMatrix::Bt2020:
        return u"BT.2020"_s;
    case QCameraFormatPrivate::YuvMatrix::Other:
        return u"other"_s;
    case QCameraFormatPrivate::YuvMatrix::Unknown:
        break;
    }
    return u"unknown"_s;
}

QString colorPrimariesName(QCameraFormatPrivate::ColorPrimaries colorPrimaries)
{
    switch (colorPrimaries) {
    case QCameraFormatPrivate::ColorPrimaries::Bt709:
        return u"BT.709"_s;
    case QCameraFormatPrivate::ColorPrimaries::Bt601:
        return u"BT.601"_s;
    case QCameraFormatPrivate::ColorPrimaries::Bt2020:
        return u"BT.2020"_s;
    case QCameraFormatPrivate::ColorPrimaries::DisplayP3:
        return u"Display P3"_s;
    case QCameraFormatPrivate::ColorPrimaries::Other:
        return u"other"_s;
    case QCameraFormatPrivate::ColorPrimaries::Unknown:
        break;
    }
    return u"unknown"_s;
}

QString transferFunctionName(QCameraFormatPrivate::TransferFunction transferFunction)
{
    switch (transferFunction) {
    case QCameraFormatPrivate::TransferFunction::Srgb:
        return u"sRGB"_s;
    case QCameraFormatPrivate::TransferFunction::Bt709:
        return u"BT.709"_s;
    case QCameraFormatPrivate::TransferFunction::Smpte240m:
        return u"SMPTE 240M"_s;
    case QCameraFormatPrivate::TransferFunction::Hlg:
        return u"HLG"_s;
    case QCameraFormatPrivate::TransferFunction::Pq:
        return u"PQ"_s;
    case QCameraFormatPrivate::TransferFunction::AppleLog:
        return u"Apple Log"_s;
    case QCameraFormatPrivate::TransferFunction::Linear:
        return u"linear"_s;
    case QCameraFormatPrivate::TransferFunction::Other:
        return u"other"_s;
    case QCameraFormatPrivate::TransferFunction::Unknown:
        break;
    }
    return u"unknown"_s;
}

[[nodiscard]] QString preferredBackendKey()
{
    return u"preferredMediaBackend"_s;
}

[[nodiscard]] QString savedPreferredBackend()
{
    QSettings settings;
    return settings.value(preferredBackendKey()).toString();
}

[[nodiscard]] QString preferredCameraBackendKey()
{
    return u"preferredCameraBackend"_s;
}

[[nodiscard]] QString savedPreferredCameraBackend()
{
    QSettings settings;
    return settings.value(preferredCameraBackendKey()).toString();
}

[[nodiscard]] QString preferredGraphicsApiKey()
{
    return u"preferredGraphicsApi"_s;
}

[[nodiscard]] QString savedPreferredGraphicsApi()
{
    QSettings settings;
    return settings.value(preferredGraphicsApiKey()).toString();
}

struct GraphicsApiEntry
{
    QSGRendererInterface::GraphicsApi api;
    const char16_t *name;
};

constexpr std::array graphicsApis = {
    GraphicsApiEntry{ QSGRendererInterface::GraphicsApi::Software, u"Software" },
    GraphicsApiEntry{ QSGRendererInterface::GraphicsApi::OpenGL, u"OpenGL" },
    GraphicsApiEntry{ QSGRendererInterface::GraphicsApi::Vulkan, u"Vulkan" },
    GraphicsApiEntry{ QSGRendererInterface::GraphicsApi::Metal, u"Metal" },
    GraphicsApiEntry{ QSGRendererInterface::GraphicsApi::Direct3D11, u"Direct3D 11" },
    GraphicsApiEntry{ QSGRendererInterface::GraphicsApi::Direct3D12, u"Direct3D 12" },
};

// Can still fail at runtime, e.g. if the driver lacks support.
[[nodiscard]] bool graphicsApiAvailable(QSGRendererInterface::GraphicsApi api)
{
    switch (api) {
    case QSGRendererInterface::GraphicsApi::Software:
        return true;
    case QSGRendererInterface::GraphicsApi::OpenGL:
        return QT_CONFIG(opengl);
    case QSGRendererInterface::GraphicsApi::Vulkan:
        return QT_CONFIG(vulkan);
    case QSGRendererInterface::GraphicsApi::Metal:
        return QT_CONFIG(metal);
    case QSGRendererInterface::GraphicsApi::Direct3D11:
    case QSGRendererInterface::GraphicsApi::Direct3D12:
#ifdef Q_OS_WIN
        return true;
#else
        return false;
#endif
    default:
        return false;
    }
}

[[nodiscard]] QString normalizedGraphicsApiName(QString name)
{
    name.remove(QChar::Space);
    return name.toLower();
}

} // anonymous namespace

bool QtMultimediaPrivateQmlHelper::s_environmentOverrideActive = false;
bool QtMultimediaPrivateQmlHelper::s_cameraBackendOverriddenByEnvironment = false;
bool QtMultimediaPrivateQmlHelper::s_graphicsApiOverriddenByEnvironment = false;
std::optional<QString> QtMultimediaPrivateQmlHelper::s_requestedMediaBackend;
std::optional<QString> QtMultimediaPrivateQmlHelper::s_requestedCameraBackend;
std::optional<QString> QtMultimediaPrivateQmlHelper::s_requestedGraphicsApi;

QString QtMultimediaPrivateQmlHelper::mediaBackendName() const
{
    return QString(QPlatformMediaIntegration::instance()->name());
}

QStringList QtMultimediaPrivateQmlHelper::availableBackends() const
{
    return QPlatformMediaIntegration::availableBackends();
}

QString QtMultimediaPrivateQmlHelper::preferredBackend() const
{
    return savedPreferredBackend();
}

bool QtMultimediaPrivateQmlHelper::backendOverriddenByEnvironment() const
{
    return s_environmentOverrideActive;
}

void QtMultimediaPrivateQmlHelper::setPreferredBackend(const QString &backend)
{
    QSettings settings;
    settings.setValue(preferredBackendKey(), backend);
    emit preferredBackendChanged();
}

QStringList QtMultimediaPrivateQmlHelper::knownCameraBackends()
{
    QStringList names;
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    for (const QByteArray &backend : QPlatformMediaIntegration::instance()->knownCameraBackends())
        names.append(QString::fromLatin1(backend));
#endif
    return names;
}

QString QtMultimediaPrivateQmlHelper::cameraBackendName()
{
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    return QString::fromLatin1(QPlatformMediaIntegration::instance()->cameraBackend());
#else
    return {};
#endif
}

QString QtMultimediaPrivateQmlHelper::preferredCameraBackend() const
{
    return savedPreferredCameraBackend();
}

bool QtMultimediaPrivateQmlHelper::cameraBackendOverriddenByEnvironment() const
{
    return s_cameraBackendOverriddenByEnvironment;
}

void QtMultimediaPrivateQmlHelper::setPreferredCameraBackend(const QString &backend)
{
    QSettings settings;
    settings.setValue(preferredCameraBackendKey(), backend);
    emit preferredCameraBackendChanged();
}

QStringList QtMultimediaPrivateQmlHelper::availableGraphicsApis() const
{
    return graphicsApiNames();
}

QStringList QtMultimediaPrivateQmlHelper::graphicsApiNames()
{
    QStringList names;
    for (const GraphicsApiEntry &entry : graphicsApis) {
        if (graphicsApiAvailable(entry.api))
            names.append(QString(entry.name));
    }
    return names;
}

QString QtMultimediaPrivateQmlHelper::preferredGraphicsApi() const
{
    return savedPreferredGraphicsApi();
}

bool QtMultimediaPrivateQmlHelper::graphicsApiOverriddenByEnvironment() const
{
    return s_graphicsApiOverriddenByEnvironment;
}

void QtMultimediaPrivateQmlHelper::setPreferredGraphicsApi(const QString &api)
{
    QSettings settings;
    settings.setValue(preferredGraphicsApiKey(), api);
    emit preferredGraphicsApiChanged();
}

QString QtMultimediaPrivateQmlHelper::graphicsApiName(int api) const
{
    return graphicsApiDisplayName(api);
}

QString QtMultimediaPrivateQmlHelper::pixelFormatName(int pixelFormat) const
{
    QString name = QVideoFrameFormat::pixelFormatToString(
        QVideoFrameFormat::PixelFormat(pixelFormat));
    if (name.isEmpty())
        return u"Unrecognized pixel format (%1)"_s.arg(pixelFormat);
    return name;
}

QVariantMap QtMultimediaPrivateQmlHelper::cameraFormatDetails(const QCameraFormat &format) const
{
    const QCameraFormatPrivate *formatPrivate = QCameraFormatPrivate::handle(format);
    if (!formatPrivate)
        return {};

    return {
        { u"colorRange"_s, colorRangeName(formatPrivate->colorRange) },
        { u"yuvMatrix"_s, yuvMatrixName(formatPrivate->yuvMatrix) },
        { u"colorPrimaries"_s, colorPrimariesName(formatPrivate->colorPrimaries) },
        { u"transferFunction"_s, transferFunctionName(formatPrivate->transferFunction) },
    };
}

bool QtMultimediaPrivateQmlHelper::cameraFormatsIdentical(
    const QCameraFormat &a,
    const QCameraFormat &b) const
{
    const QCameraFormatPrivate *aPrivate = QCameraFormatPrivate::handle(a);
    const QCameraFormatPrivate *bPrivate = QCameraFormatPrivate::handle(b);
    if (!aPrivate || !bPrivate)
        return aPrivate == bPrivate;
    return QCameraFormatPrivate::isIdentical(*aPrivate, *bPrivate);
}

QString QtMultimediaPrivateQmlHelper::graphicsApiDisplayName(int api)
{
    const auto it = std::find_if(
        graphicsApis.begin(),
        graphicsApis.end(),
        [api](const GraphicsApiEntry &entry) {
            return entry.api == api;
        });
    if (it == graphicsApis.end())
        return u"Unknown"_s;
    return QString(it->name);
}

std::optional<QString> QtMultimediaPrivateQmlHelper::canonicalMediaBackend(const QString &input)
{
    const QStringList backends = QPlatformMediaIntegration::availableBackends();
    for (const QString &backend : backends) {
        if (backend.compare(input.trimmed(), Qt::CaseInsensitive) == 0)
            return backend;
    }
    return std::nullopt;
}

std::optional<QString> QtMultimediaPrivateQmlHelper::canonicalGraphicsApi(const QString &input)
{
    QString wanted = normalizedGraphicsApiName(input);
    for (const GraphicsApiEntry &entry : graphicsApis) {
        if (!graphicsApiAvailable(entry.api))
            continue;
        QString name = QString(entry.name);
        QString shortName = normalizedGraphicsApiName(name);
        shortName.replace(u"direct3d"_s, u"d3d"_s);
        if (wanted == normalizedGraphicsApiName(name) || wanted == shortName)
            return name;
    }
    return std::nullopt;
}

void QtMultimediaPrivateQmlHelper::setRequestedMediaBackend(const QString &backend)
{
    s_requestedMediaBackend = backend;
}

void QtMultimediaPrivateQmlHelper::setRequestedCameraBackend(const QString &backend)
{
    s_requestedCameraBackend = backend;
}

void QtMultimediaPrivateQmlHelper::setRequestedGraphicsApi(const QString &api)
{
    s_requestedGraphicsApi = api;
}

std::optional<QString> QtMultimediaPrivateQmlHelper::requestedGraphicsApi()
{
    return s_requestedGraphicsApi;
}

void QtMultimediaPrivateQmlHelper::applyPreferredBackends()
{
    s_environmentOverrideActive =
        s_requestedMediaBackend || qEnvironmentVariableIsSet("QT_MEDIA_BACKEND");
    if (s_requestedMediaBackend) {
        QPlatformMediaIntegration::setBackend(*s_requestedMediaBackend);
    } else if (!s_environmentOverrideActive) {
        const QString saved = savedPreferredBackend();
        if (!saved.isEmpty())
            QPlatformMediaIntegration::setBackend(saved);
    }

    s_cameraBackendOverriddenByEnvironment =
        s_requestedCameraBackend || !qEnvironmentVariableIsEmpty("QT_CAMERA_BACKEND");
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    if (s_requestedCameraBackend) {
        QPlatformMediaIntegration::setCameraBackend(s_requestedCameraBackend->toLatin1());
    } else if (!s_cameraBackendOverriddenByEnvironment) {
        const QString saved = savedPreferredCameraBackend();
        if (!saved.isEmpty())
            QPlatformMediaIntegration::setCameraBackend(saved.toLatin1());
    }
#endif

    s_graphicsApiOverriddenByEnvironment = s_requestedGraphicsApi
        || qEnvironmentVariableIsSet("QSG_RHI_BACKEND")
        || qEnvironmentVariableIsSet("QT_QUICK_BACKEND")
        || qEnvironmentVariableIsSet("QMLSCENE_DEVICE");
    if (s_requestedGraphicsApi || !s_graphicsApiOverriddenByEnvironment) {
        const QString name = s_requestedGraphicsApi.value_or(savedPreferredGraphicsApi());
        const auto it = std::find_if(
            graphicsApis.begin(),
            graphicsApis.end(),
            [&name](const GraphicsApiEntry &entry) {
                return name == QStringView(entry.name);
            });
        if (it != graphicsApis.end() && graphicsApiAvailable(it->api))
            QQuickWindow::setGraphicsApi(it->api);
    }
}

std::optional<QString> QtMultimediaPrivateQmlHelper::verifyRequestedBackends()
{
    if (!s_requestedMediaBackend && !s_requestedCameraBackend)
        return std::nullopt;

    QPlatformMediaIntegration *integration = QPlatformMediaIntegration::instance();
    QString mediaBackend = QString(integration->name());
    if (s_requestedMediaBackend
        && mediaBackend.compare(*s_requestedMediaBackend, Qt::CaseInsensitive) != 0) {
        return u"Requested media backend \"%1\" but got \"%2\"."_s.arg(
            *s_requestedMediaBackend,
            mediaBackend);
    }

    if (s_requestedCameraBackend) {
        const QStringList known = knownCameraBackends();
        if (known.isEmpty()) {
            return u"The media backend \"%1\" offers no choice of camera backend."_s.arg(
                mediaBackend);
        }
        if (!known.contains(*s_requestedCameraBackend, Qt::CaseInsensitive)) {
            return u"Unknown camera backend \"%1\". Known: %2."_s.arg(
                *s_requestedCameraBackend,
                known.join(u", "));
        }
        if (cameraBackendName().compare(*s_requestedCameraBackend, Qt::CaseInsensitive) != 0
            || !integration->videoDevices()) {
            return u"Camera backend \"%1\" is not available on this system."_s.arg(
                *s_requestedCameraBackend);
        }
    }
    return std::nullopt;
}
