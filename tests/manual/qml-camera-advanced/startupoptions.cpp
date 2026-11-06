// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

#include "startupoptions.h"

#include <QtCore/qregularexpression.h>
#include <QtCore/qstringlist.h>

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] QString normalizedPixelFormatName(QString name)
{
    name.remove(QChar::Space);
    return name.toLower();
}

[[nodiscard]] std::optional<QVideoFrameFormat::PixelFormat> parsePixelFormat(const QString &name)
{
    QString wanted = normalizedPixelFormatName(name);
    for (int i = 0; i < QVideoFrameFormat::NPixelFormats; ++i) {
        auto format = QVideoFrameFormat::PixelFormat(i);
        if (format == QVideoFrameFormat::Format_Invalid)
            continue;
        if (normalizedPixelFormatName(QVideoFrameFormat::pixelFormatToString(format)) == wanted)
            return format;
    }
    return std::nullopt;
}

// Frame rates are reported as floats, so "30" should also match a range ending at 29.97.
constexpr float frameRateTolerance = 0.5f;

[[nodiscard]] bool matches(
    const QCameraFormat &format,
    const StartupOptions::CameraFormatSpec &spec)
{
    if (format.resolution() != spec.resolution)
        return false;
    if (spec.pixelFormat && format.pixelFormat() != *spec.pixelFormat)
        return false;
    if (spec.frameRate
        && (*spec.frameRate < format.minFrameRate() - frameRateTolerance
            || *spec.frameRate > format.maxFrameRate() + frameRateTolerance)) {
        return false;
    }
    return true;
}

[[nodiscard]] QString describe(const QCameraFormat &format)
{
    QString frameRates = format.minFrameRate() == format.maxFrameRate()
        ? QString::number(format.maxFrameRate())
        : u"%1-%2"_s.arg(format.minFrameRate()).arg(format.maxFrameRate());
    return u"%1x%2@%3:%4"_s.arg(format.resolution().width())
        .arg(format.resolution().height())
        .arg(frameRates)
        .arg(QVideoFrameFormat::pixelFormatToString(format.pixelFormat()));
}

} // namespace

QString StartupOptions::s_camera;
QString StartupOptions::s_cameraFormat;
std::optional<StartupOptions::CameraFormatSpec> StartupOptions::s_cameraFormatSpec;
bool StartupOptions::s_record = false;
std::optional<std::chrono::milliseconds> StartupOptions::s_exitAfter;
bool StartupOptions::s_noGui = false;

std::optional<StartupOptions::CameraFormatSpec>
StartupOptions::parseCameraFormat(const QString &spec)
{
    static const QRegularExpression pattern{
        uR"(^(\d+)x(\d+)(?:@(\d+(?:\.\d+)?))?(?::(.+))?$)"_s,
        QRegularExpression::CaseInsensitiveOption,
    };
    QRegularExpressionMatch match = pattern.match(spec.trimmed());
    if (!match.hasMatch())
        return std::nullopt;

    CameraFormatSpec format;
    format.resolution = QSize{ match.captured(1).toInt(), match.captured(2).toInt() };
    if (format.resolution.isEmpty())
        return std::nullopt;
    if (match.hasCaptured(3))
        format.frameRate = match.captured(3).toFloat();
    if (match.hasCaptured(4)) {
        format.pixelFormat = parsePixelFormat(match.captured(4));
        if (!format.pixelFormat)
            return std::nullopt;
    }
    return format;
}

bool StartupOptions::selectsCamera() const
{
    return !s_camera.isEmpty() || s_cameraFormatSpec;
}

QString StartupOptions::camera() const
{
    return s_camera;
}

QString StartupOptions::cameraFormat() const
{
    return s_cameraFormat;
}

bool StartupOptions::record() const
{
    return s_record;
}

bool StartupOptions::hasExitAfter() const
{
    return s_exitAfter.has_value();
}

int StartupOptions::exitAfterMs() const
{
    return int(s_exitAfter.value_or(std::chrono::milliseconds{ 0 }).count());
}

bool StartupOptions::noGui() const
{
    return s_noGui;
}

void StartupOptions::setCamera(const QString &selector)
{
    s_camera = selector.trimmed();
}

void StartupOptions::setCameraFormat(const QString &spec, const CameraFormatSpec &format)
{
    s_cameraFormat = spec;
    s_cameraFormatSpec = format;
}

void StartupOptions::setRecord(bool record)
{
    s_record = record;
}

void StartupOptions::setExitAfter(std::chrono::milliseconds duration)
{
    s_exitAfter = duration;
}

void StartupOptions::setNoGui(bool noGui)
{
    s_noGui = noGui;
}

QVariant StartupOptions::findCamera(
    const QList<QCameraDevice> &devices,
    const QCameraDevice &defaultDevice) const
{
    QString selector = s_camera.isEmpty() ? u"default"_s : s_camera;
    if (selector.compare(u"default", Qt::CaseInsensitive) == 0) {
        if (defaultDevice.isNull())
            return {};
        return QVariant::fromValue(defaultDevice);
    }

    bool isIndex = false;
    int index = selector.toInt(&isIndex);
    if (isIndex) {
        if (index < 0 || index >= devices.size())
            return {};
        return QVariant::fromValue(devices.at(index));
    }

    for (const QCameraDevice &device : devices) {
        if (device.description().contains(selector, Qt::CaseInsensitive))
            return QVariant::fromValue(device);
    }
    return {};
}

QVariant StartupOptions::findCameraFormat(const QCameraDevice &device) const
{
    if (!s_cameraFormatSpec)
        return {};
    const QList<QCameraFormat> formats = device.videoFormats();
    for (const QCameraFormat &format : formats) {
        if (matches(format, *s_cameraFormatSpec))
            return QVariant::fromValue(format);
    }
    return {};
}

QString StartupOptions::describeCameras(const QList<QCameraDevice> &devices) const
{
    if (devices.isEmpty())
        return u"none"_s;
    QStringList descriptions;
    for (qsizetype i = 0; i < devices.size(); ++i)
        descriptions.append(u"%1: %2"_s.arg(i).arg(devices.at(i).description()));
    return descriptions.join(u", ");
}

QString StartupOptions::describeCameraFormats(const QCameraDevice &device) const
{
    QStringList descriptions;
    const QList<QCameraFormat> formats = device.videoFormats();
    for (const QCameraFormat &format : formats)
        descriptions.append(describe(format));
    descriptions.removeDuplicates();
    return descriptions.join(u", ");
}
