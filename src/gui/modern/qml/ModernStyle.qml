/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

pragma Singleton

import QtQuick
import Style

// Design tokens of the modern UI: palette, type scale, spacing and icon helpers.
// Only the accent color and the light or dark mode come from the upstream Style.
QtObject {
    id: tokens

    readonly property bool dark: Style.darkMode

    // Palette
    readonly property color accent: Style.accentColor
    readonly property color accentText: dark ? Qt.lighter(accent, 1.45) : accent
    readonly property color accentSoft: Qt.rgba(accent.r, accent.g, accent.b, dark ? 0.22 : 0.10)
    readonly property color textOnAccent: "#ffffff"

    readonly property color windowBackground: dark ? "#1c1d20" : "#ffffff"
    readonly property color surface: dark ? "#25272b" : "#f4f5f7"
    readonly property color surfaceRaised: dark ? "#303237" : "#ffffff"
    readonly property color border: dark ? "#34363b" : "#e4e7eb"
    readonly property color divider: dark ? "#2c2e32" : "#eceef1"
    readonly property color hover: dark ? "#2a2c30" : "#f1f3f5"
    readonly property color pressed: dark ? "#33353a" : "#e7eaee"
    readonly property color shadow: dark ? "#66000000" : "#22000000"

    readonly property color textPrimary: dark ? "#f2f3f5" : "#16181b"
    readonly property color textSecondary: dark ? "#a7acb4" : "#5c636e"
    readonly property color textTertiary: dark ? "#7c818a" : "#8c929b"
    readonly property color textDisabled: dark ? "#5a5e66" : "#b6bbc2"

    readonly property color success: dark ? "#4cc38a" : "#1a8f55"
    readonly property color warning: dark ? "#f0b549" : "#b7700b"
    readonly property color danger: dark ? "#ff7070" : "#d13438"
    readonly property color info: accentText

    readonly property color warningSoft: dark ? "#3a2f1a" : "#fff6e5"
    readonly property color warningBorder: dark ? "#5c4a22" : "#f5d9a3"

    // Type scale. Windows 11 ships Segoe UI Variable; elsewhere the system font is used.
    readonly property string fontFamily: Qt.platform.os === "windows" ? "Segoe UI Variable Text" : Qt.application.font.family
    readonly property string displayFontFamily: Qt.platform.os === "windows" ? "Segoe UI Variable Display" : Qt.application.font.family
    readonly property int titleSize: 15
    readonly property int bodySize: 13
    readonly property int captionSize: 12
    readonly property int smallSize: 11
    readonly property int heroSize: 20

    // Spacing on a 4 px grid
    readonly property int space1: 4
    readonly property int space2: 8
    readonly property int space3: 12
    readonly property int space4: 16
    readonly property int space5: 20
    readonly property int space6: 24

    // Shape
    readonly property int radiusSmall: 6
    readonly property int radius: 8
    readonly property int radiusLarge: 12

    // Popup metrics
    readonly property int popupWidth: 380
    readonly property int popupHeight: 580
    readonly property int popupRadius: radiusLarge
    readonly property int popupBorderWidth: 1

    // Standalone windows
    readonly property int windowWidth: 560
    readonly property int windowHeight: 720
    readonly property int windowMinimumWidth: 420
    readonly property int windowMinimumHeight: 480

    readonly property int avatarSize: 40
    readonly property int iconButtonSize: 32
    readonly property int iconSize: 20
    readonly property int smallIconSize: 16
    readonly property int fileTileSize: 36
    readonly property int badgeSize: 16
    readonly property int listRowMinimumHeight: 56
    readonly property int segmentedHeight: 34
    readonly property int progressBarHeight: 4
    readonly property int statusDotSize: 14
    readonly property int statusDotRing: 2
    readonly property int menuWidth: 220
    readonly property int logoChipHeight: 30
    readonly property int logoHeight: 20
    readonly property int logoMaximumWidth: 160

    function icon(name, color) {
        return "image://modern-icon/" + name + "/" + color
    }

    // Color and icon of a TrayPopupController.syncState value.
    function syncStateColor(state) {
        switch (state) {
        case "syncing":
            return accentText
        case "paused":
            return textTertiary
        case "warning":
            return warning
        case "error":
        case "offline":
            return danger
        default:
            return success
        }
    }

    function syncStateIcon(state) {
        switch (state) {
        case "syncing":
            return "status-sync"
        case "paused":
            return "status-paused"
        case "warning":
            return "status-warning"
        case "error":
            return "status-error"
        case "offline":
            return "status-offline"
        default:
            return "status-ok"
        }
    }

    // Short age of a date for list rows: "now", "5m", "3h", "2d" or a date. Strings are shown as they are.
    function relativeTime(value) {
        if (value === undefined || value === null || value === "") {
            return ""
        }
        if (!(value instanceof Date)) {
            return String(value)
        }
        const seconds = Math.max(0, (Date.now() - value.getTime()) / 1000)
        if (seconds < 60) {
            //: Age of a file change that happened less than a minute ago
            return qsTr("now")
        }
        if (seconds < 3600) {
            //: Age in minutes, %1 is a number, for example "5m"
            return qsTr("%1m").arg(Math.floor(seconds / 60))
        }
        if (seconds < 86400) {
            //: Age in hours, %1 is a number, for example "3h"
            return qsTr("%1h").arg(Math.floor(seconds / 3600))
        }
        if (seconds < 7 * 86400) {
            //: Age in days, %1 is a number, for example "2d"
            return qsTr("%1d").arg(Math.floor(seconds / 86400))
        }
        return value.toLocaleDateString(Qt.locale(), Locale.ShortFormat)
    }

    function alpha(color, opacity) {
        const c = Qt.darker(color, 1)
        return Qt.rgba(c.r, c.g, c.b, opacity)
    }

    // File type tile: icon name and hue, picked from the extension of a file name.
    readonly property var fileKinds: ({
        "image": { icon: "file-image", hue: "#8b5cf6" },
        "video": { icon: "file-video", hue: "#e5488f" },
        "audio": { icon: "file-audio", hue: "#e09a12" },
        "archive": { icon: "file-archive", hue: "#a26b2d" },
        "pdf": { icon: "file-pdf", hue: "#e5484d" },
        "text": { icon: "file-text", hue: "#3b82f6" },
        "sheet": { icon: "file-sheet", hue: "#12a150" },
        "slides": { icon: "file-slides", hue: "#f2711c" },
        "code": { icon: "file-code", hue: "#64748b" },
        "folder": { icon: "file-folder", hue: "#0ea5e9" },
        "chat": { icon: "chat", hue: "#0ea5e9" },
        "calendar": { icon: "calendar", hue: "#e5484d" },
        "bell": { icon: "bell", hue: "#8b5cf6" },
        "warning": { icon: "status-warning", hue: "#e09a12" },
        "other": { icon: "file-document", hue: "#64748b" }
    })

    readonly property var extensionKinds: ({
        "jpg": "image", "jpeg": "image", "png": "image", "gif": "image", "webp": "image", "heic": "image", "bmp": "image", "svg": "image", "tif": "image", "tiff": "image", "raw": "image", "cr2": "image", "nef": "image", "psd": "image",
        "mp4": "video", "mov": "video", "mkv": "video", "avi": "video", "webm": "video", "m4v": "video", "wmv": "video",
        "mp3": "audio", "wav": "audio", "flac": "audio", "m4a": "audio", "ogg": "audio", "aac": "audio", "opus": "audio",
        "zip": "archive", "7z": "archive", "rar": "archive", "tar": "archive", "gz": "archive", "bz2": "archive", "xz": "archive", "iso": "archive",
        "pdf": "pdf",
        "doc": "text", "docx": "text", "odt": "text", "rtf": "text", "txt": "text", "md": "text",
        "xls": "sheet", "xlsx": "sheet", "ods": "sheet", "csv": "sheet",
        "ppt": "slides", "pptx": "slides", "odp": "slides", "key": "slides",
        "js": "code", "ts": "code", "py": "code", "sh": "code", "ps1": "code", "cpp": "code", "h": "code", "json": "code", "xml": "code", "html": "code", "css": "code", "qml": "code", "yml": "code", "yaml": "code"
    })

    // systemIconName comes from the activity model: trash, pencil, exclamationmark.triangle, message, calendar, bell, doc...
    function fileKind(fileName, systemIconName) {
        if (systemIconName === "message") {
            return fileKinds.chat
        }
        if (systemIconName === "calendar") {
            return fileKinds.calendar
        }
        if (systemIconName === "bell") {
            return fileKinds.bell
        }
        const name = (fileName ?? "").toLowerCase()
        const dot = name.lastIndexOf(".")
        if (dot > 0 && dot < name.length - 1) {
            const kind = extensionKinds[name.substring(dot + 1)]
            if (kind !== undefined) {
                return fileKinds[kind]
            }
        } else if (name !== "" && systemIconName !== "exclamationmark.triangle") {
            // No extension: most likely a folder.
            return fileKinds.folder
        }
        return fileKinds.other
    }

    // Activity model row to the systemIconName vocabulary used by fileKind() and changeBadge().
    // type is "Activity", "Notification", "File" or "Sync"; icon is the model's icon path, such as ".../delete.svg".
    function activitySystemIconName(type, objectType, icon) {
        if (objectType === "chat" || objectType === "room" || objectType === "call") {
            return "message"
        }
        if (objectType === "calendar") {
            return "calendar"
        }
        const iconName = (icon ?? "").toString()
        if (type === "Sync" || iconName.indexOf("error") >= 0 || iconName.indexOf("warning") >= 0) {
            return "exclamationmark.triangle"
        }
        if (type === "Notification") {
            return "bell"
        }
        if (iconName.indexOf("delete") >= 0) {
            return "trash"
        }
        if (iconName.indexOf("change") >= 0 && objectType !== "files") {
            return "pencil"
        }
        return "doc"
    }

    // Small badge on a file tile that tells what happened to the file; null for no badge.
    function changeBadge(systemIconName) {
        switch (systemIconName) {
        case "trash":
            return { icon: "badge-delete", color: danger }
        case "pencil":
            return { icon: "badge-rename", color: accentText }
        case "exclamationmark.triangle":
            return { icon: "badge-warning", color: warning }
        default:
            return null
        }
    }
}
