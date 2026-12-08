// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#include "qmultimedia_gl_support_p.h"

#include <QtMultimedia/private/qvideotexturehelper_p.h>
#include <QtMultimedia/qvideoframeformat.h>

#include <QtGui/qopenglcontext.h>
#include <QtGui/qopenglfunctions.h>
#include <QtGui/rhi/qrhi.h>

#include <QtCore/qdebug.h>
#include <QtCore/qfile.h>

#include <cstring>
#include <memory>

#if QT_CONFIG(egl)
#  include <QtMultimedia/private/qeglimagefunctions_p.h>
#  include <EGL/egl.h>
#endif

QT_BEGIN_NAMESPACE

using namespace Qt::StringLiterals;

namespace QtMultimediaPrivate {

static QString toString(GLError error)
{
    switch (error) {
    case GLError::NoError:
        return u"GL_NO_ERROR"_s;
    case GLError::InvalidEnum:
        return u"GL_INVALID_ENUM"_s;
    case GLError::InvalidValue:
        return u"GL_INVALID_VALUE"_s;
    case GLError::InvalidOperation:
        return u"GL_INVALID_OPERATION"_s;
    case GLError::StackOverflow:
        return u"GL_STACK_OVERFLOW"_s;
    case GLError::StackUnderflow:
        return u"GL_STACK_UNDERFLOW"_s;
    case GLError::OutOfMemory:
        return u"GL_OUT_OF_MEMORY"_s;
    case GLError::InvalidFramebufferOperation:
        return u"GL_INVALID_FRAMEBUFFER_OPERATION"_s;
    }
    return u"unknown GL error"_s;
}

QDebug operator<<(QDebug debug, GLError error)
{
    const QDebugStateSaver saver(debug);
    debug.nospace().noquote() << "GLError(0x" << Qt::hex << qToUnderlying(error) << Qt::dec << ", "
                              << toString(error) << ')';
    return debug;
}

#if QT_CONFIG(egl)

static QString toString(EGLError error)
{
    switch (error) {
    case EGLError::Success:
        return u"EGL_SUCCESS"_s;
    case EGLError::NotInitialized:
        return u"EGL_NOT_INITIALIZED"_s;
    case EGLError::BadAccess:
        return u"EGL_BAD_ACCESS"_s;
    case EGLError::BadAlloc:
        return u"EGL_BAD_ALLOC"_s;
    case EGLError::BadAttribute:
        return u"EGL_BAD_ATTRIBUTE"_s;
    case EGLError::BadConfig:
        return u"EGL_BAD_CONFIG"_s;
    case EGLError::BadContext:
        return u"EGL_BAD_CONTEXT"_s;
    case EGLError::BadCurrentSurface:
        return u"EGL_BAD_CURRENT_SURFACE"_s;
    case EGLError::BadDisplay:
        return u"EGL_BAD_DISPLAY"_s;
    case EGLError::BadMatch:
        return u"EGL_BAD_MATCH"_s;
    case EGLError::BadNativePixmap:
        return u"EGL_BAD_NATIVE_PIXMAP"_s;
    case EGLError::BadNativeWindow:
        return u"EGL_BAD_NATIVE_WINDOW"_s;
    case EGLError::BadParameter:
        return u"EGL_BAD_PARAMETER"_s;
    case EGLError::BadSurface:
        return u"EGL_BAD_SURFACE"_s;
    case EGLError::ContextLost:
        return u"EGL_CONTEXT_LOST"_s;
    }
    return u"unknown EGL error"_s;
}

QDebug operator<<(QDebug debug, EGLError error)
{
    const QDebugStateSaver saver(debug);
    debug.nospace().noquote() << "EGLError(0x" << Qt::hex << qToUnderlying(error) << Qt::dec << ", "
                              << toString(error) << ')';
    return debug;
}

EGLDisplay resolveEglDisplay(QRhi &rhi)
{
    if (rhi.backend() != QRhi::OpenGLES2)
        return EGL_NO_DISPLAY;

    auto *nativeHandles = static_cast<const QRhiGles2NativeHandles *>(rhi.nativeHandles());
    QOpenGLContext *glContext = nativeHandles ? nativeHandles->context : nullptr;
    if (!glContext)
        return EGL_NO_DISPLAY;

    auto *eglContext = glContext->nativeInterface<QNativeInterface::QEGLContext>();
    return eglContext ? eglContext->display() : EGL_NO_DISPLAY;
}

void EglImageDeleter::operator()(EGLImage image) const noexcept
{
    if (image != EGL_NO_IMAGE)
        QEglImageFunctions::instance().eglDestroyImage(m_display, image);
}
#endif

void GlTextureDeleter::operator()(GLuint texture) const noexcept
{
    if (texture && m_context) {
        QOpenGLFunctions functions(m_context);
        functions.glDeleteTextures(1, &texture);
    }
}

namespace {

q23::expected<QShader, QString> loadShader(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return q23::unexpected(u"Could not open shader file: "_s + path);
    QShader shader = QShader::fromSerialized(file.readAll());
    if (!shader.isValid())
        return q23::unexpected(u"Invalid/unsupported shader file: "_s + path);
    return shader;
}

} // namespace

// EXTERNAL_OES textures can't be read back directly: they're only consumable by a shader
// (samplerExternalOES). Renders the texture into a plain RGBA8 target, then reads that back.
q23::expected<QByteArray, QString> readBackExternalOesTexture(QRhi &rhi, GLuint textureName,
                                                              QSize size)
{
    std::unique_ptr<QRhiTexture> sourceTexture{
        rhi.newTexture(QRhiTexture::RGBA8, size, 1, QRhiTexture::ExternalOES),
    };
    if (!sourceTexture->createFrom(QRhiTexture::NativeTexture{ textureName, 0 }))
        return q23::unexpected(u"Failed to wrap the native handle as an ExternalOES QRhiTexture"_s);

    std::unique_ptr<QRhiTexture> targetTexture{
        rhi.newTexture(QRhiTexture::RGBA8, size, 1,
                       QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource),
    };
    if (!targetTexture->create())
        return q23::unexpected(u"Failed to create the readback render target texture"_s);

    QRhiColorAttachment colorAttachment(targetTexture.get());
    std::unique_ptr<QRhiTextureRenderTarget> renderTarget{
        rhi.newTextureRenderTarget(QRhiTextureRenderTargetDescription(colorAttachment)),
    };
    std::unique_ptr<QRhiRenderPassDescriptor> renderPassDescriptor{
        renderTarget->newCompatibleRenderPassDescriptor(),
    };
    renderTarget->setRenderPassDescriptor(renderPassDescriptor.get());
    if (!renderTarget->create())
        return q23::unexpected(u"Failed to create the readback render target"_s);

    const QVideoFrameFormat format(size, QVideoFrameFormat::Format_SamplerExternalOES);
    auto vertexShader = loadShader(QVideoTextureHelper::vertexShaderFileName(format));
    if (!vertexShader)
        return q23::unexpected(vertexShader.error());
    auto fragmentShader = loadShader(QVideoTextureHelper::fragmentShaderFileName(format, &rhi));
    if (!fragmentShader)
        return q23::unexpected(fragmentShader.error());

    std::unique_ptr<QRhiSampler> sampler{
        rhi.newSampler(QRhiSampler::Linear, QRhiSampler::Linear, QRhiSampler::None,
                       QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge),
    };
    if (!sampler->create())
        return q23::unexpected(u"Failed to create the sampler"_s);

    std::unique_ptr<QRhiBuffer> uniformBuffer{
        rhi.newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer,
                      sizeof(QVideoTextureHelper::UniformData)),
    };
    if (!uniformBuffer->create())
        return q23::unexpected(u"Failed to create the uniform buffer"_s);

