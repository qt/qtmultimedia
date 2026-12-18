// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

#include <QtMultimediaTestLib/private/rhi_support_p.h>
#include <QtMultimediaTestLib/private/udmabuftestutils_p.h>
#include <QtTest/qtest.h>
#include <QtMultimedia/private/qdmabuftextureimporter_p.h>
#include <QtMultimedia/private/qeglimagefunctions_p.h>
#include <QtMultimedia/private/qeglimagetextureimporter_p.h>
#include <QtMultimedia/private/qmultimedia_drm_support_p.h>
#include <QtMultimedia/private/qmultimedia_gl_support_p.h>
#include <QtMultimedia/private/qvideotexturehelper_p.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qopenglcontext.h>
#include <QtGui/qopenglfunctions.h>
#include <QtGui/qsurfaceformat.h>
#include <QtGui/rhi/qrhi.h>
#include <QtCore/qregularexpression.h>
#include <QtCore/qscopeguard.h>
#include <QtCore/qspan.h>
#include <QtCore/private/quniquehandle_types_p.h>

#include <array>
#include <optional>
#include <vector>

// NOLINTBEGIN(readability-convert-member-functions-to-static)

using namespace QtMultimediaPrivate;
using namespace QtMultimediaTest;
using namespace Qt::Literals;

namespace {

constexpr int nv12Width = 4;
constexpr int nv12Height = 4;
constexpr int nv12YPitch = nv12Width;
constexpr int nv12YSize = nv12YPitch * nv12Height;
constexpr int nv12UVPitch = nv12Width;
constexpr int nv12UVSize = nv12UVPitch * nv12Height / 2;

struct Nv12UdmabufPlanes
{
    QUniqueFileDescriptorHandle memfd;
    QUniqueFileDescriptorHandle dmabufFd;
    std::array<DmaBufPlane, 2> planes;
};

QByteArray nv12TestPixels()
{
    QByteArray pixels(nv12YSize + nv12UVSize, '\0');
    for (int i = 0; i < nv12YSize; ++i)
        pixels[i] = char(16 + i);
    for (int i = 0; i < nv12UVSize; ++i)
        pixels[nv12YSize + i] = char(64 + i);
    return pixels;
}

std::optional<Nv12UdmabufPlanes> createNv12UdmabufPlanes(QSpan<const DRMFormat> formats)
{
    const QByteArray pixels = nv12TestPixels();
    const quint64 bufferSize = udmabufPageAlignedSize(pixels.size());

    QUniqueFileDescriptorHandle memfd =
            createUdmabufTestMemfd(pixels, bufferSize, "tst_qdmabuftextureimporter");
    if (!memfd)
        return std::nullopt;

    QUniqueFileDescriptorHandle dmabufFd = createUdmabufFd(memfd, bufferSize);
    if (!dmabufFd)
        return std::nullopt;

    Nv12UdmabufPlanes result;
    result.memfd = std::move(memfd);
    result.dmabufFd = std::move(dmabufFd);
    result.planes[0] = { result.dmabufFd.get(), 0, quint32(nv12YPitch), formats[0] };
    result.planes[1] = { result.dmabufFd.get(), quint32(nv12YSize), quint32(nv12UVPitch),
                         formats[1] };
    return result;
}

constexpr int rgbaWidth = 4;
constexpr int rgbaHeight = 4;
constexpr int rgbaBytesPerPixel = 4;
constexpr int rgbaStride = rgbaWidth * rgbaBytesPerPixel;
constexpr QSize rgbaSize{ rgbaWidth, rgbaHeight };

struct GlTestEnvironment
{
    std::optional<OffscreenGlRhi> offscreen;
    std::optional<EglImageContext> eglContext;

    QRhi &rhi() { return *offscreen->rhi; }

    // Returns why the environment is unavailable, or an empty string on success.
    QString init()
    {
        q23::expected<OffscreenGlRhi, QString> created = createOffscreenGlRhi();
        if (!created)
            return u"Could not create an OpenGL ES2 QRhi backend on this system: "_s
                    + created.error();

        offscreen = std::move(*created);
        eglContext.emplace(offscreen->rhi.get());
        if (!eglContext->isValid())
            return u"EGL DMABUF import is not available (no EGL display or missing GL "
                   "extensions); try running with QT_XCB_GL_INTEGRATION=xcb_egl"_s;
        return {};
    }
};

struct RgbaUdmabuf
{
    QUniqueFileDescriptorHandle memfd;
    QUniqueFileDescriptorHandle dmabufFd;
    QByteArray pixels;

    DmaBufPlane plane() const
    {
        return { dmabufFd.get(), 0, quint32(rgbaStride),
                 dmaBufFourccFromPixelFormat(QVideoFrameFormat::Format_RGBA8888)[0] };
    }
};

// byte order in memory is R, G, B, A.
QByteArray solidRgbaPixels(uchar r, uchar g, uchar b)
{
    QByteArray pixels(rgbaStride * rgbaHeight, '\0');
    for (int i = 0; i < rgbaWidth * rgbaHeight; ++i) {
        char *p = pixels.data() + i * rgbaBytesPerPixel;
        p[0] = char(r);
        p[1] = char(g);
        p[2] = char(b);
        p[3] = char(255);
    }
    return pixels;
}

std::optional<RgbaUdmabuf> createRgbaUdmabuf(QByteArray pixels)
{
    const quint64 bufferSize = udmabufPageAlignedSize(pixels.size());

    QUniqueFileDescriptorHandle memfd =
            createUdmabufTestMemfd(pixels, bufferSize, "tst_qdmabuftextureimporter");
    if (!memfd)
        return std::nullopt;

    QUniqueFileDescriptorHandle dmabufFd = createUdmabufFd(memfd, bufferSize);
    if (!dmabufFd)
        return std::nullopt;

    return RgbaUdmabuf{ std::move(memfd), std::move(dmabufFd), std::move(pixels) };
}

std::array<EGLAttrib, 13> rgbaImageAttribs(int fd)
{
    return {
        EGL_LINUX_DRM_FOURCC_EXT,
        EGLAttrib(
                qToUnderlying(dmaBufFourccFromPixelFormat(QVideoFrameFormat::Format_RGBA8888)[0])),
        EGL_WIDTH,
        EGLAttrib(rgbaWidth),
        EGL_HEIGHT,
        EGLAttrib(rgbaHeight),
        EGL_DMA_BUF_PLANE0_FD_EXT,
        EGLAttrib(fd),
        EGL_DMA_BUF_PLANE0_OFFSET_EXT,
        0,
        EGL_DMA_BUF_PLANE0_PITCH_EXT,
        EGLAttrib(rgbaStride),
        EGL_NONE,
    };
}

} // namespace

