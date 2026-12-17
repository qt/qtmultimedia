// Copyright (C) 2016 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#include "qcameradevice_p.h"

#include "qcamera_p.h"

#include <QtMultimedia/private/qmultimedia_enum_to_string_converter_p.h>

QT_BEGIN_NAMESPACE

using namespace Qt::StringLiterals;

/*!
    \class QCameraFormat
    \since 6.2
    \brief The QCameraFormat class describes a video format supported by a camera device.
    \inmodule QtMultimedia
    \ingroup multimedia
    \ingroup multimedia_camera

    QCameraFormat represents a certain video format supported by a camera device.

    //! [format-description]
    The format is a combination of a
    \l{QVideoFrameFormat::PixelFormat}{pixel format}, resolution and a range of frame
    rates.
    //! [format-description]

    QCameraFormat objects can be queried from QCameraDevice to inspect the set of
    supported video formats.

    \sa QCameraDevice, QCamera
*/

/*!
    \qmlvaluetype cameraFormat
    \ingroup qmlvaluetypes
    \inqmlmodule QtMultimedia
    \since 6.2
    \nativetype QCameraFormat
    \brief Describes a video format supported by a camera device.
    \ingroup multimedia_qml
    \ingroup multimedia_video_qml

    cameraFormat represents a certain video format supported by a camera device.

    \include qcameradevice.cpp format-description

    cameraFormat objects can be queried from \l cameraDevice to inspect the set of
    supported video formats.

    \sa cameraDevice, Camera
*/

/*!
    Constructs a null camera format.

    \sa isNull()
*/
QCameraFormat::QCameraFormat() noexcept = default;

/*!
    Copy constructs a camera format from the \a other format.
*/
QCameraFormat::QCameraFormat(const QCameraFormat &other) noexcept = default;

/*!
    Assign \a other to this.
*/
QCameraFormat &QCameraFormat::operator=(const QCameraFormat &other) noexcept = default;

/*!
    Destructs the camera format object.
*/
QCameraFormat::~QCameraFormat() = default;

/*! \fn bool QCameraFormat::isNull() const noexcept

    Returns true if this is a default constructed QCameraFormat.
*/

/*!
    \qmlproperty enumeration QtMultimedia::cameraFormat::pixelFormat

    Holds the pixel format.

    Most commonly this is either QVideoFrameFormat::Format_Jpeg or QVideoFrameFormat::Format_YUYV
    but other formats could also be supported by the camera.

    \include qcameradevice.cpp android-yuv-note

    \sa QVideoFrameFormat::PixelFormat
*/

/*!
    \property QCameraFormat::pixelFormat

    Returns the pixel format.

    Most commonly this is either QVideoFrameFormat::Format_Jpeg or QVideoFrameFormat::Format_YUYV
    but other formats could also be supported by the camera.

    //! [android-yuv-note]
    \note On Android with the FFmpeg media backend, camera formats are reported as
    QVideoFrameFormat::Format_YUV420P, but the delivered video frames can be either
    fully planar YUV420P or semi-planar NV12 or NV21. The memory layout is chosen by
    the camera implementation of the device, and Android provides no way to query
    it in advance. Check the pixel format of the received video frames instead.
    //! [android-yuv-note]

    \sa QVideoFrameFormat::PixelFormat
*/
QVideoFrameFormat::PixelFormat QCameraFormat::pixelFormat() const noexcept
{
    return d ? d->pixelFormat : QVideoFrameFormat::Format_Invalid;
}

/*!
    \qmlproperty size QtMultimedia::cameraFormat::resolution

    Returns the resolution.
*/

/*!
    \property QCameraFormat::resolution

    Returns the resolution.
*/
QSize QCameraFormat::resolution() const noexcept
{
    return d ? d->resolution : QSize();
}

/*!
    \qmlproperty real QtMultimedia::cameraFormat::minFrameRate

    Returns the lowest frame rate defined by this format.
*/

/*!
    \property QCameraFormat::minFrameRate

    Returns the lowest frame rate defined by this format.
*/
float QCameraFormat::minFrameRate() const noexcept
{
    return d ? d->minFrameRate : 0;
}

/*!
    \qmlproperty real QtMultimedia::cameraFormat::maxFrameRate

    Returns the highest frame rate defined by this format.

    The camera will always try to use the maximum frame rate supported by a
    certain video format.
*/

/*!
    \property QCameraFormat::maxFrameRate

    Returns the highest frame rate defined by this format.

    The camera will always try to use the highest frame rate supported by a
    certain video format.
*/
float QCameraFormat::maxFrameRate() const noexcept
{
    return d ? d->maxFrameRate : 0;
}

/*!
    \internal
*/
QCameraFormat::QCameraFormat(QCameraFormatPrivate *p)
    : d(p)
{
}

