// Copyright (C) 2021 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#include <QtFFmpegMediaPluginImpl/private/qffmpegmediaintegration_p.h>

#include <QtFFmpegMediaPluginImpl/private/qffmpegaudiodecoder_p.h>
#include <QtFFmpegMediaPluginImpl/private/qffmpegaudioinput_p.h>
#include <QtFFmpegMediaPluginImpl/private/qffmpegconverter_p.h>
#include <QtFFmpegMediaPluginImpl/private/qffmpeghwaccel_p.h>
#include <QtFFmpegMediaPluginImpl/private/qffmpegimagecapture_p.h>
#include <QtFFmpegMediaPluginImpl/private/qffmpegmediacapturesession_p.h>
#include <QtFFmpegMediaPluginImpl/private/qffmpegmediaformatinfo_p.h>
#include <QtFFmpegMediaPluginImpl/private/qffmpegmediaplayer_p.h>
#include <QtFFmpegMediaPluginImpl/private/qffmpegmediarecorder_p.h>
#include <QtFFmpegMediaPluginImpl/private/qffmpegresampler_p.h>
#include <QtFFmpegMediaPluginImpl/private/qgrabwindowsurfacecapture_p.h>

#include <QtMultimedia/private/qplatformmediaplugin_p.h>
#include <QtMultimedia/qcameradevice.h>

#ifdef Q_OS_DARWIN
#include <QtFFmpegMediaPluginImpl/private/qffmpegdarwinintegrationfactory_p.h>
#include <QtMultimedia/private/qdarwinintegrationfactory_p.h>
#endif

#ifdef Q_OS_WINDOWS
#  include <QtMultimedia/private/qwindowsmediafoundation_p.h>
#  include <QtMultimedia/private/qwindowsresampler_p.h>
#  include <QtMultimedia/private/qwindowsvideodevices_p.h>
#  include "qwindowscamera_p.h"
#  include "qffmpegscreencapture_dxgi_p.h"
#  include "qwincapturablewindows_p.h"
#  include "qgdiwindowcapture_p.h"
#endif

#ifdef Q_OS_LINUX
#  include <QtMultimedia/private/qplatformlibcameraintegration_p.h>
#endif

#ifdef Q_OS_ANDROID
#include <QtFFmpegMediaPluginImpl/private/qandroidcamera_p.h>
#include <QtFFmpegMediaPluginImpl/private/qandroidimagecapture_p.h>
#include <QtFFmpegMediaPluginImpl/private/qandroidscreencapture_p.h>
#include <QtFFmpegMediaPluginImpl/private/qandroidvideodevices_p.h>
#include <jni.h>
extern "C" {
#  include <libavutil/log.h>
#  include <libavcodec/jni.h>
}
#endif

#if QT_CONFIG(linux_v4l)
#  include <QtMultimedia/private/qv4l2camera_p.h>
#  include <QtMultimedia/private/qv4l2cameradevices_p.h>
#endif

#if QT_CONFIG(cpp_winrt)
#include "qffmpegwindowcapture_uwp_p.h"
#endif

#if QT_CONFIG(xlib)
#include "qx11surfacecapture_p.h"
#include "qx11capturablewindows_p.h"
#endif

#if QT_CONFIG(pipewire_screencapture)
#  include <QtMultimedia/private/qpipewire_screencapture_p.h>
#endif

#if QT_CONFIG(pipewire)
#  include <QtMultimedia/private/qpipewire_camera_p.h>
#  include <QtMultimedia/private/qpipewire_cameradevices_p.h>
#endif

#if QT_CONFIG(eglfs)
#include "qeglfsscreencapture_p.h"
#endif

#include <QtCore/qloggingcategory.h>

QT_BEGIN_NAMESPACE

Q_STATIC_LOGGING_CATEGORY(qLcFFmpeg, "qt.multimedia.ffmpeg");

using namespace Qt::Literals;

bool thread_local FFmpegLogsEnabledInThread = true;

