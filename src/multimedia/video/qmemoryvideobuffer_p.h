// Copyright (C) 2016 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#ifndef QMEMORYVIDEOBUFFER_P_H
#define QMEMORYVIDEOBUFFER_P_H

#include "qabstractvideobuffer.h"

#include <QtCore/qbytearray.h>
#include <QtCore/qvarlengtharray.h>

#include <memory>

//
//  W A R N I N G
//  -------------
//
// This file is not part of the Qt API.  It exists purely as an
// implementation detail.  This header file may change from version to
// version without notice, or even be removed.
//
// We mean it.
//

QT_BEGIN_NAMESPACE

class Q_MULTIMEDIA_EXPORT QMemoryVideoBuffer : public QAbstractVideoBuffer
{
public:
    QMemoryVideoBuffer(QByteArray data, int bytesPerLine);
    ~QMemoryVideoBuffer() override;

    MapData map(QVideoFrame::MapMode mode) override;

    QVideoFrameFormat format() const override { return {}; }

private:
    int m_bytesPerLine = 0;
    QByteArray m_data;
};

class Q_MULTIMEDIA_EXPORT QMultiPlaneMemoryVideoBuffer : public QAbstractVideoBuffer
{
public:
    struct Plane
    {
        QByteArray data;
        int bytesPerLine = 0;
    };

    explicit QMultiPlaneMemoryVideoBuffer(QVarLengthArray<Plane, 4> planes);
    ~QMultiPlaneMemoryVideoBuffer() override;

    // Copies every plane reported by source.map(ReadOnly). Returns nullptr if the source has no data.
    static std::unique_ptr<QMultiPlaneMemoryVideoBuffer> copyFrom(QAbstractVideoBuffer &source);

    MapData map(QVideoFrame::MapMode mode) override;

    QVideoFrameFormat format() const override { return {}; }

private:
    QVarLengthArray<Plane, 4> m_planes;
};

QT_END_NAMESPACE


#endif
