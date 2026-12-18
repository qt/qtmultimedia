// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only

#include "qnativebufferimagecache_p.h"

#include <QtCore/QtEnvironmentVariables>

QT_BEGIN_NAMESPACE

bool qIsDmaBufImageCacheEnabled(bool defaultValue)
{
    static bool isSet = false;
    static const int value =
            qEnvironmentVariableIntValue("QT_MULTIMEDIA_DMABUF_IMAGE_CACHE", &isSet);

    return isSet ? static_cast<bool>(value) : defaultValue;
}

QT_END_NAMESPACE
