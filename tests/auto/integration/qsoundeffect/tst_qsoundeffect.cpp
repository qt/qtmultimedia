// Copyright (C) 2016 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

#include <QtMultimediaTestLib/private/mediabackendutils_p.h>
#include <QtMultimediaTestLib/private/qmockresolvers_p.h>
#include <QtTest/qsignalspy.h>
#include <QtTest/qtest.h>
#include <QtTest/qtesteventloop.h>
#include <QtMultimedia/qaudio.h>
#include <QtMultimedia/qaudiodevice.h>
#include <QtMultimedia/qmediadevices.h>
#include <QtMultimedia/qsoundeffect.h>
#include <QtMultimedia/private/qsamplecache_p.h>
#include <QtMultimedia/private/qsoundeffectsynchronous_p.h>
#include <QtMultimedia/private/qsoundeffectwithplayer_p.h>

// NOLINTBEGIN(readability-convert-member-functions-to-static)

#ifdef Q_OS_MACOS
#  include <QtMultimediaTestLib/private/qcoreaudioaggregatedevice_p.h>
#  include <QtCore/quuid.h>
#endif

using namespace Qt::Literals;
using namespace std::chrono_literals;

class tst_QSoundEffect : public QObject
{
    Q_OBJECT
public:
    tst_QSoundEffect(QObject* parent=nullptr) : QObject(parent) {}

public slots:
    void init();
    void cleanup();

private slots:
    void initTestCase();
    void cleanupTestCase();
    void testSource();
    void testLooping();
    void testVolume();
    void testMuting();

    void testPlaying();
    void testStatus();
    void loopsRemaining_isUpdatedWhenPlaying();

    void testDestroyWhilePlaying();
    void testDestroyWhileRestartPlaying();

    void testSetSourceWhileLoading();
    void testSetSourceWhilePlaying();
    void testSupportedMimeTypes_data();
    void testSupportedMimeTypes();
    void testCorruptFile();

    void setAudioDevice_emitsSignalsInExpectedOrder_data();
    void setAudioDevice_emitsSignalsInExpectedOrder();

    void testQSoundEffectVoiceMonoToStereo();
    void testQSoundEffectVoiceStereoToMono();
    void testQSoundEffectVoiceSameChannels();
    void testQSoundEffectVoiceWithVolume();
    void testQSoundEffectVoiceSilentLeavesMixIntact_data();
    void testQSoundEffectVoiceSilentLeavesMixIntact();
    void testQSoundEffectVoiceLooping();

    void testSourceResolver();

    void changeDeviceBetweenPlay();
    void setAudioDevice_restoresOneVoicePerPlayingVoice();

    void getPlaybackEngine();
    void getPlaybackEngine_nullDevice();
    void getPlaybackEngine_invalidFormat();
#ifdef Q_OS_MACOS
    void removal_whilePlaying_data();
    void removal_whilePlaying();
    void removal_whileIdle_data();
    void removal_whileIdle();
    void play_afterRemoval_data();
    void play_afterRemoval();
    void play_afterReAdd_data();
    void play_afterReAdd();
    void play_afterFailedPlay_recovers();
#endif

private:
    QSoundEffect* sound;
    QUrl url; // test.wav: pcm_s16le, 48000 Hz, stereo, s16
    QUrl url2; // test_tone.wav: pcm_s16le, 44100 Hz, mono
    QUrl urlCorrupted; // test_corrupted.wav: corrupted

    SharedSamplePtr createTestSample(QSpan<const float> floats, const QAudioFormat &format)
    {
        QByteArray data(reinterpret_cast<const char *>(floats.data()),
                        floats.size() * sizeof(float));
        return std::make_shared<QSample>(data, format);
    }

    static QAudioFormat getFormat()
    {
        QAudioDevice device = QMediaDevices::defaultAudioOutput();
        auto format = device.preferredFormat();
        format.setSampleFormat(QAudioFormat::Float);
        if (format.channelCount() > 2) {
            format.setChannelCount(2);
            format.setChannelConfig(QAudioFormat::ChannelConfigStereo);
        }
        return format;
    }
};

void tst_QSoundEffect::init()
{
    sound = new QSoundEffect(this);
}

void tst_QSoundEffect::cleanup()
{
    // Destroying a playing effect emits signals; the lambdas connected by the test must not run
    // after the test function returned, so disconnect them first
    if (sound)
        QObject::disconnect(sound, nullptr, this, nullptr);
    delete sound;
    sound = nullptr;
}

void tst_QSoundEffect::cleanupTestCase()
{
#ifdef Q_OS_MACOS
    QCoreAudioAggregateDevice::removeStaleDevices();
#endif
}

void tst_QSoundEffect::initTestCase()
{
#ifdef Q_OS_MACOS
    QCoreAudioAggregateDevice::removeStaleDevices();
#endif

    // Only perform tests if audio device exists
    QStringList mimeTypes = sound->supportedMimeTypes();
    if (mimeTypes.empty())
        QSKIP("No audio devices available");

    QString testFileName = QStringLiteral("test.wav");
    QString fullPath = QFINDTESTDATA(testFileName);
    QVERIFY2(!fullPath.isEmpty(), qPrintable(QStringLiteral("Unable to locate ") + testFileName));
    url = QUrl::fromLocalFile(fullPath);

    testFileName = QStringLiteral("test_tone.wav");
    fullPath = QFINDTESTDATA(testFileName);
    QVERIFY2(!fullPath.isEmpty(), qPrintable(QStringLiteral("Unable to locate ") + testFileName));
    url2 = QUrl::fromLocalFile(fullPath);

    testFileName = QStringLiteral("test_corrupted.wav");
    fullPath = QFINDTESTDATA(testFileName);
    QVERIFY2(!fullPath.isEmpty(), qPrintable(QStringLiteral("Unable to locate ") + testFileName));
    urlCorrupted = QUrl::fromLocalFile(fullPath);

    sound = new QSoundEffect(this);

    QVERIFY(sound->source().isEmpty());
    QVERIFY(sound->loopCount() == 1);
    QVERIFY(sound->volume() == 1);
    QVERIFY(sound->isMuted() == false);
    sound = nullptr;
}