namespace {

bool UseCustomFFmpegLogger = false;

void qffmpegLogCallback(void *ptr, int level, const char *fmt, va_list vl)
{
    if (!FFmpegLogsEnabledInThread)
        return;

    if (!UseCustomFFmpegLogger)
        return av_log_default_callback(ptr, level, fmt, vl);

    // filter logs above the chosen level and AV_LOG_QUIET (negative level)
    if (level < 0 || level > av_log_get_level())
        return;

    QString message = QStringLiteral("FFmpeg log: %1").arg(QString::vasprintf(fmt, vl));
    if (message.endsWith(u"\n"))
        message.removeLast();

    if (level == AV_LOG_DEBUG || level == AV_LOG_TRACE)
        qDebug() << message;
    else if (level == AV_LOG_VERBOSE || level == AV_LOG_INFO)
        qInfo() << message;
    else if (level == AV_LOG_WARNING)
        qWarning() << message;
    else if (level == AV_LOG_ERROR || level == AV_LOG_FATAL || level == AV_LOG_PANIC)
        qCritical() << message;
}

void setupFFmpegLogger()
{
    if (qEnvironmentVariableIsSet("QT_FFMPEG_DEBUG")) {
        av_log_set_level(AV_LOG_DEBUG);
        UseCustomFFmpegLogger = true;
    }

    av_log_set_callback(&qffmpegLogCallback);
}

QPlatformSurfaceCapture *createScreenCaptureByBackend(const QString &backend)
{
    if (backend == u"grabwindow")
        return new QGrabWindowSurfaceCapture(QPlatformSurfaceCapture::ScreenSource{});

#if QT_CONFIG(eglfs)
    if (backend == u"eglfs")
        return new QEglfsScreenCapture;
#endif

#if QT_CONFIG(pipewire_screencapture)
    if (backend == u"pipewire") {
        if (auto capture = QtPipeWire::QPipeWireCapture::create())
            return capture.release();
    }
#endif

#if QT_CONFIG(xlib)
    if (backend == u"x11")
        return new QX11SurfaceCapture(QPlatformSurfaceCapture::ScreenSource{});
#elif defined(Q_OS_WINDOWS)
    if (backend == u"dxgi")
        return new QFFmpegScreenCaptureDxgi;
#elif defined(Q_OS_MACOS)
    if (backend == u"avf")
        return QFFmpeg::makeQSckScreenCapture().release();
#endif
    return nullptr;
}

QPlatformSurfaceCapture *createWindowCaptureByBackend(const QString &backend)
{
    if (backend == u"grabwindow")
        return new QGrabWindowSurfaceCapture(QPlatformSurfaceCapture::WindowSource{});

#if QT_CONFIG(xlib)
    if (backend == u"x11")
        return new QX11SurfaceCapture(QPlatformSurfaceCapture::WindowSource{});
#elif defined(Q_OS_WINDOWS)
    if (backend == u"gdi")
        return new QGdiWindowCapture;
#if QT_CONFIG(cpp_winrt)
    if (backend == u"uwp")
        return new QFFmpegWindowCaptureUwp;
#endif
#elif defined(Q_OS_MACOS)
    if (backend == u"cg")
        return QFFmpeg::makeQSckWindowCapture().release();
#endif
    return nullptr;
}

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
using CameraBackend = QFFmpegMediaIntegration::CameraBackend;

std::optional<CameraBackend> parseCameraBackend(const QByteArray &name)
{
    if (name == "v4l2"_ba)
        return CameraBackend::V4L2;
    if (name == "libcamera"_ba)
        return CameraBackend::Libcamera;
#  if QT_CONFIG(pipewire)
    if (name == "pipewire"_ba)
        return CameraBackend::PipeWire;
#  endif
    return std::nullopt;
}

std::optional<CameraBackend> readPreferredCameraBackend()
{
    if (const std::optional<QByteArray> requested =
            QPlatformMediaIntegration::requestedCameraBackend()) {
        if (const std::optional<CameraBackend> backend = parseCameraBackend(*requested))
            return backend;
        qWarning() << "Unknown camera backend:" << *requested << "... No camera backend is used.";
        return CameraBackend::None;
    }

    const QByteArray requested = qgetenv("QT_CAMERA_BACKEND").toLower();
    if (requested.isEmpty())
        return std::nullopt;
    if (const std::optional<CameraBackend> backend = parseCameraBackend(requested))
        return backend;
    qWarning() << "Unknown QT_CAMERA_BACKEND:" << requested << "... Using default.";
    return std::nullopt;
}

CameraBackend resolveCameraBackend(std::optional<CameraBackend> preferred)
{
    if (preferred == CameraBackend::None)
        return CameraBackend::None;
#  if QT_CONFIG(pipewire)
    if (preferred == CameraBackend::PipeWire) {
        if (QtPipeWire::QCameraDevices::isSupported())
            return CameraBackend::PipeWire;
        qWarning() << "Camera backend pipewire requested but PipeWire is not supported on this "
                      "system.";
    }
#  endif
    if (preferred == CameraBackend::Libcamera) {
        if (QLibCamera::libCameraIntegration())
            return CameraBackend::Libcamera;
        qWarning() << "Camera backend libcamera requested but libcamera is not supported on this "
                      "system.";
    }
    return CameraBackend::V4L2;
}
#endif

} // namespace

