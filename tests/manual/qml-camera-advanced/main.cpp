// Copyright (C) 2025 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

#include "qtmultimediaprivateqmlhelper.h"
#include "startupoptions.h"

#include <QtMultimedia/private/qplatformmediaintegration_p.h>
#include <QtQml/qqmlapplicationengine.h>
#include <QtQuick/qquickwindow.h>
#include <QtQuick/qsgrendererinterface.h>
#include <QtGui/qguiapplication.h>
#include <QtCore/qcommandlineparser.h>

#include <chrono>
#include <optional>

using namespace Qt::StringLiterals;

namespace {

struct CommandLineArguments
{
    std::optional<QString> mediaBackend;
    std::optional<QString> cameraBackend;
    std::optional<QString> graphicsApi;
    std::optional<QString> camera;
    std::optional<QString> cameraFormat;
    std::optional<StartupOptions::CameraFormatSpec> cameraFormatSpec;
    bool record = false;
    std::optional<std::chrono::milliseconds> exitAfter;
    bool noGui = false;
};

[[nodiscard]] std::optional<CommandLineArguments> parseArguments(QCoreApplication &app)
{
    QCommandLineParser parser;
    parser.setApplicationDescription(
        u"Advanced camera test. Options that select backends take precedence over the saved "
        "settings and the environment, and the app exits with code 1 if it does not get "
        "exactly what was requested."_s);
    parser.addHelpOption();

    QCommandLineOption mediaBackendOption{
        u"media-backend"_s,
        u"Media backend to use, one of: %1."_s.arg(
            QPlatformMediaIntegration::availableBackends().join(u", ")),
        u"backend"_s,
    };
    QCommandLineOption cameraBackendOption{
        u"camera-backend"_s,
        u"Camera backend to use, e.g. v4l2, pipewire or libcamera with FFmpeg on Linux. The app "
        "exits with code 1 if it is unknown or unavailable."_s,
        u"backend"_s,
    };
    QCommandLineOption graphicsApiOption{
        u"graphics-api"_s,
        u"Qt Quick graphics API to use, one of: %1."_s.arg(
            QtMultimediaPrivateQmlHelper::graphicsApiNames().join(u", ")),
        u"api"_s,
    };
    QCommandLineOption cameraOption{
        u"camera"_s,
        u"Camera to use: \"default\", an index into the list of cameras, or part of a camera's "
        "description. The app exits with code 1 if no camera matches within a few seconds."_s,
        u"camera"_s,
    };
    QCommandLineOption cameraFormatOption{
        u"camera-format"_s,
        u"Camera format to use, as WxH[@fps][:pixelformat], e.g. 1280x720@30:NV12. The first "
        "matching format of the camera is used. The app exits with code 1 if none matches."_s,
        u"format"_s,
    };
    QCommandLineOption recordOption{
        u"record"_s,
        u"Start recording as soon as the camera delivers frames."_s,
    };
    QCommandLineOption exitAfterOption{
        u"exit-after"_s,
        u"Exit this many seconds after the first video frame, after finishing any recording. "
        "The app then exits with code 1 on any camera or recorder error, or if no video frame "
        "arrives within 10 seconds."_s,
        u"seconds"_s,
    };
    QCommandLineOption noGuiOption{
        u"no-gui"_s,
        u"Hide the controls and settings, leaving only the camera feed. Useful for "
        "screenshots."_s,
    };
    parser.addOptions({
        mediaBackendOption,
        cameraBackendOption,
        graphicsApiOption,
        cameraOption,
        cameraFormatOption,
        recordOption,
        exitAfterOption,
        noGuiOption,
    });
    parser.process(app);

    auto fail = [](const QString &message) -> std::optional<CommandLineArguments> {
        qCritical().noquote() << message;
        return std::nullopt;
    };

    if (!parser.positionalArguments().isEmpty())
        return fail(u"Unexpected argument \"%1\"."_s.arg(parser.positionalArguments().first()));

    CommandLineArguments arguments;
    if (parser.isSet(mediaBackendOption)) {
        QString value = parser.value(mediaBackendOption);
        arguments.mediaBackend = QtMultimediaPrivateQmlHelper::canonicalMediaBackend(value);
        if (!arguments.mediaBackend) {
            return fail(u"Unknown or unavailable media backend \"%1\". Available: %2."_s.arg(
                value,
                QPlatformMediaIntegration::availableBackends().join(u", ")));
        }
    }
    // The camera backends are only known once the media backend is loaded, so they are
    // verified after that.
    if (parser.isSet(cameraBackendOption))
        arguments.cameraBackend = parser.value(cameraBackendOption);
    if (parser.isSet(graphicsApiOption)) {
        QString value = parser.value(graphicsApiOption);
        arguments.graphicsApi = QtMultimediaPrivateQmlHelper::canonicalGraphicsApi(value);
        if (!arguments.graphicsApi) {
            return fail(u"Unknown or unavailable graphics API \"%1\". Available: %2."_s.arg(
                value,
                QtMultimediaPrivateQmlHelper::graphicsApiNames().join(u", ")));
        }
    }
    if (parser.isSet(cameraOption))
        arguments.camera = parser.value(cameraOption);
    if (parser.isSet(cameraFormatOption)) {
        QString value = parser.value(cameraFormatOption);
        arguments.cameraFormatSpec = StartupOptions::parseCameraFormat(value);
        if (!arguments.cameraFormatSpec) {
            return fail(
                u"Invalid camera format \"%1\", expected WxH[@fps][:pixelformat], e.g. "
                "1280x720@30:NV12."_s.arg(value));
        }
        arguments.cameraFormat = value;
    }
    arguments.record = parser.isSet(recordOption);
    if (parser.isSet(exitAfterOption)) {
        QString value = parser.value(exitAfterOption);
        bool ok = false;
        double seconds = value.toDouble(&ok);
        if (!ok || seconds <= 0)
            return fail(u"Invalid --exit-after \"%1\", expected a positive number."_s.arg(value));
        arguments.exitAfter =
            std::chrono::round<std::chrono::milliseconds>(std::chrono::duration<double>(seconds));
    }
    arguments.noGui = parser.isSet(noGuiOption);
    return arguments;
}

// The graphics API is only known once the scene graph has been initialized, which can fail or
// silently end up on another API.
void exitUnlessGraphicsApiIs(const QString &requested, QQmlApplicationEngine &engine)
{
    // Queued, since exit() has no effect before the event loop has started.
    auto exitWithFailure = []() {
        QMetaObject::invokeMethod(
            qApp,
            []() {
                QCoreApplication::exit(1);
            },
            Qt::QueuedConnection);
    };
    auto checkGraphicsApi = [requested, exitWithFailure](QQuickWindow *window) {
        const QSGRendererInterface *rendererInterface = window->rendererInterface();
        if (!rendererInterface)
            return;
        QString actual =
            QtMultimediaPrivateQmlHelper::graphicsApiDisplayName(rendererInterface->graphicsApi());
        if (actual == requested)
            return;
        qCritical().noquote() << "Requested graphics API" << requested << "but got" << actual;
        exitWithFailure();
    };

    const QList<QObject *> rootObjects = engine.rootObjects();
    for (QObject *object : rootObjects) {
        auto *window = qobject_cast<QQuickWindow *>(object);
        if (!window)
            continue;
        QObject::connect(
            window,
            &QQuickWindow::sceneGraphInitialized,
            qApp,
            [window, checkGraphicsApi]() {
                checkGraphicsApi(window);
            },
            Qt::QueuedConnection);
        QObject::connect(
            window,
            &QQuickWindow::sceneGraphError,
            qApp,
            [requested, exitWithFailure](QQuickWindow::SceneGraphError, const QString &message) {
                qCritical().noquote() << "Requested graphics API" << requested
                    << "failed:" << message;
                exitWithFailure();
            },
            Qt::QueuedConnection);
        checkGraphicsApi(window);
    }
}

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // QSettings needs these to resolve a storage location.
    QCoreApplication::setOrganizationName("QtProject");
    QCoreApplication::setApplicationName("qml-camera-advanced");

