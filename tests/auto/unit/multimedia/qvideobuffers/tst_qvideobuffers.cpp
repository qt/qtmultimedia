// Copyright (C) 2024 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

#include <QtTest/qtest.h>
#include <QtMultimedia/qvideoframeformat.h>
#include <QtMultimedia/private/qimagevideobuffer_p.h>
#include <QtMultimedia/private/qmemoryvideobuffer_p.h>
#include <QtMultimedia/private/qvideoframe_p.h>

// NOLINTBEGIN(readability-convert-member-functions-to-static)

using BufferPtr = std::shared_ptr<QAbstractVideoBuffer>;

class tst_QVideoBuffers : public QObject
{
    Q_OBJECT

public:
    tst_QVideoBuffers() {}
public slots:
    void initTestCase();

private slots:
    void map_returnsProperMappings_whenBufferIsNotMapped_data();
    void map_returnsProperMappings_whenBufferIsNotMapped();

    void map_returnsProperMappings_whenBufferIsMapped_data();
    void map_returnsProperMappings_whenBufferIsMapped();

    void mapMemoryOrImageBuffer_detachesDataDependingOnMode_data();
    void mapMemoryOrImageBuffer_detachesDataDependingOnMode();

    void unmap_resetsMappedState_whenBufferIsMapped_data();
    void unmap_resetsMappedState_whenBufferIsMapped();

    void imageBuffer_fixesInputImage_data();
    void imageBuffer_fixesInputImage();

    void copyToCpuMemory_copiesAllPlanes();
    void copyToCpuMemory_isIndependentFromSource();
    void copyToCpuMemory_preservesMetadata();
    void copyToCpuMemory_returnsInvalidFrame_whenSourceHasNoData();
    void copyToCpuMemory_publicApi_returnsCopy();

private:
    void generateImageAndMemoryBuffersWithAllModes() const
    {
        QTest::addColumn<BufferPtr>("buffer");
        QTest::addColumn<QVideoFrame::MapMode>("mapMode");
        QTest::addColumn<const uint8_t *>("sourcePointer");

        static QMetaEnum modeEnum = QMetaEnum::fromType<QVideoFrame::MapMode>();
        QTEST_ASSERT(modeEnum.isValid());
        for (int i = 0; i < modeEnum.keyCount(); ++i) {
            const QVideoFrame::MapMode mode = QVideoFrame::MapMode(modeEnum.value(i));
            if (mode == QVideoFrame::NotMapped)
                continue;
            QTest::newRow(QStringLiteral("ImageBuffer, %1").arg(modeEnum.key(i)).toLocal8Bit().constData())
                    << createImageBuffer() << mode << m_image.constBits();
            QTest::newRow(QStringLiteral("MemoryBuffer, %1").arg(modeEnum.key(i)).toLocal8Bit().constData())
                    << createMemoryBuffer() << mode << reinterpret_cast<const uint8_t *>(m_byteArray.constData());
        }
    }

    BufferPtr createImageBuffer() const
    {
        return std::make_shared<QImageVideoBuffer>(m_image);
    }

    BufferPtr createMemoryBuffer() const
    {
        return std::make_shared<QMemoryVideoBuffer>(m_byteArray, m_byteArray.size() / m_image.height());
    }

    QImage m_image = { QSize(5, 4), QImage::Format_RGBA8888 };
    QByteArray m_byteArray;
};


void tst_QVideoBuffers::initTestCase()
{
    m_image.fill(Qt::gray);
    m_image.setPixelColor(0, 0, Qt::green);
    m_image.setPixelColor(m_image.width() - 1, 0, Qt::blue);
    m_image.setPixelColor(0, m_image.height() - 1, Qt::red);

    m_byteArray.assign(m_image.constBits(), m_image.constBits() + m_image.sizeInBytes());
}

void tst_QVideoBuffers::map_returnsProperMappings_whenBufferIsNotMapped_data()
{
    generateImageAndMemoryBuffersWithAllModes();
}

void tst_QVideoBuffers::map_returnsProperMappings_whenBufferIsNotMapped()
{
    QFETCH(BufferPtr, buffer);
    QFETCH(QVideoFrame::MapMode, mapMode);

    auto mappedData = buffer->map(mapMode);

    QCOMPARE(mappedData.planeCount, 1);
    QVERIFY(mappedData.data[0]);
    QCOMPARE(mappedData.dataSize[0], 80);
    QCOMPARE(mappedData.bytesPerLine[0], 20);

    const auto data = reinterpret_cast<const char*>(mappedData.data[0]);
    QCOMPARE(QByteArray(data, mappedData.dataSize[0]), m_byteArray);
}