[[nodiscard]] static bool fuzzyCompareFrameRates(float a, float b)
{
    if (qFuzzyIsNull(a) || qFuzzyIsNull(b))
        return qFuzzyIsNull(a) && qFuzzyIsNull(b);
    return qFuzzyCompare(a, b);
}

/*!
    Returns \c true if the \a other format is equal to this camera format, otherwise \c false.

    Frame rates are compared with a small relative tolerance, since camera devices can
    report the same frame rate with slightly different floating-point values.
*/
bool QCameraFormat::operator==(const QCameraFormat &other) const
{
    if (d == other.d)
        return true;
    if (!d || !other.d)
        return false;
    return d->pixelFormat == other.d->pixelFormat
        && fuzzyCompareFrameRates(d->minFrameRate, other.d->minFrameRate)
        && fuzzyCompareFrameRates(d->maxFrameRate, other.d->maxFrameRate)
        && d->resolution == other.d->resolution;
}

/*!
    \fn bool QCameraFormat::operator!=(const QCameraFormat &other) const

    Returns \c false if the \a other format is equal to this camera format, otherwise \c true.
*/

/*!
    \class QCameraDevice
    \brief The QCameraDevice class provides general information about camera devices.
    \inmodule QtMultimedia
    \ingroup multimedia
    \ingroup multimedia_camera

    QCameraDevice represents a physical camera device and its properties.

    You can discover what cameras are available on a system using the
    availableCameras() and defaultCamera() functions. These are contained within
    QtMultimedia::MediaDevices.

    \include qdevice-retains-properties.qdocinc {retains-properties} {QCameraDevice} {QMediaDevices}

    This example prints the name of all available cameras:

    \snippet multimedia-snippets/camerasnippets.cpp Camera listing

    A QCameraDevice can be used to construct a QCamera. The following example
    instantiates a QCamera whose camera device is named \c {mycamera}:

    \snippet multimedia-snippets/camerasnippets.cpp Camera selection

    You can also use QCameraDevice to get general information about a camera
    device such as description and physical position on the system.

    \snippet multimedia-snippets/camerasnippets.cpp Camera info

    \sa QCamera
*/

/*!
    \qmlvaluetype cameraDevice
    \ingroup qmlvaluetypes
    \inqmlmodule QtMultimedia
    \since 6.2
    \nativetype QCameraDevice
    \brief Describes a camera device.
    \ingroup multimedia_qml
    \ingroup multimedia_video_qml

    The cameraDevice value type describes the properties of a camera device that
    is connected to the system.

    \include qdevice-retains-properties.qdocinc {retains-properties} {cameraDevice} {MediaDevices}

    Two cameraDevice instances can be compared for equality. They are
    considered equal if they represent the same physical device,
    regardless of whether their properties are equal or up-to-date.

    The list of camera devices can be queried from the \l{MediaDevices}
    type. To select a certain camera device set it as the device
    on \l{Camera}.

    \qml
    CaptureSession {
        camera: Camera {
            cameraDevice: mediaDevices.defaultVideoInput
        }
    }
    MediaDevices {
        id: mediaDevices
    }
    \endqml
*/

/*!
  Constructs a null camera device
*/
QCameraDevice::QCameraDevice() = default;

/*!
    Constructs a copy of \a other.
*/
QCameraDevice::QCameraDevice(const QCameraDevice &other) = default;

/*!
    Destroys the QCameraDevice.
*/
QCameraDevice::~QCameraDevice() = default;

/*!
    Returns true if this \l QCameraDevice represents the same device as \a other.

    Due to the behavior of the properties in QCameraDevice, two
    QCameraDevice instances can be considered equal even if not
    all the properties are equal.
*/
bool QCameraDevice::operator==(const QCameraDevice &other) const
{
    return id() == other.id();
}

/*!
    Returns true if this QCameraDevice is null or invalid.
*/
bool QCameraDevice::isNull() const
{
    return !d;
}

/*!
    \qmlproperty string QtMultimedia::cameraDevice::id

    Holds the device id of the camera

    This is a unique ID to identify the camera and may not be human-readable.
*/

/*!
    \property QCameraDevice::id

    Returns the device id of the camera

    This is a unique ID to identify the camera and may not be human-readable.
*/
QByteArray QCameraDevice::id() const
{
    return d ? d->id : QByteArray();
}

/*!
    \qmlproperty bool QtMultimedia::cameraDevice::isDefault

    Is true if this is the default camera device.
*/

/*!
    \property QCameraDevice::isDefault

    Returns true if this is the default camera device.
*/
bool QCameraDevice::isDefault() const
{
    return d ? d->isDefault : false;
}

