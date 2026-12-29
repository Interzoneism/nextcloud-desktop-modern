# SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
# SPDX-License-Identifier: GPL-2.0-or-later

# Included from src/gui/CMakeLists.txt. Appends the modern UI sources to client_SRCS
# and its QML resources to client_UI_SRCS.

option(NC_MODERN_UI "Build the Nextcloud Modern tray UI and diagnostics" ON)

if(NC_MODERN_UI)
    set(modern_SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR})

    set(modern_SRCS
        ${modern_SOURCE_DIR}/diagnostics/diagnostics.h
        ${modern_SOURCE_DIR}/diagnostics/diagnostics.cpp
        ${modern_SOURCE_DIR}/diagnostics/structuredlogsink.h
        ${modern_SOURCE_DIR}/diagnostics/structuredlogsink.cpp
        ${modern_SOURCE_DIR}/diagnostics/crashhandler.h
        ${modern_SOURCE_DIR}/diagnostics/crashreport.h
        ${modern_SOURCE_DIR}/diagnostics/crashreport.cpp
        ${modern_SOURCE_DIR}/tray/traypopupcontroller.h
        ${modern_SOURCE_DIR}/tray/traypopupcontroller.cpp
        ${modern_SOURCE_DIR}/tray/traypopupgeometry.h
        ${modern_SOURCE_DIR}/tray/traypopupgeometry.cpp
        ${modern_SOURCE_DIR}/tray/transferlistmodel.h
        ${modern_SOURCE_DIR}/tray/transferlistmodel.cpp
        ${modern_SOURCE_DIR}/theme/moderniconprovider.h
        ${modern_SOURCE_DIR}/theme/moderniconprovider.cpp
        ${modern_SOURCE_DIR}/theme/settingsstyle.h
        ${modern_SOURCE_DIR}/theme/settingsstyle.cpp
        ${modern_SOURCE_DIR}/theme/folderrowpainter.h
        ${modern_SOURCE_DIR}/theme/folderrowpainter.cpp
        ${modern_SOURCE_DIR}/theme/modernfolderstatusdelegate.h
        ${modern_SOURCE_DIR}/theme/modernfolderstatusdelegate.cpp
        ${modern_SOURCE_DIR}/theme/dialogstyle.h
        ${modern_SOURCE_DIR}/theme/dialogstyle.cpp
    )

    if(WIN32)
        list(APPEND modern_SRCS ${modern_SOURCE_DIR}/diagnostics/crashhandler_win.cpp)
        # windows.h macros must not leak into other sources of a unity build.
        set_property(SOURCE ${modern_SOURCE_DIR}/diagnostics/crashhandler_win.cpp PROPERTY SKIP_UNITY_BUILD_INCLUSION ON)
    else()
        list(APPEND modern_SRCS ${modern_SOURCE_DIR}/diagnostics/crashhandler_unix.cpp)
    endif()

    list(APPEND client_SRCS ${modern_SRCS})
    qt_add_resources(client_UI_SRCS ${modern_SOURCE_DIR}/modern.qrc)
    add_compile_definitions(NC_MODERN_UI)
endif()
