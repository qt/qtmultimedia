// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

#include "qmlmediaplayeradvancedhelper.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdebug.h>
#include <QtCore/qelapsedtimer.h>
#include <QtCore/qfile.h>
#include <QtCore/qjsonarray.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qmutex.h>
#include <QtCore/qsavefile.h>
#include <QtCore/qsettings.h>
#include <QtCore/qthread.h>
#include <QtCore/qtimer.h>

#include <QtMultimedia/qvideoframe.h>
#include <QtMultimedia/private/qplatformmediaintegration_p.h>

#include <QtQuick/qquickwindow.h>
#include <QtQuick/qsgrendererinterface.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <limits>
#include <optional>

using namespace Qt::StringLiterals;

namespace {

const QString mediaBackendKey = u"preferredMediaBackend"_s;
const QString graphicsApiKey = u"preferredGraphicsApi"_s;
// Initialized before main(), so that times are measured from process start.
const QElapsedTimer sinceProcessStart = []() {
    QElapsedTimer timer;
    timer.start();
    return timer;
}();

// Frames arrive on a backend thread, while the statistics are printed from the main thread.
struct VideoFrameStats
{
    QMutex mutex;
    std::optional<std::chrono::nanoseconds> firstFrameTime;
    std::chrono::nanoseconds lastFrameTime{};
    qint64 frames = 0;
    qint64 skippedFrames = 0;
    qint64 discontinuities = 0;
    std::chrono::microseconds mediaTime{};
    std::optional<std::chrono::microseconds> frameInterval;
    std::optional<std::chrono::microseconds> previousStartTime;
    QVideoFrameFormat firstFormat;
};

[[nodiscard]] VideoFrameStats &videoFrameStats()
{
    static VideoFrameStats stats;
    return stats;
}

[[nodiscard]] std::optional<std::chrono::microseconds> frameTime(qint64 microseconds)
{
    if (microseconds < 0)
        return std::nullopt;
    return std::chrono::microseconds(microseconds);
}

void addVideoFrame(const QVideoFrame &frame)
{
    using namespace std::chrono;
    using namespace std::chrono_literals;

    if (!frame.isValid())
        return;

    QmlMediaPlayerAdvancedHelper::startDurationCountdown();

    VideoFrameStats &stats = videoFrameStats();
    QMutexLocker locker(&stats.mutex);
    nanoseconds now = sinceProcessStart.durationElapsed();
    if (!stats.firstFrameTime) {
        stats.firstFrameTime = now;
        stats.firstFormat = frame.surfaceFormat();
    }
    stats.lastFrameTime = now;
    ++stats.frames;

    std::optional<microseconds> startTime = frameTime(frame.startTime());
    std::optional<microseconds> endTime = frameTime(frame.endTime());
    qreal frameRate = frame.surfaceFormat().streamFrameRate();
    bool hasFrameDuration = startTime && endTime && *endTime > *startTime;
    if (hasFrameDuration)
        stats.frameInterval = *endTime - *startTime;
    else if (frameRate > 0)
        stats.frameInterval = round<microseconds>(duration<double>(1.0 / frameRate));

    if (stats.previousStartTime && startTime) {
        microseconds delta = *startTime - *stats.previousStartTime;
        if (delta <= 0us || delta > 1s) {
            ++stats.discontinuities;
        } else {
            stats.mediaTime += delta;
            if (!hasFrameDuration && frameRate <= 0
                && (!stats.frameInterval || delta < *stats.frameInterval)) {
                stats.frameInterval = delta;
            }
            if (stats.frameInterval && *stats.frameInterval > 0us) {
                double intervals =
                    duration<double>(delta) / duration<double>(*stats.frameInterval);
                stats.skippedFrames += std::max<qint64>(0, qRound64(intervals) - 1);
            }
        }
    }
    stats.previousStartTime = startTime;
}

const QString onlineSamplesPath =
    u":/qt/qml/QmlMediaPlayerAdvanced/qml-mediaplayer-advanced-onlinesamples.json"_s;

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

// Whether the graphics API can be requested in this build on this platform. It might
// still fail at runtime, for example if the driver lacks support.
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

// Lower case with spaces removed, so that "direct3d 11", "Direct3D11" and "d3d11" compare equal.
[[nodiscard]] QString normalized(QString name)
{
    name.remove(QChar::Space);
    return name.toLower();
}

[[nodiscard]] QString savedSetting(const QString &key)
{
    QSettings settings;
    return settings.value(key).toString();
}

} // namespace

