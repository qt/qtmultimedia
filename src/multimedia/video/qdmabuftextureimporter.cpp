// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#include "qdmabuftextureimporter_p.h"

#include <QtMultimedia/private/qeglimagefunctions_p.h>
#include <QtMultimedia/private/qmultimedia_gl_support_p.h>
#include <QtMultimedia/private/qmultimedia_ranges_p.h>
#include <QtMultimedia/private/qmultimediautils_p.h>
#include <QtMultimedia/private/qvideotexturehelper_p.h>

#include <QtGui/qopenglcontext.h>
#include <QtGui/rhi/qrhi.h>
#include <QtCore/qloggingcategory.h>

#include <EGL/egl.h>
#include <EGL/eglext.h>

#include <array>
#include <variant>
#include <vector>

static_assert(QT_CONFIG(linux_dmabuf_egl));

QT_BEGIN_NAMESPACE

Q_STATIC_LOGGING_CATEGORY(qLDmaBuf, "qt.multimedia.dmabuf")

namespace QtMultimediaPrivate {

namespace {

// The attributes of one eglCreateImage() call for a DMA-BUF import, terminated by EGL_NONE.
struct DmaBufImageAttribs
{
    static constexpr size_t maxAttrCount = 6 + 4 * 10 + 1;

    std::array<EGLAttrib, maxAttrCount> values{};
    size_t count = 0;

