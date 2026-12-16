// Copyright (C) 2016 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#include "qandroidaudiosink_p.h"

#include "qaaudiocallbackcontext_p.h"
#include "qaaudiosinkstate_p.h"
#include "qandroidaudioutil_p.h"

#include <QtMultimedia/private/qaudiohelpers_p.h>

#include <cstring>
#include <type_traits>

QT_BEGIN_NAMESPACE

namespace QtAAudio {

Q_STATIC_LOGGING_CATEGORY(qLcAndroidAudioSink, "qt.multimedia.android.audiosink")

using SinkCallbackContext = CallbackContext<QAndroidAudioSinkStream>;

QAndroidAudioSinkStream::QAndroidAudioSinkStream(QAudioDevice device, const QAudioFormat &format,
                                                 std::optional<qsizetype> ringbufferSize,
                                                 QAndroidAudioSink *parent, float volume,
                                                 std::optional<NativePeriodFrames> nativePeriodFrames,
                                                 AudioEndpointRole role)
    : QtMultimediaPrivate::QPlatformAudioSinkStream(std::move(device), format, ringbufferSize,
                                                    nativePeriodFrames, volume),
      m_parent(parent),
      m_role(role)
{
    QtAAudio::StreamBuilder builder(format);

    qCDebug(qLcAndroidAudioSink) << "Creating sink for device id:" << m_audioDevice.id()
                                 << ", description:" << m_audioDevice.description();

    builder.setTarget(m_audioDevice, m_nativePeriodFrames, AAUDIO_DIRECTION_OUTPUT);

    // NOTE: AAudio doesn't support UINT8, so convert to INT16 if that's requested
    if (format.sampleFormat() == QAudioFormat::UInt8) {
        m_hostFormat = format;
        m_hostFormat->setSampleFormat(QAudioFormat::Int16);
    }

    // Set builder parameters for audio sink
    switch (m_role) {
    case QtMultimediaPrivate::AudioEndpointRole::SoundEffect:
        builder.params.outputUsage = AAUDIO_USAGE_GAME;
        builder.params.outputContentType = AAUDIO_CONTENT_TYPE_SONIFICATION;
        break;
    case QtMultimediaPrivate::AudioEndpointRole::Accessibility:
        builder.params.outputUsage = AAUDIO_USAGE_ASSISTANCE_ACCESSIBILITY;
        builder.params.outputContentType = AAUDIO_CONTENT_TYPE_SPEECH;
        break;
    case QtMultimediaPrivate::AudioEndpointRole::MediaPlayback:
    case QtMultimediaPrivate::AudioEndpointRole::Other:
        builder.params.outputUsage = AAUDIO_USAGE_MEDIA;
        builder.params.outputContentType = AAUDIO_CONTENT_TYPE_MUSIC;
        break;
    }

    if (QAndroidAudioUtil::supportsLowLatency())
        builder.params.performanceMode = AAUDIO_PERFORMANCE_MODE_LOW_LATENCY;

    m_callbackContext = std::make_shared<SinkCallbackContext>(this);

    builder.userData = m_callbackContext.get();
    builder.userDataOwner = m_callbackContext;
    builder.callback = [](AAudioStream *, void *userData, void *audioData,
                          int32_t numFrames) -> aaudio_data_callback_result_t {
        return SinkCallbackContext::dispatch(
                userData,
                [&](QAndroidAudioSinkStream &stream) {
                    QSpan<std::byte> audioSpan = stream.getHostSpan(audioData, numFrames);
                    return stream.m_audioCallback ? stream.processCallback(audioSpan)
                                                  : stream.processRingbuffer(audioSpan, numFrames);
                },
                [&](SinkCallbackContext &context) {
                    // Stream destroyed, output silence
                    std::memset(audioData, 0, size_t(numFrames) * context.bytesPerFrame);
                    return AAUDIO_CALLBACK_RESULT_STOP;
                });
    };
    builder.errorCallback = [](AAudioStream *, void *userData, aaudio_result_t error) -> void {
        SinkCallbackContext::dispatch(
                userData, [&](QAndroidAudioSinkStream &stream) { stream.handleError(error); },
                [](SinkCallbackContext &) {});
    };

    builder.setupBuilder();
    m_stream = std::make_unique<QtAAudio::Stream>(builder);
    if (builder.format.sampleFormat() != format.sampleFormat()) {
        // Original sample format unsupported, so doing sample format conversion
        Q_ASSERT(builder.format.sampleFormat() == QAudioFormat::Float);
        m_hostFormat = builder.format;
    }

    m_callbackContext->bytesPerFrame = (m_hostFormat ? *m_hostFormat : m_format).bytesPerFrame();
}

QAndroidAudioSinkStream::~QAndroidAudioSinkStream()
{
    Q_ASSERT(thread()->isCurrentThread());
    Q_ASSERT(m_state != SinkState::Draining && !m_self); // Owns itself while draining
    m_callbackContext->detach();
}

bool QAndroidAudioSinkStream::open()
{
    if (!m_stream->isOpen()) {
        qCWarning(qLcAndroidAudioSink) << "Stream null";
        requestStop();
        return false;
    }

    if (!m_stream->areStreamParametersRespected())
        qCWarning(qLcAndroidAudioSink) << "Stream parameters not correct";

    return true;
}

bool QAndroidAudioSinkStream::start(QIODevice *device)
{
    Q_ASSERT(thread()->isCurrentThread());
    setQIODevice(device);
    pullFromQIODevice();
    createQIODeviceConnections(device);

    // TODO: Fill host ringbuffer before starting
    if (!m_stream->start()) {
        requestStop();
        return false;
    }

    return true;
}

QIODevice *QAndroidAudioSinkStream::start()
{
    auto *writer = createRingbufferWriterDevice();
    return start(writer) ? writer : nullptr;
}

bool QAndroidAudioSinkStream::start(AudioCallback cb)
{
    Q_ASSERT(thread()->isCurrentThread());
    m_audioCallback = std::move(cb);

    if (!m_stream->start()) {
        requestStop();
        return false;
    }

    return true;
}

void QAndroidAudioSinkStream::suspend()
{
    Q_ASSERT(thread()->isCurrentThread());
    m_stream->stop();
    setState(SinkState::Suspended);
}

void QAndroidAudioSinkStream::resume()
{
    Q_ASSERT(thread()->isCurrentThread());
    if (m_state != SinkState::Running)
        setState(SinkState::Running);
    if (!m_stream->start())
        handleError();
}

void QAndroidAudioSinkStream::stop(ShutdownPolicy policy)
{
    requestStop();
    disconnectQIODeviceConnections();

    switch (policy) {
    case ShutdownPolicy::DrainRingbuffer:
        stop();
        break;
    case ShutdownPolicy::DiscardRingbuffer:
        reset();
        break;
    default:
        Q_UNREACHABLE_RETURN();
    }
}

void QAndroidAudioSinkStream::stop()
{
    if (isIdle() || m_audioCallback || m_state == SinkState::Suspended)
        return reset();

    // The callback reports no idle after requestStop(), it signals when the ringbuffer is empty
    m_drainFinishedConnection = m_drainFinished.callOnActivated([this] {
        // clang-format off
        finishDrain();
        // clang-format on
    });

    m_parent = nullptr;

    // Take ownership of self to avoid deletion until AAudio stream is stopped
    setState(SinkState::Draining);
    m_self = shared_from_this();
}

void QAndroidAudioSinkStream::finishDrain()
{
    Q_ASSERT(thread()->isCurrentThread());
    QObject::disconnect(m_drainFinishedConnection);

    m_stream->stop();
    setState(SinkState::Stopped);
    m_self = nullptr; // might delete the instance
}

void QAndroidAudioSinkStream::setState(SinkState state)
{
    Q_ASSERT(thread()->isCurrentThread());
    Q_ASSERT(isValidSinkTransition(m_state, state));
    m_state = state;
}

void QAndroidAudioSinkStream::reset()
{
    Q_ASSERT(thread()->isCurrentThread());
    m_stream->stop();
    setState(SinkState::Stopped);
}

void QAndroidAudioSinkStream::updateStreamIdle(bool arg)
{
    if (m_parent)
        m_parent->updateStreamIdle(arg);
}

QSpan<std::byte>
QAndroidAudioSinkStream::getHostSpan(void *audioData,
                                     int numFrames) const noexcept Q_DECL_NONBLOCKING_FUNCTION
{
    qsizetype byteAmount = m_hostFormat ? m_hostFormat->bytesForFrames(numFrames)
                                        : m_format.bytesForFrames(numFrames);
    return QSpan{ reinterpret_cast<std::byte *>(audioData), byteAmount };
}

aaudio_data_callback_result_t
QAndroidAudioSinkStream::processRingbuffer(QSpan<std::byte> audioSpan,
                                           int numFrames) noexcept Q_DECL_NONBLOCKING_FUNCTION
{
    auto consumedFrames = m_hostFormat
            ? QPlatformAudioSinkStream::process(
                      audioSpan, numFrames,
                      QAudioHelperInternal::toNativeSampleFormat(m_hostFormat->sampleFormat()))
            : QPlatformAudioSinkStream::process(audioSpan, numFrames);
    if (consumedFrames != static_cast<uint64_t>(numFrames) && isStopRequested()) {
        m_drainFinished.set();
        return AAUDIO_CALLBACK_RESULT_STOP;
    }

    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

aaudio_data_callback_result_t
QAndroidAudioSinkStream::processCallback(QSpan<std::byte> audioSpan) noexcept Q_DECL_NONBLOCKING_FUNCTION
{
    if (isStopRequested())
        return AAUDIO_CALLBACK_RESULT_STOP;

    if (m_hostFormat)
        QtMultimediaPrivate::runAudioCallback(*m_audioCallback, audioSpan, m_format, volume(),
                                              *m_hostFormat);
    else
        QtMultimediaPrivate::runAudioCallback(*m_audioCallback, audioSpan, m_format, volume());

    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

void QAndroidAudioSinkStream::handleError(std::optional<aaudio_result_t> error)
{
    // Handle as IO error which closes the stream
    // TODO: Check for underruns
    requestStop();
    invokeOnAppThread([this, error] {
        if (error)
            qCWarning(qLcAndroidAudioSink) << "Stream error:" << AAudio_convertResultToText(*error);
        if (m_state == SinkState::Draining) { // No parent to report to
            setState(SinkState::Stopped);
            m_self = nullptr;
            return;
        }
        handleIOError(m_parent);
    });
}

QAndroidAudioSink::QAndroidAudioSink(QAudioDevice device, const QAudioFormat &fmt, QObject *parent)
    : BaseClass(std::move(device), fmt, parent)
{
}

QAndroidAudioSink::~QAndroidAudioSink()
    = default;

} // namespace QtAAudio

QT_END_NAMESPACE