class tst_QDmaBufTextureImporter : public QObject
{
    Q_OBJECT

private slots:
    void importDmaBufTextures_roundTripsPixelData_whenGivenUdmabufBackedPlane();
    void importDmaBufTextures_exposesBothHandles_whenGivenUdmabufBackedNV12Planes();
    void importDmaBufTextures_failsRecoverablyWithoutWarning_whenPlanesAreExternalOnly();
    void isDmaBufModifierExternalOnly_returnsNullopt_whenModifierIsNotAdvertised();
    void isDmaBufModifierExternalOnly_returnsSameResult_whenQueriedRepeatedly();
    void isDmaBufModifierSupported_agreesWithExternalOnlyLookup_whenModifierIsAdvertised();
    void importDmaBufTextures_exposesSingleHandle_whenGivenUdmabufBackedNV12PlanesSingleImage();
    void importDmaBufTextures_failsRecoverably_whenFormatHasNoSingleImageFourcc();
    void createEglImageTextures_reportsCreationFailure_whenFdIsInvalid();
    void createTexturesFromHandles_exposesSingleTexture_whenGivenSingleImageHandles();
    void createEglImages_returnsImagePerSource_whenGivenUdmabufBackedPlane();
    void createEglImages_reportsIndexOfFailedImage_whenLaterSourceHasInvalidFd();
    void bindEglImageTextures_roundTripsPixelData_whenImageIsBoundToTexture();
    void bindEglImageTextures_createsIndependentTextures_whenSameImagesAreBoundTwice();
    void createEglImageTextures_returnsTexturesAndImages_whenGivenUdmabufBackedSource();
    void importDmaBufEglImages_returnsImagePerPlane_whenGivenUdmabufBackedNV12Planes();
    void importDmaBufEglImages_returnsSingleImage_whenImportModeIsSingleImage();
    void importDmaBufEglImages_failsRecoverably_whenFormatHasNoSingleImageFourcc();
    void importDmaBufTextures_roundTripsPixelData_whenBindingImportedImages();
    void importDmaBufTextures_createsIndependentTextures_whenBindingSameImagesTwice();
    void importDmaBufTextures_keepsKeepAliveUntilHandlesAreReleased_whenBindingImportedImages();
};

void tst_QDmaBufTextureImporter::
        importDmaBufTextures_roundTripsPixelData_whenGivenUdmabufBackedPlane()
{
    if (!canUseUdmabuf())
        QSKIP("/dev/udmabuf is not accessible on this system");

    constexpr int width = 4;
    constexpr int height = 4;
    constexpr int bytesPerPixel = 4;
    constexpr int stride = width * bytesPerPixel;

    // A solid-color RGBA8888 buffer; byte order in memory is R, G, B, A.
    QByteArray pixels(stride * height, '\0');
    for (int i = 0; i < width * height; ++i) {
        char *p = pixels.data() + i * bytesPerPixel;
        p[0] = char(10);
        p[1] = char(20);
        p[2] = char(30);
        p[3] = char(255);
    }

    const quint64 bufferSize = udmabufPageAlignedSize(pixels.size());

    QUniqueFileDescriptorHandle memfd =
            createUdmabufTestMemfd(pixels, bufferSize, "tst_qdmabuftextureimporter");
    if (!memfd)
        QSKIP("Could not create a memfd-backed test buffer");

    QUniqueFileDescriptorHandle dmabufFd = createUdmabufFd(memfd, bufferSize);
    if (!dmabufFd)
        QSKIP("Could not wrap the test buffer as a udmabuf dma-buf fd");

    q23::expected<OffscreenGlRhi, QString> offscreenRhi = createOffscreenGlRhi();
    if (!offscreenRhi)
        QSKIP(qPrintable(u"Could not create an OpenGL ES2 QRhi backend on this system: "_s
                         + offscreenRhi.error()));
    auto &[fallbackSurface, rhi] = *offscreenRhi;

    EglImageContext eglContext(rhi.get());
    if (!eglContext.isValid())
        QSKIP("EGL DMABUF import is not available (no EGL display or missing GL extensions); "
              "try running with QT_XCB_GL_INTEGRATION=xcb_egl");

    QSpan<const DRMFormat> drmFormats =
            dmaBufFourccFromPixelFormat(QVideoFrameFormat::Format_RGBA8888);
    QVERIFY(!drmFormats.empty());

    DmaBufPlane plane;
    plane.fd = dmabufFd.get();
    plane.offset = 0;
    plane.pitch = stride;
    plane.drmFormat = drmFormats[0];

    q23::expected<QVideoFrameTexturesHandlesUPtr, FailureSeverity> handles =
            importDmaBufTextures(*rhi, eglContext, QSpan(&plane, 1),
                                 QVideoFrameFormat::Format_RGBA8888, QSize(width, height));

    if (!handles)
        QSKIP("Importing a CPU-backed dma-buf as a GL texture failed; the driver/EGL "
              "implementation on this system likely doesn't support it (see the qWarning "
              "above for the specific EGL/GL error)");

    rhi->makeThreadLocalNativeContextCurrent();
    const quint64 texture = (*handles)->textureHandle(*rhi, 0);
    QVERIFY(texture != 0);

    // The import samples linearly and clamps to the edge.
    QOpenGLContext *glContext = QOpenGLContext::currentContext();
    QVERIFY(glContext);
    QOpenGLFunctions gl(glContext);
    gl.glBindTexture(GL_TEXTURE_2D, GLuint(texture));
    GLint minFilter = 0;
    GLint magFilter = 0;
    GLint wrapS = 0;
    GLint wrapT = 0;
    gl.glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &minFilter);
    gl.glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &magFilter);
    gl.glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, &wrapS);
    gl.glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, &wrapT);
    gl.glBindTexture(GL_TEXTURE_2D, 0);
    QCOMPARE(minFilter, GLint(GL_LINEAR));
    QCOMPARE(magFilter, GLint(GL_LINEAR));
    QCOMPARE(wrapS, GLint(GL_CLAMP_TO_EDGE));
    QCOMPARE(wrapT, GLint(GL_CLAMP_TO_EDGE));

    auto readbackResult = readBackPlane(*rhi, texture, QSize(width, height), QRhiTexture::RGBA8);
    if (!readbackResult)
        QFAIL(qPrintable(u"Failed to read back RGBA plane: "_s + readbackResult.error()));

    QCOMPARE(*readbackResult, pixels);
}

