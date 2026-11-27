// Copyright (C) 2016 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#include "qmemoryvideobuffer_p.h"

#include <QtMultimedia/private/qcaptureslotregistry_p.h>

#include <QtCore/qloggingcategory.h>
#include <QtCore/qscopeguard.h>

QT_BEGIN_NAMESPACE

Q_LOGGING_CATEGORY(qLcCaptureSlots, "qt.multimedia.captureslots")
Q_LOGGING_CATEGORY(qLcCaptureSlotsTrace, "qt.multimedia.captureslots.trace")

/*!
    \class QMemoryVideoBuffer
    \brief The QMemoryVideoBuffer class provides a system memory allocated video data buffer.
    \internal

    QMemoryVideoBuffer is the default video buffer for allocating system memory.  It may be used to
    allocate memory for a QVideoFrame without implementing your own QAbstractVideoBuffer.
*/

/*!
    Constructs a video buffer with an image stride of \a bytesPerLine from a byte \a array.
*/
QMemoryVideoBuffer::QMemoryVideoBuffer(QByteArray data, int bytesPerLine)
    : m_bytesPerLine(bytesPerLine), m_data(std::move(data))
{
}

/*!
    Destroys a system memory allocated video buffer.
*/
QMemoryVideoBuffer::~QMemoryVideoBuffer() = default;

/*!
    \reimp
*/
QAbstractVideoBuffer::MapData QMemoryVideoBuffer::map(QVideoFrame::MapMode mode)
{
    MapData mapData;

    if (!m_data.isEmpty()) {
        mapData.planeCount = 1;
        mapData.bytesPerLine[0] = m_bytesPerLine;
        // avoid detaching and extra copying in case the underlyingByteArray is
        // being held by textures or anything else.
        if (mode == QVideoFrame::ReadOnly)
            mapData.data[0] = reinterpret_cast<uchar *>(const_cast<char *>(m_data.constData()));
        else
            mapData.data[0] = reinterpret_cast<uchar *>(m_data.data());
        mapData.dataSize[0] = m_data.size();
    }

    return mapData;
}

/*!
    \internal
    \class QMultiPlaneMemoryVideoBuffer
    \brief Holds the planes of a video frame in CPU memory, one QByteArray per plane.
*/

QMultiPlaneMemoryVideoBuffer::QMultiPlaneMemoryVideoBuffer(QVarLengthArray<Plane, 4> planes)
    : m_planes(std::move(planes))
{
}

QMultiPlaneMemoryVideoBuffer::~QMultiPlaneMemoryVideoBuffer() = default;

std::unique_ptr<QMultiPlaneMemoryVideoBuffer>
QMultiPlaneMemoryVideoBuffer::copyFrom(QAbstractVideoBuffer &source)
{
    const MapData sourceData = source.map(QVideoFrame::ReadOnly);
    if (sourceData.planeCount == 0)
        return nullptr;

    const QScopeGuard unmapOnExit([&] {
        source.unmap();
    });

    QVarLengthArray<Plane, 4> planes;
    for (int plane = 0; plane < sourceData.planeCount; ++plane) {
        Plane copy;
        copy.data = QByteArray(reinterpret_cast<const char *>(sourceData.data[plane]),
                               sourceData.dataSize[plane]);
        copy.bytesPerLine = sourceData.bytesPerLine[plane];
        planes.append(std::move(copy));
    }

    return std::make_unique<QMultiPlaneMemoryVideoBuffer>(std::move(planes));
}

QAbstractVideoBuffer::MapData QMultiPlaneMemoryVideoBuffer::map(QVideoFrame::MapMode mode)
{
    MapData mapData;
    mapData.planeCount = int(m_planes.size());
    for (int plane = 0; plane < mapData.planeCount; ++plane) {
        QByteArray &data = m_planes[plane].data;
        // avoid detaching the array in read-only mode, as the data may be shared
        mapData.data[plane] = reinterpret_cast<uchar *>(
                mode == QVideoFrame::ReadOnly ? const_cast<char *>(data.constData()) : data.data());
        mapData.bytesPerLine[plane] = m_planes[plane].bytesPerLine;
        mapData.dataSize[plane] = int(data.size());
    }
    return mapData;
}

QT_END_NAMESPACE