/*!
    \since 6.7
    \qmlproperty QtVideo::Rotation QtMultimedia::cameraDevice::correctionAngle

    Returns the rotation angle needed to compensate for the physical camera rotation of the camera
    compared to its native orientation. In other words, the property represents the clockwise angle
    through which the output image needs to be rotated to be upright on the device screen in its
    native orientation. Since \a correctionAngle is relative to the native orientation, this value
    does not change with altering the device orientation (portrait/landscape). The correction angle
    may be non-zero mostly on Android, where native and camera orientations are defined by the manufacturer.

    \image camera_correctionAngle_90.png Example with 90 degrees \a correctionAngle
*/

/*!
    \since 6.7
    \property QCameraDevice::correctionAngle

    Returns the rotation angle needed to compensate for the physical camera rotation of the camera
    compared to its native orientation. In other words, the property represents the clockwise angle
    through which the output image needs to be rotated to be upright on the device screen in its
    native orientation. Since \a correctionAngle is relative to the native orientation, this value
    does not change with altering the device orientation (portrait/landscape). The correction angle
    may be non-zero mostly on Android, where native and camera orientations are defined by the manufacturer.

    \image camera_correctionAngle_90.png Example with 90 degrees \a correctionAngle
*/
QtVideo::Rotation QCameraDevice::correctionAngle() const
{
    return d ? QtVideo::Rotation(d->orientation) : QtVideo::Rotation::None;
}

/*!
    \qmlproperty string QtMultimedia::cameraDevice::description

    Holds a human readable name of the camera.

    Use this string to present the device to the user.
*/

/*!
    \property QCameraDevice::description

    Returns the human-readable description of the camera.

    Use this string to present the device to the user.
*/
QString QCameraDevice::description() const
{
    return d ? d->description : QString();
}

/*!
    \enum QCameraDevice::Position

    This enum specifies the physical position of the camera on the system hardware.

    \value UnspecifiedPosition  The camera position is unspecified or unknown.
    \value BackFace  The camera is on the back face of the system hardware. For example on a
           mobile device, it means it is on the opposite side to that of the screen.
    \value FrontFace  The camera is on the front face of the system hardware. For example on a
           mobile device, it means it is on the same side as that of the screen.
           Front-facing cameras generate video frames with the property
           \l QVideoFrame::mirrored set to \c true. This means that the presentation of these
           frames is flipped around the vertical axis to display the video output as a mirror,
           whereas recording only considers the transformations of the surface specified in
           \l QVideoFrame::surfaceFormat.

    \sa position()
*/

/*!
    \qmlproperty enumeration QtMultimedia::cameraDevice::position

    Returns the physical position of the camera on the hardware system.

    The returned value can be one of the following:

    \value cameraDevice.UnspecifiedPosition  The camera position is unspecified or unknown.
    \value cameraDevice.BackFace  The camera is on the back face of the system hardware. For example on a
           mobile device, it means it is on the opposite side to that of the screen.
    \value cameraDevice.FrontFace  The camera is on the front face of the system hardware. For example on a
           mobile device, it means it is on the same side as that of the screen.
           Preview of front-facing cameras is flipped around the vertical axis
           to display the video output as a mirror, whereas this flipping is not
           performed during recording.
*/

/*!
    \property QCameraDevice::position

    Returns the physical position of the camera on the hardware system.
*/
QCameraDevice::Position QCameraDevice::position() const
{
    return d ? d->position : QCameraDevice::UnspecifiedPosition;
}

/*!
    \qmlproperty list<size> QtMultimedia::cameraDevice::photoResolutions
    \since 6.13

    Holds the resolutions the camera can use to capture still images.

    \sa ImageCapture::resolution, videoFormats
*/

/*!
    \property QCameraDevice::photoResolutions

    Returns the resolutions the camera can use to capture still images.

    The list can be empty if the camera or platform does not report still capture resolutions.
    The order of the sizes is unspecified. Not every size is guaranteed to be usable together
    with every QCameraFormat.

    \sa QImageCapture::resolution, videoFormats()
*/

QList<QSize> QCameraDevice::photoResolutions() const
{
    return d ? d->photoResolutions : QList<QSize>{};
}

/*!
    \qmlproperty CameraFormat QtMultimedia::cameraDevice::videoFormats

    Holds the video formats supported by the camera.
*/

/*!
    \property QCameraDevice::videoFormats

    Returns the video formats supported by the camera.
*/
QList<QCameraFormat> QCameraDevice::videoFormats() const
{
    return d ? d->videoFormats : QList<QCameraFormat>{};
}

bool QCameraFormatPrivate::isIdentical(const QCameraFormatPrivate &a, const QCameraFormatPrivate &b)
{
    return a.pixelFormat == b.pixelFormat && a.resolution == b.resolution
        && fuzzyCompareFrameRates(a.minFrameRate, b.minFrameRate)
        && fuzzyCompareFrameRates(a.maxFrameRate, b.maxFrameRate)
        && a.colorRange == b.colorRange && a.yuvMatrix == b.yuvMatrix
        && a.colorPrimaries == b.colorPrimaries && a.transferFunction == b.transferFunction;
}