void tst_QVideoBuffers::map_returnsProperMappings_whenBufferIsMapped_data()
{
    generateImageAndMemoryBuffersWithAllModes();
}

void tst_QVideoBuffers::map_returnsProperMappings_whenBufferIsMapped()
{
    QFETCH(BufferPtr, buffer);
    QFETCH(QVideoFrame::MapMode, mapMode);

    auto mappedData1 = buffer->map(mapMode);
    auto mappedData2 = buffer->map(mapMode);

    QCOMPARE(mappedData1.planeCount, mappedData2.planeCount);
    QCOMPARE(mappedData1.data[0], mappedData2.data[0]);
    QCOMPARE(mappedData1.dataSize[0], mappedData2.dataSize[0]);
    QCOMPARE(mappedData1.bytesPerLine[0], mappedData2.bytesPerLine[0]);
}

void tst_QVideoBuffers::mapMemoryOrImageBuffer_detachesDataDependingOnMode_data()
{
    generateImageAndMemoryBuffersWithAllModes();
}

void tst_QVideoBuffers::mapMemoryOrImageBuffer_detachesDataDependingOnMode()
{
    QFETCH(BufferPtr, buffer);
    QFETCH(QVideoFrame::MapMode, mapMode);
    QFETCH(const uint8_t *, sourcePointer);

    auto mappedData = buffer->map(mapMode);
    QCOMPARE(mappedData.planeCount, 1);

    const bool isDetached = mappedData.data[0] != sourcePointer;
    const bool isWriteMode = (mapMode & QVideoFrame::WriteOnly) == QVideoFrame::WriteOnly;
    QCOMPARE(isDetached, isWriteMode);
}

void tst_QVideoBuffers::unmap_resetsMappedState_whenBufferIsMapped_data()
{
    generateImageAndMemoryBuffersWithAllModes();
}

void tst_QVideoBuffers::unmap_resetsMappedState_whenBufferIsMapped()
{
    QFETCH(BufferPtr, buffer);
    QFETCH(QVideoFrame::MapMode, mapMode);

    buffer->map(mapMode);

    buffer->unmap();

    // Check buffer is valid and it's possible to map again
    auto mappedData = buffer->map(QVideoFrame::ReadOnly);
    QCOMPARE(mappedData.planeCount, 1);

    const auto data = reinterpret_cast<const char*>(mappedData.data[0]);
    QCOMPARE(QByteArray(data, mappedData.dataSize[0]), m_byteArray);
}

