// Copyright (C) 2021 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#ifndef QMULTIMEDIAUTILS_P_H
#define QMULTIMEDIAUTILS_P_H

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

#include <QtMultimedia/qtmultimediaglobal.h>
#include <QtMultimedia/private/qmultimedia_ranges_p.h>
#include <QtMultimedia/private/qvideotransformation_p.h>
#include <QtCore/private/qexpected_p.h>
#include <QtCore/qlist.h>
#include <QtCore/qsize.h>
#include <QtCore/qspan.h>
#include <QtCore/qurl.h>
#include <QtGui/rhi/qrhi.h>

#include <array>
#include <memory>

QT_BEGIN_NAMESPACE

class QRhiSwapChain;
class QFile;
class QTemporaryFile;
class QVideoFrame;
class QVideoFrameFormat;

struct Fraction {
    int numerator;
    int denominator;
};

Q_MULTIMEDIA_EXPORT Fraction qRealToFraction(qreal value);

Q_MULTIMEDIA_EXPORT QSize qCalculateFrameSize(QSize resolution, Fraction pixelAspectRatio);

// TODO: after adding pixel aspect ratio to QVideoFrameFormat, the function should
// consider PAR as well as rotation
Q_MULTIMEDIA_EXPORT QSize qRotatedFrameSize(QSize size, int rotation);

inline QSize qRotatedFrameSize(QSize size, QtVideo::Rotation rotation)
{
    return qRotatedFrameSize(size, qToUnderlying(rotation));
}

Q_MULTIMEDIA_EXPORT QSize qRotatedFramePresentationSize(const QVideoFrame &frame);

/* Pick the resolution from supportedResolutions that matches requested best.
 *
 * The aspect ratios are compared first, so scaling between resolutions doesn't
 * require cropping or cause distortion. This comparison has a small tolerance
 * added to it. Then the closest pixel count is picked among the candidates.
 *
 * Returns an invalid size if requested is empty, or if supportedResolutions
 * doesn't contain any valid resolutions.
 */
Q_MULTIMEDIA_EXPORT QSize qClosestSupportedResolution(QSize requested,
                                                      QSpan<const QSize> supportedResolutions);

Q_MULTIMEDIA_EXPORT QUrl qMediaFromUserInput(const QUrl &fileName);

Q_MULTIMEDIA_EXPORT bool qIsAutoHdrEnabled();

Q_MULTIMEDIA_EXPORT QRhiSwapChain::Format
qGetRequiredSwapChainFormat(const QVideoFrameFormat &format);

Q_MULTIMEDIA_EXPORT bool
qShouldUpdateSwapChainFormat(QRhiSwapChain *swapChain,
                             QRhiSwapChain::Format requiredSwapChainFormat);

Q_MULTIMEDIA_EXPORT VideoTransformation
qNormalizedSurfaceTransformation(const QVideoFrameFormat &format);

Q_MULTIMEDIA_EXPORT VideoTransformation qNormalizedFrameTransformation(
        const QVideoFrame &frame, VideoTransformation videoOutputTransformation = {});

Q_MULTIMEDIA_EXPORT QtVideo::Rotation
qVideoRotationFromDegrees(int clockwiseDegrees);

inline VideoTransformation qNormalizedFrameTransformation(const QVideoFrame &frame,
                                                          int videoOutputRotation)
{
    return qNormalizedFrameTransformation(
            frame, VideoTransformation{ qVideoRotationFromDegrees(videoOutputRotation) });
}

/* The function get mirroring and rotation from the specified QTransform.
 *
 * Matrix translation is not taken into consideration.
 * Matrix negative scaling is interpreted as mirroring.
 * Absolute X and Y scale values are not taken into consideration as
 * QVideoFrame and QVideoFrameFormat don't support scaling transformations.
 *
 * Sheared matrixes are not supported,
 * as shearing can make the transformation ambiguous
 * (the same matrix can be reached by different angle,scaleX,scaleY,shearV,shearH).
 *
 * If the given matrix is invalid, or the scale sign is ambiguous,
 * the function returns an empty optional value.
 */
Q_MULTIMEDIA_EXPORT VideoTransformationOpt qVideoTransformationFromMatrix(const QTransform &matrix);

namespace QtMultimediaPrivate {

template <class... Ts>
struct qOverloadedVisitor : Ts...
{
    using Ts::operator()...;
    constexpr qOverloadedVisitor(Ts... args) : Ts(std::move(args))... {}
};
template <class... Ts>
qOverloadedVisitor(Ts...) -> qOverloadedVisitor<Ts...>;

struct DeleteLaterDeleter
{
    void operator()(QObject *ptr) const
    {
        if (ptr)
            ptr->deleteLater();
    }
};

template <typename T, typename... Args>
std::shared_ptr<T> makeSharedDeleteLater(Args &&...args)
{
    return std::shared_ptr<T>(new T(std::forward<Args>(args)...), DeleteLaterDeleter());
}

struct QrcMedia
{
    QUrl url;
    std::unique_ptr<QTemporaryFile> file;
};

q23::expected<QrcMedia, QString> qCopyQrcToTemporaryFile(QFile &, const QUrl &);

#ifdef Q_OS_UNIX
Q_MULTIMEDIA_EXPORT int qt_safe_ioctl(int fd, int request, void *arg);
#endif

// clang-format off
template <typename Key, typename Value, size_t N>
#ifdef __cpp_concepts
requires std::is_enum_v<Key>
#endif
class EnumMap : public std::array<Value, N>
// clang-format on
{
    using Base = std::array<Value, N>;

public:
    using Base::operator[];

    constexpr Value &operator[](Key key) { return Base::operator[](qToUnderlying(key)); }
    constexpr const Value &operator[](Key key) const
    {
        return Base::operator[](qToUnderlying(key));
    }
};

// QAudioDevice and QCameraDevice compare equal by identity only, so a change of the default device
// is not noticed by operator==.
template <typename Device>
struct DeviceListsEqual
{
    bool operator()(QSpan<const Device> lhs, QSpan<const Device> rhs) const
    {
        return ranges::equal(lhs, rhs, [](const Device &a, const Device &b) {
            return a == b && a.isDefault() == b.isDefault();
        });
    }
};

} // namespace QtMultimediaPrivate

QT_END_NAMESPACE

#endif // QMULTIMEDIAUTILS_P_H