QFFmpegMediaIntegration::QFFmpegMediaIntegration()
    : QPlatformMediaIntegration(QLatin1String("ffmpeg"))
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    , m_preferredCameraBackend(readPreferredCameraBackend())
#endif
{
    setupFFmpegLogger();

    qCInfo(qLcFFmpeg) << "Using Qt multimedia with FFmpeg version" << av_version_info()
                      << avutil_license();

    qCDebug(qLcFFmpeg) << "Available HW decoding frameworks:";
    for (auto type : QFFmpeg::HWAccel::decodingDeviceTypes())
        qCDebug(qLcFFmpeg) << "    " << type;

    qCDebug(qLcFFmpeg) << "Available HW encoding frameworks:";
    for (auto type : QFFmpeg::HWAccel::encodingDeviceTypes())
        qCDebug(qLcFFmpeg) << "    " << type;
}

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
QFFmpegMediaIntegration::CameraBackend QFFmpegMediaIntegration::selectedCameraBackend() const
{
    std::call_once(m_cameraBackendSelected, [this] {
        m_cameraBackend = resolveCameraBackend(m_preferredCameraBackend);
    });
    return m_cameraBackend;
}

QSpan<const QByteArray> QFFmpegMediaIntegration::knownCameraBackends() const
{
    static const QByteArray backends[] = {
        "v4l2"_ba,
        "libcamera"_ba,
#  if QT_CONFIG(pipewire)
        "pipewire"_ba,
#  endif
    };
    return backends;
}

QByteArray QFFmpegMediaIntegration::cameraBackend() const
{
    switch (selectedCameraBackend()) {
    case CameraBackend::V4L2:
        return "v4l2"_ba;
    case CameraBackend::PipeWire:
        return "pipewire"_ba;
    case CameraBackend::Libcamera:
        return "libcamera"_ba;
    case CameraBackend::None:
        return {};
    }
    return {};
}
#endif

q23::expected<QPlatformAudioDecoder *, QString>
QFFmpegMediaIntegration::createAudioDecoder(QAudioDecoder *decoder)
{
    return new QFFmpegAudioDecoder(decoder);
}

q23::expected<std::unique_ptr<QPlatformAudioResampler>, QString>
QFFmpegMediaIntegration::createAudioResampler(const QAudioFormat &inputFormat,
                                              const QAudioFormat &outputFormat)
{
    auto ffmpegResampler = QFFmpegResampler::createFromInputFormat(inputFormat, outputFormat);
    if (ffmpegResampler)
        return ffmpegResampler;

#ifdef Q_OS_WINDOWS
    auto windowsResampler = std::make_unique<QWindowsResampler>();
    if (windowsResampler->setup(inputFormat, outputFormat))
        return windowsResampler;
#endif

    return q23::unexpected{ notAvailable };
}