void tst_QSoundEffect::testSource()
{
    QSignalSpy readSignal(sound, &QSoundEffect::sourceChanged);

    sound->setSource(url);
    sound->setVolume(0.1f);

    QCOMPARE(sound->source(),url);
    QCOMPARE(readSignal.size(),1);

    QTestEventLoop::instance().enterLoop(1);
    sound->play();
    QTRY_COMPARE(sound->isPlaying(), false);
    QCOMPARE(sound->loopsRemaining(), 0);
}

void tst_QSoundEffect::testLooping()
{
    sound->setSource(url);
    QTRY_COMPARE(sound->status(), QSoundEffect::Ready);

    QSignalSpy readSignal_Count(sound, &QSoundEffect::loopCountChanged);
    QSignalSpy readSignal_Remaining(sound, &QSoundEffect::loopsRemainingChanged);

    sound->setLoopCount(3);
    sound->setVolume(0.1f);
    QCOMPARE(sound->loopCount(), 3);
    QCOMPARE(readSignal_Count.size(), 1);
    QCOMPARE(sound->loopsRemaining(), 0);
    QCOMPARE(readSignal_Remaining.size(), 0);

    sound->play();
    QVERIFY(readSignal_Remaining.size() > 0);

    // test.wav is about 200ms, wait until it has finished playing 3 times
    QTestEventLoop::instance().enterLoop(3);

    QTRY_COMPARE(sound->loopsRemaining(), 0);
    QCOMPARE(readSignal_Remaining.size(), 4);
    QTRY_VERIFY(!sound->isPlaying());

    // QTBUG-36643 (setting the loop count while playing should work)
    {
        readSignal_Count.clear();
        readSignal_Remaining.clear();

        sound->setLoopCount(10);
        QCOMPARE(sound->loopCount(), 10);
        QCOMPARE(readSignal_Count.size(), 1);
        QCOMPARE(sound->loopsRemaining(), 0);
        QCOMPARE(readSignal_Remaining.size(), 0);

        sound->play();
        QVERIFY(readSignal_Remaining.size() > 0);

        // wait for the sound to be played several times
        QTRY_VERIFY(sound->loopsRemaining() <= 7);
        QVERIFY(readSignal_Remaining.size() >= 3);
        readSignal_Count.clear();
        readSignal_Remaining.clear();

        // change the loop count while playing
        sound->setLoopCount(3);
        QCOMPARE(sound->loopCount(), 3);
        QCOMPARE(readSignal_Count.size(), 1);
        QCOMPARE(sound->loopsRemaining(), 3);
        QCOMPARE(readSignal_Remaining.size(), 1);

        // wait for all the loops to be completed
        QTRY_COMPARE(sound->loopsRemaining(), 0);
        QTRY_VERIFY(readSignal_Remaining.size() == 4);
        QTRY_VERIFY(!sound->isPlaying());
    }

    {
        readSignal_Count.clear();
        readSignal_Remaining.clear();

        sound->setLoopCount(QSoundEffect::Infinite);
        QCOMPARE(sound->loopCount(), int(QSoundEffect::Infinite));
        QCOMPARE(readSignal_Count.size(), 1);
        QCOMPARE(sound->loopsRemaining(), 0);
        QCOMPARE(readSignal_Remaining.size(), 0);

        sound->play();
        QTRY_COMPARE(sound->loopsRemaining(), int(QSoundEffect::Infinite));
        QCOMPARE(readSignal_Remaining.size(), 1);

        QTest::qWait(500);
        QVERIFY(sound->isPlaying());
        readSignal_Count.clear();
        readSignal_Remaining.clear();

        // Setting the loop count to 0 should play it one last time
        sound->setLoopCount(0);
        QCOMPARE(sound->loopCount(), 1);
        QCOMPARE(readSignal_Count.size(), 1);
        QCOMPARE(sound->loopsRemaining(), 1);
        QCOMPARE(readSignal_Remaining.size(), 1);

        QTRY_COMPARE(sound->loopsRemaining(), 0);
        QTRY_VERIFY(readSignal_Remaining.size() >= 2);
        QTRY_VERIFY(!sound->isPlaying());
    }
}

void tst_QSoundEffect::testVolume()
{
    QSignalSpy readSignal(sound, &QSoundEffect::volumeChanged);

    sound->setVolume(0.5);
    QCOMPARE(sound->volume(),0.5);

    QTRY_COMPARE(readSignal.size(),1);
}

void tst_QSoundEffect::testMuting()
{
    QSignalSpy readSignal(sound, &QSoundEffect::mutedChanged);

    sound->setMuted(true);
    QCOMPARE(sound->isMuted(),true);

    QTRY_COMPARE(readSignal.size(),1);
}