void tst_QDmaBufTextureImporter::
        importDmaBufTextures_exposesBothHandles_whenGivenUdmabufBackedNV12Planes()
{
    if (!canUseUdmabuf())
        QSKIP("/dev/udmabuf is not accessible on this system");

    QSpan<const DRMFormat> drmFormats = dmaBufFourccFromPixelFormat(QVideoFrameFormat::Format_NV12);
    QVERIFY(drmFormats.size() == 2);

    std::optional<Nv12UdmabufPlanes> nv12 = createNv12UdmabufPlanes(drmFormats);
    if (!nv12)
        QSKIP("Could not create udmabuf-backed NV12 test planes");

    q23::expected<OffscreenGlRhi, QString> offscreenRhi = createOffscreenGlRhi();
    if (!offscreenRhi)
        QSKIP(qPrintable(u"Could not create an OpenGL ES2 QRhi backend on this system: "_s
                         + offscreenRhi.error()));
    auto &[fallbackSurface, rhi] = *offscreenRhi;

    EglImageContext eglContext(rhi.get());
    if (!eglContext.isValid())
        QSKIP("EGL DMABUF import is not available (no EGL display or missing GL extensions); "
              "try running with QT_XCB_GL_INTEGRATION=xcb_egl");

    q23::expected<QVideoFrameTexturesHandlesUPtr, FailureSeverity> handles = importDmaBufTextures(
            *rhi, eglContext, QSpan<const DmaBufPlane>(nv12->planes.data(), nv12->planes.size()),
            QVideoFrameFormat::Format_NV12, QSize(nv12Width, nv12Height));

    if (!handles)
        QSKIP("Importing a CPU-backed dma-buf as GL textures failed; the driver/EGL "
              "implementation on this system likely doesn't support it (see the qWarning "
              "above for the specific EGL/GL error)");

    rhi->makeThreadLocalNativeContextCurrent();
    QVERIFY((*handles)->textureHandle(*rhi, 0) != 0);
    QVERIFY((*handles)->textureHandle(*rhi, 1) != 0);
}

void tst_QDmaBufTextureImporter::
        importDmaBufTextures_failsRecoverablyWithoutWarning_whenPlanesAreExternalOnly()
{
    if (!canUseUdmabuf())
        QSKIP("/dev/udmabuf is not accessible on this system");

    QSpan<const DRMFormat> drmFormats = dmaBufFourccFromPixelFormat(QVideoFrameFormat::Format_NV12);
    QVERIFY(drmFormats.size() == 2);

    std::optional<Nv12UdmabufPlanes> nv12 = createNv12UdmabufPlanes(drmFormats);
    if (!nv12)
        QSKIP("Could not create udmabuf-backed NV12 test planes");

    q23::expected<OffscreenGlRhi, QString> offscreenRhi = createOffscreenGlRhi();
    if (!offscreenRhi)
        QSKIP(qPrintable(u"Could not create an OpenGL ES2 QRhi backend on this system: "_s
                         + offscreenRhi.error()));
    auto &[fallbackSurface, rhi] = *offscreenRhi;

    EglImageContext eglContext(rhi.get());
    if (!eglContext.isValid())
        QSKIP("EGL DMABUF import is not available (no EGL display or missing GL extensions); "
              "try running with QT_XCB_GL_INTEGRATION=xcb_egl");

    const bool linearIsExternalOnly =
            QEglImageFunctions::instance()
                    .isDmaBufModifierExternalOesOnly(eglContext.eglDisplay(), drmFormats[0],
                                                     DrmFormatModifierLinear)
                    .value_or(false);
    if (!linearIsExternalOnly)
        QSKIP("The driver can sample linear dma-bufs as GL_TEXTURE_2D");

    // Binding an external-only image to GL_TEXTURE_2D fails in the driver; the importer
    // must not attempt it.
    QTest::failOnWarning(QRegularExpression(u"eglCreateImage|eglImageTargetTexture2D"_s));

    q23::expected<QVideoFrameTexturesHandlesUPtr, FailureSeverity> handles = importDmaBufTextures(
            *rhi, eglContext, QSpan<const DmaBufPlane>(nv12->planes.data(), nv12->planes.size()),
            QVideoFrameFormat::Format_NV12, QSize(nv12Width, nv12Height));

    QVERIFY(!handles);
    QCOMPARE_EQ(handles.error(), FailureSeverity::recoverable);
}

void tst_QDmaBufTextureImporter::
        isDmaBufModifierExternalOnly_returnsNullopt_whenModifierIsNotAdvertised()
{
    q23::expected<OffscreenGlRhi, QString> offscreenRhi = createOffscreenGlRhi();
    if (!offscreenRhi)
        QSKIP(qPrintable(u"Could not create an OpenGL ES2 QRhi backend on this system: "_s
                         + offscreenRhi.error()));
    auto &[fallbackSurface, rhi] = *offscreenRhi;

    EglImageContext eglContext(rhi.get());
    if (!eglContext.isValid())
        QSKIP("EGL DMABUF import is not available (no EGL display or missing GL extensions); "
              "try running with QT_XCB_GL_INTEGRATION=xcb_egl");

    constexpr DRMModifier unadvertisedModifier{ 0x00ffeeddccbbaa99 };
    const std::optional<bool> externalOnly =
            QEglImageFunctions::instance().isDmaBufModifierExternalOesOnly(
                    eglContext.eglDisplay(), DRMFormat::R8, unadvertisedModifier);

    QCOMPARE_EQ(externalOnly.has_value(), false);
}