void tst_QVideoBuffers::imageBuffer_fixesInputImage_data()
{
    QTest::addColumn<QImage::Format>("inputImageFormat");
    QTest::addColumn<QImage::Format>("underlyingImageFormat");

    QTest::newRow("Format_RGB32 => Format_RGB32") << QImage::Format_RGB32 << QImage::Format_RGB32;
    QTest::newRow("Format_ARGB32 => Format_ARGB32")
            << QImage::Format_ARGB32 << QImage::Format_ARGB32;
    QTest::newRow("Format_ARGB32_Premultiplied => Format_ARGB32_Premultiplied")
            << QImage::Format_ARGB32_Premultiplied << QImage::Format_ARGB32_Premultiplied;
    QTest::newRow("Format_RGBA8888 => Format_RGBA8888")
            << QImage::Format_RGBA8888 << QImage::Format_RGBA8888;
    QTest::newRow("Format_RGBA8888_Premultiplied => Format_RGBA8888_Premultiplied")
            << QImage::Format_RGBA8888_Premultiplied << QImage::Format_RGBA8888_Premultiplied;
    QTest::newRow("Format_RGBX8888 => Format_RGBX8888")
            << QImage::Format_RGBX8888 << QImage::Format_RGBX8888;
    QTest::newRow("Format_Grayscale8 => Format_Grayscale8")
            << QImage::Format_Grayscale8 << QImage::Format_Grayscale8;
    QTest::newRow("Format_Grayscale16 => Format_Grayscale16")
            << QImage::Format_Grayscale16 << QImage::Format_Grayscale16;

    QTest::newRow("Format_ARGB8565_Premultiplied => Format_ARGB32_Premultiplied")
            << QImage::Format_ARGB8565_Premultiplied << QImage::Format_ARGB32_Premultiplied;
    QTest::newRow("Format_ARGB6666_Premultiplied => Format_ARGB32_Premultiplied")
            << QImage::Format_ARGB6666_Premultiplied << QImage::Format_ARGB32_Premultiplied;
    QTest::newRow("Format_ARGB8555_Premultiplied => Format_ARGB32_Premultiplied")
            << QImage::Format_ARGB8555_Premultiplied << QImage::Format_ARGB32_Premultiplied;
    QTest::newRow("Format_ARGB4444_Premultiplied => Format_ARGB32_Premultiplied")
            << QImage::Format_ARGB4444_Premultiplied << QImage::Format_ARGB32_Premultiplied;
    QTest::newRow("Format_A2BGR30_Premultiplied => Format_ARGB32_Premultiplied")
            << QImage::Format_A2BGR30_Premultiplied << QImage::Format_ARGB32_Premultiplied;
    QTest::newRow("Format_A2RGB30_Premultiplied => Format_ARGB32_Premultiplied")
            << QImage::Format_A2RGB30_Premultiplied << QImage::Format_ARGB32_Premultiplied;
    QTest::newRow("Format_RGBA64_Premultiplied => Format_ARGB32_Premultiplied")
            << QImage::Format_RGBA64_Premultiplied << QImage::Format_ARGB32_Premultiplied;
    QTest::newRow("Format_RGBA16FPx4_Premultiplied => Format_ARGB32_Premultiplied")
            << QImage::Format_RGBA16FPx4_Premultiplied << QImage::Format_ARGB32_Premultiplied;
    QTest::newRow("Format_RGBA32FPx4_Premultiplied => Format_ARGB32_Premultiplied")
            << QImage::Format_RGBA32FPx4_Premultiplied << QImage::Format_ARGB32_Premultiplied;

    QTest::newRow("Format_Alpha8 => Format_ARGB32")
            << QImage::Format_Alpha8 << QImage::Format_ARGB32;
    QTest::newRow("Format_RGBA64 => Format_ARGB32")
            << QImage::Format_RGBA64 << QImage::Format_ARGB32;
    QTest::newRow("Format_RGBA16FPx4 => Format_ARGB32")
            << QImage::Format_RGBA16FPx4 << QImage::Format_ARGB32;
    QTest::newRow("Format_RGBA32FPx4 => Format_ARGB32")
            << QImage::Format_RGBA32FPx4 << QImage::Format_ARGB32;
}

void tst_QVideoBuffers::imageBuffer_fixesInputImage()
{
    QFETCH(QImage::Format, inputImageFormat);
    QFETCH(QImage::Format, underlyingImageFormat);

    m_image.convertTo(inputImageFormat);
    QImageVideoBuffer buffer(m_image);

    auto underlyingImage = buffer.underlyingImage();

    QCOMPARE(underlyingImage.format(), underlyingImageFormat);
    QCOMPARE_NE(QVideoFrameFormat::pixelFormatFromImageFormat(underlyingImage.format()),
                QVideoFrameFormat::Format_Invalid);
    QCOMPARE(m_image.convertedTo(underlyingImageFormat), underlyingImage);

    if (inputImageFormat == underlyingImageFormat)
        QCOMPARE(m_image.constBits(), underlyingImage.constBits());
}