void tst_QSoundEffect::testPlaying()
{
    QSignalSpy playingChangedSignal(sound, &QSoundEffect::playingChanged);

    sound->setLoopCount(QSoundEffect::Infinite);
    sound->setVolume(0.1f);
    //valid source
    sound->setSource(url);
    QTestEventLoop::instance().enterLoop(1);
    sound->play();
    QTestEventLoop::instance().enterLoop(1);
    QTRY_COMPARE(sound->isPlaying(), true);
    QCOMPARE(playingChangedSignal.size(), 1);
    sound->stop();
    QCOMPARE(playingChangedSignal.size(), 2);

    //empty source
    playingChangedSignal.clear();
    sound->setSource(QUrl());
    QTestEventLoop::instance().enterLoop(1);
    sound->play();
    QTestEventLoop::instance().enterLoop(1);
    QTRY_COMPARE(sound->isPlaying(), false);
    QCOMPARE(playingChangedSignal.size(), 0);

    //invalid source
    sound->setSource(QUrl((QLatin1String("invalid source"))));
    QTest::ignoreMessage(QtMsgType::QtWarningMsg, QRegularExpression(".*Error decoding source.*"));
    QTestEventLoop::instance().enterLoop(1);
    sound->play();
    QTestEventLoop::instance().enterLoop(1);
    QTRY_COMPARE(sound->isPlaying(), false);

    sound->setLoopCount(1); // TODO: What if one of the tests fail?
}

void tst_QSoundEffect::testStatus()
{
    sound->setSource(QUrl());
    QCOMPARE(sound->status(), QSoundEffect::Null);

    //valid source
    sound->setSource(url);

    QTestEventLoop::instance().enterLoop(1);
    QCOMPARE(sound->status(), QSoundEffect::Ready);

    //empty source
    sound->setSource(QUrl());
    QTestEventLoop::instance().enterLoop(1);
    QCOMPARE(sound->status(), QSoundEffect::Null);

    //invalid source
    sound->setLoopCount(QSoundEffect::Infinite);

    sound->setSource(QUrl(QLatin1String("invalid source")));
    QTest::ignoreMessage(QtMsgType::QtWarningMsg, QRegularExpression(".*Error decoding source.*"));
    QTestEventLoop::instance().enterLoop(1);
    QCOMPARE(sound->status(), QSoundEffect::Error);
}

void tst_QSoundEffect::loopsRemaining_isUpdatedWhenPlaying()
{
    sound->setSource(url);
    QTRY_COMPARE(sound->status(), QSoundEffect::Ready);
    sound->setLoopCount(3);

    QSignalSpy loopsRemaining(sound, &QSoundEffect::loopsRemainingChanged);
    QCOMPARE(sound->loopsRemaining(), 0);
    sound->play();

    QTRY_COMPARE(sound->loopsRemaining(), 0);
    QCOMPARE(loopsRemaining.size(), 4);
}

void tst_QSoundEffect::testDestroyWhilePlaying()
{
    QSoundEffect *instance = new QSoundEffect();
    instance->setSource(url);
    instance->setVolume(0.1f);
    QTestEventLoop::instance().enterLoop(1);
    instance->play();
    QTest::qWait(100);
    delete instance;
    QTestEventLoop::instance().enterLoop(1);
}

void tst_QSoundEffect::testDestroyWhileRestartPlaying()
{
    QSoundEffect *instance = new QSoundEffect();
    instance->setSource(url);
    instance->setVolume(0.1f);
    QTestEventLoop::instance().enterLoop(1);
    instance->play();
    QTRY_COMPARE(instance->isPlaying(), false);
    //restart playing
    instance->play();
    delete instance;
    QTestEventLoop::instance().enterLoop(1);
}

void tst_QSoundEffect::testSetSourceWhileLoading()
{
    for (int i = 0; i < 2; i++) {
        sound->setSource(url);
        QVERIFY(sound->status() == QSoundEffect::Loading || sound->status() == QSoundEffect::Ready);
        sound->setSource(url); // set same source again
        QVERIFY(sound->status() == QSoundEffect::Loading || sound->status() == QSoundEffect::Ready);
        QTRY_COMPARE(sound->status(), QSoundEffect::Ready); // make sure it switches to ready state
        sound->play();
        QVERIFY(sound->isPlaying());

        sound->setSource(QUrl());
        QCOMPARE(sound->status(), QSoundEffect::Null);

        sound->setSource(url2);
        QVERIFY(sound->status() == QSoundEffect::Loading || sound->status() == QSoundEffect::Ready);
        sound->setSource(url); // set different source
        QVERIFY(sound->status() == QSoundEffect::Loading || sound->status() == QSoundEffect::Ready);
        QTRY_COMPARE(sound->status(), QSoundEffect::Ready);
        sound->play();
        QVERIFY(sound->isPlaying());
        sound->stop();

        sound->setSource(QUrl());
        QCOMPARE(sound->status(), QSoundEffect::Null);
    }
}

void tst_QSoundEffect::testSetSourceWhilePlaying()
{
    for (int i = 0; i < 2; i++) {
        sound->setSource(url);
        QTRY_COMPARE(sound->status(), QSoundEffect::Ready);
        sound->play();
        QVERIFY(sound->isPlaying());
        sound->setSource(url); // set same source again
        QCOMPARE(sound->status(), QSoundEffect::Ready);
        QVERIFY(sound->isPlaying()); // playback doesn't stop, URL is the same
        sound->play();
        QVERIFY(sound->isPlaying());

        sound->setSource(QUrl());
        QCOMPARE(sound->status(), QSoundEffect::Null);

        sound->setSource(url2);
        QTRY_COMPARE(sound->status(), QSoundEffect::Ready);
        sound->play();
        QVERIFY(sound->isPlaying());
        sound->setSource(url); // set different source
        QTRY_COMPARE(sound->status(), QSoundEffect::Ready);
        QVERIFY(!sound->isPlaying()); // playback stops, URL is different
        sound->play();
        QVERIFY(sound->isPlaying());
        sound->stop();

        sound->setSource(QUrl());
        QCOMPARE(sound->status(), QSoundEffect::Null);
    }
}

