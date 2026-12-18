// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only
#ifndef QDMABUFTEXTUREIMPORTER_P_H
#define QDMABUFTEXTUREIMPORTER_P_H

//
//  W A R N I N G
//  -------------
//
// This file is not part of the Qt API. It exists purely as an
// implementation detail. This header file may change from version to
// version without notice, or even be removed.
//
// We mean it.
//

#include <QtMultimedia/qvideoframeformat.h>
#include <QtMultimedia/private/qeglimagetextureimporter_p.h>
#include <QtMultimedia/private/qhwvideobuffer_p.h>
#include <QtMultimedia/private/qmultimedia_drm_support_p.h>
#include <QtMultimedia/private/qnativebufferimagecache_p.h>
#include <QtMultimedia/private/qtextureimportfailure_p.h>
#include <QtMultimedia/private/qtmultimediaglobal_p.h>

#include <QtCore/qsize.h>
#include <QtCore/qspan.h>
#include <QtCore/qvarlengtharray.h>
#include <QtCore/private/qexpected_p.h>

#include <memory>

static_assert(QT_CONFIG(linux_dmabuf_egl));

QT_BEGIN_NAMESPACE

class QRhi;

namespace QtMultimediaPrivate {

// Destroying the images needs no current GL context, so they can be released on any thread.
struct DmaBufEglImages
{
    QVarLengthArray<EGLImageHandle, 4> images;

    QVideoFrameFormat::PixelFormat texturePixelFormat = QVideoFrameFormat::Format_Invalid;
    GLenum glTarget = GL_TEXTURE_2D;
};

using DmaBufEglImagesHolder = QNativeBufferImageHolder<DmaBufEglImages>;

Q_MULTIMEDIA_EXPORT q23::expected<DmaBufEglImages, FailureSeverity>
importDmaBufEglImages(QRhi &rhi, const EglImageContext &eglContext, QSpan<const DmaBufPlane> planes,
                      QVideoFrameFormat::PixelFormat qtFormat, QSize frameSize,
                      DmaBufImportMode importMode = DmaBufImportMode::PerPlane);

Q_MULTIMEDIA_EXPORT q23::expected<QVideoFrameTexturesHandlesUPtr, FailureSeverity>
importDmaBufTextures(QRhi &rhi, const EglImageContext &eglContext, const DmaBufEglImages &images,
                     std::shared_ptr<void> keepAlive = {});

Q_MULTIMEDIA_EXPORT q23::expected<QVideoFrameTexturesHandlesUPtr, FailureSeverity>
importDmaBufTextures(QRhi &rhi, const EglImageContext &eglContext, QSpan<const DmaBufPlane> planes,
                     QVideoFrameFormat::PixelFormat qtFormat, QSize frameSize,
                     std::shared_ptr<void> keepAlive = {},
                     DmaBufImportMode importMode = DmaBufImportMode::PerPlane);

} // namespace QtMultimediaPrivate

QT_END_NAMESPACE

#endif // QDMABUFTEXTUREIMPORTER_P_H