void tst_QDmaBufTextureImporter::
        isDmaBufModifierExternalOnly_returnsSameResult_whenQueriedRepeatedly()
{
    q23::expected<OffscreenGlRhi, QString> offscreenRhi = createOffscreenGlRhi();
    if (!offscreenRhi)
        QSKIP(qPrintable(u"Could not create an OpenGL ES2 QRhi backend on this system: "_s
                         + offscreenRhi.error()));
    auto &[fallbackSurface, rhi] = *offscreenRhi;

    EglImageContext eglContext(rhi.get());
    if (!eglContext.isValid())
        QSKIP("EGL DMABUF import is not available (no EGL display or missing GL extensions); "
              "try running with QT_XCB_GL_INTEGRATION=xcb_egl");

    const QEglImageFunctions &eglFunctions = QEglImageFunctions::instance();
    const EGLDisplay display = eglContext.eglDisplay();

    const std::optional<bool> first = eglFunctions.isDmaBufModifierExternalOesOnly(
            display, DRMFormat::R8, DrmFormatModifierLinear);
    const std::optional<bool> second = eglFunctions.isDmaBufModifierExternalOesOnly(
            display, DRMFormat::R8, DrmFormatModifierLinear);
    QCOMPARE_EQ(second, first);

    eglFunctions.isDmaBufModifierExternalOesOnly(display, DRMFormat::NV12, DrmFormatModifierLinear);

    const std::optional<bool> third = eglFunctions.isDmaBufModifierExternalOesOnly(
            display, DRMFormat::R8, DrmFormatModifierLinear);
    QCOMPARE_EQ(third, first);
}

void tst_QDmaBufTextureImporter::
        isDmaBufModifierSupported_agreesWithExternalOnlyLookup_whenModifierIsAdvertised()
{
    q23::expected<OffscreenGlRhi, QString> offscreenRhi = createOffscreenGlRhi();
    if (!offscreenRhi)
        QSKIP(qPrintable(u"Could not create an OpenGL ES2 QRhi backend on this system: "_s
                         + offscreenRhi.error()));
    auto &[fallbackSurface, rhi] = *offscreenRhi;

    EglImageContext eglContext(rhi.get());
    if (!eglContext.isValid())
        QSKIP("EGL DMABUF import is not available (no EGL display or missing GL extensions); "
              "try running with QT_XCB_GL_INTEGRATION=xcb_egl");

    const QEglImageFunctions &eglFunctions = QEglImageFunctions::instance();
    const EGLDisplay display = eglContext.eglDisplay();

    const std::optional<bool> linearExternalOnly = eglFunctions.isDmaBufModifierExternalOesOnly(
            display, DRMFormat::R8, DrmFormatModifierLinear);
    const std::optional<bool> linearSupported =
            eglFunctions.isDmaBufModifierSupported(display, DRMFormat::R8, DrmFormatModifierLinear);
    if (linearExternalOnly.has_value()) {
        QVERIFY(linearSupported.has_value());
        QCOMPARE_EQ(*linearSupported, true);
    }

    constexpr DRMModifier unadvertisedModifier{ 0x00ffeeddccbbaa99 };
    QCOMPARE_EQ(
            eglFunctions
                    .isDmaBufModifierExternalOesOnly(display, DRMFormat::R8, unadvertisedModifier)
                    .has_value(),
            false);

    const std::optional<bool> unadvertisedSupported =
            eglFunctions.isDmaBufModifierSupported(display, DRMFormat::R8, unadvertisedModifier);
    QCOMPARE_EQ(unadvertisedSupported.has_value(), linearSupported.has_value());
    QCOMPARE_EQ(unadvertisedSupported.value_or(false), false);
}

void tst_QDmaBufTextureImporter::
        importDmaBufTextures_exposesSingleHandle_whenGivenUdmabufBackedNV12PlanesSingleImage()
{
    if (!canUseUdmabuf())
        QSKIP("/dev/udmabuf is not accessible on this system");

    const bool previousForce = QVideoTextureHelper::forceGlTextureExternalOesIsSet();
    auto restoreForce = qScopeGuard([&] {
        QVideoTextureHelper::setForceGlTextureExternalOesIsSet(previousForce);
    });
    QVideoTextureHelper::setForceGlTextureExternalOesIsSet(false);

    static constexpr std::array<DRMFormat, 2> combinedFormats = { DRMFormat::NV12,
                                                                  DRMFormat::NV12 };

    std::optional<Nv12UdmabufPlanes> nv12 = createNv12UdmabufPlanes(
            QSpan<const DRMFormat>(combinedFormats.data(), combinedFormats.size()));
    if (!nv12)
        QSKIP("Could not create udmabuf-backed NV12 test planes");

    q23::expected<OffscreenGlRhi, QString> offscreenRhi = createOffscreenGlRhi();
    if (!offscreenRhi)
        QSKIP(qPrintable(u"Could not create an OpenGL ES2 QRhi backend on this system: "_s
                         + offscreenRhi.error()));
    auto &[fallbackSurface, rhi] = *offscreenRhi;

    EglImageContext eglContext(rhi.get());
    if (!eglContext.isValid())
        QSKIP("EGL DMABUF import is not available (no EGL display or missing GL extensions); "
              "try running with QT_XCB_GL_INTEGRATION=xcb_egl");

    q23::expected<QVideoFrameTexturesHandlesUPtr, FailureSeverity> handles = importDmaBufTextures(
            *rhi, eglContext, QSpan<const DmaBufPlane>(nv12->planes.data(), nv12->planes.size()),
            QVideoFrameFormat::Format_NV12, QSize(nv12Width, nv12Height), {},
            DmaBufImportMode::SingleImage);

    if (!handles)
        QSKIP("Importing a CPU-backed dma-buf as a single GL texture failed; the driver/EGL "
              "implementation on this system likely doesn't support multi-plane EGL images "
              "(see the qWarning above for the specific EGL/GL error)");

    rhi->makeThreadLocalNativeContextCurrent();
    QVERIFY((*handles)->textureHandle(*rhi, 0) != 0);
    QVERIFY((*handles)->texturePixelFormat().has_value());
    QCOMPARE_EQ(*(*handles)->texturePixelFormat(), QVideoFrameFormat::Format_RGBA8888);
}