void tst_QSoundEffect::testSupportedMimeTypes_data()
{
    // Verify also passing of audio device info as parameter
    QTest::addColumn<QSoundEffect*>("instance");
    QTest::newRow("without QAudioDevice") << sound;
    QAudioDevice deviceInfo(QMediaDevices::defaultAudioOutput());
    QTest::newRow("with QAudioDevice")    << new QSoundEffect(deviceInfo, this);
}

void tst_QSoundEffect::testSupportedMimeTypes()
{
    QFETCH(QSoundEffect*, instance);
    QStringList mimeTypes = instance->supportedMimeTypes();
    QVERIFY(!mimeTypes.empty());
    QVERIFY(mimeTypes.indexOf(QLatin1String("audio/wav")) != -1 ||
            mimeTypes.indexOf(QLatin1String("audio/x-wav")) != -1 ||
            mimeTypes.indexOf(QLatin1String("audio/wave")) != -1 ||
            mimeTypes.indexOf(QLatin1String("audio/x-pn-wav")) != -1);
}

void tst_QSoundEffect::testCorruptFile()
{
    using namespace Qt::Literals;
    auto expectedMessagePattern =
            QRegularExpression(uR"(^QSoundEffect.*: Error decoding source .*$)"_s);

    for (int i = 0; i < 10; i++) {
        QSignalSpy statusSpy(sound, &QSoundEffect::statusChanged);
        QTest::ignoreMessage(QtMsgType::QtWarningMsg, expectedMessagePattern);

        sound->setSource(urlCorrupted);
        QVERIFY(!sound->isPlaying());
        QVERIFY(sound->status() == QSoundEffect::Loading || sound->status() == QSoundEffect::Error);
        QTRY_COMPARE(sound->status(), QSoundEffect::Error);
        QCOMPARE(statusSpy.size(), 2);
        sound->play();
        QVERIFY(!sound->isPlaying());

        sound->setSource(url);
        QTRY_COMPARE(sound->status(), QSoundEffect::Ready);
        sound->play();
        QVERIFY(sound->isPlaying());
    }
}

void tst_QSoundEffect::setAudioDevice_emitsSignalsInExpectedOrder_data()
{
    QTest::addColumn<bool>("while_playing");
    QTest::addColumn<bool>("with_source");
    QTest::addColumn<QStringList>("expectedSignals");
    QSoundEffect sfx(this);

    if (dynamic_cast<QSoundEffectPrivateSynchronous *>(QSoundEffectPrivate::get(&sfx))) {
        QTest::addRow("while_playing")
                << true << true
                << QStringList{ u"playingChanged"_s, u"playingChanged"_s, u"audioDeviceChanged"_s };
    } else {
        QTest::addRow("while_playing")
                << true << true << QStringList{ u"playingChanged"_s, u"audioDeviceChanged"_s };
    }
    QTest::addRow("while_stopped, with source")
            << false << true << QStringList{ u"audioDeviceChanged"_s };
    QTest::addRow("while_stopped, without source")
            << false << false << QStringList{ u"audioDeviceChanged"_s };
}

void tst_QSoundEffect::setAudioDevice_emitsSignalsInExpectedOrder()
{
    // Arrange
    QList outputs = QMediaDevices::audioOutputs();
    if (outputs.size() < 2)
        QSKIP("Needs at least 2 audioOuputs");

    QFETCH(bool, while_playing);
    QFETCH(bool, with_source);
    QFETCH(QStringList, expectedSignals);

    // Track the order of emitted signals by appending them to a list
    QStringList emittedSignals;
    connect(sound, &QSoundEffect::audioDeviceChanged, this, [&emittedSignals]() {
        emittedSignals.append(u"audioDeviceChanged"_s);
    });
    connect(sound, &QSoundEffect::playingChanged, this, [&emittedSignals]() {
        emittedSignals.append(u"playingChanged"_s);
    });
    connect(sound, &QSoundEffect::statusChanged, this, [&emittedSignals]() {
        emittedSignals.append(u"statusChanged"_s);
    });

    // Set source or not based on test data
    if (with_source)
        sound->setSource(url2); // Long tone to prevent playback to stop before test finishes
    QTRY_COMPARE(sound->isLoaded(), with_source);

    // Start playback or not based on test data
    if (while_playing) {
        sound->play();
    }
    QTRY_COMPARE(sound->isPlaying(), while_playing);

    QAudioDevice nonDefaultDevice = [&] {
        if (!outputs[0].isDefault())
            return outputs[0];
        return outputs[1];
    }();

    emittedSignals.clear();

    // Act
    sound->setAudioDevice(nonDefaultDevice);

    // Assert
    QTRY_VERIFY(sound->isPlaying() == while_playing); // Verify that playback state didn't change
    QCOMPARE(emittedSignals, expectedSignals);
}

using QtMultimediaPrivate::QSoundEffectVoice;
using QtMultimediaPrivate::VoiceId;

void tst_QSoundEffect::testQSoundEffectVoiceMonoToStereo()
{
    std::array<float, 2> sampleData = { 1.0f, 0.5f };
    QAudioFormat sampleFormat;
    sampleFormat.setSampleFormat(QAudioFormat::Float);
    sampleFormat.setChannelCount(1);
    sampleFormat.setSampleRate(44100);
    auto sample = createTestSample(sampleData, sampleFormat);

    QAudioFormat engineFormat = sampleFormat;
    engineFormat.setChannelCount(2);

    QSoundEffectVoice voice(VoiceId{ 0 }, sample, 1.0f, false, 1, engineFormat);

    std::array<float, 4> buffer = { 0.0f, 0.0f, 0.0f, 0.0f };
    qsizetype played = voice.playVoice(buffer);

    QCOMPARE(played, 2);
    QCOMPARE(buffer[0], 1.0f);
    QCOMPARE(buffer[1], 1.0f);
    QCOMPARE(buffer[2], 0.5f);
    QCOMPARE(buffer[3], 0.5f);
}