    std::unique_ptr<QRhiShaderResourceBindings> srb(rhi.newShaderResourceBindings());
    srb->setBindings({
            QRhiShaderResourceBinding::uniformBuffer(
                    0,
                    QRhiShaderResourceBinding::VertexStage
                            | QRhiShaderResourceBinding::FragmentStage,
                    uniformBuffer.get()),
            QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage,
                                                      sourceTexture.get(), sampler.get()),
    });
    if (!srb->create())
        return q23::unexpected(u"Failed to create the shader resource bindings"_s);

    // A single full-screen quad (vertexPosition: vec4, vertexTexCoord: vec2, interleaved),
    // matching the vertex layout every one of this module's video shaders expects.
    static constexpr float vertexData[] = {
        // x,    y,   z,   w,   u,   v
        -1.f, -1.f, 0.f, 1.f, 0.f, 0.f, //
        1.f,  -1.f, 0.f, 1.f, 1.f, 0.f, //
        -1.f, 1.f,  0.f, 1.f, 0.f, 1.f, //
        1.f,  1.f,  0.f, 1.f, 1.f, 1.f,
    };
    std::unique_ptr<QRhiBuffer> vertexBuffer{
        rhi.newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer, sizeof(vertexData)),
    };
    if (!vertexBuffer->create())
        return q23::unexpected(u"Failed to create the vertex buffer"_s);

    QRhiVertexInputLayout inputLayout;
    inputLayout.setBindings({ { 6 * sizeof(float) } });
    inputLayout.setAttributes({
            { 0, 0, QRhiVertexInputAttribute::Float4, 0 },
            { 0, 1, QRhiVertexInputAttribute::Float2, 4 * sizeof(float) },
    });

    std::unique_ptr<QRhiGraphicsPipeline> pipeline(rhi.newGraphicsPipeline());
    pipeline->setShaderStages({
            { QRhiShaderStage::Vertex, *vertexShader },
            { QRhiShaderStage::Fragment, *fragmentShader },
    });
    pipeline->setVertexInputLayout(inputLayout);
    pipeline->setShaderResourceBindings(srb.get());
    pipeline->setRenderPassDescriptor(renderPassDescriptor.get());
    pipeline->setTopology(QRhiGraphicsPipeline::TriangleStrip);
    if (!pipeline->create())
        return q23::unexpected(u"Failed to create the graphics pipeline"_s);

    QRhiCommandBuffer *cb = nullptr;
    if (rhi.beginOffscreenFrame(&cb) != QRhi::FrameOpSuccess || !cb)
        return q23::unexpected(u"QRhi::beginOffscreenFrame failed"_s);

    QRhiResourceUpdateBatch *batch = rhi.nextResourceUpdateBatch();
    batch->uploadStaticBuffer(vertexBuffer.get(), vertexData);

    QVideoTextureHelper::UniformData uniformData{};
    const QMatrix4x4 identity;
    memcpy(uniformData.transformMatrix, identity.constData(), sizeof(uniformData.transformMatrix));
    memcpy(uniformData.colorMatrix, identity.constData(), sizeof(uniformData.colorMatrix));
    uniformData.opacity = 1.f;
    batch->updateDynamicBuffer(uniformBuffer.get(), 0, sizeof(uniformData), &uniformData);

    cb->beginPass(renderTarget.get(), Qt::black, { 1.0f, 0 }, batch);
    cb->setGraphicsPipeline(pipeline.get());
    cb->setViewport({ 0, 0, float(size.width()), float(size.height()) });
    cb->setShaderResources(srb.get());
    const QRhiCommandBuffer::VertexInput vertexBinding(vertexBuffer.get(), 0);
    cb->setVertexInput(0, 1, &vertexBinding);
    cb->draw(4);
    cb->endPass();

    QRhiReadbackResult result;
    QRhiResourceUpdateBatch *readbackBatch = rhi.nextResourceUpdateBatch();
    readbackBatch->readBackTexture(targetTexture.get(), &result);
    cb->resourceUpdate(readbackBatch);

    rhi.endOffscreenFrame();

    return result.data;
}

} // namespace QtMultimediaPrivate

QT_END_NAMESPACE
