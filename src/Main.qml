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

    Material.theme: theme.isDark ? Material.Dark : Material.Light
    Material.accent: theme.accent
    Material.roundedScale: theme.panelRadius

    readonly property bool fullModalOpen: commandPalette.open || surahDrawer.open
                                          || bookmarksSheet.open || shortcutsModal.open
                                          || settingsModal.open
    readonly property bool overlayOpen: fullModalOpen || tafsirPanel.open
    readonly property bool audioBarShown: audio.active && !fullModalOpen
    readonly property int bottomStackOffset: (quickHudVisible ? 50 : 0) + (audioBarShown ? 48 : 0)
    readonly property bool flipping: mushafBook.flipping
    readonly property bool currentIsBookmarked: (backend.bookmarks.length >= 0) && (
        backend.selectedKey !== ""
        ? backend.isBookmarked(backend.selectedKey)
        : backend.isPageBookmarked(backend.page))
    property string toastText: ""
    property bool statusVisible: false
    property bool showPerfHud: false
    property bool quickHudVisible: false
    property bool userFlippedWhilePlaying: false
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

    function openSettings() {
        closeAllOverlays()
        clearPendingMotion()
        tafsir.refreshCacheStats()
        audio.refreshCacheStats()
        settingsModal.show()
    }

    function openTafsir() {
        clearPendingMotion()
        if (fullModalOpen)
            closeAllOverlays()
        if (backend.selectedKey === "")
            backend.selectFirstVisibleVerse()
        if (backend.selectedKey !== "")
            tafsirPanel.show()
    }

    function toggleAudioAction() {
        clearPendingMotion()
        userFlippedWhilePlaying = false
        if (backend.selectedKey === "" && !audio.active)
            backend.selectFirstVisibleVerse()
        audio.togglePlayPause(backend.selectedKey)
    }

    function openQuickHud() {
        closeAllOverlays()
        clearPendingMotion()
        quickHudVisible = true
    }

    function openPerfHud() {
        closeAllOverlays()
        clearPendingMotion()
        showPerfHud = true
    }

    function toggleQuickHud() {
        clearPendingMotion()
        if (fullModalOpen)
            closeAllOverlays()
        quickHudVisible = !quickHudVisible
    }

    function openTajweedLegend() {
        clearPendingMotion()
        if (fullModalOpen)
            closeAllOverlays()
        backend.toggleTajweedLegend()
        showToast(backend.tajweedLegend ? qsTr("Tajweed legend on") : qsTr("Tajweed legend off"))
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
        if (settingsModal.open) settingsModal.close()
        if (tafsirPanel.open) tafsirPanel.close()
        rootMirror.forceActiveFocus()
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
        else if (quickHudVisible)
            quickHudVisible = false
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

    // Keep the centralized C++ KeyRouter in exact sync with whichever overlay is open.
    Binding {
        target: keyRouter
        property: "activeModal"
        value: commandPalette.open ? "search"
             : surahDrawer.open    ? "surahs"
             : bookmarksSheet.open ? "bookmarks"
             : shortcutsModal.open ? "help"
             : settingsModal.open  ? "settings"
             : tafsirPanel.open    ? "tafsir"
             : "none"
    }

    // Auto-highlight and turn Mushaf page smoothly during Continuous recitation,
    // while respecting manual page exploration (never yanks you back if you flipped away!).
    Connections {
        target: audio
        function onVersePlaybackStarted(key) {
            if (!win.userFlippedWhilePlaying && key !== "")
                backend.selectVerse(key)
        }
    }

    // Single centralized keyboard shortcut connection — zero scattered QML Shortcut items.
    Connections {
        target: keyRouter

        function onNextTurn()          { win.clearPendingMotion(); if (audio.playing) win.userFlippedWhilePlaying = true; backend.nextTurn() }
        function onPreviousTurn()      { win.clearPendingMotion(); if (audio.playing) win.userFlippedWhilePlaying = true; backend.previousTurn() }
        function onFirstPage()         { win.clearPendingMotion(); if (audio.playing) win.userFlippedWhilePlaying = true; backend.goToPage(1) }
        function onLastPage()          { win.clearPendingMotion(); if (audio.playing) win.userFlippedWhilePlaying = true; backend.goToPage(backend.totalPages) }
        function onNextSurah()         { win.clearPendingMotion(); if (audio.playing) win.userFlippedWhilePlaying = true; if (backend.nextSurah()) win.showToast(backend.spread.surahName + " · " + qsTr("page %1").arg(backend.page)) }
        function onPreviousSurah()     { win.clearPendingMotion(); if (audio.playing) win.userFlippedWhilePlaying = true; if (backend.previousSurah()) win.showToast(backend.spread.surahName + " · " + qsTr("page %1").arg(backend.page)) }
        function onNextJuz()           { win.clearPendingMotion(); if (audio.playing) win.userFlippedWhilePlaying = true; if (backend.nextJuz()) win.showToast(qsTr("Juz %1").arg(backend.spread.juz) + " · " + qsTr("page %1").arg(backend.page)) }
        function onPreviousJuz()       { win.clearPendingMotion(); if (audio.playing) win.userFlippedWhilePlaying = true; if (backend.previousJuz()) win.showToast(qsTr("Juz %1").arg(backend.spread.juz) + " · " + qsTr("page %1").arg(backend.page)) }
        function onDigitPressed(d)     { win.pushDigit(d) }
        function onGoKeyPressed(shift) {
            if (shift) {
                win.clearPendingMotion()
                if (audio.playing) win.userFlippedWhilePlaying = true
                backend.goToPage(backend.totalPages)
            } else {
                win.handleG()
            }
        }
        function onSelectNextVerse()     { win.clearPendingMotion(); backend.selectNextVerse() }
        function onSelectPreviousVerse() { win.clearPendingMotion(); backend.selectPreviousVerse() }
        function onToggleBookmark()      { win.clearPendingMotion(); win.toggleBookmarkAction() }
        function onCopyRequested()       { win.clearPendingMotion(); win.copyAction() }
        function onOpenSearch(prefix)    { win.openSearch(prefix) }
        function onOpenSurahs()          { win.openSurahs() }
        function onOpenBookmarks()       { win.openBookmarks() }
        function onOpenHelp()            { win.openHelp() }
        function onOpenSettings()        { win.openSettings() }
        function onOpenTafsir()          { win.openTafsir() }
        function onToggleAudioPlay()     { win.toggleAudioAction() }
        function onStopAudio()           { win.userFlippedWhilePlaying = false; audio.stop() }
        function onCycleAudioMode()      { audio.cyclePlaybackMode(); win.showToast(qsTr("Recitation: %1").arg(audio.playbackModeLabel)) }
        function onToggleQuickHud()      { win.toggleQuickHud() }
        function onOpenTajweedLegend()   { win.openTajweedLegend() }
        function onCyclePaperMode()      { win.clearPendingMotion(); theme.cyclePaperMode(); win.showToast(theme.paperModeName) }
        function onToggleTajweed()       { win.clearPendingMotion(); backend.toggleTajweed(); win.showToast(backend.tajweed ? qsTr("Tajweed colors on · R for legend") : qsTr("Tajweed colors off")) }
        function onToggleViewMode()      { win.clearPendingMotion(); backend.toggleViewMode(); win.showToast(backend.singlePage ? qsTr("Single page") : qsTr("Two-page spread")) }
        function onToggleStatus()        { win.clearPendingMotion(); win.statusVisible = !win.statusVisible; if (win.statusVisible) statusAutoHide.restart() }
        function onToggleFullscreen()    { win.toggleFullscreen() }
        function onTogglePerfHud()       { win.showPerfHud = !win.showPerfHud }
        function onJumpBack()            { win.clearPendingMotion(); if (backend.jumpBack()) win.showToast(qsTr("Page %1").arg(backend.page)) }
        function onJumpForward()         { win.clearPendingMotion(); if (backend.jumpForward()) win.showToast(qsTr("Page %1").arg(backend.page)) }
        function onEscapePressed()       { win.handleEscape() }
        function onModalClose()          { win.closeAllOverlays() }
        function onQuitRequested()       { Qt.quit() }
    }

    // Right-to-left UI mirroring root (MushafBook keeps its physical book orientation).
    Item {
        id: rootMirror
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        // Full-window physical mushaf with GPU Apple Books page-curl & mouse drag.
        // In Single-Page mode with Tafsir open, shifts smoothly right via GPU Translate (zero re-render!).
        BookCurlView {
            id: mushafBook
            anchors.fill: parent
            appBackend: backend
            appTheme: theme
            fontFamily: quranFontFamily
            transform: Translate {
                x: (tafsirPanel.open && tafsirPanel.isSingleSplit)
                   ? Math.round(tafsirPanel.panelWidth * 0.5 + 8)
                   : 0
                Behavior on x { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
            }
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
        // Fixed width and fixed-width tabular columns so digits NEVER cause width flicker or jumps!
        Rectangle {
            id: perfHud
            anchors.top: parent.top
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.topMargin: 5
            width: 492
            height: 24
            radius: 12
            color: theme.surface
            border.color: theme.surfaceBorder
            border.width: 1
            opacity: mushafBook.perfActive ? 0.96 : 0.88
            visible: win.showPerfHud && !win.overlayOpen
            z: 95

            Row {
                anchors.centerIn: parent
                spacing: 10

                Rectangle {
                    width: 7
                    height: 7
                    radius: 3.5
                    anchors.verticalCenter: parent.verticalCenter
                    color: !mushafBook.perfActive ? theme.uiMuted
                         : (mushafBook.fps >= 55 ? (theme.isDark ? "#4ade80" : "#15803d")
                         : (mushafBook.fps >= 35 ? (theme.isDark ? "#fbbf24" : "#b45309")
                                                 : (theme.isDark ? "#f87171" : "#b91c1c")))
                }

                Text {
                    width: 66
                    anchors.verticalCenter: parent.verticalCenter
                    horizontalAlignment: Text.AlignLeft
                    font.family: "monospace"
                    font.pixelSize: 11
                    font.bold: true
                    color: !mushafBook.perfActive ? theme.uiMuted
                         : (mushafBook.fps >= 55 ? (theme.isDark ? "#4ade80" : "#15803d")
                         : (mushafBook.fps >= 35 ? (theme.isDark ? "#fbbf24" : "#b45309")
                                                 : (theme.isDark ? "#f87171" : "#b91c1c")))
                    text: mushafBook.perfActive
                          ? (String(mushafBook.fps).padStart(3, " ") + " FPS")
                          : (mushafBook.fps > 0 ? (String(mushafBook.fps).padStart(3, " ") + " IDLE") : "  — IDLE")
                }

                Text {
                    width: 58
                    anchors.verticalCenter: parent.verticalCenter
                    horizontalAlignment: Text.AlignRight
                    font.family: "monospace"
                    font.pixelSize: 11
                    color: theme.uiText
                    text: mushafBook.frameMs > 0 ? (mushafBook.frameMs.toFixed(1) + "ms") : "— ms"
                }

                Text {
                    width: 84
                    anchors.verticalCenter: parent.verticalCenter
                    horizontalAlignment: Text.AlignRight
                    font.family: "monospace"
                    font.pixelSize: 11
                    color: theme.uiMuted
                    text: "CPU " + mushafBook.renderMs.toFixed(1).padStart(4, " ") + "ms"
                }

                Text {
                    width: 78
                    anchors.verticalCenter: parent.verticalCenter
                    horizontalAlignment: Text.AlignRight
                    font.family: "monospace"
                    font.pixelSize: 11
                    color: theme.uiMuted
                    text: "SG " + mushafBook.sgMs.toFixed(1).padStart(4, " ") + "ms"
                }

                Text {
                    width: 26
                    anchors.verticalCenter: parent.verticalCenter
                    horizontalAlignment: Text.AlignCenter
                    font.family: "monospace"
                    font.pixelSize: 11
                    color: mushafBook.activeSheets > 0 ? theme.accent : theme.uiMuted
                    text: mushafBook.activeSheets + "p"
                }

                Text {
                    width: 96
                    anchors.verticalCenter: parent.verticalCenter
                    horizontalAlignment: Text.AlignRight
                    font.family: "monospace"
                    font.pixelSize: 11
                    color: theme.uiMuted
                    text: mushafBook.graphicsApi + " " + mushafBook.displayHz + "Hz"
                }
            }
        }

        // Ephemeral numeric prefix pill (shows e.g. "42g" while typing a page number).
        // Lifts cleanly above QuickHud and AudioMiniPlayer so they never overlap even on narrow screens.
        Rectangle {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: 18
            anchors.bottomMargin: 18 + win.bottomStackOffset
            width: motionLabel.implicitWidth + 24
            height: 32
            radius: Math.max(6, Math.min(8, theme.panelRadius - 2))
            color: theme.surface
            border.color: theme.accent
            border.width: 1
            opacity: (!win.overlayOpen && (win.countBuffer.length > 0 || win.pendingG)) ? 0.96 : 0
            visible: opacity > 0
            z: 90
            Behavior on opacity { NumberAnimation { duration: 120 } }
            Behavior on anchors.bottomMargin { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

            Text {
                id: motionLabel
                anchors.centerIn: parent
                text: win.pendingG ? "g…" : (win.countBuffer + "g")
                font.family: "monospace"
                font.pixelSize: 13
                font.bold: true
                color: theme.accent
            }
        }

        // Ephemeral status / Ayah Action pill (on-demand via I, or when a verse is focused).
        // When an Ayah is highlighted, offers quiet 1-click/keyboard hints for Tafsir, Listen & Bookmark!
        // Strictly mutually exclusive with toast & TafsirPanel, and always stacks above QuickHud + Audio!
        Rectangle {
            id: statusPill
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 14 + win.bottomStackOffset
            width: Math.min(parent.width - 36, statusContent.implicitWidth + 26)
            height: backend.selectedKey !== "" ? 36 : 32
            radius: 18
            color: theme.surface
            border.color: theme.surfaceBorder
            border.width: 1
            opacity: (!win.overlayOpen && win.toastText === "" && (win.statusVisible || backend.selectedKey !== "")) ? 0.96 : 0
            visible: opacity > 0
            z: 88
            Behavior on opacity { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
            Behavior on anchors.bottomMargin { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

            Row {
                id: statusContent
                anchors.centerIn: parent
                spacing: 10

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: !statusPill.visible ? ""
                          : (backend.selectedKey !== ""
                             ? (backend.selectedVerse.reference || backend.selectedKey)
                             : (backend.surahName + " · " + qsTr("Juz %1").arg(backend.juz)
                                + " · " + qsTr("Page %1 of %2").arg(backend.pageLabel).arg(backend.totalPages)
                                + " · " + Math.round(backend.progress * 100) + "%"))
                    color: backend.selectedKey !== "" ? theme.accent : theme.uiText
                    font.pixelSize: 12
                    font.bold: backend.selectedKey !== ""
                }

                Rectangle {
                    visible: backend.selectedKey !== ""
                    width: 1; height: 16
                    anchors.verticalCenter: parent.verticalCenter
                    color: theme.surfaceBorder
                }

                // Clickable Tafsir action chip
                Rectangle {
                    visible: backend.selectedKey !== ""
                    width: tafChipRow.implicitWidth + 10
                    height: 26
                    radius: 6
                    anchors.verticalCenter: parent.verticalCenter
                    color: tafChipH.hovered ? theme.surfaceRaised : "transparent"
                    HoverHandler { id: tafChipH }
                    Row {
                        id: tafChipRow
                        anchors.centerIn: parent
                        spacing: 5
                        Kbd { text: "Enter"; compact: true; anchors.verticalCenter: parent.verticalCenter }
                        Text { text: qsTr("Tafsir"); color: theme.uiText; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                    }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: win.openTafsir() }
                }

                // Clickable Listen action chip (Al-Minshawi Murattal)
                Rectangle {
                    visible: backend.selectedKey !== ""
                    width: audChipRow.implicitWidth + 10
                    height: 26
                    radius: 6
                    anchors.verticalCenter: parent.verticalCenter
                    color: audChipH.hovered ? theme.surfaceRaised : "transparent"
                    HoverHandler { id: audChipH }
                    Row {
                        id: audChipRow
                        anchors.centerIn: parent
                        spacing: 5
                        Kbd { text: "P"; compact: true; anchors.verticalCenter: parent.verticalCenter }
                        Text { text: qsTr("Listen"); color: theme.uiText; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                    }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: win.toggleAudioAction() }
                }

                // Clickable Bookmark chip
                Rectangle {
                    visible: backend.selectedKey !== ""
                    width: bmChipRow.implicitWidth + 10
                    height: 26
                    radius: 6
                    anchors.verticalCenter: parent.verticalCenter
                    color: bmChipH.hovered ? theme.surfaceRaised : "transparent"
                    HoverHandler { id: bmChipH }
                    Row {
                        id: bmChipRow
                        anchors.centerIn: parent
                        spacing: 5
                        Kbd { text: "M"; compact: true; anchors.verticalCenter: parent.verticalCenter }
                        Text { text: win.currentIsBookmarked ? qsTr("Saved") : qsTr("Save"); color: win.currentIsBookmarked ? theme.accent : theme.uiText; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                    }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: win.toggleBookmarkAction() }
                }
            }
        }

        // Whisper-quiet toast pill (always sits cleanly above QuickHud + Audio; hides behind full modals).
        Rectangle {
            id: toast
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 16 + win.bottomStackOffset
            width: Math.min(parent.width - 40, toastLabel.implicitWidth + 28)
            height: 32
            radius: 16
            color: theme.surfaceRaised
            border.color: theme.surfaceBorder
            border.width: 1
            opacity: (!win.fullModalOpen && win.toastText !== "") ? 0.96 : 0
            visible: opacity > 0
            z: 112
            Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
            Behavior on anchors.bottomMargin { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

            Text {
                id: toastLabel
                anchors.centerIn: parent
                text: win.toastText
                color: theme.uiText
                font.pixelSize: 12
            }
        }

        // Floating Audio Recitation Dock (Al-Minshawi Murattal Hafs) — visible ONLY when active!
        AudioMiniPlayer {
            id: audioMiniPlayer
            anchors.fill: parent
            shown: win.audioBarShown
            quickHudVisible: win.quickHudVisible && !win.fullModalOpen
            tafsirOpen: tafsirPanel.open
            tafsirWideSpread: tafsirPanel.isWideSpread
            tafsirSingleSplit: tafsirPanel.isSingleSplit
            tafsirDockRight: tafsirPanel.dockRight
            tafsirPanelWidth: tafsirPanel.panelWidth
            onJumpToActiveAyah: {
                win.userFlippedWhilePlaying = false
                if (audio.currentKey !== "")
                    backend.goToVerse(audio.currentKey)
            }
        }

        // Opposite-page scholarly Tafsir reader panel (Enter / E).
        TafsirPanel {
            id: tafsirPanel
            anchors.fill: parent
            onToastRequested: (msg) => win.showToast(msg)
            onListenRequested: win.toggleAudioAction()
            onPrevAyahRequested: backend.selectPreviousVerse()
            onNextAyahRequested: backend.selectNextVerse()
        }

        // Beginner-friendly Quick Action HUD (revealed via Ctrl+. with explicit Hide button).
        QuickHud {
            id: quickHud
            anchors.fill: parent
            open: win.quickHudVisible && !win.fullModalOpen
            pageBookmarked: win.currentIsBookmarked
            tafsirOpen: tafsirPanel.open
            audioPlaying: audio.playing
            onPreviousPageRequested: { win.clearPendingMotion(); backend.previousTurn() }
            onNextPageRequested: { win.clearPendingMotion(); backend.nextTurn() }
            onSearchRequested: win.openSearch("")
            onSurahsRequested: win.openSurahs()
            onBookmarksRequested: win.openBookmarks()
            onBookmarkToggleRequested: win.toggleBookmarkAction()
            onTafsirRequested: { if (tafsirPanel.open) tafsirPanel.close(); else win.openTafsir() }
            onListenRequested: win.toggleAudioAction()
            onTajweedToggleRequested: {
                win.clearPendingMotion()
                backend.toggleTajweed()
                win.showToast(backend.tajweed ? qsTr("Tajweed colors on · R for legend") : qsTr("Tajweed colors off"))
            }
            onViewModeToggleRequested: {
                win.clearPendingMotion()
                backend.toggleViewMode()
                win.showToast(backend.singlePage ? qsTr("Single page") : qsTr("Two-page spread"))
            }
            onPaperCycleRequested: {
                win.clearPendingMotion()
                theme.cyclePaperMode()
                win.showToast(theme.paperModeName)
            }
            onSettingsRequested: win.openSettings()
            onShortcutsRequested: win.openHelp()
            onHideRequested: win.quickHudVisible = false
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

        SettingsModal {
            id: settingsModal
            anchors.fill: parent
            quickHudVisible: win.quickHudVisible
            perfHudVisible: win.showPerfHud
            isFullscreen: win.visibility === Window.FullScreen
            onToggleQuickHudRequested: win.quickHudVisible = !win.quickHudVisible
            onTogglePerfHudRequested: win.showPerfHud = !win.showPerfHud
            onToggleFullscreenRequested: win.toggleFullscreen()
            onOpenShortcutsRequested: win.openHelp()
        }

        // Fatal data error modal.
        Rectangle {
            anchors.fill: parent
            color: theme.scrim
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
            radius: theme.panelRadius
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