    std::optional<CommandLineArguments> arguments = parseArguments(app);
    if (!arguments)
        return 1;

    if (arguments->mediaBackend)
        QtMultimediaPrivateQmlHelper::setRequestedMediaBackend(*arguments->mediaBackend);
    if (arguments->cameraBackend)
        QtMultimediaPrivateQmlHelper::setRequestedCameraBackend(*arguments->cameraBackend);
    if (arguments->graphicsApi)
        QtMultimediaPrivateQmlHelper::setRequestedGraphicsApi(*arguments->graphicsApi);
    if (arguments->camera)
        StartupOptions::setCamera(*arguments->camera);
    if (arguments->cameraFormatSpec)
        StartupOptions::setCameraFormat(*arguments->cameraFormat, *arguments->cameraFormatSpec);
    StartupOptions::setRecord(arguments->record);
    if (arguments->exitAfter)
        StartupOptions::setExitAfter(*arguments->exitAfter);
    StartupOptions::setNoGui(arguments->noGui);

    // Must happen before any QtMultimedia usage and before the first window is created.
    QtMultimediaPrivateQmlHelper::applyPreferredBackends();

    if (std::optional<QString> error = QtMultimediaPrivateQmlHelper::verifyRequestedBackends()) {
        qCritical().noquote() << *error;
        return 1;
    }

    QQmlApplicationEngine engine;
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() {
            QCoreApplication::exit(-1);
        },
        Qt::QueuedConnection);
    engine.loadFromModule("QmlCameraAdvanced", "Main");

    if (std::optional<QString> graphicsApi = QtMultimediaPrivateQmlHelper::requestedGraphicsApi())
        exitUnlessGraphicsApiIs(*graphicsApi, engine);

    return app.exec();
}
