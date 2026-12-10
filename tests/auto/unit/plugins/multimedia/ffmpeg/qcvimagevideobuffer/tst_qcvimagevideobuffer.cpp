// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

#include <QtFFmpegMediaPluginImpl/private/qcvimagevideobuffer_p.h>

#include <QtMultimedia/private/qavfhelpers_p.h>
#include <QtMultimedia/private/qvideoframe_p.h>

#include <QtTest/qtest.h>

#include <CoreVideo/CoreVideo.h>

#include <algorithm>
#include <memory>

// NOLINTBEGIN(readability-convert-member-functions-to-static)

class tst_QCVImageVideoBuffer : public QObject
{
    Q_OBJECT

private slots:
    void copyToCpuMemory_roundTripsPixelData_whenGivenNV12Buffer();
};

void tst_QCVImageVideoBuffer::copyToCpuMemory_roundTripsPixelData_whenGivenNV12Buffer()
{
    const QSize size(64, 64);

    CVPixelBufferRef rawBuffer = nullptr;
    QCOMPARE(CVPixelBufferCreate(kCFAllocatorDefault, size.width(), size.height(),
                                 kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, nullptr,
                                 &rawBuffer),
             kCVReturnSuccess);
    auto pixelBuffer = QAVFHelpers::QSharedCVPixelBuffer(
            rawBuffer, QAVFHelpers::QSharedCVPixelBuffer::RefMode::NeedsRef);
    CVPixelBufferRelease(rawBuffer);

    CVPixelBufferLockBaseAddress(pixelBuffer.get(), 0);
    for (int plane = 0; plane < 2; ++plane) {
        auto *base =
                static_cast<uchar *>(CVPixelBufferGetBaseAddressOfPlane(pixelBuffer.get(), plane));
        const size_t bytes = CVPixelBufferGetBytesPerRowOfPlane(pixelBuffer.get(), plane)
                * CVPixelBufferGetHeightOfPlane(pixelBuffer.get(), plane);
        std::fill_n(base, bytes, uchar(plane == 0 ? 0x40 : 0x80));
    }
    CVPixelBufferUnlockBaseAddress(pixelBuffer.get(), 0);

    QVideoFrame source = QVideoFramePrivate::createFrame(
            std::make_unique<QFFmpeg::CVImageVideoBuffer>(std::move(pixelBuffer)),
            QVideoFrameFormat(size, QVideoFrameFormat::Format_NV12));

    QVideoFrame clone = QVideoFramePrivate::copyToCpuMemory(source);
    QVERIFY(clone.isValid());
    QCOMPARE(clone.pixelFormat(), QVideoFrameFormat::Format_NV12);
    QCOMPARE(clone.size(), size);

    QVERIFY(source.map(QVideoFrame::ReadOnly));
    QVERIFY(clone.map(QVideoFrame::ReadOnly));
    QCOMPARE(clone.planeCount(), 2);
    for (int plane = 0; plane < 2; ++plane) {
        QCOMPARE(clone.bytesPerLine(plane), source.bytesPerLine(plane));
        QCOMPARE(QByteArray(reinterpret_cast<const char *>(clone.bits(plane)),
                            clone.mappedBytes(plane)),
                 QByteArray(reinterpret_cast<const char *>(source.bits(plane)),
                            source.mappedBytes(plane)));
    }
    QCOMPARE(uchar(clone.bits(0)[0]), uchar(0x40));
    QCOMPARE(uchar(clone.bits(1)[0]), uchar(0x80));
    clone.unmap();
    source.unmap();
}

QTEST_APPLESS_MAIN(tst_QCVImageVideoBuffer)

#include "tst_qcvimagevideobuffer.moc"
