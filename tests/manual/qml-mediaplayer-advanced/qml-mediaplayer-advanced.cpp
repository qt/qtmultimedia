// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

#include "qmlmediaplayeradvancedhelper.h"

#include <QtCore/qcommandlineparser.h>
#include <QtCore/qdir.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qlibraryinfo.h>
#include <QtCore/qrect.h>
#include <QtCore/qsettings.h>
#include <QtCore/qtemporarydir.h>

#include <QtGui/qguiapplication.h>

#include <QtMultimedia/private/qplatformmediaintegration_p.h>

#include <QtQml/qqmlapplicationengine.h>

#include <QtQuick/qquickwindow.h>
#include <QtQuick/qsgrendererinterface.h>

#include <algorithm>
#include <chrono>
#include <limits>
#include <optional>

struct CLIArgs
{
    std::optional<QUrl> source;
    std::optional<int> loops; // -1 for infinite
    std::optional<std::chrono::milliseconds> startPosition;
    std::optional<std::chrono::milliseconds> duration;
    bool exitOnEnd = false;
    bool noGui = false;
    bool noSettings = false;
    bool frameless = false;
    std::optional<QString> statsFile;
    bool noAudio = false;
    QString graphicsApi;
    QString mediaBackend;
    std::optional<QRect> geometry;
};

