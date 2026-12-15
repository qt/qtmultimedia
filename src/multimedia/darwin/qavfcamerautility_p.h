// Copyright (C) 2016 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#ifndef QAVFCAMERAUTILITY_P_H
#define QAVFCAMERAUTILITY_P_H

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

#include <QtCore/qglobal.h>
#include <QtCore/qdebug.h>
#include <QtCore/qlist.h>
#include <QtCore/qsize.h>
#include <QtCore/qtclasshelpermacros.h>

#include <QtMultimedia/qcameradevice.h>
#include <QtMultimedia/qtmultimediaexports.h>
#include <QtMultimedia/private/qcameradevice_p.h>

#import <AVFoundation/AVCaptureDevice.h>
#import <AVFoundation/AVCaptureSession.h>
#include <CoreVideo/CVImageBuffer.h>

#include <optional>

QT_BEGIN_NAMESPACE

class AVFConfigurationLock
{
public:
    explicit AVFConfigurationLock(AVCaptureDevice *captureDevice)
        : m_captureDevice(captureDevice),
          m_locked(false)
    {
        Q_ASSERT(m_captureDevice);
        NSError *error = nil;
        m_locked = [m_captureDevice lockForConfiguration:&error];
    }

    ~AVFConfigurationLock()
    {
        if (m_locked)
            [m_captureDevice unlockForConfiguration];
    }

    operator bool() const
    {
        return m_locked;
    }

private:
    Q_DISABLE_COPY(AVFConfigurationLock)

    AVCaptureDevice *m_captureDevice;
    bool m_locked;
};

struct AVFObjectDeleter {
    void operator()(NSObject *obj)
    {
        if (obj)
            [obj release];
    }
};

template<class T>
class AVFScopedPointer : public std::unique_ptr<NSObject, AVFObjectDeleter>
{
public:
    AVFScopedPointer() {}
    explicit AVFScopedPointer(T *ptr) : std::unique_ptr<NSObject, AVFObjectDeleter>(ptr) {}
    operator T*() const
    {
        // Quite handy operator to enable Obj-C messages: [ptr someMethod];
        return data();
    }

    T *data() const
    {
        return static_cast<T *>(get());
    }

    T *take()
    {
        return static_cast<T *>(release());
    }
};

template<>
class AVFScopedPointer<dispatch_queue_t>
{
public:
    AVFScopedPointer() : m_queue(nullptr) {}
    explicit AVFScopedPointer(dispatch_queue_t q) : m_queue(q) {}
    AVFScopedPointer(AVFScopedPointer &&other) noexcept :
        m_queue{ std::exchange(other.m_queue, nullptr) }
    {}

    QT_MOVE_ASSIGNMENT_OPERATOR_IMPL_VIA_MOVE_AND_SWAP(AVFScopedPointer)

    ~AVFScopedPointer()
    {
        if (m_queue)
            dispatch_release(m_queue);
    }

    void swap(AVFScopedPointer &other)
    {
        std::swap(m_queue, other.m_queue);
    }

    operator dispatch_queue_t() const
    {
        // Quite handy operator to enable Obj-C messages: [ptr someMethod];
        return m_queue;
    }

    dispatch_queue_t data() const
    {
        return m_queue;
    }

    void reset(dispatch_queue_t q = nullptr)
    {
        if (m_queue)
            dispatch_release(m_queue);
        m_queue = q;
    }

    // Relinquishes ownership of the dispatch_queue_t and returns the
    // pointer, without freeing the object.
    [[nodiscard]] dispatch_queue_t take()
    {
        return std::exchange(m_queue, nullptr);
    }

private:
    dispatch_queue_t m_queue;

    Q_DISABLE_COPY(AVFScopedPointer)
};

typedef std::pair<qreal, qreal> AVFPSRange;
Q_MULTIMEDIA_EXPORT AVFPSRange qt_connection_framerates(AVCaptureConnection *videoConnection);

Q_MULTIMEDIA_EXPORT AVCaptureDeviceFormat *qt_convert_to_capture_device_format(
        AVCaptureDevice *captureDevice, const QCameraFormat &format,
        const std::function<bool(uint32_t)> &cvFormatValidator = nullptr);
Q_MULTIMEDIA_EXPORT QList<AVCaptureDeviceFormat *> qt_unique_device_formats(AVCaptureDevice *captureDevice,
                                                        FourCharCode preferredFormat);
