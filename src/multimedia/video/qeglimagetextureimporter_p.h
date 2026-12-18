// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#ifndef QEGLIMAGETEXTUREIMPORTER_P_H
#define QEGLIMAGETEXTUREIMPORTER_P_H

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
#include <QtMultimedia/private/qhwvideobuffer_p.h>
#include <QtMultimedia/private/qmultimedia_gl_support_p.h>
#include <QtMultimedia/private/qtmultimediaglobal_p.h>

#include <QtCore/qspan.h>
#include <QtCore/private/qexpected_p.h>

#include <EGL/egl.h>

#include <memory>
#include <optional>
#include <variant>
#include <vector>

QT_BEGIN_NAMESPACE

class QRhi;
class QOpenGLContext;

namespace QtMultimediaPrivate {

class Q_MULTIMEDIA_EXPORT EglImageTextureHandles final : public QVideoFrameTexturesHandles
{
public:
    EglImageTextureHandles(QRhi &rhi, std::vector<GlTextureHandle> textures,
                           QVideoFrameFormat::PixelFormat format,
                           std::shared_ptr<void> keepAlive = {});

    ~EglImageTextureHandles() override;

    quint64 textureHandle(QRhi &, int plane) override
    {
        return plane >= 0 && plane < qsizetype(m_textures.size()) ? m_textures[plane].get() : 0;
    }
    std::optional<QVideoFrameFormat::PixelFormat> texturePixelFormat() const override
    {
        return m_texturePixelFormat;
    }

private:
    // Declared first, so it is destroyed after the textures.
    const std::shared_ptr<void> m_keepAlive;
    QRhi &m_rhi;
    const std::vector<GlTextureHandle> m_textures;
    const QVideoFrameFormat::PixelFormat m_texturePixelFormat;
};

class Q_MULTIMEDIA_EXPORT EglImageContext
{
public:
    explicit EglImageContext(QRhi *rhi);

    bool isValid() const { return m_valid; }
    void invalidate() { m_valid = false; }

    QOpenGLContext *glContext() const { return m_glContext; }
    EGLDisplay eglDisplay() const { return m_eglDisplay; }

private:
    QOpenGLContext *m_glContext = nullptr;
    EGLDisplay m_eglDisplay = nullptr;
    bool m_valid = false;
};

struct EglImageSource
{
    EGLenum target{};
    EGLClientBuffer buffer{};
    QSpan<const EGLAttrib> attribs{}; // passed to eglCreateImage, so it must end with EGL_NONE
};

struct EglImageCreationFailed
{
    qsizetype image{};
    EGLError error{};
};

struct TextureBindFailed
{
    GLError error{};
};

using EglImageImportError = std::variant<EglImageCreationFailed, TextureBindFailed>;

struct EglImageTextures
{
    std::vector<GlTextureHandle> textures;
    std::vector<EGLImageHandle> images;
};

Q_MULTIMEDIA_EXPORT q23::expected<std::vector<EGLImageHandle>, EglImageCreationFailed>
createEglImages(const EglImageContext &, QSpan<const EglImageSource>);

Q_MULTIMEDIA_EXPORT q23::expected<std::vector<GlTextureHandle>, TextureBindFailed>
bindEglImageTextures(QRhi &, const EglImageContext &, QSpan<const EGLImageHandle> images,
                     GLenum glTarget);

Q_MULTIMEDIA_EXPORT q23::expected<EglImageTextures, EglImageImportError>
createEglImageTextures(QRhi &, const EglImageContext &, QSpan<const EglImageSource>,
                       GLenum glTarget);

} // namespace QtMultimediaPrivate

QT_END_NAMESPACE

#endif // QEGLIMAGETEXTUREIMPORTER_P_H