void tst_QDmaBufTextureImporter::
        importDmaBufTextures_failsRecoverably_whenFormatHasNoSingleImageFourcc()
{
    q23::expected<OffscreenGlRhi, QString> offscreenRhi = createOffscreenGlRhi();
    if (!offscreenRhi)
        QSKIP(qPrintable(u"Could not create an OpenGL ES2 QRhi backend on this system: "_s
                         + offscreenRhi.error()));
    auto &[fallbackSurface, rhi] = *offscreenRhi;

    EglImageContext eglContext(rhi.get());
    if (!eglContext.isValid())
        QSKIP("EGL DMABUF import is not available (no EGL display or missing GL extensions); "
              "try running with QT_XCB_GL_INTEGRATION=xcb_egl");

    // The format is rejected before any plane is imported, so the fd is never used.
    const DmaBufPlane plane{ -1, 0, 0, DRMFormat::ARGB8888 };

    q23::expected<QVideoFrameTexturesHandlesUPtr, FailureSeverity> handles =
            importDmaBufTextures(*rhi, eglContext, QSpan<const DmaBufPlane>(&plane, 1),
                                 QVideoFrameFormat::Format_RGBA8888, QSize(nv12Width, nv12Height),
                                 {}, DmaBufImportMode::SingleImage);

    QVERIFY(!handles);
    QCOMPARE_EQ(handles.error(), FailureSeverity::recoverable);
}

void tst_QDmaBufTextureImporter::createEglImageTextures_reportsCreationFailure_whenFdIsInvalid()
{
    q23::expected<OffscreenGlRhi, QString> offscreenRhi = createOffscreenGlRhi();
    if (!offscreenRhi)
        QSKIP(qPrintable(u"Could not create an OpenGL ES2 QRhi backend on this system: "_s
                         + offscreenRhi.error()));
    auto &[fallbackSurface, rhi] = *offscreenRhi;

    EglImageContext eglContext(rhi.get());
    if (!eglContext.isValid())
        QSKIP("EGL DMABUF import is not available (no EGL display or missing GL extensions); "
              "try running with QT_XCB_GL_INTEGRATION=xcb_egl");

    // An invalid fd makes eglCreateImage() fail before any texture is created.
    const EGLAttrib attribs[] = {
        EGL_LINUX_DRM_FOURCC_EXT,
        EGLAttrib(qToUnderlying(DRMFormat::ARGB8888)),
        EGL_WIDTH,
        EGLAttrib(nv12Width),
        EGL_HEIGHT,
        EGLAttrib(nv12Height),
        EGL_DMA_BUF_PLANE0_FD_EXT,
        -1,
        EGL_DMA_BUF_PLANE0_OFFSET_EXT,
        0,
        EGL_DMA_BUF_PLANE0_PITCH_EXT,
        EGLAttrib(nv12Width * 4),
        EGL_NONE,
    };
    const EglImageSource source{ EGL_LINUX_DMA_BUF_EXT, nullptr, QSpan(attribs) };

    q23::expected<EglImageTextures, EglImageImportError> imports =
            createEglImageTextures(*rhi, eglContext, QSpan(&source, 1), GL_TEXTURE_2D);

    QVERIFY(!imports);
    QVERIFY(std::holds_alternative<EglImageCreationFailed>(imports.error()));
    const auto &failure = std::get<EglImageCreationFailed>(imports.error());
    QCOMPARE(failure.image, qsizetype(0));
    QCOMPARE_NE(failure.error, EGLError::Success);
}

void tst_QDmaBufTextureImporter::
        createTexturesFromHandles_exposesSingleTexture_whenGivenSingleImageHandles()
{
    q23::expected<OffscreenGlRhi, QString> offscreenRhi = createOffscreenGlRhi();
    if (!offscreenRhi)
        QSKIP(qPrintable(u"Could not create an OpenGL ES2 QRhi backend on this system: "_s
                         + offscreenRhi.error()));
    auto &[fallbackSurface, rhi] = *offscreenRhi;

    rhi->makeThreadLocalNativeContextCurrent();
    QOpenGLContext *glContext = QOpenGLContext::currentContext();
    if (!glContext)
        QSKIP("No current OpenGL context");

    QOpenGLFunctions gl(glContext);
    for (const QVideoFrameFormat::PixelFormat texturePixelFormat :
         { QVideoFrameFormat::Format_RGBA8888, QVideoFrameFormat::Format_SamplerExternalOES }) {
        GLuint rawTexture = 0;
        gl.glGenTextures(1, &rawTexture);
        gl.glBindTexture(GL_TEXTURE_2D, rawTexture);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, nv12Width, nv12Height, 0, GL_RGBA,
                        GL_UNSIGNED_BYTE, nullptr);
        gl.glBindTexture(GL_TEXTURE_2D, 0);

        std::vector<GlTextureHandle> glTextures;
        glTextures.push_back(GlTextureHandle{ rawTexture, GlTextureDeleter(glContext) });

        QVideoFrameTexturesUPtr textures = QVideoTextureHelper::createTexturesFromHandles(
                std::make_unique<EglImageTextureHandles>(*rhi, std::move(glTextures),
                                                         texturePixelFormat),
                *rhi, QVideoFrameFormat::Format_NV12, QSize(nv12Width, nv12Height));

        QVERIFY(textures);
        QVERIFY(textures->texture(0));
        QVERIFY(!textures->texture(1));
        QCOMPARE_EQ(textures->texture(0)->flags().testFlag(QRhiTexture::ExternalOES),
                    texturePixelFormat == QVideoFrameFormat::Format_SamplerExternalOES);
    }
}