QCameraDevice::QCameraDevice(QCameraDevicePrivate *p)
    : d(p)
{}

/*!
    Sets the QCameraDevice object to be equal to \a other.
*/
QCameraDevice& QCameraDevice::operator=(const QCameraDevice& other) = default;

/*!
    \fn QCameraDevice::operator!=(const QCameraDevice &other) const

    Returns true if this QCameraDevice does not represent the same
    device as \a other.
*/

#ifndef QT_NO_DEBUG_STREAM
QDebug operator<<(QDebug d, const QCameraFormat &format)
{
    if (format.isNull())
        d.maybeSpace() << u"QCameraFormat(null)"_s;
    else {
        const char *pixelFormatCharPtr = QMetaEnum::fromType<QVideoFrameFormat::PixelFormat>()
            .valueToKey(format.pixelFormat());
        QString pixelFormatString = pixelFormatCharPtr
            ? QString::fromUtf8(pixelFormatCharPtr)
            : u"Invalid"_s;

        d.maybeSpace()
            << u"QCameraFormat(resolution=%1x%2, pixelFormat=%3, minFrameRate=%4, maxFrameRate=%5"_s
            .arg(format.resolution().width())
            .arg(format.resolution().height())
            .arg(pixelFormatString)
            .arg(format.minFrameRate())
            .arg(format.maxFrameRate());
    }

    return d.space();
}

QDebug operator<<(QDebug d, const QCameraDevice &camera)
{
    d.maybeSpace() << u"QCameraDevice(name=%1, id=%2, position=%3)"_s
                              .arg(camera.description())
                              .arg(QLatin1StringView(camera.id()))
                              .arg(QLatin1StringView(
                                      QMetaEnum::fromType<QCameraDevice::Position>().valueToKey(
                                              camera.position())));
    return d.space();
}

// clang-format off
QT_MM_MAKE_STRING_RESOLVER(QCameraFormatPrivate::ColorPrimaries, QtMultimediaPrivate::EnumName,
                           (QCameraFormatPrivate::ColorPrimaries::Unknown, "Unknown")
                           (QCameraFormatPrivate::ColorPrimaries::Bt709, "BT.709")
                           (QCameraFormatPrivate::ColorPrimaries::Bt601, "BT.601")
                           (QCameraFormatPrivate::ColorPrimaries::Bt2020, "BT.2020")
                           (QCameraFormatPrivate::ColorPrimaries::DisplayP3, "Display P3")
                           (QCameraFormatPrivate::ColorPrimaries::Other, "Other")
                           );
QT_MM_DEFINE_QDEBUG_ENUM(QCameraFormatPrivate::ColorPrimaries);

QT_MM_MAKE_STRING_RESOLVER(QCameraFormatPrivate::TransferFunction, QtMultimediaPrivate::EnumName,
                           (QCameraFormatPrivate::TransferFunction::Unknown, "Unknown")
                           (QCameraFormatPrivate::TransferFunction::Srgb, "sRGB")
                           (QCameraFormatPrivate::TransferFunction::Bt709, "BT.709")
                           (QCameraFormatPrivate::TransferFunction::Smpte240m, "SMPTE 240M")
                           (QCameraFormatPrivate::TransferFunction::Hlg, "HLG")
                           (QCameraFormatPrivate::TransferFunction::Pq, "PQ")
                           (QCameraFormatPrivate::TransferFunction::AppleLog, "Apple Log")
                           (QCameraFormatPrivate::TransferFunction::Linear, "Linear")
                           (QCameraFormatPrivate::TransferFunction::Other, "Other")
                           );
QT_MM_DEFINE_QDEBUG_ENUM(QCameraFormatPrivate::TransferFunction);

QT_MM_MAKE_STRING_RESOLVER(QCameraFormatPrivate::YuvMatrix, QtMultimediaPrivate::EnumName,
                           (QCameraFormatPrivate::YuvMatrix::Unknown, "Unknown")
                           (QCameraFormatPrivate::YuvMatrix::Bt601, "BT.601")
                           (QCameraFormatPrivate::YuvMatrix::Bt709, "BT.709")
                           (QCameraFormatPrivate::YuvMatrix::Bt2020, "BT.2020")
                           (QCameraFormatPrivate::YuvMatrix::Other, "Other")
                           );
QT_MM_DEFINE_QDEBUG_ENUM(QCameraFormatPrivate::YuvMatrix);

// clang-format on

#endif // QT_NO_DEBUG_STREAM

QT_END_NAMESPACE

#include "moc_qcameradevice.cpp"