void tst_QSoundEffect::testQSoundEffectVoiceStereoToMono()
{
    std::array<float, 4> sampleData = { 1.0f, 0.2f, 0.5f, 0.3f };
    QAudioFormat sampleFormat;
    sampleFormat.setSampleFormat(QAudioFormat::Float);
    sampleFormat.setChannelCount(2);
    sampleFormat.setSampleRate(44100);
    auto sample = createTestSample(sampleData, sampleFormat);

    QAudioFormat engineFormat = sampleFormat;
    engineFormat.setChannelCount(1);

    QSoundEffectVoice voice(VoiceId{ 0 }, sample, 1.0f, false, 1, engineFormat);

    std::array<float, 2> buffer = { 0.0f, 0.0f };
    qsizetype played = voice.playVoice(buffer);

    QCOMPARE(played, 2);
    QCOMPARE(buffer[0], 0.6f);
    QCOMPARE(buffer[1], 0.4f);
}

void tst_QSoundEffect::testQSoundEffectVoiceSameChannels()
{
    std::array<float, 2> sampleData = { 1.0f, 0.5f };
    QAudioFormat sampleFormat;
    sampleFormat.setSampleFormat(QAudioFormat::Float);
    sampleFormat.setChannelCount(1);
    sampleFormat.setSampleRate(44100);
    auto sample = createTestSample(sampleData, sampleFormat);

    QAudioFormat engineFormat = sampleFormat; // Same channels

    QSoundEffectVoice voice(VoiceId{ 0 }, sample, 1.0f, false, 1, engineFormat);

    std::array<float, 2> buffer = { 0.0f, 0.0f };
    qsizetype played = voice.playVoice(buffer);

    QCOMPARE(played, 2);
    QCOMPARE(buffer[0], 1.0f);
    QCOMPARE(buffer[1], 0.5f);
}

void tst_QSoundEffect::testQSoundEffectVoiceWithVolume()
{
    std::array<float, 2> sampleData = { 1.0f, 0.5f };
    QAudioFormat sampleFormat;
    sampleFormat.setSampleFormat(QAudioFormat::Float);
    sampleFormat.setChannelCount(1);
    sampleFormat.setSampleRate(44100);
    auto sample = createTestSample(sampleData, sampleFormat);

    QAudioFormat engineFormat = sampleFormat;
    engineFormat.setChannelCount(2);

    QSoundEffectVoice voice(VoiceId{ 0 }, sample, 0.5f, false, 1, engineFormat);

    std::array<float, 4> buffer = { 0.0f, 0.0f, 0.0f, 0.0f };
    qsizetype played = voice.playVoice(buffer);

    QCOMPARE(played, 2);
    QCOMPARE(buffer[0], 0.5f);
    QCOMPARE(buffer[1], 0.5f);
    QCOMPARE(buffer[2], 0.25f);
    QCOMPARE(buffer[3], 0.25f);
}

void tst_QSoundEffect::testQSoundEffectVoiceSilentLeavesMixIntact_data()
{
    QTest::addColumn<float>("volume");
    QTest::addColumn<bool>("muted");

    QTest::newRow("muted") << 1.0f << true;
    QTest::newRow("zeroVolume") << 0.0f << false;
}

void tst_QSoundEffect::testQSoundEffectVoiceSilentLeavesMixIntact()
{
    QFETCH(float, volume);
    QFETCH(bool, muted);

    std::array<float, 2> sampleData = { 1.0f, 0.5f };
    QAudioFormat sampleFormat;
    sampleFormat.setSampleFormat(QAudioFormat::Float);
    sampleFormat.setChannelCount(1);
    sampleFormat.setSampleRate(44100);
    auto sample = createTestSample(sampleData, sampleFormat);

    QAudioFormat engineFormat = sampleFormat;
    engineFormat.setChannelCount(2);

    QSoundEffectVoice voice(VoiceId{ 0 }, sample, volume, muted, 1, engineFormat);

    std::array<float, 4> buffer = { 0.25f, -0.5f, 0.75f, -0.125f };
    qsizetype played = voice.playVoice(buffer);

    QCOMPARE(played, 2);
    QCOMPARE(buffer[0], 0.25f);
    QCOMPARE(buffer[1], -0.5f);
    QCOMPARE(buffer[2], 0.75f);
    QCOMPARE(buffer[3], -0.125f);
}

void tst_QSoundEffect::testQSoundEffectVoiceLooping()
{
    std::array<float, 2> sampleData = { 1.0f, 0.5f };
    QAudioFormat sampleFormat;
    sampleFormat.setSampleFormat(QAudioFormat::Float);
    sampleFormat.setChannelCount(1);
    sampleFormat.setSampleRate(44100);
    auto sample = createTestSample(sampleData, sampleFormat);

    QAudioFormat engineFormat = sampleFormat;

    QSoundEffectVoice voice(VoiceId{ 0 }, sample, 1.0f, false, 2, engineFormat);

    // Buffer large enough for 2 loops: 2 frames * 1 channel * 2 loops = 4 samples
    std::array<float, 4> buffer = { 0.0f, 0.0f, 0.0f, 0.0f };

    // Check initial
    QCOMPARE(voice.loopsRemaining(), 2);

    // Spy on signal
    using namespace QtMultimediaPrivate;
    QSignalSpy spy(&voice.m_currentLoopChanged, &QAutoResetEvent::activated);

    // Play
    VoicePlayResult result = voice.play(buffer);

    QCOMPARE(result, VoicePlayResult::Finished);
    QCOMPARE(voice.loopsRemaining(), 0);
    QTRY_VERIFY(spy.size() == 1); // Wait for signal

    // Check buffer: should have the sample repeated
    QCOMPARE(buffer[0], 1.0f);
    QCOMPARE(buffer[1], 0.5f);
    QCOMPARE(buffer[2], 1.0f);
    QCOMPARE(buffer[3], 0.5f);
}