[[nodiscard]] std::optional<CLIArgs> parseArgs(QCoreApplication &app)
{
    QCommandLineParser parser;
    parser.setApplicationDescription(
        "Advanced media player test. If a source is given, it is played right away, and the app "
        "exits with code 1 if playback fails.");
    parser.addHelpOption();
    parser.addPositionalArgument(
        "source",
        "Media file or URL to play. Relative paths are resolved against the current directory. "
        "The word \"help\" prints this help, like --help.",
        "[source]");
    const QCommandLineOption graphicsApiOption(
        "graphics-api",
        "Qt Quick graphics API to use, one of: "
            + QmlMediaPlayerAdvancedHelper::graphicsApiNames().join(", ")
            + ". Takes precedence over the saved setting and the environment. The app exits "
              "with an error if it does not get exactly this API.",
        "api");
    const QCommandLineOption mediaBackendOption(
        "media-backend",
        "Media backend to use, one of: "
            + QPlatformMediaIntegration::availableBackends().join(", ")
            + ". Takes precedence over the saved setting and the environment. The app exits "
              "with an error if it does not get exactly this backend.",
        "backend");
    const QCommandLineOption loopsOption(
        "loops",
        "Number of times to play the source, or \"infinite\".",
        "count");
    const QCommandLineOption exitOnEndOption(
        "exit-on-end",
        "Exit with code 0 when playback reaches the end of the media.");
    const QCommandLineOption noGuiOption(
        "no-gui",
        "Hide the controls and settings, leaving only the video. Useful for screenshots.");
    const QCommandLineOption startPositionOption(
        "start-position",
        "Position in milliseconds where playback of the source starts. Only the first "
        "playback starts there; further loops start from the beginning. The app exits "
        "with an error if the source is not seekable or shorter than this.",
        "ms");
    const QCommandLineOption durationOption(
        "duration",
        "Exit with code 0 after playing the source for this many seconds, counted from the "
        "first video frame, or from the start of playback if the source has no video. "
        "Decimals are allowed.",
        "seconds");
    const QCommandLineOption statsOption(
        "stats",
        "On exit, write statistics about the received video frames as JSON to this file: "
        "frames received and skipped, time from process start to the first frame, average "
        "frame rate, media time played, and the pixel format and size of the first frame. "
        "The file is created, or emptied, at startup.",
        "file");
    const QCommandLineOption noAudioOption(
        "no-audio",
        "Play without audio: no audio output is attached and the audio track is disabled, so "
        "audio is neither decoded nor played.");
    const QCommandLineOption framelessOption(
        "frameless",
        "Show the window without a frame or title bar.");
    const QCommandLineOption noSettingsOption(
        "no-settings",
        "Ignore saved settings and do not save any. Settings changed during this run are "
        "kept in a temporary directory that is deleted on exit. Useful when running several "
        "instances at the same time.");
    const QCommandLineOption geometryOption(
        "geometry",
        "Position and size of the window content area, excluding the window frame, in "
        "device-independent pixels, as \"x,y,width,height\". For example 0,0,1280,720.",
        "x,y,width,height");
    parser.addOption(graphicsApiOption);
    parser.addOption(mediaBackendOption);
    parser.addOption(loopsOption);
    parser.addOption(exitOnEndOption);
    parser.addOption(noGuiOption);
    parser.addOption(geometryOption);
    parser.addOption(noSettingsOption);
    parser.addOption(startPositionOption);
    parser.addOption(durationOption);
    parser.addOption(framelessOption);
    parser.addOption(statsOption);
    parser.addOption(noAudioOption);
    parser.process(app);

    CLIArgs args;
    const auto fail = [](const QString &message) -> std::optional<CLIArgs> {
        qCritical().noquote() << message;
        return std::nullopt;
    };

    const QStringList positionalArguments = parser.positionalArguments();
    if (positionalArguments.size() > 1)
        return fail("Too many arguments, expected at most one source.");
    if (positionalArguments.size() == 1) {
        if (positionalArguments.first() == "help")
            parser.showHelp();
        args.source = QUrl::fromUserInput(
            positionalArguments.first(),
            QDir::currentPath(),
            QUrl::AssumeLocalFile);
    }

    if (parser.isSet(graphicsApiOption)) {
        const QString api =
            QmlMediaPlayerAdvancedHelper::canonicalGraphicsApi(parser.value(graphicsApiOption));
        if (api.isEmpty())
            return fail(
                "Unknown or unavailable graphics API \"" + parser.value(graphicsApiOption)
                + "\". Available: " + QmlMediaPlayerAdvancedHelper::graphicsApiNames().join(", ")
                + ".");
        args.graphicsApi = api;
    }
    if (parser.isSet(mediaBackendOption)) {
        const QString backend =
            QmlMediaPlayerAdvancedHelper::canonicalMediaBackend(parser.value(mediaBackendOption));
        if (backend.isEmpty())
            return fail(
                "Unknown or unavailable media backend \"" + parser.value(mediaBackendOption)
                + "\". Available: " + QPlatformMediaIntegration::availableBackends().join(", ")
                + ".");
        args.mediaBackend = backend;
    }

    if (parser.isSet(loopsOption)) {
        const QString value = parser.value(loopsOption);
        if (value.compare("infinite", Qt::CaseInsensitive) == 0) {
            args.loops = -1;
        } else {
            bool ok = false;
            const int count = value.toInt(&ok);
            if (!ok || count < 1)
                return fail(
                    "Invalid loop count \"" + value
                    + "\", expected a positive integer or \"infinite\".");
            args.loops = count;
        }
    }
    if (parser.isSet(geometryOption)) {
        const QString value = parser.value(geometryOption);
        const QStringList parts = value.split(',');
        bool ok = parts.size() == 4;
        int numbers[4] = {};
        for (qsizetype i = 0; ok && i < parts.size(); ++i)
            numbers[i] = parts[i].trimmed().toInt(&ok);
        if (!ok || numbers[2] < 1 || numbers[3] < 1)
            return fail(
                "Invalid geometry \"" + value
                + "\", expected \"x,y,width,height\" with a positive width and height.");
        args.geometry = QRect(numbers[0], numbers[1], numbers[2], numbers[3]);
    }
    if (parser.isSet(startPositionOption)) {
        if (!args.source)
            return fail("--start-position requires a source.");
        const QString value = parser.value(startPositionOption);
        bool ok = false;
        std::chrono::milliseconds position{ value.toLongLong(&ok) };
        if (!ok || position < std::chrono::milliseconds::zero())
            return fail(
                "Invalid start position \"" + value
                + "\", expected a non-negative number of milliseconds.");
        args.startPosition = position;
    }
    if (parser.isSet(durationOption)) {
        if (!args.source)
            return fail("--duration requires a source.");
        const QString value = parser.value(durationOption);
        bool ok = false;
        std::chrono::duration<double> seconds{ value.toDouble(&ok) };
        // QTimer intervals are ints of milliseconds.
        constexpr std::chrono::milliseconds maxDuration{ std::numeric_limits<int>::max() };
        if (!ok || seconds <= seconds.zero() || seconds > maxDuration)
            return fail(
                "Invalid duration \"" + value + "\", expected a positive number of seconds.");
        args.duration = std::max(
            std::chrono::milliseconds(1),
            std::chrono::round<std::chrono::milliseconds>(seconds));
    }
    args.exitOnEnd = parser.isSet(exitOnEndOption);
    args.noGui = parser.isSet(noGuiOption);
    args.noSettings = parser.isSet(noSettingsOption);
    args.frameless = parser.isSet(framelessOption);
    if (parser.isSet(statsOption)) {
        QString path = QFileInfo(parser.value(statsOption)).absoluteFilePath();
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return fail("Cannot write stats file \"" + path + "\": " + file.errorString());
        args.statsFile = path;
    }
    args.noAudio = parser.isSet(noAudioOption);

    return args;
}

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    QCoreApplication::setOrganizationName("QtProject");
    QCoreApplication::setApplicationName("qml-mediaplayer-advanced");
    // Store settings in an INI file on every platform, rather than the registry on
    // Windows or a plist on macOS, so that they are easy to inspect, edit and reset.
    // Must be set before any settings are read.
    QSettings::setDefaultFormat(QSettings::IniFormat);

    const std::optional<CLIArgs> args = parseArgs(app);
    if (!args)
        return 1;

    if (args->statsFile) {
        QObject::connect(
            &app,
            &QCoreApplication::aboutToQuit,
            &app,
            [path = *args->statsFile]() {
                QmlMediaPlayerAdvancedHelper::writeStats(path);
            });
    }

    // Must outlive every QSettings, including the ones created by QML.
    std::optional<QTemporaryDir> settingsDir;
    if (args->noSettings) {
        settingsDir.emplace();
        if (!settingsDir->isValid()) {
            qCritical().noquote() << "Failed to create a temporary settings directory:"
                                  << settingsDir->errorString();
            return 1;
        }
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir->path());
        QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, settingsDir->path());
    }

    if (args->source)
        QmlMediaPlayerAdvancedHelper::setStartupSource(*args->source);
    if (args->loops)
        QmlMediaPlayerAdvancedHelper::setStartupLoops(*args->loops);
    if (args->startPosition)
        QmlMediaPlayerAdvancedHelper::setStartupPosition(*args->startPosition);
    if (args->duration)
        QmlMediaPlayerAdvancedHelper::setStartupDuration(*args->duration);
    QmlMediaPlayerAdvancedHelper::setExitOnEnd(args->exitOnEnd);
    QmlMediaPlayerAdvancedHelper::setNoGui(args->noGui);
    QmlMediaPlayerAdvancedHelper::setNoAudio(args->noAudio);
    // Changing playback from the UI would invalidate the timing of --duration and the
    // --stats of the source.
    QmlMediaPlayerAdvancedHelper::setPlaybackLocked(
        args->source && (args->duration || args->statsFile));
    if (!args->graphicsApi.isEmpty())
        QmlMediaPlayerAdvancedHelper::setRequestedGraphicsApi(args->graphicsApi);
    if (!args->mediaBackend.isEmpty())
        QmlMediaPlayerAdvancedHelper::setRequestedMediaBackend(args->mediaBackend);

    QmlMediaPlayerAdvancedHelper::applyPreferredBackends();

    // The media backend is loaded on first use, so force it now to fail before any window or
    // playback exists.
    if (const QString error = QmlMediaPlayerAdvancedHelper::verifyRequestedMediaBackend();
        !error.isEmpty()) {
        qCritical().noquote() << error;
        return 1;
    }

    qDebug() << QLibraryInfo::paths(QLibraryInfo::QmlImportsPath);

    QQmlApplicationEngine engine;
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);
    engine.loadFromModule("QmlMediaPlayerAdvanced", "QmlMediaPlayerAdvanced");

    if (args->geometry || args->frameless) {
        const auto rootObjects = engine.rootObjects();
        for (QObject *object : rootObjects) {
            auto *window = qobject_cast<QQuickWindow *>(object);
            if (!window)
                continue;
            if (args->frameless)
                window->setFlags(window->flags() | Qt::FramelessWindowHint);
            if (args->geometry)
                window->setGeometry(*args->geometry);
        }
    }

    // The graphics API is only known once the scene graph has been initialized, which can fail
    // or silently end up on another API. Exit right away if it is not the requested one.
    const QString requestedGraphicsApi = QmlMediaPlayerAdvancedHelper::requestedGraphicsApi();
    if (!requestedGraphicsApi.isEmpty()) {
        // Queued, since exit() has no effect before the event loop has started.
        const auto exitWithFailure = []() {
            QMetaObject::invokeMethod(
                qApp,
                []() {
                    QCoreApplication::exit(1);
                },
                Qt::QueuedConnection);
        };
        const auto checkGraphicsApi =
            [requestedGraphicsApi, exitWithFailure](QQuickWindow *window) {
                const QSGRendererInterface *rendererInterface = window->rendererInterface();
                if (!rendererInterface)
                    return;
                const QString actual = QmlMediaPlayerAdvancedHelper::graphicsApiDisplayName(
                    rendererInterface->graphicsApi());
                if (actual == requestedGraphicsApi)
                    return;
                qCritical().noquote() << "Requested graphics API" << requestedGraphicsApi
                                      << "but got" << actual;
                exitWithFailure();
            };
        const auto rootObjects = engine.rootObjects();
        for (QObject *object : rootObjects) {
            auto *window = qobject_cast<QQuickWindow *>(object);
            if (!window)
                continue;
            QObject::connect(
                window,
                &QQuickWindow::sceneGraphInitialized,
                &app,
                [window, checkGraphicsApi]() {
                    checkGraphicsApi(window);
                },
                Qt::QueuedConnection);
            QObject::connect(
                window,
                &QQuickWindow::sceneGraphError,
                &app,
                [requestedGraphicsApi, exitWithFailure](
                    QQuickWindow::SceneGraphError,
                    const QString &message) {
                    qCritical().noquote() << "Requested graphics API" << requestedGraphicsApi
                                          << "failed:" << message;
                    exitWithFailure();
                },
                Qt::QueuedConnection);
            checkGraphicsApi(window);
        }
    }

    return app.exec();
}