void tst_QDmaBufTextureImporter::createEglImages_returnsImagePerSource_whenGivenUdmabufBackedPlane()
{
    if (!canUseUdmabuf())
        QSKIP("/dev/udmabuf is not accessible on this system");

    GlTestEnvironment gl;
    if (const QString reason = gl.init(); !reason.isEmpty())
        QSKIP(qPrintable(reason));

    std::optional<RgbaUdmabuf> buffer = createRgbaUdmabuf(solidRgbaPixels(10, 20, 30));
    if (!buffer)
        QSKIP("Could not create a udmabuf-backed test buffer");

    const std::array<EGLAttrib, 13> attribs = rgbaImageAttribs(buffer->dmabufFd.get());
    const std::array<EglImageSource, 2> sources{
        EglImageSource{ EGL_LINUX_DMA_BUF_EXT, nullptr, QSpan(attribs) },
        EglImageSource{ EGL_LINUX_DMA_BUF_EXT, nullptr, QSpan(attribs) },
    };

    q23::expected<std::vector<EGLImageHandle>, EglImageCreationFailed> images =
            createEglImages(*gl.eglContext, QSpan<const EglImageSource>(sources));
    if (!images)
        QSKIP("Creating an EGL image from a CPU-backed dma-buf failed; the driver/EGL "
              "implementation on this system likely doesn't support it");

    QCOMPARE_EQ(images->size(), size_t(2));
    for (const EGLImageHandle &image : *images)
        QVERIFY(image.isValid());
}

void tst_QDmaBufTextureImporter::
        createEglImages_reportsIndexOfFailedImage_whenLaterSourceHasInvalidFd()
{
    if (!canUseUdmabuf())
        QSKIP("/dev/udmabuf is not accessible on this system");

    GlTestEnvironment gl;
    if (const QString reason = gl.init(); !reason.isEmpty())
        QSKIP(qPrintable(reason));

    std::optional<RgbaUdmabuf> buffer = createRgbaUdmabuf(solidRgbaPixels(10, 20, 30));
    if (!buffer)
        QSKIP("Could not create a udmabuf-backed test buffer");

    const std::array<EGLAttrib, 13> validAttribs = rgbaImageAttribs(buffer->dmabufFd.get());
    const std::array<EGLAttrib, 13> invalidAttribs = rgbaImageAttribs(-1);
    const std::array<EglImageSource, 2> sources{
        EglImageSource{ EGL_LINUX_DMA_BUF_EXT, nullptr, QSpan(validAttribs) },
        EglImageSource{ EGL_LINUX_DMA_BUF_EXT, nullptr, QSpan(invalidAttribs) },
    };

    if (!createEglImages(*gl.eglContext, QSpan<const EglImageSource>(sources.data(), 1)))
        QSKIP("Creating an EGL image from a CPU-backed dma-buf failed; the driver/EGL "
              "implementation on this system likely doesn't support it");

    q23::expected<std::vector<EGLImageHandle>, EglImageCreationFailed> images =
            createEglImages(*gl.eglContext, QSpan<const EglImageSource>(sources));

    QVERIFY(!images);
    QCOMPARE(images.error().image, qsizetype(1));
    QCOMPARE_NE(images.error().error, EGLError::Success);
}

void tst_QDmaBufTextureImporter::
        bindEglImageTextures_roundTripsPixelData_whenImageIsBoundToTexture()
{
    if (!canUseUdmabuf())
        QSKIP("/dev/udmabuf is not accessible on this system");

    GlTestEnvironment gl;
    if (const QString reason = gl.init(); !reason.isEmpty())
        QSKIP(qPrintable(reason));

    std::optional<RgbaUdmabuf> buffer = createRgbaUdmabuf(solidRgbaPixels(10, 20, 30));
    if (!buffer)
        QSKIP("Could not create a udmabuf-backed test buffer");

    const std::array<EGLAttrib, 13> attribs = rgbaImageAttribs(buffer->dmabufFd.get());
    const EglImageSource source{ EGL_LINUX_DMA_BUF_EXT, nullptr, QSpan(attribs) };
    q23::expected<std::vector<EGLImageHandle>, EglImageCreationFailed> images =
            createEglImages(*gl.eglContext, QSpan(&source, 1));
    if (!images)
        QSKIP("Creating an EGL image from a CPU-backed dma-buf failed; the driver/EGL "
              "implementation on this system likely doesn't support it");

    q23::expected<std::vector<GlTextureHandle>, TextureBindFailed> textures = bindEglImageTextures(
            gl.rhi(), *gl.eglContext, QSpan<const EGLImageHandle>(*images), GL_TEXTURE_2D);
    if (!textures)
        QSKIP("Binding an EGL image to a GL texture failed; the driver likely cannot sample "
              "it as GL_TEXTURE_2D");

    QCOMPARE_EQ(textures->size(), size_t(1));

    gl.rhi().makeThreadLocalNativeContextCurrent();
    auto readback =
            readBackPlane(gl.rhi(), quint64((*textures)[0].get()), rgbaSize, QRhiTexture::RGBA8);
    if (!readback)
        QFAIL(qPrintable(u"Failed to read back RGBA plane: "_s + readback.error()));
    QCOMPARE(*readback, buffer->pixels);
}

void tst_QDmaBufTextureImporter::
        bindEglImageTextures_createsIndependentTextures_whenSameImagesAreBoundTwice()
{
    if (!canUseUdmabuf())
        QSKIP("/dev/udmabuf is not accessible on this system");

    GlTestEnvironment gl;
    if (const QString reason = gl.init(); !reason.isEmpty())
        QSKIP(qPrintable(reason));

    std::optional<RgbaUdmabuf> buffer = createRgbaUdmabuf(solidRgbaPixels(10, 20, 30));
    if (!buffer)
        QSKIP("Could not create a udmabuf-backed test buffer");

    const std::array<EGLAttrib, 13> attribs = rgbaImageAttribs(buffer->dmabufFd.get());
    const EglImageSource source{ EGL_LINUX_DMA_BUF_EXT, nullptr, QSpan(attribs) };
    q23::expected<std::vector<EGLImageHandle>, EglImageCreationFailed> images =
            createEglImages(*gl.eglContext, QSpan(&source, 1));
    if (!images)
        QSKIP("Creating an EGL image from a CPU-backed dma-buf failed; the driver/EGL "
              "implementation on this system likely doesn't support it");

    const QSpan<const EGLImageHandle> imageSpan(*images);
    auto first = bindEglImageTextures(gl.rhi(), *gl.eglContext, imageSpan, GL_TEXTURE_2D);
    if (!first)
        QSKIP("Binding an EGL image to a GL texture failed; the driver likely cannot sample "
              "it as GL_TEXTURE_2D");
    auto second = bindEglImageTextures(gl.rhi(), *gl.eglContext, imageSpan, GL_TEXTURE_2D);
    QVERIFY(second);

    QCOMPARE_NE((*first)[0].get(), (*second)[0].get());

    // The images are not consumed by binding, and not owned by the textures.
    first->clear();

    gl.rhi().makeThreadLocalNativeContextCurrent();
    auto readback =
            readBackPlane(gl.rhi(), quint64((*second)[0].get()), rgbaSize, QRhiTexture::RGBA8);
    if (!readback)
        QFAIL(qPrintable(u"Failed to read back RGBA plane: "_s + readback.error()));
    QCOMPARE(*readback, buffer->pixels);
}