Q_MULTIMEDIA_EXPORT QSize qt_device_format_resolution(AVCaptureDeviceFormat *format);
Q_MULTIMEDIA_EXPORT QSize qt_device_format_high_resolution(AVCaptureDeviceFormat *format);
Q_MULTIMEDIA_EXPORT QSize qt_device_format_pixel_aspect_ratio(AVCaptureDeviceFormat *format);
Q_MULTIMEDIA_EXPORT QList<AVFPSRange> qt_device_format_framerates(AVCaptureDeviceFormat *format);
Q_MULTIMEDIA_EXPORT AVCaptureDeviceFormat *qt_find_best_resolution_match(AVCaptureDevice *captureDevice, const QSize &res,
                                                     FourCharCode preferredFormat, bool stillImage = true);
Q_MULTIMEDIA_EXPORT AVCaptureDeviceFormat *qt_find_best_framerate_match(AVCaptureDevice *captureDevice,
                                                    FourCharCode preferredFormat,
                                                    Float64 fps);
Q_MULTIMEDIA_EXPORT AVFrameRateRange *qt_find_supported_framerate_range(AVCaptureDeviceFormat *format, Float64 fps);
Q_MULTIMEDIA_EXPORT bool qt_format_supports_framerate(AVCaptureDeviceFormat *format, qreal fps);

Q_MULTIMEDIA_EXPORT bool qt_formats_are_equal(AVCaptureDeviceFormat *f1, AVCaptureDeviceFormat *f2);
Q_MULTIMEDIA_EXPORT bool qt_set_active_format(AVCaptureDevice *captureDevice, AVCaptureDeviceFormat *format, bool preserveFps);

Q_MULTIMEDIA_EXPORT AVFPSRange qt_current_framerates(AVCaptureDevice *captureDevice, AVCaptureConnection *videoConnection);
Q_MULTIMEDIA_EXPORT void qt_set_framerate_limits(AVCaptureDevice *captureDevice, AVCaptureConnection *videoConnection,
                             qreal minFPS, qreal maxFPS);

Q_MULTIMEDIA_EXPORT QList<AudioValueRange> qt_supported_sample_rates_for_format(int codecId);
Q_MULTIMEDIA_EXPORT QList<AudioValueRange> qt_supported_bit_rates_for_format(int codecId);
Q_MULTIMEDIA_EXPORT std::optional<QList<UInt32>> qt_supported_channel_counts_for_format(int codecId);
Q_MULTIMEDIA_EXPORT QList<UInt32> qt_supported_channel_layout_tags_for_format(int codecId, int noChannels);