bool QmlMediaPlayerAdvancedHelper::s_mediaBackendOverriddenByEnvironment = false;
bool QmlMediaPlayerAdvancedHelper::s_graphicsApiOverriddenByEnvironment = false;
QUrl QmlMediaPlayerAdvancedHelper::s_startupSource;
std::optional<int> QmlMediaPlayerAdvancedHelper::s_startupLoops;
std::optional<std::chrono::milliseconds> QmlMediaPlayerAdvancedHelper::s_startupPosition;
std::optional<std::chrono::milliseconds> QmlMediaPlayerAdvancedHelper::s_startupDuration;
std::atomic_bool QmlMediaPlayerAdvancedHelper::s_durationCountdownStarted = false;
bool QmlMediaPlayerAdvancedHelper::s_exitOnEnd = false;
bool QmlMediaPlayerAdvancedHelper::s_noGui = false;
bool QmlMediaPlayerAdvancedHelper::s_noAudio = false;
bool QmlMediaPlayerAdvancedHelper::s_playbackLocked = false;
QString QmlMediaPlayerAdvancedHelper::s_requestedMediaBackend;
QString QmlMediaPlayerAdvancedHelper::s_requestedGraphicsApi;

QString QmlMediaPlayerAdvancedHelper::mediaBackendName() const
{
    return QString(QPlatformMediaIntegration::instance()->name());
}

QStringList QmlMediaPlayerAdvancedHelper::availableMediaBackends() const
{
    return QPlatformMediaIntegration::availableBackends();
}

QString QmlMediaPlayerAdvancedHelper::preferredMediaBackend() const
{
    return savedSetting(mediaBackendKey);
}

bool QmlMediaPlayerAdvancedHelper::mediaBackendOverriddenByEnvironment() const
{
    return s_mediaBackendOverriddenByEnvironment;
}

void QmlMediaPlayerAdvancedHelper::setPreferredMediaBackend(const QString &backend)
{
    QSettings settings;
    settings.setValue(mediaBackendKey, backend);
    emit preferredMediaBackendChanged();
}

QStringList QmlMediaPlayerAdvancedHelper::availableGraphicsApis() const
{
    return graphicsApiNames();
}

QStringList QmlMediaPlayerAdvancedHelper::graphicsApiNames()
{
    QStringList names;
    for (const GraphicsApiEntry &entry : graphicsApis) {
        if (graphicsApiAvailable(entry.api))
            names.append(QString(entry.name));
    }
    return names;
}

QString QmlMediaPlayerAdvancedHelper::canonicalGraphicsApi(const QString &input)
{
    const QString wanted = normalized(input);
    for (const GraphicsApiEntry &entry : graphicsApis) {
        if (!graphicsApiAvailable(entry.api))
            continue;
        const QString name = QString(entry.name);
        // Also accept the short forms "d3d11" and "d3d12".
        QString shortName = normalized(name);
        shortName.replace(u"direct3d"_s, u"d3d"_s);
        if (wanted == normalized(name) || wanted == shortName)
            return name;
    }
    return {};
}

QString QmlMediaPlayerAdvancedHelper::canonicalMediaBackend(const QString &input)
{
    const QStringList backends = QPlatformMediaIntegration::availableBackends();
    for (const QString &backend : backends) {
        if (backend.compare(input.trimmed(), Qt::CaseInsensitive) == 0)
            return backend;
    }
    return {};
}

void QmlMediaPlayerAdvancedHelper::setRequestedMediaBackend(const QString &backend)
{
    s_requestedMediaBackend = backend;
}

void QmlMediaPlayerAdvancedHelper::setRequestedGraphicsApi(const QString &api)
{
    s_requestedGraphicsApi = api;
}

QString QmlMediaPlayerAdvancedHelper::requestedMediaBackend()
{
    return s_requestedMediaBackend;
}

QString QmlMediaPlayerAdvancedHelper::requestedGraphicsApi()
{
    return s_requestedGraphicsApi;
}