void tst_QDmaBufTextureImporter::
        createEglImageTextures_returnsTexturesAndImages_whenGivenUdmabufBackedSource()
{
    if (!canUseUdmabuf())
        QSKIP("/dev/udmabuf is not accessible on this system");

    GlTestEnvironment gl;
    if (const QString reason = gl.init(); !reason.isEmpty())
        QSKIP(qPrintable(reason));

    std::optional<RgbaUdmabuf> buffer = createRgbaUdmabuf(solidRgbaPixels(10, 20, 30));
    if (!buffer)
        QSKIP("Could not create a udmabuf-backed test buffer");

    const std::array<EGLAttrib, 13> attribs = rgbaImageAttribs(buffer->dmabufFd.get());
    const EglImageSource source{ EGL_LINUX_DMA_BUF_EXT, nullptr, QSpan(attribs) };

    q23::expected<EglImageTextures, EglImageImportError> imports =
            createEglImageTextures(gl.rhi(), *gl.eglContext, QSpan(&source, 1), GL_TEXTURE_2D);
    if (!imports)
        QSKIP("Importing a CPU-backed dma-buf as a GL texture failed; the driver/EGL "
              "implementation on this system likely doesn't support it");

    QCOMPARE_EQ(imports->textures.size(), size_t(1));
    QCOMPARE_EQ(imports->images.size(), size_t(1));
    QVERIFY(imports->textures[0].isValid());
    QVERIFY(imports->images[0].isValid());
}

void tst_QDmaBufTextureImporter::
        importDmaBufEglImages_returnsImagePerPlane_whenGivenUdmabufBackedNV12Planes()
{
    if (!canUseUdmabuf())
        QSKIP("/dev/udmabuf is not accessible on this system");

    QSpan<const DRMFormat> drmFormats = dmaBufFourccFromPixelFormat(QVideoFrameFormat::Format_NV12);
    QVERIFY(drmFormats.size() == 2);

    std::optional<Nv12UdmabufPlanes> nv12 = createNv12UdmabufPlanes(drmFormats);
    if (!nv12)
        QSKIP("Could not create udmabuf-backed NV12 test planes");

    GlTestEnvironment gl;
    if (const QString reason = gl.init(); !reason.isEmpty())
        QSKIP(qPrintable(reason));

    q23::expected<DmaBufEglImages, FailureSeverity> images = importDmaBufEglImages(
            gl.rhi(), *gl.eglContext,
            QSpan<const DmaBufPlane>(nv12->planes.data(), nv12->planes.size()),
            QVideoFrameFormat::Format_NV12, QSize(nv12Width, nv12Height));

    if (!images)
        QSKIP("Importing a CPU-backed dma-buf as EGL images failed; the driver/EGL "
              "implementation on this system likely doesn't support it (see the qWarning "
              "above for the specific EGL error)");

    QCOMPARE_EQ(images->images.size(), qsizetype(2));
    for (const EGLImageHandle &image : images->images)
        QVERIFY(image.isValid());
}

void tst_QDmaBufTextureImporter::
        importDmaBufEglImages_returnsSingleImage_whenImportModeIsSingleImage()
{
    if (!canUseUdmabuf())
        QSKIP("/dev/udmabuf is not accessible on this system");

    const bool previousForce = QVideoTextureHelper::forceGlTextureExternalOesIsSet();
    auto restoreForce = qScopeGuard(
            [&] { QVideoTextureHelper::setForceGlTextureExternalOesIsSet(previousForce); });
    QVideoTextureHelper::setForceGlTextureExternalOesIsSet(false);

    static constexpr std::array<DRMFormat, 2> combinedFormats = { DRMFormat::NV12,
                                                                  DRMFormat::NV12 };

    std::optional<Nv12UdmabufPlanes> nv12 = createNv12UdmabufPlanes(
            QSpan<const DRMFormat>(combinedFormats.data(), combinedFormats.size()));
    if (!nv12)
        QSKIP("Could not create udmabuf-backed NV12 test planes");

    GlTestEnvironment gl;
    if (const QString reason = gl.init(); !reason.isEmpty())
        QSKIP(qPrintable(reason));

    q23::expected<DmaBufEglImages, FailureSeverity> images = importDmaBufEglImages(
            gl.rhi(), *gl.eglContext,
            QSpan<const DmaBufPlane>(nv12->planes.data(), nv12->planes.size()),
            QVideoFrameFormat::Format_NV12, QSize(nv12Width, nv12Height),
            DmaBufImportMode::SingleImage);

    if (!images)
        QSKIP("Importing a CPU-backed dma-buf as a single EGL image failed; the driver/EGL "
              "implementation on this system likely doesn't support multi-plane EGL images "
              "(see the qWarning above for the specific EGL error)");

    QCOMPARE_EQ(images->images.size(), qsizetype(1));
    QVERIFY(images->images[0].isValid());
    QCOMPARE_EQ(images->texturePixelFormat, QVideoFrameFormat::Format_RGBA8888);
}

void tst_QDmaBufTextureImporter::
        importDmaBufEglImages_failsRecoverably_whenFormatHasNoSingleImageFourcc()
{
    GlTestEnvironment gl;
    if (const QString reason = gl.init(); !reason.isEmpty())
        QSKIP(qPrintable(reason));

    // The format is rejected before any plane is imported, so the fd is never used.
    const DmaBufPlane plane{ -1, 0, 0, DRMFormat::ARGB8888 };

    q23::expected<DmaBufEglImages, FailureSeverity> images =
            importDmaBufEglImages(gl.rhi(), *gl.eglContext, QSpan<const DmaBufPlane>(&plane, 1),
                                  QVideoFrameFormat::Format_RGBA8888, QSize(nv12Width, nv12Height),
                                  DmaBufImportMode::SingleImage);

    QVERIFY(!images);
    QCOMPARE_EQ(images.error(), FailureSeverity::recoverable);
}