void tst_QVideoBuffers::copyToCpuMemory_copiesAllPlanes()
{
    const QSize size(6, 4);
    auto buffer = std::make_unique<QMultiPlaneMemoryVideoBuffer>(
            QVarLengthArray<QMultiPlaneMemoryVideoBuffer::Plane, 4>{
                    { QByteArray(24, char(1)), 6 },
                    { QByteArray(6, char(2)), 3 },
                    { QByteArray(6, char(3)), 3 },
            });
    QVideoFrame source = QVideoFramePrivate::createFrame(
            std::move(buffer), QVideoFrameFormat(size, QVideoFrameFormat::Format_YUV420P));

    QVideoFrame clone = QVideoFramePrivate::copyToCpuMemory(source);
    QVERIFY(clone.isValid());
    QCOMPARE(clone.pixelFormat(), QVideoFrameFormat::Format_YUV420P);
    QCOMPARE(clone.size(), size);

    QVERIFY(clone.map(QVideoFrame::ReadOnly));
    QVERIFY(source.map(QVideoFrame::ReadOnly));
    QCOMPARE(clone.planeCount(), 3);
    for (int plane = 0; plane < 3; ++plane) {
        QCOMPARE(clone.bytesPerLine(plane), source.bytesPerLine(plane));
        QCOMPARE(clone.mappedBytes(plane), source.mappedBytes(plane));
        QCOMPARE(QByteArray(reinterpret_cast<const char *>(clone.bits(plane)),
                            clone.mappedBytes(plane)),
                 QByteArray(reinterpret_cast<const char *>(source.bits(plane)),
                            source.mappedBytes(plane)));
    }
    clone.unmap();
    source.unmap();
}

void tst_QVideoBuffers::copyToCpuMemory_isIndependentFromSource()
{
    QByteArray data(16, char(1));
    QVideoFrame source = QVideoFramePrivate::createFrame(
            std::make_unique<QMemoryVideoBuffer>(data, 4),
            QVideoFrameFormat(QSize(4, 4), QVideoFrameFormat::Format_ARGB8888));

    QVideoFrame clone = QVideoFramePrivate::copyToCpuMemory(source);
    QVERIFY(clone.map(QVideoFrame::WriteOnly));
    std::fill_n(clone.bits(0), clone.mappedBytes(0), uchar(2));
    clone.unmap();

    QVERIFY(source.map(QVideoFrame::ReadOnly));
    QCOMPARE(QByteArray(reinterpret_cast<const char *>(source.bits(0)), source.mappedBytes(0)),
             data);
    source.unmap();
}

void tst_QVideoBuffers::copyToCpuMemory_preservesMetadata()
{
    QVideoFrame source = QVideoFramePrivate::createFrame(
            std::make_unique<QMemoryVideoBuffer>(QByteArray(16, char(0)), 4),
            QVideoFrameFormat(QSize(4, 4), QVideoFrameFormat::Format_ARGB8888));
    source.setStartTime(1000);
    source.setEndTime(2000);
    source.setSubtitleText(QStringLiteral("subtitle"));

    QVideoFrame clone = QVideoFramePrivate::copyToCpuMemory(source);
    QCOMPARE(clone.startTime(), 1000);
    QCOMPARE(clone.endTime(), 2000);
    QCOMPARE(clone.subtitleText(), QStringLiteral("subtitle"));
    QCOMPARE(clone.surfaceFormat(), source.surfaceFormat());
}

void tst_QVideoBuffers::copyToCpuMemory_returnsInvalidFrame_whenSourceHasNoData()
{
    QVideoFrame source = QVideoFramePrivate::createFrame(
            std::make_unique<QMemoryVideoBuffer>(QByteArray{}, 4),
            QVideoFrameFormat(QSize(4, 4), QVideoFrameFormat::Format_ARGB8888));

    QVideoFrame clone = QVideoFramePrivate::copyToCpuMemory(source);
    QCOMPARE(clone.isValid(), false);
}

void tst_QVideoBuffers::copyToCpuMemory_publicApi_returnsCopy()
{
    QVideoFrame source = QVideoFramePrivate::createFrame(
            std::make_unique<QMemoryVideoBuffer>(QByteArray(16, char(5)), 4),
            QVideoFrameFormat(QSize(4, 4), QVideoFrameFormat::Format_ARGB8888));
    source.setStartTime(42);

    QVideoFrame clone = source.copyToCpuMemory();
    QVERIFY(clone.isValid());
    QCOMPARE(clone.startTime(), 42);
    QCOMPARE(clone.surfaceFormat(), source.surfaceFormat());
    QVERIFY(clone.map(QVideoFrame::ReadOnly));
    QCOMPARE(QByteArray(reinterpret_cast<const char *>(clone.bits(0)), clone.mappedBytes(0)),
             QByteArray(16, char(5)));
    clone.unmap();

    QVideoFrame invalid;
    QCOMPARE(invalid.copyToCpuMemory().isValid(), false);
}

QTEST_APPLESS_MAIN(tst_QVideoBuffers);

#include "tst_qvideobuffers.moc"