QString QmlMediaPlayerAdvancedHelper::verifyRequestedMediaBackend()
{
    if (s_requestedMediaBackend.isEmpty())
        return {};
    const QString actual = QString(QPlatformMediaIntegration::instance()->name());
    if (actual.compare(s_requestedMediaBackend, Qt::CaseInsensitive) == 0)
        return {};
    return u"Requested media backend \"%1\" but got \"%2\"."_s.arg(
        s_requestedMediaBackend,
        actual);
}

QString QmlMediaPlayerAdvancedHelper::preferredGraphicsApi() const
{
    return savedSetting(graphicsApiKey);
}

bool QmlMediaPlayerAdvancedHelper::graphicsApiOverriddenByEnvironment() const
{
    return s_graphicsApiOverriddenByEnvironment;
}

void QmlMediaPlayerAdvancedHelper::setPreferredGraphicsApi(const QString &api)
{
    QSettings settings;
    settings.setValue(graphicsApiKey, api);
    emit preferredGraphicsApiChanged();
}

QString QmlMediaPlayerAdvancedHelper::graphicsApiName(int api) const
{
    return graphicsApiDisplayName(api);
}

QString QmlMediaPlayerAdvancedHelper::graphicsApiDisplayName(int api)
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

QUrl QmlMediaPlayerAdvancedHelper::startupSource() const
{
    return s_startupSource;
}

void QmlMediaPlayerAdvancedHelper::setStartupSource(const QUrl &source)
{
    s_startupSource = source;
}

int QmlMediaPlayerAdvancedHelper::startupLoops() const
{
    return s_startupLoops.value_or(0);
}

void QmlMediaPlayerAdvancedHelper::setStartupLoops(int loops)
{
    s_startupLoops = loops;
}

qint64 QmlMediaPlayerAdvancedHelper::startupPositionMs() const
{
    return s_startupPosition.value_or(std::chrono::milliseconds::zero()).count();
}

void QmlMediaPlayerAdvancedHelper::setStartupPosition(std::chrono::milliseconds position)
{
    Q_ASSERT(position >= std::chrono::milliseconds::zero());
    s_startupPosition = position;
}

void QmlMediaPlayerAdvancedHelper::setStartupDuration(std::chrono::milliseconds duration)
{
    Q_ASSERT(duration > std::chrono::milliseconds::zero());
    Q_ASSERT(duration <= std::chrono::milliseconds(std::numeric_limits<int>::max()));
    // Read without locking by startDurationCountdown(), which may run on a backend thread.
    Q_ASSERT(QThread::isMainThread());
    Q_ASSERT(!s_durationCountdownStarted);
    s_startupDuration = duration;
}

void QmlMediaPlayerAdvancedHelper::startDurationCountdown()
{
    if (!s_startupDuration || s_durationCountdownStarted.exchange(true))
        return;

    std::chrono::milliseconds duration = *s_startupDuration;
    QMetaObject::invokeMethod(
        qApp,
        [duration]() {
            Q_ASSERT(QThread::isMainThread());
            qInfo().noquote() << "Playing for" << duration.count() << "ms from now";
            QTimer::singleShot(
                duration,
                Qt::TimerType::PreciseTimer,
                qApp,
                []() {
                    QCoreApplication::exit(0);
                });
        },
        Qt::QueuedConnection);
}

void QmlMediaPlayerAdvancedHelper::notifyPlayingWithoutVideo()
{
    Q_ASSERT(QThread::isMainThread());
    startDurationCountdown();
}

bool QmlMediaPlayerAdvancedHelper::exitOnEnd() const
{
    return s_exitOnEnd;
}

void QmlMediaPlayerAdvancedHelper::setExitOnEnd(bool exitOnEnd)
{
    s_exitOnEnd = exitOnEnd;
}

bool QmlMediaPlayerAdvancedHelper::noGui() const
{
    return s_noGui;
}

void QmlMediaPlayerAdvancedHelper::setNoGui(bool noGui)
{
    s_noGui = noGui;
}

bool QmlMediaPlayerAdvancedHelper::noAudio() const
{
    return s_noAudio;
}

void QmlMediaPlayerAdvancedHelper::setNoAudio(bool noAudio)
{
    s_noAudio = noAudio;
}

bool QmlMediaPlayerAdvancedHelper::playbackLocked() const
{
    return s_playbackLocked;
}