void tst_QSoundEffect::testSourceResolver()
{
    using namespace QtMultimediaTest;

    QSoundEffect sound;
    auto *d = QSoundEffectPrivate::get(&sound);

    auto mock = std::make_unique<MockSourceResolver>(QUrl(u"mock://resolved"_s));
    MockSourceResolver *mockPtr = mock.get();
    d->m_sourceResolver = std::move(mock);

    QTest::ignoreMessage(QtWarningMsg, "QSoundEffect: Error decoding source mock://resolved");

    sound.setSource(QUrl(u"original://test"_s));

    QCOMPARE(mockPtr->m_callCount, 1);
    QCOMPARE(mockPtr->m_lastInput, QUrl(u"original://test"_s));

    // wait for loader thread to finish
    QTRY_COMPARE_NE(sound.status(), QSoundEffect::Loading);

    QCOMPARE(sound.source(), QUrl(u"original://test"_s));
}

void tst_QSoundEffect::changeDeviceBetweenPlay()
{
    QList outputs = QMediaDevices::audioOutputs();
    if (outputs.size() < 2)
        QSKIP("Needs at least 2 audioOuputs");

    sound->setAudioDevice(outputs[0]);

    sound->setSource(url);
    // wait for async load before playing
    QTRY_COMPARE(sound->status(), QSoundEffect::Ready);
    sound->play();
    QTest::qWait(20ms); // give the engine a bit of time to start playback
    sound->stop();

    sound->setAudioDevice(outputs[1]);
    sound->setSource(url2);
    sound->play();
}

using QRtAudioEngine = QtMultimediaPrivate::QRtAudioEngine;
using QSoundEffectPrivateWithPlayer = QtMultimediaPrivate::QSoundEffectPrivateWithPlayer;

void tst_QSoundEffect::setAudioDevice_restoresOneVoicePerPlayingVoice()
{
    QList outputs = QMediaDevices::audioOutputs();
    if (outputs.size() < 2)
        QSKIP("Needs at least 2 audioOuputs");

    auto *effect = dynamic_cast<QSoundEffectPrivateWithPlayer *>(QSoundEffectPrivate::get(sound));
    if (!effect)
        QSKIP("Needs the QRtAudioEngine backed QSoundEffect");

    sound->setAudioDevice(outputs[0]);
    sound->setVolume(0.1f);
    sound->setLoopCount(QSoundEffect::Infinite);
    sound->setSource(url2);
    QTRY_COMPARE(sound->status(), QSoundEffect::Ready);
    sound->play();
    QTRY_VERIFY(sound->isPlaying());

    QCOMPARE(effect->voices().size(), size_t(1));
    QCOMPARE((*effect->voices().begin())->m_engineFormat, effect->player()->audioSink().format());

    sound->setAudioDevice(outputs[1]);
    QCOMPARE(effect->voices().size(), size_t(1));
    QCOMPARE((*effect->voices().begin())->m_engineFormat, effect->player()->audioSink().format());

    sound->setAudioDevice(outputs[0]);
    QCOMPARE(effect->voices().size(), size_t(1));
    QCOMPARE((*effect->voices().begin())->m_engineFormat, effect->player()->audioSink().format());

    sound->stop();
}

void tst_QSoundEffect::getPlaybackEngine()
{
    QSKIP_OHOS("OH_AudioRenderer_Pause does not propagate SuspendedState through QAudioSink::state()");
    std::shared_ptr<QRtAudioEngine> engine = QSoundEffectPrivateWithPlayer::getEngineFor(
            QMediaDevices::defaultAudioOutput(), getFormat());

    // the sink starts suspended
    QTRY_COMPARE(engine->audioSink().state(), QAudio::SuspendedState);
}

void tst_QSoundEffect::getPlaybackEngine_nullDevice()
{
    QTest::ignoreMessage(QtMsgType::QtWarningMsg,
                         "QRtAudioEngine needs to be called with a valid device");

    std::shared_ptr<QRtAudioEngine> engine =
            QSoundEffectPrivateWithPlayer::getEngineFor(QAudioDevice(), QAudioFormat());
    QCOMPARE(engine, nullptr);
}

void tst_QSoundEffect::getPlaybackEngine_invalidFormat()
{
    QTest::ignoreMessage(QtMsgType::QtWarningMsg, "QRtAudioEngine requires floating point samples");

    std::shared_ptr<QRtAudioEngine> engine = QSoundEffectPrivateWithPlayer::getEngineFor(
            QMediaDevices::defaultAudioOutput(), QAudioFormat());
    QCOMPARE(engine, nullptr);
}

#ifdef Q_OS_MACOS
static QSoundEffectPrivateWithPlayer *playerPrivate(QSoundEffect &sfx)
{
    return dynamic_cast<QSoundEffectPrivateWithPlayer *>(QSoundEffectPrivate::get(&sfx));
}

// Explicit rows bind the effect to a private aggregate. Default rows use a public aggregate
// and make it the system default, so the effect follows the default device
static QCoreAudioAggregateDevice::Visibility visibilityFor(bool explicitDevice)
{
    return explicitDevice ? QCoreAudioAggregateDevice::Visibility::Private
                          : QCoreAudioAggregateDevice::Visibility::Public;
}

void tst_QSoundEffect::removal_whilePlaying_data()
{
    QTest::addColumn<bool>("explicitDevice");
    QTest::newRow("explicit") << true;
    QTest::newRow("default") << false;
}

