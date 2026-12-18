// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#ifndef QNATIVEBUFFERIMAGECACHE_P_H
#define QNATIVEBUFFERIMAGECACHE_P_H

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

#include <QtGui/rhi/qrhi.h>
#include <QtCore/qmutex.h>

#include <QtMultimedia/private/qtmultimediaglobal_p.h>

#include <map>
#include <memory>
#include <utility>

QT_BEGIN_NAMESPACE

struct QNativeBufferImage
{
    virtual ~QNativeBufferImage() = default;
};

template <typename Value>
struct QNativeBufferImageHolder final : QNativeBufferImage
{
    explicit QNativeBufferImageHolder(Value initialValue) : value(std::move(initialValue)) { }

    Value value;
};

class QNativeBufferImageCache
{
public:
    using ImageUPtr = std::unique_ptr<QNativeBufferImage>;

    // Render threads of different QRhis may share an image, so factory runs under the lock.
    template <typename Factory>
    QNativeBufferImage *getOrCreate(QRhi &rhi, Factory &&factory)
    {
        QMutexLocker locker(&m_mutex);

        auto it = m_images.find(rhi.backend());
        if (it == m_images.end()) {
            ImageUPtr created = std::forward<Factory>(factory)();
            if (!created)
                return nullptr;
            it = m_images.emplace(rhi.backend(), std::move(created)).first;
        }
        return it->second.get();
    }

    template <typename Image = QNativeBufferImage>
    Image *find(QRhi &rhi) const
    {
        QMutexLocker locker(&m_mutex);

        auto it = m_images.find(rhi.backend());
        if (it == m_images.end())
            return nullptr;

        Q_ASSERT(dynamic_cast<Image *>(it->second.get()));
        return static_cast<Image *>(it->second.get());
    }

private:
    mutable QMutex m_mutex;
    std::map<QRhi::Implementation, ImageUPtr> m_images;
};

Q_MULTIMEDIA_EXPORT bool qIsDmaBufImageCacheEnabled(
        bool defaultValue = false /*disabled by default due to gpu/dma coherency issues*/);

QT_END_NAMESPACE

#endif // QNATIVEBUFFERIMAGECACHE_P_H
