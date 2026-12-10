// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

#include "qmockintegration.h"

#include <QtTest/qsignalspy.h>
#include <QtTest/qtest.h>
#include <QtMultimedia/qvideoframe.h>
#include <QtMultimedia/qvideoframeformat.h>
#include <QtMultimedia/qvideosink.h>

// NOLINTBEGIN(readability-convert-member-functions-to-static)

Q_ENABLE_MOCK_MULTIMEDIA_PLUGIN

using namespace Qt::StringLiterals;

class tst_QVideoSink : public QObject
{
    Q_OBJECT

public slots:
    void cleanup() { QMockIntegration::instance()->resetInstance(); }

private slots:
    void setVideoFrame_emitsVideoFrameChanged_whenFrameIsValid();
    void setVideoFrame_emitsOnce_whenSameFrameIsSetTwice();
    void setVideoFrame_doesNotEmit_whenDefaultFrameIsSetOnNewSink();
    void setVideoFrame_emitsOnce_whenDefaultFrameIsSetTwiceAfterValidFrame();
    void setVideoFrame_emitsOnce_whenDefaultFrameIsSetTwiceWithSubtitleText();
};

namespace {

[[nodiscard]] QVideoFrame makeValidFrame()
{
    return QVideoFrame(QVideoFrameFormat(QSize(16, 16), QVideoFrameFormat::Format_ARGB8888));
}

} // namespace

void tst_QVideoSink::setVideoFrame_emitsVideoFrameChanged_whenFrameIsValid()
{
    QVideoSink sink;
    QSignalSpy spy(&sink, &QVideoSink::videoFrameChanged);
    QVideoFrame frame = makeValidFrame();

    sink.setVideoFrame(frame);

    QCOMPARE(spy.size(), 1);
    QCOMPARE(spy.at(0).at(0).value<QVideoFrame>(), frame);
    QCOMPARE(sink.videoFrame(), frame);
}

void tst_QVideoSink::setVideoFrame_emitsOnce_whenSameFrameIsSetTwice()
{
    QVideoSink sink;
    QSignalSpy spy(&sink, &QVideoSink::videoFrameChanged);
    QVideoFrame frame = makeValidFrame();

    sink.setVideoFrame(frame);
    sink.setVideoFrame(frame);

    QCOMPARE(spy.size(), 1);
}

void tst_QVideoSink::setVideoFrame_doesNotEmit_whenDefaultFrameIsSetOnNewSink()
{
    QVideoSink sink;
    QSignalSpy spy(&sink, &QVideoSink::videoFrameChanged);

    sink.setVideoFrame(QVideoFrame());
    sink.setVideoFrame(QVideoFrame());

    QCOMPARE(spy.size(), 0);
    QCOMPARE(sink.videoFrame(), QVideoFrame());
}

void tst_QVideoSink::setVideoFrame_emitsOnce_whenDefaultFrameIsSetTwiceAfterValidFrame()
{
    QVideoSink sink;
    sink.setVideoFrame(makeValidFrame());
    QSignalSpy spy(&sink, &QVideoSink::videoFrameChanged);

    sink.setVideoFrame(QVideoFrame());
    sink.setVideoFrame(QVideoFrame());

    QCOMPARE(spy.size(), 1);
    QCOMPARE(spy.at(0).at(0).value<QVideoFrame>(), QVideoFrame());
    QCOMPARE(sink.videoFrame(), QVideoFrame());
}

void tst_QVideoSink::setVideoFrame_emitsOnce_whenDefaultFrameIsSetTwiceWithSubtitleText()
{
    QVideoSink sink;
    sink.setSubtitleText(u"subtitle"_s);
    sink.setVideoFrame(makeValidFrame());
    QSignalSpy spy(&sink, &QVideoSink::videoFrameChanged);

    sink.setVideoFrame(QVideoFrame());
    sink.setVideoFrame(QVideoFrame());

    QCOMPARE(spy.size(), 1);
    QCOMPARE(sink.videoFrame(), QVideoFrame());
}

QTEST_MAIN(tst_QVideoSink)

#include "tst_qvideosink.moc"
