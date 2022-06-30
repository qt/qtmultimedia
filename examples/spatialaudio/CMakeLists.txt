# Copyright (C) 2022 The Qt Company Ltd.
# SPDX-License-Identifier: LicenseRef-Qt-Commercial OR BSD-3-Clause

if(TARGET Qt::Widgets)
    qt_internal_add_example(audiopanning)
endif()

if(TARGET Qt::Quick3D)
    qt_internal_add_example(declarative-audioroom)
endif()
