// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

#include <QtFFmpegMediaPluginImpl/private/qffmpeg_p.h>
#include <QtFFmpegMediaPluginImpl/private/qffmpegcodeccontext_p.h>
#include <QtFFmpegMediaPluginImpl/private/qffmpegframe_p.h>
#include <QtFFmpegMediaPluginImpl/private/qffmpegpacket_p.h>
#include <QtFFmpegMediaPluginImpl/private/qffmpegstreamdecoder_p.h>
#include <QtMultimedia/qplaybackoptions.h>
#include <QtTest/qtest.h>
#include <QtCore/qfile.h>
#include <QtCore/qobject.h>
#include <QtCore/qthread.h>
#include <QtCore/qscopeguard.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <vector>

using namespace QFFmpeg;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

class tst_QFFmpegStreamDecoder : public QObject
{
    Q_OBJECT

private slots:
    void audioFrames_withoutDecoderPts_haveContiguousTimes_data();
    void audioFrames_withoutDecoderPts_haveContiguousTimes();
};

void tst_QFFmpegStreamDecoder::audioFrames_withoutDecoderPts_haveContiguousTimes_data()
{
    QTest::addColumn<QString>("file");
    QTest::addColumn<int>("expectedFrameCount");

    QTest::newRow("adpcm_ima") << u"testdata/multiframe_packets_adpcm_ima.wav"_s << 22;
    QTest::newRow("ape") << u"testdata/multiframe_packets_ape.ape"_s << 48;
}

void tst_QFFmpegStreamDecoder::audioFrames_withoutDecoderPts_haveContiguousTimes()
{
    // Arrange: the decoder returns several frames per packet, and only the first of each packet
    // carries a pts
    QFETCH(const QString, file);
    QFETCH(const int, expectedFrameCount);
    constexpr std::chrono::microseconds tolerance = 2ms;

    const QByteArray path = QFile::encodeName(QFINDTESTDATA(file));
    if (path.isEmpty())
        QSKIP("test file not found");

    AVFormatContext *formatRaw = nullptr;
    if (avformat_open_input(&formatRaw, path.constData(), nullptr, nullptr) != 0)
        QSKIP("FFmpeg cannot open the test file");

    AVDemuxerContextUPtr format{ formatRaw };
    QCOMPARE(avformat_find_stream_info(format.get(), nullptr), 0);

    const int audioIndex =
            av_find_best_stream(format.get(), AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    QVERIFY(audioIndex >= 0);
    AVStream *stream = format->streams[audioIndex];

    auto codecExpected = CodecContext::create(stream, format.get(), QPlaybackOptions{});
    if (!codecExpected)
        QSKIP("FFmpeg has no decoder for the test file");
    const CodecContext codecContext = *codecExpected;

    std::vector<Packet> packets;
    for (;;) {
        AVPacketUPtr packet{ av_packet_alloc() };
        if (av_read_frame(format.get(), packet.get()) < 0)
            break;
        if (packet->stream_index != audioIndex)
            continue;
        packets.emplace_back(LoopOffset{}, std::move(packet), PlaybackEngineObjectID{});
    }
    QVERIFY(!packets.empty());

    QObject sink;
    std::vector<Frame> frames;
    std::atomic<bool> ended = false;

    // The decoder must not run on the test thread: PlaybackEngineObject asserts when it is
    // driven from its own thread through invokePriorityMethod().
    QThread decoderThread;
    decoderThread.start();

    auto decoder = std::make_unique<StreamDecoder>(PlaybackEngineObjectID{}, codecContext,
                                                   TrackPosition(0));
    decoder->moveToThread(&decoderThread);

    auto cleanup = qScopeGuard([&] {
        if (decoder) {
            QMetaObject::invokeMethod(decoder.get(), [&decoder] {
                decoder.reset();
            }, Qt::BlockingQueuedConnection);
        }
        decoderThread.quit();
        decoderThread.wait();
    });

    connect(decoder.get(), &StreamDecoder::requestHandleFrame, &sink, [&](const Frame &frame) {
        frames.push_back(frame);
        QMetaObject::invokeMethod(decoder.get(), [&, frame] {
            decoder->onFrameProcessed(frame);
        });
    });
    connect(decoder.get(), &PlaybackEngineObject::atEnd, &sink,
            [&](const PlaybackEngineObjectID &) {
        ended = true;
    }, Qt::DirectConnection);

    // Act
    decoder->setPaused(false);
    for (const Packet &packet : packets) {
        QMetaObject::invokeMethod(decoder.get(), [&decoder, packet] {
            decoder->decode(packet);
        });
    }
    QMetaObject::invokeMethod(decoder.get(), [&decoder] {
        decoder->onFinalPacketReceived(PlaybackEngineObjectID{});
    });

    // Assert
    QTRY_COMPARE_WITH_TIMEOUT(int(frames.size()), expectedFrameCount, 10s);
    QTRY_VERIFY_WITH_TIMEOUT(ended.load(), 10s);

    QCOMPARE(frames.front().startTime().get(), qint64(0));
    for (size_t i = 1; i < frames.size(); ++i) {
        const qint64 previousEnd = frames[i - 1].endTime().get();
        QCOMPARE_LE(
                std::chrono::microseconds{ std::abs(frames[i].startTime().get() - previousEnd) },
                tolerance);
    }
}

QTEST_MAIN(tst_QFFmpegStreamDecoder)

#include "tst_qffmpegstreamdecoder.moc"