    QSpan<const EGLAttrib> span() const { return { values.data(), qsizetype(count) }; }
};

DmaBufImageAttribs makeDmaBufImageAttribs(DRMFormat drmFormat, QSize imageSize,
                                          QSpan<const DmaBufPlane> imagePlanes)
{
    constexpr EGLint fdAttrs[4] = {
        EGL_DMA_BUF_PLANE0_FD_EXT,
        EGL_DMA_BUF_PLANE1_FD_EXT,
        EGL_DMA_BUF_PLANE2_FD_EXT,
        EGL_DMA_BUF_PLANE3_FD_EXT,
    };
    constexpr EGLint offsetAttrs[4] = {
        EGL_DMA_BUF_PLANE0_OFFSET_EXT,
        EGL_DMA_BUF_PLANE1_OFFSET_EXT,
        EGL_DMA_BUF_PLANE2_OFFSET_EXT,
        EGL_DMA_BUF_PLANE3_OFFSET_EXT,
    };
    constexpr EGLint pitchAttrs[4] = {
        EGL_DMA_BUF_PLANE0_PITCH_EXT,
        EGL_DMA_BUF_PLANE1_PITCH_EXT,
        EGL_DMA_BUF_PLANE2_PITCH_EXT,
        EGL_DMA_BUF_PLANE3_PITCH_EXT,
    };
    constexpr EGLint modifierLoAttrs[4] = {
        EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT,
        EGL_DMA_BUF_PLANE1_MODIFIER_LO_EXT,
        EGL_DMA_BUF_PLANE2_MODIFIER_LO_EXT,
        EGL_DMA_BUF_PLANE3_MODIFIER_LO_EXT,
    };
    constexpr EGLint modifierHiAttrs[4] = {
        EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT,
        EGL_DMA_BUF_PLANE1_MODIFIER_HI_EXT,
        EGL_DMA_BUF_PLANE2_MODIFIER_HI_EXT,
        EGL_DMA_BUF_PLANE3_MODIFIER_HI_EXT,
    };

    DmaBufImageAttribs result;
    std::array<EGLAttrib, DmaBufImageAttribs::maxAttrCount> &img_attr = result.values;
    img_attr = {
        EGL_LINUX_DRM_FOURCC_EXT,
        (EGLint)qToUnderlying(drmFormat),
        EGL_WIDTH,
        imageSize.width(),
        EGL_HEIGHT,
        imageSize.height(),
    };
    size_t img_attr_idx = 6;
    for (int plane = 0; plane < imagePlanes.size() && plane < 4; ++plane) {
        const DmaBufPlane &dmabuf = imagePlanes[plane];
        img_attr[img_attr_idx++] = fdAttrs[plane];
        img_attr[img_attr_idx++] = dmabuf.fd;
        img_attr[img_attr_idx++] = offsetAttrs[plane];
        img_attr[img_attr_idx++] = (EGLint)dmabuf.offset;
        img_attr[img_attr_idx++] = pitchAttrs[plane];
        img_attr[img_attr_idx++] = (EGLint)dmabuf.pitch;
        if (dmabuf.modifier != DmaBufFormatModifierInvalid) {
            const auto modifier = qToUnderlying(dmabuf.modifier);
            img_attr[img_attr_idx++] = modifierLoAttrs[plane];
            img_attr[img_attr_idx++] = EGLAttrib(modifier & 0xFFFFFFFF);
            img_attr[img_attr_idx++] = modifierHiAttrs[plane];
            img_attr[img_attr_idx++] = EGLAttrib(modifier >> 32);
        }
    }
    img_attr[img_attr_idx++] = EGL_NONE;
    Q_ASSERT(img_attr_idx <= DmaBufImageAttribs::maxAttrCount);
    result.count = img_attr_idx;
    return result;
}

} // namespace

static bool dmaModifierIsNotSupportedByDisplay(const DmaBufPlane &plane, EGLDisplay eglDisplay)
{
    if (plane.modifier == DmaBufFormatModifierInvalid)
        return true; // no modifier info to check

    auto &eglFunctions = QEglImageFunctions::instance();
    constexpr bool assumeSupportedWhenUnknown = true;
    const bool formatIsSupported =
            eglFunctions.isDmaBufModifierSupported(eglDisplay, plane.drmFormat, plane.modifier)
                    .value_or(assumeSupportedWhenUnknown);
    return formatIsSupported;
}

// Decides whether a failed import disables DMA-BUF import (unrecoverable) or only this frame.
static FailureSeverity classifyImportError(const EglImageImportError &error, EGLDisplay eglDisplay,
                                           const std::vector<QSpan<const DmaBufPlane>> &imagePlanes)
{
    const auto disableHardwareAcceleration = [&](qsizetype image, EGLError eglError) {
        qCWarning(qLDmaBuf) << "eglCreateImage failed for image" << image << "with" << eglError
                            << ", disabling hardware acceleration. "
                               "This could indicate an EGL implementation issue."
                               "\nEGL vendor:"
                            << eglQueryString(eglDisplay, EGL_VENDOR);
        // Disabling texture conversion here to fix QTBUG-112312
        return FailureSeverity::unrecoverable;
    };

    return std::visit(qOverloadedVisitor(
                              [&](const EglImageCreationFailed &failure) {
        switch (failure.error) {
        case EGLError::BadMatch:
            return disableHardwareAcceleration(failure.image, failure.error);
        case EGLError::BadParameter: {
            const bool dmaModifierNotSupported = ranges::any_of(imagePlanes[size_t(failure.image)],
                                                                [&](const DmaBufPlane &plane) {
                return dmaModifierIsNotSupportedByDisplay(plane, eglDisplay);
            });
            if (dmaModifierNotSupported)
                return disableHardwareAcceleration(failure.image, failure.error);
            return FailureSeverity::recoverable;
        }
        default:
            return FailureSeverity::recoverable;
        }
    },
                              [](const TextureBindFailed &) {
        return FailureSeverity::recoverable;
    }),
                      error);
}

static bool isExternalOesOnly(const QEglImageFunctions &eglFunctions, EGLDisplay eglDisplay,
                              const DmaBufPlane &plane)
{
    // an implicit modifier is assumed to be linear
    const DRMModifier modifier = plane.modifier == DmaBufFormatModifierInvalid
            ? DrmFormatModifierLinear
            : plane.modifier;
    return eglFunctions.isDmaBufModifierExternalOesOnly(eglDisplay, plane.drmFormat, modifier)
            .value_or(false);
}

q23::expected<DmaBufEglImages, FailureSeverity>
importDmaBufEglImages(QRhi &rhi, const EglImageContext &eglContext, QSpan<const DmaBufPlane> planes,
                      QVideoFrameFormat::PixelFormat qtFormat, QSize frameSize,
                      DmaBufImportMode importMode)
{
    qCDebug(qLDmaBuf) << "Importing EGL images from DMA buffer," << qtFormat;
    const EGLDisplay eglDisplay = eglContext.eglDisplay();

    const auto *desc = QVideoTextureHelper::textureDescription(qtFormat);
    const int nPlanes = desc->nplanes;
    Q_ASSERT(planes.size() == nPlanes);

    rhi.makeThreadLocalNativeContextCurrent();

    // Binding an external-only image to GL_TEXTURE_2D fails (e.g. NVIDIA, for dma-bufs it did not
    // allocate itself), so skip the import and let the caller use the CPU path.
    const auto &eglImageFunctions = QEglImageFunctions::instance();
    if (importMode == DmaBufImportMode::PerPlane
        && ranges::any_of(planes.first(nPlanes), [&](const DmaBufPlane &plane) {
        return isExternalOesOnly(eglImageFunctions, eglDisplay, plane);
    })) {
        qCDebug(qLDmaBuf) << "Planes can only be sampled as external textures, not importing";
        return q23::unexpected{ FailureSeverity::recoverable };
    }

    QVideoFrameFormat::PixelFormat texturePixelFormat = qtFormat;
    GLenum glTarget = GL_TEXTURE_2D;
    if (importMode == DmaBufImportMode::SingleImage) {
        // the driver converts the planes to RGB when sampling
        texturePixelFormat = QVideoFrameFormat::Format_RGBA8888;
#ifdef GL_OES_EGL_image_external
        if (QVideoTextureHelper::forceGlTextureExternalOesIsSet()) {
            texturePixelFormat = QVideoFrameFormat::Format_SamplerExternalOES;
            glTarget = GL_TEXTURE_EXTERNAL_OES;
        }
#endif
    }

    // One EGLImage per plane, or a single image combining all planes.
    std::vector<DmaBufImageAttribs> attribs;
    std::vector<QSpan<const DmaBufPlane>> imagePlanes;
    if (importMode == DmaBufImportMode::SingleImage) {
        const auto combinedFormat = dmaBufSingleImageFourccFromPixelFormat(qtFormat);
        if (!combinedFormat) {
            qCWarning(qLDmaBuf) << "No single-image DRM format for" << qtFormat;
            return q23::unexpected(FailureSeverity::recoverable);
        }
        attribs.push_back(
                makeDmaBufImageAttribs(*combinedFormat, frameSize, planes.first(nPlanes)));
        imagePlanes.push_back(planes.first(nPlanes));
    } else {
        for (int plane = 0; plane < nPlanes; ++plane) {
            const QSize planeSize = desc->rhiPlaneSize(frameSize, plane, &rhi);
            attribs.push_back(makeDmaBufImageAttribs(planes[plane].drmFormat, planeSize,
                                                     planes.subspan(plane, 1)));
            imagePlanes.push_back(planes.subspan(plane, 1));
        }
    }

    std::vector<EglImageSource> sources;
    sources.reserve(attribs.size());
    for (const DmaBufImageAttribs &imageAttribs : attribs)
        sources.push_back(EglImageSource{ EGL_LINUX_DMA_BUF_EXT, nullptr, imageAttribs.span() });

    q23::expected<std::vector<EGLImageHandle>, EglImageCreationFailed> created =
            createEglImages(eglContext, sources);
    if (!created) {
        return q23::unexpected(classifyImportError(EglImageImportError{ created.error() },
                                                   eglDisplay, imagePlanes));
    }

    DmaBufEglImages result{ {}, texturePixelFormat, glTarget };
    for (EGLImageHandle &image : *created)
        result.images.push_back(std::move(image));
    return result;
}

q23::expected<QVideoFrameTexturesHandlesUPtr, FailureSeverity>
importDmaBufTextures(QRhi &rhi, const EglImageContext &eglContext, const DmaBufEglImages &images,
                     std::shared_ptr<void> keepAlive)
{
    q23::expected<std::vector<GlTextureHandle>, TextureBindFailed> textures =
            bindEglImageTextures(rhi, eglContext, images.images, images.glTarget);
    if (!textures)
        return q23::unexpected(FailureSeverity::recoverable);

    return std::make_unique<EglImageTextureHandles>(
            rhi, std::move(*textures), images.texturePixelFormat, std::move(keepAlive));
}

q23::expected<QVideoFrameTexturesHandlesUPtr, FailureSeverity>
importDmaBufTextures(QRhi &rhi, const EglImageContext &eglContext, QSpan<const DmaBufPlane> planes,
                     QVideoFrameFormat::PixelFormat qtFormat, QSize frameSize,
                     std::shared_ptr<void> keepAlive, DmaBufImportMode importMode)
{
    auto images = importDmaBufEglImages(rhi, eglContext, planes, qtFormat, frameSize, importMode);
    if (!images)
        return q23::unexpected(images.error());

    // EGL allows the images to be destroyed once the textures are bound.
    return importDmaBufTextures(rhi, eglContext, *images, std::move(keepAlive));
}

} // namespace QtMultimediaPrivate

QT_END_NAMESPACE