void QmlMediaPlayerAdvancedHelper::setPlaybackLocked(bool locked)
{
    s_playbackLocked = locked;
}

void QmlMediaPlayerAdvancedHelper::trackVideoSink(QVideoSink *sink)
{
    Q_ASSERT(sink);
    // Direct, so that no frame is kept alive in the event queue.
    connect(sink, &QVideoSink::videoFrameChanged, sink, &addVideoFrame, Qt::DirectConnection);
}

void QmlMediaPlayerAdvancedHelper::writeStats(const QString &filePath)
{
    using namespace std::chrono;
    using namespace std::chrono_literals;
    using FractionalMilliseconds = duration<double, std::milli>;

    Q_ASSERT(QThread::isMainThread());
    VideoFrameStats &stats = videoFrameStats();
    QMutexLocker locker(&stats.mutex);

    nanoseconds span = stats.firstFrameTime ? stats.lastFrameTime - *stats.firstFrameTime : 0ns;

    QJsonObject json;
    json[u"framesReceived"_s] = stats.frames;
    json[u"framesSkipped"_s] = stats.skippedFrames;
    json[u"discontinuities"_s] = stats.discontinuities;
    // Rep of std::chrono::milliseconds may be long, which is ambiguous for QJsonValue.
    qint64 firstFrameMs =
        stats.firstFrameTime ? duration_cast<milliseconds>(*stats.firstFrameTime).count() : -1;
    qint64 firstToLastFrameMs =
        stats.firstFrameTime ? duration_cast<milliseconds>(span).count() : -1;
    json[u"firstFrameMs"_s] = firstFrameMs;
    json[u"firstToLastFrameMs"_s] = firstToLastFrameMs;
    json[u"averageFps"_s] =
        span > 0ns ? (stats.frames - 1) / duration<double>(span).count() : 0.0;
    json[u"mediaTimeMs"_s] = FractionalMilliseconds(stats.mediaTime).count();
    json[u"frameIntervalMs"_s] =
        stats.frameInterval ? FractionalMilliseconds(*stats.frameInterval).count() : -1.0;
    if (stats.frames > 0) {
        json[u"pixelFormat"_s] =
            QVideoFrameFormat::pixelFormatToString(stats.firstFormat.pixelFormat());
        json[u"frameWidth"_s] = stats.firstFormat.frameWidth();
        json[u"frameHeight"_s] = stats.firstFormat.frameHeight();
    }

    locker.unlock();

    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)
        || file.write(QJsonDocument(json).toJson(QJsonDocument::JsonFormat::Indented)) < 0
        || !file.commit()) {
        qCritical().noquote() << "Failed to write stats to" << filePath << ":"
                              << file.errorString();
    }
}

QVariantList QmlMediaPlayerAdvancedHelper::onlineSamples() const
{
    QFile file(onlineSamplesPath);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "Failed to open" << onlineSamplesPath << file.errorString();
        return {};
    }

    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError) {
        qWarning() << "Failed to parse" << onlineSamplesPath << error.errorString();
        return {};
    }
    return document.array().toVariantList();
}

void QmlMediaPlayerAdvancedHelper::applyPreferredBackends()
{
    s_mediaBackendOverriddenByEnvironment = qEnvironmentVariableIsSet("QT_MEDIA_BACKEND")
        || !s_requestedMediaBackend.isEmpty();
    if (!s_requestedMediaBackend.isEmpty()) {
        QPlatformMediaIntegration::setBackend(s_requestedMediaBackend);
    } else if (!s_mediaBackendOverriddenByEnvironment) {
        const QString backend = savedSetting(mediaBackendKey);
        if (!backend.isEmpty())
            QPlatformMediaIntegration::setBackend(backend);
    }

    s_graphicsApiOverriddenByEnvironment = qEnvironmentVariableIsSet("QSG_RHI_BACKEND")
        || qEnvironmentVariableIsSet("QT_QUICK_BACKEND")
        || qEnvironmentVariableIsSet("QMLSCENE_DEVICE") || !s_requestedGraphicsApi.isEmpty();
    if (!s_requestedGraphicsApi.isEmpty() || !s_graphicsApiOverriddenByEnvironment) {
        const QString name = !s_requestedGraphicsApi.isEmpty() ? s_requestedGraphicsApi
                                                               : savedSetting(graphicsApiKey);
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