q23::expected<QPlatformMediaCaptureSession *, QString>
QFFmpegMediaIntegration::createCaptureSession()
{
    return new QFFmpegMediaCaptureSession();
}

q23::expected<QPlatformMediaPlayer *, QString>
QFFmpegMediaIntegration::createPlayer(QMediaPlayer *player)
{
    return new QFFmpegMediaPlayer(player);
}

q23::expected<QPlatformCamera *, QString> QFFmpegMediaIntegration::createCamera(QCamera *camera)
{
    Q_ASSERT(camera);

#ifdef Q_OS_DARWIN
    return QFFmpeg::makeQAvfCamera(*camera).release();
#elif defined(Q_OS_ANDROID)
    return new QFFmpeg::QAndroidCamera(camera);
#elif defined(Q_OS_WINDOWS)
    return new QFFmpeg::QWindowsCamera(camera);
#elif defined(Q_OS_LINUX)
    switch (selectedCameraBackend()) {
#  if QT_CONFIG(pipewire)
    case CameraBackend::PipeWire:
        return new QtPipeWire::QPipeWireCamera(camera);
#  endif
    case CameraBackend::V4L2:
        return new QtV4L2::QV4L2Camera(camera);
    case CameraBackend::Libcamera:
        return QLibCamera::libCameraIntegration()->createCamera(camera);
    default:
        return q23::unexpected{ notAvailable };
    }
#else
    Q_UNUSED(camera);
    return q23::unexpected{ notAvailable };
#endif
}

QPlatformSurfaceCapture *QFFmpegMediaIntegration::createScreenCapture(QScreenCapture *)
{
    static const QString screenCaptureBackend =
            QString::fromLocal8Bit(qgetenv("QT_SCREEN_CAPTURE_BACKEND")).toLower();

    if (!screenCaptureBackend.isEmpty()) {
        if (auto screenCapture = createScreenCaptureByBackend(screenCaptureBackend))
            return screenCapture;

        qWarning() << "Not supported QT_SCREEN_CAPTURE_BACKEND:" << screenCaptureBackend;
    }

#if QT_CONFIG(xlib)
    if (QX11SurfaceCapture::isSupported())
        return new QX11SurfaceCapture(QPlatformSurfaceCapture::ScreenSource{});
#endif

#if QT_CONFIG(pipewire_screencapture)
    if (auto capture = QtPipeWire::QPipeWireCapture::create())
        return capture.release();
#endif

#if QT_CONFIG(eglfs)
    if (QEglfsScreenCapture::isSupported())
        return new QEglfsScreenCapture;
#endif

#if defined(Q_OS_WINDOWS)
    return new QFFmpegScreenCaptureDxgi;
#elif defined(Q_OS_MACOS) // TODO: probably use it for iOS as well
    return QFFmpeg::makeQSckScreenCapture().release();
#elif defined(Q_OS_ANDROID)
    return new QAndroidScreenCapture;
#else
    return new QGrabWindowSurfaceCapture(QPlatformSurfaceCapture::ScreenSource{});
#endif
}

QPlatformSurfaceCapture *QFFmpegMediaIntegration::createWindowCapture(QWindowCapture *)
{
    static const QString windowCaptureBackend =
            QString::fromLocal8Bit(qgetenv("QT_WINDOW_CAPTURE_BACKEND")).toLower();

    if (!windowCaptureBackend.isEmpty()) {
        if (auto windowCapture = createWindowCaptureByBackend(windowCaptureBackend))
            return windowCapture;

        qWarning() << "Not supported QT_WINDOW_CAPTURE_BACKEND:" << windowCaptureBackend;
    }

#if QT_CONFIG(xlib)
    if (QX11SurfaceCapture::isSupported())
        return new QX11SurfaceCapture(QPlatformSurfaceCapture::WindowSource{});
#endif

#if defined(Q_OS_WINDOWS)
#  if QT_CONFIG(cpp_winrt)
    if (QFFmpegWindowCaptureUwp::isSupported())
        return new QFFmpegWindowCaptureUwp;
#  endif

    return new QGdiWindowCapture;
#elif defined(Q_OS_MACOS)
    return QFFmpeg::makeQSckWindowCapture().release();
#else
    return new QGrabWindowSurfaceCapture(QPlatformSurfaceCapture::WindowSource{});
#endif
}

