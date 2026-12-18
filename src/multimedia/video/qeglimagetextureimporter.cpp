// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#include "qeglimagetextureimporter_p.h"

#include <QtMultimedia/private/qeglimagefunctions_p.h>

#include <QtGui/qopenglcontext.h>
#include <QtGui/qopenglfunctions.h>
#include <QtGui/rhi/qrhi.h>
#include <QtCore/qloggingcategory.h>
#include <QtCore/qscopeguard.h>

#include <EGL/egl.h>
#include <EGL/eglext.h>

QT_BEGIN_NAMESPACE

Q_STATIC_LOGGING_CATEGORY(qLcEglImage, "qt.multimedia.eglimage")

namespace QtMultimediaPrivate {

EglImageContext::EglImageContext(QRhi *rhi)
{
    if (!rhi || rhi->backend() != QRhi::OpenGLES2) {
        qCDebug(qLcEglImage) << "EglImageContext: no rhi or non openGL based RHI";
        return;
    }

    m_glContext = static_cast<const QRhiGles2NativeHandles *>(rhi->nativeHandles())->context;
    if (!m_glContext) {
        qCDebug(qLcEglImage) << "    no GL context, disabling";
        return;
    }

    auto *eglContext = m_glContext->nativeInterface<QNativeInterface::QEGLContext>();
    if (!eglContext) {
        qCDebug(qLcEglImage) << "    no EGL context, disabling";
        return;
    }

    m_eglDisplay = eglContext->display();
    if (!m_eglDisplay) {
        qCDebug(qLcEglImage) << "    no egl display, disabling";
        return;
    }

    if (!QEglImageFunctions::instance().isValid()) {
        qCDebug(qLcEglImage) << "    no eglImageTargetTexture2D, disabling";
        return;
    }

    m_valid = true;
}

EglImageTextureHandles::EglImageTextureHandles(QRhi &rhi, std::vector<GlTextureHandle> textures,
                                               QVideoFrameFormat::PixelFormat format,
                                               std::shared_ptr<void> keepAlive)
    : m_keepAlive(std::move(keepAlive)),
      m_rhi(rhi),
      m_textures(std::move(textures)),
      m_texturePixelFormat(format)
{
}

EglImageTextureHandles::~EglImageTextureHandles()
{
    // The GL context must be current when the textures are deleted.
    m_rhi.makeThreadLocalNativeContextCurrent();
}

q23::expected<std::vector<EGLImageHandle>, EglImageCreationFailed>
createEglImages(const EglImageContext &context, QSpan<const EglImageSource> sources)
{
    const auto &eglImageFunctions = QEglImageFunctions::instance();
    const EGLDisplay eglDisplay = context.eglDisplay();

    std::vector<EGLImageHandle> images;
    images.reserve(sources.size());

    for (qsizetype index = 0; index < sources.size(); ++index) {
        const EglImageSource &source = sources[index];
        EGLImageHandle image = eglImageFunctions.eglCreateImage(
                eglDisplay, EGL_NO_CONTEXT, source.target, source.buffer, source.attribs);
        if (!image) {
            const EGLError error = EGLError(eglGetError());
            qCWarning(qLcEglImage) << "eglCreateImage failed for image" << index << "with" << error;
            return q23::unexpected{ EglImageCreationFailed{ index, error } };
        }
        images.push_back(std::move(image));
    }

    return images;
}

q23::expected<std::vector<GlTextureHandle>, TextureBindFailed>
bindEglImageTextures(QRhi &rhi, const EglImageContext &context, QSpan<const EGLImageHandle> images,
                     GLenum glTarget)
{
    Q_ASSERT(rhi.backend() == QRhi::OpenGLES2);

    rhi.makeThreadLocalNativeContextCurrent();

    QOpenGLContext *glContext = context.glContext();
    QOpenGLFunctions functions(glContext);
    const auto &eglImageFunctions = QEglImageFunctions::instance();

    std::vector<GlTextureHandle> textures;
    textures.reserve(images.size());

    qsizetype boundUnits = 0;
    const auto unbindUnits = qScopeGuard([&] {
        for (qsizetype index = 0; index < boundUnits; ++index) {
            functions.glActiveTexture(GL_TEXTURE0 + GLenum(index));
            functions.glBindTexture(glTarget, 0);
        }
    });

    for (qsizetype index = 0; index < images.size(); ++index) {
        GLuint rawTexture = 0;
        functions.glGenTextures(1, &rawTexture);
        GlTextureHandle texture{ rawTexture, GlTextureDeleter(glContext) };

        functions.glActiveTexture(GL_TEXTURE0 + GLenum(index));
        functions.glBindTexture(glTarget, texture.get());
        ++boundUnits;
        functions.glTexParameteri(glTarget, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        functions.glTexParameteri(glTarget, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        functions.glTexParameteri(glTarget, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        functions.glTexParameteri(glTarget, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        while (glGetError() != GL_NO_ERROR) { }
        eglImageFunctions.glEGLImageTargetTexture2DOES(glTarget, images[index].get());

        const GLError glError = GLError(glGetError());
        if (glError != GLError::NoError) {
            qCWarning(qLcEglImage)
                    << "eglImageTargetTexture2D failed for image" << index << "with" << glError
                    << "(the driver may not support importing this buffer as a GL "
                       "texture)";
            return q23::unexpected{ TextureBindFailed{ glError } };
        }

        textures.push_back(std::move(texture));
    }

    return textures;
}

q23::expected<EglImageTextures, EglImageImportError>
createEglImageTextures(QRhi &rhi, const EglImageContext &context,
                       QSpan<const EglImageSource> sources, GLenum glTarget)
{
    auto images = createEglImages(context, sources);
    if (!images)
        return q23::unexpected{ EglImageImportError{ images.error() } };

    auto textures = bindEglImageTextures(rhi, context, *images, glTarget);
    if (!textures)
        return q23::unexpected{ EglImageImportError{ textures.error() } };

    return EglImageTextures{ std::move(*textures), std::move(*images) };
}

} // namespace QtMultimediaPrivate

QT_END_NAMESPACE