namespace QAVFCameraUtils {

inline QCameraFormatPrivate::ColorPrimaries toColorPrimaries(CFTypeRef value)
{
    using ColorPrimaries = QCameraFormatPrivate::ColorPrimaries;
    if (!value)
        return ColorPrimaries::Unknown;
    if (CFEqual(value, kCMFormatDescriptionColorPrimaries_ITU_R_709_2))
        return ColorPrimaries::Bt709;
    if (CFEqual(value, kCMFormatDescriptionColorPrimaries_EBU_3213)
        || CFEqual(value, kCMFormatDescriptionColorPrimaries_SMPTE_C)) {
        return ColorPrimaries::Bt601;
    }
    if (CFEqual(value, kCMFormatDescriptionColorPrimaries_ITU_R_2020))
        return ColorPrimaries::Bt2020;
    if (CFEqual(value, kCMFormatDescriptionColorPrimaries_P3_D65))
        return ColorPrimaries::DisplayP3;
    return ColorPrimaries::Other;
}

inline QCameraFormatPrivate::TransferFunction toTransferFunction(CFTypeRef value)
{
    using TransferFunction = QCameraFormatPrivate::TransferFunction;
    if (!value)
        return TransferFunction::Unknown;
    // ITU_R_2020 is equal to ITU_R_709_2. CVImageBuffer.h says:
    // "kCVImageBufferTransferFunction_ITU_R_709_2 is equivalent, and preferred"
    if (CFEqual(value, kCMFormatDescriptionTransferFunction_ITU_R_709_2)
        || CFEqual(value, kCMFormatDescriptionTransferFunction_ITU_R_2020)) {
        return TransferFunction::Bt709;
    }
    if (CFEqual(value, kCMFormatDescriptionTransferFunction_sRGB))
        return TransferFunction::Srgb;
    if (CFEqual(value, kCMFormatDescriptionTransferFunction_SMPTE_240M_1995))
        return TransferFunction::Smpte240m;
    if (CFEqual(value, kCMFormatDescriptionTransferFunction_ITU_R_2100_HLG))
        return TransferFunction::Hlg;
    if (CFEqual(value, kCMFormatDescriptionTransferFunction_SMPTE_ST_2084_PQ))
        return TransferFunction::Pq;
    if (CFEqual(value, kCMFormatDescriptionTransferFunction_Linear))
        return TransferFunction::Linear;
    return TransferFunction::Other;
}

inline QCameraFormatPrivate::YuvMatrix toYuvMatrix(CFTypeRef value)
{
    using YuvMatrix = QCameraFormatPrivate::YuvMatrix;
    if (!value)
        return YuvMatrix::Unknown;
    if (CFEqual(value, kCMFormatDescriptionYCbCrMatrix_ITU_R_601_4))
        return YuvMatrix::Bt601;
    if (CFEqual(value, kCMFormatDescriptionYCbCrMatrix_ITU_R_709_2))
        return YuvMatrix::Bt709;
    if (CFEqual(value, kCMFormatDescriptionYCbCrMatrix_ITU_R_2020))
        return YuvMatrix::Bt2020;
    return YuvMatrix::Other;
}

inline void setColorDescription(QCameraFormatPrivate &format, CMFormatDescriptionRef description)
{
    format.colorPrimaries = toColorPrimaries(
        CMFormatDescriptionGetExtension(description, kCMFormatDescriptionExtension_ColorPrimaries));
    format.transferFunction = toTransferFunction(CMFormatDescriptionGetExtension(
        description, kCMFormatDescriptionExtension_TransferFunction));
    format.yuvMatrix = toYuvMatrix(
        CMFormatDescriptionGetExtension(description, kCMFormatDescriptionExtension_YCbCrMatrix));
}

inline void setColorDescription(QCameraFormatPrivate &format, AVCaptureColorSpace colorSpace)
{
    using ColorPrimaries = QCameraFormatPrivate::ColorPrimaries;
    using TransferFunction = QCameraFormatPrivate::TransferFunction;
    using YuvMatrix = QCameraFormatPrivate::YuvMatrix;

    ColorPrimaries primaries = ColorPrimaries::Other;
    TransferFunction transferFunction = TransferFunction::Other;
    std::optional<YuvMatrix> yuvMatrix;
    switch (colorSpace) {
    case AVCaptureColorSpace_sRGB:
        primaries = ColorPrimaries::Bt709;
        transferFunction = TransferFunction::Srgb;
        break;
    case AVCaptureColorSpace_P3_D65:
        primaries = ColorPrimaries::DisplayP3;
        transferFunction = TransferFunction::Srgb;
        break;
#ifdef Q_OS_IOS
    case AVCaptureColorSpace_HLG_BT2020:
        primaries = ColorPrimaries::Bt2020;
        transferFunction = TransferFunction::Hlg;
        yuvMatrix = YuvMatrix::Bt2020;
        break;
    case AVCaptureColorSpace_AppleLog:
        primaries = ColorPrimaries::Bt2020;
        transferFunction = TransferFunction::AppleLog;
        yuvMatrix = YuvMatrix::Bt2020;
        break;
#endif
    default:
        break;
    }

    // The format description is more precise about the default color space, e.g. sRGB
    // capture delivers the BT.709 transfer function.
    bool describesThisColorSpace = format.colorPrimaries == primaries
        && format.transferFunction != TransferFunction::Unknown;
    if (!describesThisColorSpace) {
        format.colorPrimaries = primaries;
        format.transferFunction = transferFunction;
    }
    if (yuvMatrix)
        format.yuvMatrix = *yuvMatrix;
}

inline bool isVideoBinned([[maybe_unused]] AVCaptureDeviceFormat *format)
{
    Q_ASSERT(format);

#ifdef Q_OS_IOS
    return format.isVideoBinned;
#else
    return false;
#endif
}

// The system appends this extension to formats where the system decodes a compressed camera stream,
// such as MJPEG. AVFoundation tends to also expose formats that are not from compressed, but
// otherwise have identical properties. Such "duplicate" formats are indistinguishable once we use
// them in a stream.
inline bool isDecodedFromCameraStream(AVCaptureDeviceFormat *format)
{
    Q_ASSERT(format);

    return CMFormatDescriptionGetExtension(
        format.formatDescription,
        CFSTR("com.apple.cmio.format_extension.decompressed_from_format_type")) != nullptr;
}

} // namespace QAVFCameraUtils

QT_END_NAMESPACE

#endif // QAVFCAMERAUTILITY_P_H