void tst_QDmaBufTextureImporter::
        importDmaBufTextures_roundTripsPixelData_whenBindingImportedImages()
{
    if (!canUseUdmabuf())
        QSKIP("/dev/udmabuf is not accessible on this system");

    GlTestEnvironment gl;
    if (const QString reason = gl.init(); !reason.isEmpty())
        QSKIP(qPrintable(reason));

    std::optional<RgbaUdmabuf> buffer = createRgbaUdmabuf(solidRgbaPixels(10, 20, 30));
    if (!buffer)
        QSKIP("Could not create a udmabuf-backed test buffer");

    const DmaBufPlane plane = buffer->plane();
    q23::expected<DmaBufEglImages, FailureSeverity> images =
            importDmaBufEglImages(gl.rhi(), *gl.eglContext, QSpan(&plane, 1),
                                  QVideoFrameFormat::Format_RGBA8888, rgbaSize);
    if (!images)
        QSKIP("Importing a CPU-backed dma-buf as EGL images failed; the driver/EGL "
              "implementation on this system likely doesn't support it");

    q23::expected<QVideoFrameTexturesHandlesUPtr, FailureSeverity> handles =
            importDmaBufTextures(gl.rhi(), *gl.eglContext, *images);
    if (!handles)
        QSKIP("Binding the imported EGL images failed; the driver likely cannot sample them");

    gl.rhi().makeThreadLocalNativeContextCurrent();
    const quint64 texture = (*handles)->textureHandle(gl.rhi(), 0);
    QVERIFY(texture != 0);

    auto readback = readBackPlane(gl.rhi(), texture, rgbaSize, QRhiTexture::RGBA8);
    if (!readback)
        QFAIL(qPrintable(u"Failed to read back RGBA plane: "_s + readback.error()));
    QCOMPARE(*readback, buffer->pixels);
}

void tst_QDmaBufTextureImporter::
        importDmaBufTextures_createsIndependentTextures_whenBindingSameImagesTwice()
{
    if (!canUseUdmabuf())
        QSKIP("/dev/udmabuf is not accessible on this system");

    GlTestEnvironment gl;
    if (const QString reason = gl.init(); !reason.isEmpty())
        QSKIP(qPrintable(reason));

    std::optional<RgbaUdmabuf> buffer = createRgbaUdmabuf(solidRgbaPixels(10, 20, 30));
    if (!buffer)
        QSKIP("Could not create a udmabuf-backed test buffer");

    const DmaBufPlane plane = buffer->plane();
    q23::expected<DmaBufEglImages, FailureSeverity> images =
            importDmaBufEglImages(gl.rhi(), *gl.eglContext, QSpan(&plane, 1),
                                  QVideoFrameFormat::Format_RGBA8888, rgbaSize);
    if (!images)
        QSKIP("Importing a CPU-backed dma-buf as EGL images failed; the driver/EGL "
              "implementation on this system likely doesn't support it");

    auto first = importDmaBufTextures(gl.rhi(), *gl.eglContext, *images);
    if (!first)
        QSKIP("Binding the imported EGL images failed; the driver likely cannot sample them");
    auto second = importDmaBufTextures(gl.rhi(), *gl.eglContext, *images);
    QVERIFY(second);

    gl.rhi().makeThreadLocalNativeContextCurrent();
    QCOMPARE_NE((*first)->textureHandle(gl.rhi(), 0), (*second)->textureHandle(gl.rhi(), 0));

    // The images stay usable after the frame that used them first is gone.
    first->reset();

    gl.rhi().makeThreadLocalNativeContextCurrent();
    auto readback = readBackPlane(gl.rhi(), (*second)->textureHandle(gl.rhi(), 0), rgbaSize,
                                  QRhiTexture::RGBA8);
    if (!readback)
        QFAIL(qPrintable(u"Failed to read back RGBA plane: "_s + readback.error()));
    QCOMPARE(*readback, buffer->pixels);

    auto third = importDmaBufTextures(gl.rhi(), *gl.eglContext, *images);
    QVERIFY(third);
}

void tst_QDmaBufTextureImporter::
        importDmaBufTextures_keepsKeepAliveUntilHandlesAreReleased_whenBindingImportedImages()
{
    if (!canUseUdmabuf())
        QSKIP("/dev/udmabuf is not accessible on this system");

    GlTestEnvironment gl;
    if (const QString reason = gl.init(); !reason.isEmpty())
        QSKIP(qPrintable(reason));

    std::optional<RgbaUdmabuf> buffer = createRgbaUdmabuf(solidRgbaPixels(10, 20, 30));
    if (!buffer)
        QSKIP("Could not create a udmabuf-backed test buffer");

    const DmaBufPlane plane = buffer->plane();
    q23::expected<DmaBufEglImages, FailureSeverity> images =
            importDmaBufEglImages(gl.rhi(), *gl.eglContext, QSpan(&plane, 1),
                                  QVideoFrameFormat::Format_RGBA8888, rgbaSize);
    if (!images)
        QSKIP("Importing a CPU-backed dma-buf as EGL images failed; the driver/EGL "
              "implementation on this system likely doesn't support it");

    auto keepAlive = std::make_shared<int>(0);
    std::weak_ptr<int> weak = keepAlive;

    auto handles = importDmaBufTextures(gl.rhi(), *gl.eglContext, *images, std::move(keepAlive));
    if (!handles)
        QSKIP("Binding the imported EGL images failed; the driver likely cannot sample them");

    QVERIFY(!weak.expired());

    gl.rhi().makeThreadLocalNativeContextCurrent();
    handles->reset();
    QVERIFY(weak.expired());
}

int main(int argc, char *argv[])
{
    // Force EGL-based GL integration on xcb so that QGuiApplication exposes the
    // "egldisplay" native resource that EglImageContext relies on (the default xcb_glx
    // integration does not provide one).
    qputenv("QT_XCB_GL_INTEGRATION", "xcb_egl");

    QGuiApplication app(argc, argv);
    tst_QDmaBufTextureImporter tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "tst_qdmabuftextureimporter.moc"
