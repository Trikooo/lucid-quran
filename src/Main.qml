import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1440
    height: 920
    minimumWidth: 820
    minimumHeight: 620
    visible: true
    visibility: startFullscreen ? Window.FullScreen : Window.Windowed
    color: theme.desk
    title: backend.error ? qsTr("Quran")
                         : qsTr("Quran — %1").arg(backend.spread.pageLabel || "")

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    readonly property bool overlayOpen: commandPalette.open || surahDrawer.open
                                        || bookmarksSheet.open || shortcutsModal.open
    property string toastText: ""
    property bool statusVisible: false
    property string countBuffer: ""
    property bool pendingG: false

    function showToast(text) {
        toastText = text
        toastTimer.restart()
    }

    function openSearch(prefix) {
        closeAllOverlays()
        commandPalette.show(prefix)
    }

    function openSurahs() {
        closeAllOverlays()
        surahDrawer.show()
    }

    function openBookmarks() {
        closeAllOverlays()
        bookmarksSheet.show()
    }

    function openHelp() {
        closeAllOverlays()
        shortcutsModal.show()
    }

    function previewFlip(t) {
        mushafBook.previewFlipAt(t)
    }

    function closeAllOverlays() {
        if (commandPalette.open) commandPalette.close()
        if (surahDrawer.open) surahDrawer.close()
        if (bookmarksSheet.open) bookmarksSheet.close()
        if (shortcutsModal.open) shortcutsModal.close()
    }

    function restoreReaderFocus() {
        Qt.callLater(function() { readerKeys.forceActiveFocus() })
    }

    function clearPendingMotion() {
        countBuffer = ""
        pendingG = false
        motionTimer.stop()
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

    Shortcut {
        sequence: "F11"
        context: Qt.ApplicationShortcut
        onActivated: win.toggleFullscreen()
    }
    Shortcut {
        sequence: "Ctrl+K"
        context: Qt.ApplicationShortcut
        onActivated: win.openSearch("")
    }
    Shortcut {
        sequence: "Ctrl+P"
        context: Qt.ApplicationShortcut
        onActivated: win.openSearch("")
    }
    Shortcut {
        sequence: "Ctrl+O"
        context: Qt.ApplicationShortcut
        enabled: !win.overlayOpen
        onActivated: {
            if (backend.jumpBack())
                win.showToast(qsTr("Page %1").arg(backend.page))
        }
    }
    Shortcut {
        sequence: "Ctrl+I"
        context: Qt.ApplicationShortcut
        enabled: !win.overlayOpen
        onActivated: {
            if (backend.jumpForward())
                win.showToast(qsTr("Page %1").arg(backend.page))
        }
    }

    // Calm dark desk surface behind the open mushaf.
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: theme.desk }
            GradientStop { position: 1.0; color: theme.deskEdge }
        }
        Behavior on color { ColorAnimation { duration: 240 } }
    }

    // Right-to-left UI mirroring root (MushafBook keeps its own physical book orientation).
    Item {
        id: rootMirror
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        // Fullscreen mushaf canvas — the entire window belongs to the book.
        MushafBook {
            id: mushafBook
            anchors.fill: parent
            selectedKey: backend.selectedKey
            bookmarkKeys: backend.bookmarkKeys
            onVerseClicked: (key) => {
                if (backend.selectedKey === key)
                    backend.clearSelection()
                else
                    backend.selectVerse(key)
            }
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

        // Primary keyboard engine (supports Vim numeric prefixes like 42g, gg, G).
        Item {
            id: readerKeys
            anchors.fill: parent
            focus: !win.overlayOpen

            Component.onCompleted: forceActiveFocus()

            Keys.onPressed: (event) => {
                if (win.overlayOpen)
                    return

                const ctrl = (event.modifiers & Qt.ControlModifier) !== 0
                const shift = (event.modifiers & Qt.ShiftModifier) !== 0
                const alt = (event.modifiers & Qt.AltModifier) !== 0
                if (ctrl || alt)
                    return

                // Numeric prefix accumulation for Vim-style `<page>g` jumps (e.g. 42g).
                if (event.key >= Qt.Key_0 && event.key <= Qt.Key_9 && !shift) {
                    const digit = String(event.key - Qt.Key_0)
                    if (win.countBuffer.length < 3 && !(win.countBuffer.length === 0 && digit === "0")) {
                        win.countBuffer += digit
                        win.pendingG = false
                        motionTimer.restart()
                    }
                    event.accepted = true
                    return
                }

                if (event.key === Qt.Key_G && !shift) {
                    if (win.countBuffer.length > 0) {
                        const target = parseInt(win.countBuffer, 10)
                        win.clearPendingMotion()
                        backend.goToPage(target)
                        win.showToast(qsTr("Page %1").arg(backend.page))
                    } else if (win.pendingG) {
                        win.clearPendingMotion()
                        backend.goToPage(1)
                    } else {
                        win.pendingG = true
                        motionTimer.restart()
                    }
                    event.accepted = true
                    return
                }

                if (event.key === Qt.Key_G && shift) {
                    win.clearPendingMotion()
                    backend.goToPage(backend.totalPages)
                    event.accepted = true
                    return
                }

                win.clearPendingMotion()

                if (event.key === Qt.Key_Space) {
                    if (shift) backend.previousTurn()
                    else backend.nextTurn()
                    event.accepted = true
                } else if (event.key === Qt.Key_Left || event.key === Qt.Key_H || event.key === Qt.Key_PageDown) {
                    backend.nextTurn()
                    event.accepted = true
                } else if (event.key === Qt.Key_Right || event.key === Qt.Key_L || event.key === Qt.Key_PageUp) {
                    backend.previousTurn()
                    event.accepted = true
                } else if (event.key === Qt.Key_Home) {
                    backend.goToPage(1)
                    event.accepted = true
                } else if (event.key === Qt.Key_End) {
                    backend.goToPage(backend.totalPages)
                    event.accepted = true
                } else if (event.key === Qt.Key_BracketRight) {
                    if (backend.nextSurah())
                        win.showToast(backend.spread.surahName + " · " + qsTr("page %1").arg(backend.page))
                    event.accepted = true
                } else if (event.key === Qt.Key_BracketLeft) {
                    if (backend.previousSurah())
                        win.showToast(backend.spread.surahName + " · " + qsTr("page %1").arg(backend.page))
                    event.accepted = true
                } else if (event.key === Qt.Key_BraceRight) {
                    if (backend.nextJuz())
                        win.showToast(qsTr("Juz %1").arg(backend.spread.juz) + " · " + qsTr("page %1").arg(backend.page))
                    event.accepted = true
                } else if (event.key === Qt.Key_BraceLeft) {
                    if (backend.previousJuz())
                        win.showToast(qsTr("Juz %1").arg(backend.spread.juz) + " · " + qsTr("page %1").arg(backend.page))
                    event.accepted = true
                } else if (event.key === Qt.Key_J || event.key === Qt.Key_Down) {
                    backend.selectNextVerse()
                    event.accepted = true
                } else if (event.key === Qt.Key_K || event.key === Qt.Key_Up) {
                    backend.selectPreviousVerse()
                    event.accepted = true
                } else if (event.key === Qt.Key_Slash || event.key === Qt.Key_Colon) {
                    win.openSearch("")
                    event.accepted = true
                } else if (event.key === Qt.Key_S) {
                    win.openSurahs()
                    event.accepted = true
                } else if (event.key === Qt.Key_B) {
                    win.openBookmarks()
                    event.accepted = true
                } else if (event.key === Qt.Key_M) {
                    win.toggleBookmarkAction()
                    event.accepted = true
                } else if (event.key === Qt.Key_Y || event.key === Qt.Key_C) {
                    win.copyAction()
                    event.accepted = true
                } else if (event.key === Qt.Key_T) {
                    theme.cyclePaperMode()
                    win.showToast(theme.paperModeName)
                    event.accepted = true
                } else if (event.key === Qt.Key_V) {
                    backend.toggleViewMode()
                    win.showToast(backend.singlePage ? qsTr("Single page") : qsTr("Two-page spread"))
                    event.accepted = true
                } else if (event.key === Qt.Key_I) {
                    win.statusVisible = !win.statusVisible
                    if (win.statusVisible)
                        statusAutoHide.restart()
                    event.accepted = true
                } else if (event.key === Qt.Key_F) {
                    win.toggleFullscreen()
                    event.accepted = true
                } else if (event.key === Qt.Key_Question) {
                    win.openHelp()
                    event.accepted = true
                } else if (event.key === Qt.Key_Escape) {
                    if (win.statusVisible)
                        win.statusVisible = false
                    else if (backend.selectedKey)
                        backend.clearSelection()
                    event.accepted = true
                } else if (event.key === Qt.Key_Q) {
                    Qt.quit()
                    event.accepted = true
                }
            }
        }

        // Ephemeral numeric prefix pill (shows e.g. "42g…" while typing a page number).
        Rectangle {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 20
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
            anchors.bottomMargin: 18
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
                text: backend.selectedKey
                      ? (backend.selectedVerse.reference + " · " + qsTr("page %1").arg(backend.selectedVerse.page))
                      : (backend.spread.surahName + " · " + qsTr("Juz %1").arg(backend.spread.juz)
                         + " · " + qsTr("Page %1 of %2").arg(backend.spread.pageLabel).arg(backend.totalPages)
                         + " · " + Math.round(backend.progress * 100) + "%")
                color: backend.selectedKey ? theme.accent : theme.uiText
                font.pixelSize: 12
            }
        }

        // Whisper-quiet toast pill.
        Rectangle {
            id: toast
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 18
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
            onClosed: win.restoreReaderFocus()
            onJumped: (msg) => win.showToast(msg)
        }

        SurahDrawer {
            id: surahDrawer
            anchors.fill: parent
            onClosed: win.restoreReaderFocus()
            onJumped: (msg) => win.showToast(msg)
        }

        BookmarksSheet {
            id: bookmarksSheet
            anchors.fill: parent
            onClosed: win.restoreReaderFocus()
            onJumped: (msg) => win.showToast(msg)
        }

        ShortcutsModal {
            id: shortcutsModal
            anchors.fill: parent
            onClosed: win.restoreReaderFocus()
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
