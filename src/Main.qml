import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import Quran 1.0

ApplicationWindow {
    id: win
    width: 1380
    height: 900
    minimumWidth: 760
    minimumHeight: 560
    visible: true
    visibility: startFullscreen ? Window.FullScreen : Window.Windowed
    color: theme.paper
    title: backend.error ? qsTr("Quran")
                         : qsTr("Quran — %1").arg(win.settledPageLabel || "")
    property string settledPageLabel: backend.pageLabel

    Binding {
        target: win
        property: "settledPageLabel"
        value: backend.pageLabel
        when: !win.flipping
    }

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    readonly property bool overlayOpen: commandPalette.open || surahDrawer.open
                                        || bookmarksSheet.open || shortcutsModal.open
    readonly property bool flipping: mushafBook.flipping
    property string toastText: ""
    property bool statusVisible: false
    property bool showPerfHud: false
    property string countBuffer: ""
    property bool pendingG: false

    function showToast(text) {
        toastText = text
        toastTimer.restart()
    }

    function openSearch(prefix) {
        closeAllOverlays()
        clearPendingMotion()
        commandPalette.show(prefix)
    }

    function openSurahs() {
        closeAllOverlays()
        clearPendingMotion()
        surahDrawer.show()
    }

    function openBookmarks() {
        closeAllOverlays()
        clearPendingMotion()
        bookmarksSheet.show()
    }

    function openHelp() {
        closeAllOverlays()
        clearPendingMotion()
        shortcutsModal.show()
    }

    function previewFlip(t) {
        mushafBook.previewCurl(t, 0.78)
    }

    function previewWind() {
        mushafBook.previewWind()
    }

    function closeAllOverlays() {
        if (commandPalette.open) commandPalette.close()
        if (surahDrawer.open) surahDrawer.close()
        if (bookmarksSheet.open) bookmarksSheet.close()
        if (shortcutsModal.open) shortcutsModal.close()
    }

    function clearPendingMotion() {
        countBuffer = ""
        pendingG = false
        motionTimer.stop()
    }

    function pushDigit(d) {
        if (countBuffer.length < 3 && !(countBuffer.length === 0 && d === "0")) {
            countBuffer += d
            pendingG = false
            motionTimer.restart()
        }
    }

    function handleG() {
        if (countBuffer.length > 0) {
            const target = parseInt(countBuffer, 10)
            clearPendingMotion()
            backend.goToPage(target)
            showToast(qsTr("Page %1").arg(backend.page))
        } else if (pendingG) {
            clearPendingMotion()
            backend.goToPage(1)
        } else {
            pendingG = true
            motionTimer.restart()
        }
    }

    function handleEscape() {
        clearPendingMotion()
        if (overlayOpen)
            closeAllOverlays()
        else if (statusVisible)
            statusVisible = false
        else if (backend.selectedKey)
            backend.clearSelection()
    }

    function toggleFullscreen() {
        win.visibility = (win.visibility === Window.FullScreen)
            ? Window.Windowed
            : Window.FullScreen
    }

    function toggleBookmarkAction() {
        if (backend.selectedKey) {
            const added = backend.toggleBookmark(backend.selectedKey)
            showToast(added ? qsTr("Bookmarked %1").arg(backend.selectedVerse.reference)
                            : qsTr("Bookmark removed"))
        } else {
            const added = backend.togglePageBookmark(backend.page)
            showToast(added ? qsTr("Bookmarked page %1").arg(backend.page)
                            : qsTr("Removed page bookmark"))
        }
    }

    function copyAction() {
        if (backend.selectedKey) {
            if (backend.copyVerse(backend.selectedKey))
                showToast(qsTr("Copied %1").arg(backend.selectedVerse.reference))
        } else {
            if (backend.copyPage(backend.page))
                showToast(qsTr("Copied page %1").arg(backend.page))
        }
    }

    // Application-wide shortcuts so keyboard navigation ALWAYS works regardless of focus.
    // Right / L / Space sweeps the left leaf left->right (next page in an Arabic mushaf).
    // Left / H / Shift+Space sweeps the right leaf right->left (previous page).
    Shortcut { sequences: ["Space", "Right", "L", "PageDown"]; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: { win.clearPendingMotion(); backend.nextTurn() } }
    Shortcut { sequences: ["Shift+Space", "Left", "H", "PageUp"]; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: { win.clearPendingMotion(); backend.previousTurn() } }
    Shortcut { sequence: "Home"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: { win.clearPendingMotion(); backend.goToPage(1) } }
    Shortcut { sequence: "End"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: { win.clearPendingMotion(); backend.goToPage(backend.totalPages) } }

    Shortcut { sequence: "]"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: { win.clearPendingMotion(); if (backend.nextSurah()) win.showToast(backend.spread.surahName + " · " + qsTr("page %1").arg(backend.page)) } }
    Shortcut { sequence: "["; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: { win.clearPendingMotion(); if (backend.previousSurah()) win.showToast(backend.spread.surahName + " · " + qsTr("page %1").arg(backend.page)) } }
    Shortcut { sequence: "}"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: { win.clearPendingMotion(); if (backend.nextJuz()) win.showToast(qsTr("Juz %1").arg(backend.spread.juz) + " · " + qsTr("page %1").arg(backend.page)) } }
    Shortcut { sequence: "{"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: { win.clearPendingMotion(); if (backend.previousJuz()) win.showToast(qsTr("Juz %1").arg(backend.spread.juz) + " · " + qsTr("page %1").arg(backend.page)) } }

    Shortcut { sequence: "0"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: win.pushDigit("0") }
    Shortcut { sequence: "1"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: win.pushDigit("1") }
    Shortcut { sequence: "2"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: win.pushDigit("2") }
    Shortcut { sequence: "3"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: win.pushDigit("3") }
    Shortcut { sequence: "4"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: win.pushDigit("4") }
    Shortcut { sequence: "5"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: win.pushDigit("5") }
    Shortcut { sequence: "6"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: win.pushDigit("6") }
    Shortcut { sequence: "7"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: win.pushDigit("7") }
    Shortcut { sequence: "8"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: win.pushDigit("8") }
    Shortcut { sequence: "9"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: win.pushDigit("9") }
    Shortcut { sequence: "G"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: win.handleG() }
    Shortcut { sequence: "Shift+G"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: { win.clearPendingMotion(); backend.goToPage(backend.totalPages) } }

    Shortcut { sequences: ["J", "Down"]; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: { win.clearPendingMotion(); backend.selectNextVerse() } }
    Shortcut { sequences: ["K", "Up"]; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: { win.clearPendingMotion(); backend.selectPreviousVerse() } }
    Shortcut { sequence: "M"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: { win.clearPendingMotion(); win.toggleBookmarkAction() } }
    Shortcut { sequences: ["Y", "C"]; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: { win.clearPendingMotion(); win.copyAction() } }

    Shortcut { sequences: ["/", ":", "Ctrl+K", "Ctrl+P"]; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: win.openSearch("") }
    Shortcut { sequence: "S"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: win.openSurahs() }
    Shortcut { sequence: "B"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: win.openBookmarks() }
    Shortcut { sequence: "T"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: { win.clearPendingMotion(); theme.cyclePaperMode(); win.showToast(theme.paperModeName) } }
    Shortcut { sequence: "V"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: { win.clearPendingMotion(); backend.toggleViewMode(); win.showToast(backend.singlePage ? qsTr("Single page") : qsTr("Two-page spread")) } }
    Shortcut { sequence: "I"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: { win.clearPendingMotion(); win.statusVisible = !win.statusVisible; if (win.statusVisible) statusAutoHide.restart() } }
    Shortcut { sequence: "F"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: win.toggleFullscreen() }
    Shortcut { sequence: "F11"; context: Qt.ApplicationShortcut; onActivated: win.toggleFullscreen() }
    Shortcut { sequence: "F3"; context: Qt.ApplicationShortcut; onActivated: win.showPerfHud = !win.showPerfHud }
    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: win.openHelp() }
    Shortcut { sequence: "Ctrl+O"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: { win.clearPendingMotion(); if (backend.jumpBack()) win.showToast(qsTr("Page %1").arg(backend.page)) } }
    Shortcut { sequence: "Ctrl+I"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: { win.clearPendingMotion(); if (backend.jumpForward()) win.showToast(qsTr("Page %1").arg(backend.page)) } }
    Shortcut { sequence: "Escape"; context: Qt.ApplicationShortcut; onActivated: win.handleEscape() }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: !win.overlayOpen; onActivated: Qt.quit() }

    // Right-to-left UI mirroring root (MushafBook keeps its physical book orientation).
    Item {
        id: rootMirror
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        // Full-window physical mushaf with GPU Apple Books page-curl & mouse drag.
        BookCurlView {
            id: mushafBook
            anchors.fill: parent
            appBackend: backend
            appTheme: theme
            fontFamily: quranFontFamily
            onVerseClicked: (key) => {
                if (backend.selectedKey === key)
                    backend.clearSelection()
                else
                    backend.selectVerse(key)
            }
        }

        // Native Qt 6 VSync-locked animation driver: ticks directly inside QSGThreadedRenderLoop's
        // polishAndSync() pass at native display Hz (60/120/144Hz) with zero post-swap round-trip!
        FrameAnimation {
            running: mushafBook.animating
            onTriggered: mushafBook.stepFrame()
        }

        // Smooth wheel turning with light debounce for trackpads.
        WheelHandler {
            enabled: !win.overlayOpen
            onWheel: (event) => {
                if (wheelCooldown.running)
                    return
                if (event.angleDelta.y < -15) {
                    backend.nextTurn()
                    wheelCooldown.start()
                } else if (event.angleDelta.y > 15) {
                    backend.previousTurn()
                    wheelCooldown.start()
                }
            }
        }

        Timer {
            id: wheelCooldown
            interval: 220
        }

        // Live FPS & CPU/GPU frame-timing telemetry HUD (toggle with F3).
        // Centered over the top spine margin so it never covers Surah or Juz' titles.
        Rectangle {
            id: perfHud
            anchors.top: parent.top
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.topMargin: 10
            width: perfRow.implicitWidth + 20
            height: 24
            radius: 12
            color: Qt.rgba(0.06, 0.07, 0.09, mushafBook.perfActive ? 0.84 : 0.56)
            border.color: Qt.rgba(1, 1, 1, mushafBook.perfActive ? 0.16 : 0.08)
            border.width: 1
            visible: win.showPerfHud && !win.overlayOpen
            z: 95

            Row {
                id: perfRow
                anchors.centerIn: parent
                spacing: 8

                Rectangle {
                    width: 7
                    height: 7
                    radius: 3.5
                    anchors.verticalCenter: parent.verticalCenter
                    color: !mushafBook.perfActive ? "#7f8899"
                         : (mushafBook.fps >= 55 ? "#4ade80"
                         : (mushafBook.fps >= 35 ? "#fbbf24" : "#f87171"))
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    font.family: "monospace"
                    font.pixelSize: 11
                    font.bold: true
                    color: !mushafBook.perfActive ? "#a8b0be"
                         : (mushafBook.fps >= 55 ? "#4ade80"
                         : (mushafBook.fps >= 35 ? "#fbbf24" : "#f87171"))
                    text: mushafBook.perfActive
                          ? (mushafBook.fps + " FPS")
                          : (mushafBook.fps > 0 ? ("IDLE · " + mushafBook.fps + " FPS") : "IDLE")
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    font.family: "monospace"
                    font.pixelSize: 11
                    color: "#c8d0dc"
                    text: (mushafBook.frameMs > 0 ? (mushafBook.frameMs.toFixed(1) + "ms") : "—")
                          + " · CPU " + mushafBook.renderMs.toFixed(1) + "ms"
                          + " · SG " + mushafBook.sgMs.toFixed(1) + "ms"
                          + (mushafBook.activeSheets > 0 ? (" · " + mushafBook.activeSheets + "p") : "")
                          + " · " + mushafBook.graphicsApi + " " + mushafBook.displayHz + "Hz"
                }
            }
        }

        // Ephemeral numeric prefix pill (shows e.g. "42g" while typing a page number).
        Rectangle {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 18
            width: motionLabel.implicitWidth + 24
            height: 32
            radius: Math.max(4, Math.min(8, theme.radius))
            color: theme.surface
            border.color: theme.accent
            border.width: 1
            opacity: (win.countBuffer.length > 0 || win.pendingG) ? 0.94 : 0
            visible: opacity > 0
            z: 90
            Behavior on opacity { NumberAnimation { duration: 120 } }

            Text {
                id: motionLabel
                anchors.centerIn: parent
                text: win.pendingG ? "g…" : (win.countBuffer + "g")
                font.family: "monospace"
                font.pixelSize: 13
                color: theme.accent
            }
        }

        // Ephemeral status pill (on-demand via I, or when a verse is focused).
        Rectangle {
            id: statusPill
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 16
            width: statusText.implicitWidth + 28
            height: 32
            radius: Math.max(4, Math.min(16, theme.radius > 0 ? theme.radius : 16))
            color: theme.surface
            border.color: theme.surfaceBorder
            border.width: 1
            opacity: (!win.overlayOpen && win.toastText === "" && (win.statusVisible || backend.selectedKey !== "")) ? 0.92 : 0
            visible: opacity > 0
            z: 80
            Behavior on opacity { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }

            Text {
                id: statusText
                anchors.centerIn: parent
                text: !statusPill.visible ? ""
                      : (backend.selectedKey
                         ? (backend.selectedVerse.reference + " · " + qsTr("page %1").arg(backend.selectedVerse.page))
                         : (backend.surahName + " · " + qsTr("Juz %1").arg(backend.juz)
                            + " · " + qsTr("Page %1 of %2").arg(backend.pageLabel).arg(backend.totalPages)
                            + " · " + Math.round(backend.progress * 100) + "%"))
                color: backend.selectedKey ? theme.accent : theme.uiText
                font.pixelSize: 12
            }
        }

        // Whisper-quiet toast pill.
        Rectangle {
            id: toast
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 16
            width: toastLabel.implicitWidth + 28
            height: 32
            radius: Math.max(4, Math.min(16, theme.radius > 0 ? theme.radius : 16))
            color: theme.surfaceRaised
            border.color: theme.surfaceBorder
            border.width: 1
            opacity: win.toastText !== "" ? 0.95 : 0
            visible: opacity > 0
            z: 200
            Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

            Text {
                id: toastLabel
                anchors.centerIn: parent
                text: win.toastText
                color: theme.uiText
                font.pixelSize: 12
            }
        }

        CommandPalette {
            id: commandPalette
            anchors.fill: parent
            onJumped: (msg) => win.showToast(msg)
        }

        SurahDrawer {
            id: surahDrawer
            anchors.fill: parent
            onJumped: (msg) => win.showToast(msg)
        }

        BookmarksSheet {
            id: bookmarksSheet
            anchors.fill: parent
            onJumped: (msg) => win.showToast(msg)
        }

        ShortcutsModal {
            id: shortcutsModal
            anchors.fill: parent
        }

        // Fatal data error modal.
        Rectangle {
            anchors.fill: parent
            color: "#000000"
            opacity: 0.65
            visible: backend.error !== ""
            z: 300
        }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width - 80, 500)
            height: errCol.implicitHeight + 48
            visible: backend.error !== ""
            color: theme.surface
            border.color: theme.surfaceBorder
            border.width: 1
            radius: theme.radius
            z: 301

            Column {
                id: errCol
                anchors.centerIn: parent
                width: parent.width - 48
                spacing: 14

                Text {
                    width: parent.width
                    text: qsTr("The Quran could not be opened")
                    color: theme.uiText
                    font.pixelSize: 19
                    horizontalAlignment: Text.AlignHCenter
                }

                Text {
                    width: parent.width
                    text: backend.error
                    color: theme.uiMuted
                    font.pixelSize: 13
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                }

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 88
                    height: 34
                    color: theme.accent
                    radius: Math.min(4, theme.radius)

                    Text {
                        anchors.centerIn: parent
                        text: qsTr("Quit")
                        color: theme.accentForeground
                        font.pixelSize: 13
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: Qt.quit()
                    }
                }
            }
        }
    }

    Timer {
        id: toastTimer
        interval: 2100
        onTriggered: win.toastText = ""
    }

    Timer {
        id: statusAutoHide
        interval: 4500
        onTriggered: win.statusVisible = false
    }

    Timer {
        id: motionTimer
        interval: 1600
        onTriggered: win.clearPendingMotion()
    }
}