void tst_QSoundEffect::removal_whilePlaying()
{
    QFETCH(bool, explicitDevice);

    auto aggregate = QCoreAudioAggregateDevice::create(QCoreAudioAggregateDevice::Direction::Output,
                                                       visibilityFor(explicitDevice));
    if (!aggregate)
        QSKIP("Could not create a CoreAudio aggregate device");
    const auto device = aggregate->waitForQtDevice(5s);
    if (!device)
        QSKIP("The CoreAudio aggregate device was not listed by QMediaDevices");
    if (!explicitDevice && !aggregate->makeSystemDefault())
        QSKIP("CoreAudio refused to make the aggregate device the default output");

    QSoundEffect sfx;
    if (explicitDevice)
        sfx.setAudioDevice(*device);
    sfx.setSource(url2);
    QTRY_COMPARE(sfx.status(), QSoundEffect::Ready);
    sfx.setLoopCount(QSoundEffect::Infinite);
    sfx.setVolume(0.f);

    auto *priv = playerPrivate(sfx);
    if (!priv)
        QSKIP("The callback-based QSoundEffect backend is not in use");

    QSignalSpy playingSpy(&sfx, &QSoundEffect::playingChanged);
    sfx.play();
    QTRY_VERIFY(sfx.isPlaying());
    const std::shared_ptr<QRtAudioEngine> engine = priv->player();

    QVERIFY(aggregate->destroyAndWaitForDisconnectNotification(5s));

    if (explicitDevice) {
        QTRY_VERIFY_WITH_TIMEOUT(!sfx.isPlaying(), 5s);
        QTRY_COMPARE_WITH_TIMEOUT(engine->audioState(), QtAudio::StoppedState, 5s);
        QCOMPARE(sfx.status(), QSoundEffect::Ready);
        QCOMPARE(playingSpy.size(), 2); // true, then false
    } else {
        // The default device changed, so QSoundEffect moves to the new default engine and
        // the playing voice moves with it
        QTRY_VERIFY_WITH_TIMEOUT(priv->player() != engine, 5s);
        QCOMPARE(sfx.status(), QSoundEffect::Ready);
        QTRY_VERIFY_WITH_TIMEOUT(sfx.isPlaying(), 5s);
    }
}

void tst_QSoundEffect::removal_whileIdle_data()
{
    removal_whilePlaying_data();
}

void tst_QSoundEffect::removal_whileIdle()
{
    QFETCH(bool, explicitDevice);

    auto aggregate = QCoreAudioAggregateDevice::create(QCoreAudioAggregateDevice::Direction::Output,
                                                       visibilityFor(explicitDevice));
    if (!aggregate)
        QSKIP("Could not create a CoreAudio aggregate device");
    const auto device = aggregate->waitForQtDevice(5s);
    if (!device)
        QSKIP("The CoreAudio aggregate device was not listed by QMediaDevices");
    if (!explicitDevice && !aggregate->makeSystemDefault())
        QSKIP("CoreAudio refused to make the aggregate device the default output");

    QSoundEffect sfx;
    if (explicitDevice)
        sfx.setAudioDevice(*device);
    sfx.setSource(url2);
    QTRY_COMPARE(sfx.status(), QSoundEffect::Ready);

    auto *priv = playerPrivate(sfx);
    if (!priv)
        QSKIP("The callback-based QSoundEffect backend is not in use");
    const std::shared_ptr<QRtAudioEngine> engine = priv->player();

    QSignalSpy playingSpy(&sfx, &QSoundEffect::playingChanged);
    QSignalSpy statusSpy(&sfx, &QSoundEffect::statusChanged);

    QVERIFY(aggregate->destroyAndWaitForDisconnectNotification(5s));

    if (!explicitDevice)
        QTRY_VERIFY_WITH_TIMEOUT(priv->player() != engine, 5s);

    // No playback was requested, so the effect must not report any change
    QTest::qWait(200ms);
    QCOMPARE(playingSpy.size(), 0);
    QCOMPARE(statusSpy.size(), 0);
    QCOMPARE(sfx.status(), QSoundEffect::Ready);
    QVERIFY(!sfx.isPlaying());
}

void tst_QSoundEffect::play_afterRemoval_data()
{
    removal_whilePlaying_data();
}

void tst_QSoundEffect::play_afterRemoval()
{
    QFETCH(bool, explicitDevice);

    auto aggregate = QCoreAudioAggregateDevice::create(QCoreAudioAggregateDevice::Direction::Output,
                                                       visibilityFor(explicitDevice));
    if (!aggregate)
        QSKIP("Could not create a CoreAudio aggregate device");
    const auto device = aggregate->waitForQtDevice(5s);
    if (!device)
        QSKIP("The CoreAudio aggregate device was not listed by QMediaDevices");
    if (!explicitDevice && !aggregate->makeSystemDefault())
        QSKIP("CoreAudio refused to make the aggregate device the default output");

    QSoundEffect sfx;
    if (explicitDevice)
        sfx.setAudioDevice(*device);
    sfx.setSource(url2);
    QTRY_COMPARE(sfx.status(), QSoundEffect::Ready);
    sfx.setLoopCount(QSoundEffect::Infinite);
    sfx.setVolume(0.f);

    auto *priv = playerPrivate(sfx);
    if (!priv)
        QSKIP("The callback-based QSoundEffect backend is not in use");

    sfx.play();
    QTRY_VERIFY(sfx.isPlaying());
    const std::shared_ptr<QRtAudioEngine> engine = priv->player();

    QVERIFY(aggregate->destroyAndWaitForDisconnectNotification(5s));
    if (explicitDevice)
        QTRY_VERIFY_WITH_TIMEOUT(!sfx.isPlaying(), 5s);
    else
        QTRY_VERIFY_WITH_TIMEOUT(priv->player() != engine, 5s);

    sfx.play();

    if (explicitDevice) {
        // The device is gone, so the effect must not claim to play on a dead engine
        QTRY_VERIFY_WITH_TIMEOUT(sfx.status() == QSoundEffect::Error || !sfx.isPlaying(), 5s);
    } else {
        QTRY_VERIFY_WITH_TIMEOUT(sfx.isPlaying(), 5s);
        QTRY_COMPARE_WITH_TIMEOUT(priv->player()->audioState(), QtAudio::ActiveState, 5s);
    }
}