q23::expected<QPlatformMediaRecorder *, QString>
QFFmpegMediaIntegration::createRecorder(QMediaRecorder *recorder)
{
    return new QFFmpegMediaRecorder(recorder);
}

q23::expected<QPlatformImageCapture *, QString>
QFFmpegMediaIntegration::createImageCapture(QImageCapture *imageCapture)
{
    Q_ASSERT(imageCapture);
#if defined(Q_OS_ANDROID)
    return new QFFmpeg::QAndroidImageCapture(imageCapture);
#elif defined(Q_OS_DARWIN)
    return QFFmpeg::makeQAvfImageCapture(*imageCapture).release();
#else
    return new QFFmpegImageCapture(imageCapture);
#endif
}

q23::expected<QPlatformVideoSink *, QString>
QFFmpegMediaIntegration::createVideoSink(QVideoSink *sink)
{
    return new QPlatformVideoSink(sink);
}

q23::expected<QPlatformAudioInput *, QString>
QFFmpegMediaIntegration::createAudioInput(QAudioInput *input)
{
    return new QFFmpegAudioInput(input);
}

QVideoFrame QFFmpegMediaIntegration::convertVideoFrame(QVideoFrame &srcFrame,
                                                       const QVideoFrameFormat &destFormat)
{
    return convertFrame(srcFrame, destFormat);
}

QPlatformMediaFormatInfo *QFFmpegMediaIntegration::createFormatInfo()
{
    return new QFFmpegMediaFormatInfo;
}

QPlatformVideoDevices *QFFmpegMediaIntegration::createVideoDevices()
{
#if defined(Q_OS_ANDROID)
    return new QFFmpeg::QAndroidVideoDevices(this);
#elif defined Q_OS_DARWIN
    return makeQAvfVideoDevices(
        *this,
        &QFFmpeg::isCVFormatSupported).release();
#elif defined(Q_OS_WINDOWS)
    if (!QWindowsMediaFoundation::instance())
        return nullptr;
    return new QWindowsVideoDevices(this);
#elif defined(Q_OS_LINUX)
    switch (selectedCameraBackend()) {
#  if QT_CONFIG(pipewire)
    case CameraBackend::PipeWire:
        return new QtPipeWire::QCameraDevices(this);
#  endif
    case CameraBackend::V4L2:
        return new QtV4L2::QV4L2CameraDevices(this);
    case CameraBackend::Libcamera:
        return QLibCamera::libCameraIntegration()->createVideoDevices(this);
    default:
        return nullptr;
    }
#else
    return nullptr;
#endif
}

QPlatformCapturableWindows *QFFmpegMediaIntegration::createCapturableWindows()
{
#if QT_CONFIG(xlib)
    if (QX11SurfaceCapture::isSupported())
        return new QX11CapturableWindows;
#elif defined Q_OS_MACOS
    return QFFmpeg::makeQSckCapturableWindows().release();
#elif defined(Q_OS_WINDOWS)
    return new QWinCapturableWindows;
#endif
    return nullptr;
}

QT_END_NAMESPACE

#ifdef Q_OS_ANDROID

extern "C" Q_DECL_EXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void * /*reserved*/)
{
    static bool initialized = false;
    if (initialized)
        return JNI_VERSION_1_6;
    initialized = true;

    void *environment;
    if (vm->GetEnv(&environment, JNI_VERSION_1_6))
        return JNI_ERR;

    // setting our javavm into ffmpeg.
    if (av_jni_set_java_vm(vm, nullptr))
        return JNI_ERR;

    if (!QFFmpeg::QAndroidCamera::registerNativeMethods()
        || !QAndroidScreenCapture::registerNativeMethods()
        || !QFFmpeg::QAndroidVideoDevices::registerNativeMethods()) {
        return JNI_ERR;
    }

    return JNI_VERSION_1_6;
}
#endif