void tst_QSoundEffect::play_afterReAdd_data()
{
    removal_whilePlaying_data();
}

void tst_QSoundEffect::play_afterReAdd()
{
    QFETCH(bool, explicitDevice);

    // The same identity gives the same device name and UID, so the re-added aggregate is the
    // same QAudioDevice as the one that was removed
    const QString identity = QUuid::createUuid().toString(QUuid::Id128);

    auto first = QCoreAudioAggregateDevice::create(QCoreAudioAggregateDevice::Direction::Output,
                                                   identity, visibilityFor(explicitDevice));
    if (!first)
        QSKIP("Could not create a CoreAudio aggregate device");
    const auto firstDevice = first->waitForQtDevice(5s);
    if (!firstDevice)
        QSKIP("The CoreAudio aggregate device was not listed by QMediaDevices");
    if (!explicitDevice && !first->makeSystemDefault())
        QSKIP("CoreAudio refused to make the aggregate device the default output");

    QSoundEffect sfx;
    if (explicitDevice)
        sfx.setAudioDevice(*firstDevice);
    sfx.setSource(url2);
    QTRY_COMPARE(sfx.status(), QSoundEffect::Ready);
    sfx.setLoopCount(QSoundEffect::Infinite);
    sfx.setVolume(0.f);

    auto *priv = playerPrivate(sfx);
    if (!priv)
        QSKIP("The callback-based QSoundEffect backend is not in use");

    sfx.play();
    QTRY_VERIFY(sfx.isPlaying());
    const std::shared_ptr<QRtAudioEngine> engine = priv->player();

    QVERIFY(first->destroyAndWaitForDisconnectNotification(5s));
    QTRY_VERIFY_WITH_TIMEOUT(!QMediaDevices::audioOutputs().contains(*firstDevice), 5s);
    if (explicitDevice)
        QTRY_VERIFY_WITH_TIMEOUT(!sfx.isPlaying(), 5s);

    auto second = QCoreAudioAggregateDevice::create(QCoreAudioAggregateDevice::Direction::Output,
                                                    identity, visibilityFor(explicitDevice));
    QVERIFY(second);
    const auto secondDevice = second->waitForQtDevice(5s);
    QVERIFY(secondDevice);
    QCOMPARE(*secondDevice, *firstDevice);
    if (!explicitDevice)
        QVERIFY(second->makeSystemDefault());

    sfx.play();

    QTRY_VERIFY_WITH_TIMEOUT(sfx.isPlaying(), 5s);
    QTRY_COMPARE_WITH_TIMEOUT(priv->player()->audioState(), QtAudio::ActiveState, 5s);
    QVERIFY(priv->player() != engine);
}

void tst_QSoundEffect::play_afterFailedPlay_recovers()
{
    const QString identity = QUuid::createUuid().toString(QUuid::Id128);

    auto first = QCoreAudioAggregateDevice::create(QCoreAudioAggregateDevice::Direction::Output,
                                                   identity);
    if (!first)
        QSKIP("Could not create a CoreAudio aggregate device");
    const auto firstDevice = first->waitForQtDevice(5s);
    if (!firstDevice)
        QSKIP("The CoreAudio aggregate device was not listed by QMediaDevices");

    QSoundEffect sfx;
    sfx.setAudioDevice(*firstDevice);
    sfx.setSource(url2);
    QTRY_COMPARE(sfx.status(), QSoundEffect::Ready);
    sfx.setLoopCount(QSoundEffect::Infinite);
    sfx.setVolume(0.f);

    auto *priv = playerPrivate(sfx);
    if (!priv)
        QSKIP("The callback-based QSoundEffect backend is not in use");

    sfx.play();
    QTRY_VERIFY(sfx.isPlaying());

    // The device is removed, then a play() fails and leaves the effect in Error
    QVERIFY(first->destroyAndWaitForDisconnectNotification(5s));
    QTRY_VERIFY_WITH_TIMEOUT(!QMediaDevices::audioOutputs().contains(*firstDevice), 5s);
    QTRY_VERIFY_WITH_TIMEOUT(!sfx.isPlaying(), 5s);

    sfx.play();
    QCOMPARE(sfx.status(), QSoundEffect::Error);

    // The device is back: the next play() must recover without setSource() or setAudioDevice()
    auto second = QCoreAudioAggregateDevice::create(QCoreAudioAggregateDevice::Direction::Output,
                                                    identity);
    QVERIFY(second);
    const auto secondDevice = second->waitForQtDevice(5s);
    QVERIFY(secondDevice);
    QCOMPARE(*secondDevice, *firstDevice);

    sfx.play();

    QCOMPARE(sfx.status(), QSoundEffect::Ready);
    QTRY_VERIFY_WITH_TIMEOUT(sfx.isPlaying(), 5s);
    QTRY_COMPARE_WITH_TIMEOUT(priv->player()->audioState(), QtAudio::ActiveState, 5s);
}

#endif // Q_OS_MACOS

QTEST_MAIN(tst_QSoundEffect)

#include "tst_qsoundeffect.moc"
