import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import Quran 1.0

ApplicationWindow {
    id: win
    width: 1380
    height: 900
    minimumWidth: 420
    minimumHeight: 420
    visible: true
    visibility: startFullscreen ? Window.FullScreen : Window.Windowed
    color: theme.paper
    title: backend.error ? qsTr("Lucid Quran")
                         : qsTr("Lucid Quran — %1").arg(win.settledPageLabel || "")
    property string settledPageLabel: backend.pageLabel

    Binding {
        target: win
        property: "settledPageLabel"
        value: backend.pageLabel
        when: !win.flipping
    }

    // Automatically switch to single-page reader on narrow / portrait split windows
    // without overwriting the user's saved two-page spread preference.
    Binding {
        target: backend
        property: "compactViewport"
        value: win.width < 920 || (win.height > 0 && (win.width / win.height) < 1.05)
    }

    Material.theme: theme.isDark ? Material.Dark : Material.Light
    Material.accent: theme.accent
    Material.roundedScale: theme.panelRadius

    readonly property bool fullModalOpen: commandPalette.open || surahDrawer.open
                                          || bookmarksSheet.open || shortcutsModal.open
                                          || settingsModal.open
    readonly property bool overlayOpen: fullModalOpen || tafsirPanel.open
    // Strict single-bar bottom UX: at most ONE floating bar at the bottom at any time!
    readonly property bool audioBarShown: audio.active && !fullModalOpen && !quickHudVisible
    readonly property int bottomStackOffset: quickHudVisible ? 56 : (audioBarShown ? 60 : 0)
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

    function openSettings(tabIndex) {
        closeAllOverlays()
        clearPendingMotion()
        tafsir.refreshCacheStats()
        audio.refreshCacheStats()
        settingsModal.show(tabIndex || 0)
    }

    function openAbout() {
        clearPendingMotion()
        if (updater.isMacOS)
            aboutWindow.openCentered()
        else
            openSettings(5)
    }

    function openAboutWindow() {
        clearPendingMotion()
        aboutWindow.openCentered()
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

    function openLightingStudio() {
        closeAllOverlays()
        clearPendingMotion()
        lightingStudio.show()
    }

    function toggleLightingStudio() {
        clearPendingMotion()
        if (fullModalOpen)
            closeAllOverlays()
        lightingStudio.toggle()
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
        else if (lightingStudio.open)
            lightingStudio.close()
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

    function localizedSelectedRef() {
        const v = backend.selectedVerse
        if (v && translator.arabic && v.referenceArabic)
            return v.referenceArabic
        if (v && v.reference)
            return v.reference
        return backend.selectedKey
    }

    function toggleBookmarkAction() {
        if (backend.selectedKey) {
            const added = backend.toggleBookmark(backend.selectedKey)
            showToast(added ? qsTr("Bookmarked %1").arg(localizedSelectedRef())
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
                showToast(qsTr("Copied %1").arg(localizedSelectedRef()))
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

        function onNextTurn(isRepeat)     { win.clearPendingMotion(); if (audio.playing) win.userFlippedWhilePlaying = true; mushafBook.setKeyRepeatHeld(isRepeat); backend.nextTurn() }
        function onPreviousTurn(isRepeat) { win.clearPendingMotion(); if (audio.playing) win.userFlippedWhilePlaying = true; mushafBook.setKeyRepeatHeld(isRepeat); backend.previousTurn() }
        function onTurnKeyReleased()      { mushafBook.setKeyRepeatHeld(false) }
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
        function onToggleViewMode()      { win.clearPendingMotion(); backend.toggleViewMode(); win.showToast(backend.compactViewport && !backend.userSinglePage ? qsTr("Two-page saved (single page while narrow)") : (backend.singlePage ? qsTr("Single page") : qsTr("Two-page spread"))) }
        function onToggleStatus()        { win.clearPendingMotion(); win.statusVisible = !win.statusVisible; if (win.statusVisible) statusAutoHide.restart() }
        function onToggleFullscreen()    { win.toggleFullscreen() }
        function onTogglePerfHud()       { win.showPerfHud = !win.showPerfHud }
        function onToggleLightingStudio(){ win.toggleLightingStudio() }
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
        LayoutMirroring.enabled: translator.isRtl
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
            onEmptySpaceClicked: {
                if (tafsirPanel.open)
                    tafsirPanel.close()
                if (backend.selectedKey !== "")
                    backend.clearSelection()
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

        // Ayah Action Pill (shown ONLY when an Ayah is highlighted).
        // Latches last reference so fading out on deselect NEVER morphs into the page status pill!
        Rectangle {
            id: ayahActionPill
            property string latchedRef: ""
            property bool latchedSaved: false
            readonly property bool active: !win.overlayOpen && !win.audioBarShown && !win.quickHudVisible
                                           && win.toastText === "" && backend.selectedKey !== ""

            Component.onCompleted: {
                if (backend.selectedKey !== "") {
                    latchedRef = win.localizedSelectedRef()
                    latchedSaved = win.currentIsBookmarked
                }
            }

            Connections {
                target: backend
                function onSelectionChanged() {
                    if (backend.selectedKey !== "") {
                        ayahActionPill.latchedRef = win.localizedSelectedRef()
                        ayahActionPill.latchedSaved = win.currentIsBookmarked
                    }
                }
                function onBookmarksChanged() {
                    if (backend.selectedKey !== "")
                        ayahActionPill.latchedSaved = win.currentIsBookmarked
                }
            }

            Connections {
                target: translator
                function onChanged() {
                    if (backend.selectedKey !== "")
                        ayahActionPill.latchedRef = win.localizedSelectedRef()
                }
            }

            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 12 + win.bottomStackOffset
            width: Math.min(parent.width - 24, ayahContent.implicitWidth + 24)
            height: 36
            radius: 18
            color: theme.surface
            border.color: theme.surfaceBorder
            border.width: 1
            clip: true
            opacity: active ? 0.96 : 0
            visible: opacity > 0
            z: 89
            Behavior on opacity { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
            Behavior on anchors.bottomMargin { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

            Row {
                id: ayahContent
                anchors.centerIn: parent
                spacing: win.width < 540 ? 4 : 8

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: ayahActionPill.latchedRef
                    color: theme.accent
                    font.pixelSize: 12
                    font.bold: true
                }

                Rectangle {
                    width: 1; height: 16
                    anchors.verticalCenter: parent.verticalCenter
                    color: theme.surfaceBorder
                    opacity: 0.85
                }

                // Clickable Tafsir chip
                Rectangle {
                    width: tafChipRow.implicitWidth + 10
                    height: 26
                    radius: 7
                    anchors.verticalCenter: parent.verticalCenter
                    color: tafChipH.hovered ? theme.surfaceRaised : "transparent"
                    HoverHandler { id: tafChipH }
                    Row {
                        id: tafChipRow
                        anchors.centerIn: parent
                        spacing: 5
                        Kbd { visible: win.width >= 540; text: "Enter"; compact: true; anchors.verticalCenter: parent.verticalCenter }
                        Text { text: qsTr("Tafsir"); color: theme.uiText; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                    }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: win.openTafsir() }
                }

                // Clickable Listen chip (dynamically reflects user's custom shortcut!)
                Rectangle {
                    width: audChipRow.implicitWidth + 10
                    height: 26
                    radius: 7
                    anchors.verticalCenter: parent.verticalCenter
                    color: audChipH.hovered ? theme.surfaceRaised : "transparent"
                    HoverHandler { id: audChipH }
                    Row {
                        id: audChipRow
                        anchors.centerIn: parent
                        spacing: 5
                        Kbd { visible: win.width >= 540; keys: (keyRouter.shortcutEntries.length >= 0) ? keyRouter.keysFor("toggleAudio") : ["P"]; compact: true; anchors.verticalCenter: parent.verticalCenter }
                        Text { text: qsTr("Listen"); color: theme.uiText; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                    }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: win.toggleAudioAction() }
                }

                // Clickable Save/Bookmark chip (dynamically reflects user's custom shortcut!)
                Rectangle {
                    width: bmChipRow.implicitWidth + 10
                    height: 26
                    radius: 7
                    anchors.verticalCenter: parent.verticalCenter
                    color: bmChipH.hovered ? theme.surfaceRaised : "transparent"
                    HoverHandler { id: bmChipH }
                    Row {
                        id: bmChipRow
                        anchors.centerIn: parent
                        spacing: 5
                        Kbd { visible: win.width >= 540; keys: (keyRouter.shortcutEntries.length >= 0) ? keyRouter.keysFor("toggleBookmark") : ["M"]; compact: true; anchors.verticalCenter: parent.verticalCenter }
                        Text { text: ayahActionPill.latchedSaved ? qsTr("Saved") : qsTr("Save"); color: ayahActionPill.latchedSaved ? theme.accent : theme.uiText; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                    }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: win.toggleBookmarkAction() }
                }
            }
        }

        // On-demand page status pill (ONLY shown when user presses I, never flickers on Ayah deselect!).
        Rectangle {
            id: statusPill
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 12 + win.bottomStackOffset
            width: Math.min(parent.width - 24, statusText.implicitWidth + 28)
            height: 34
            radius: 17
            color: theme.surface
            border.color: theme.surfaceBorder
            border.width: 1
            clip: true
            opacity: (!win.overlayOpen && !win.audioBarShown && !win.quickHudVisible
                      && win.toastText === "" && backend.selectedKey === "" && win.statusVisible) ? 0.95 : 0
            visible: opacity > 0
            z: 88
            Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
            Behavior on anchors.bottomMargin { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

            Text {
                id: statusText
                anchors.centerIn: parent
                text: !statusPill.visible ? ""
                      : ((translator.arabic && backend.surahArabic ? backend.surahArabic : backend.surahName)
                         + " · " + qsTr("Juz %1").arg(backend.juz)
                         + " · " + qsTr("Page %1 of %2").arg(backend.pageLabel).arg(backend.totalPages)
                         + " · " + Math.round(backend.progress * 100) + "%")
                color: theme.uiText
                font.pixelSize: 12
            }
        }

        // Whisper-quiet toast pill (centers on the open Mushaf half when Tafsir is open).
        Rectangle {
            id: toast
            readonly property int zoneCenterX: tafsirPanel.open && tafsirPanel.isWideSpread
                ? (tafsirPanel.dockRight ? Math.round(parent.width * 0.25) : Math.round(parent.width * 0.75))
                : (tafsirPanel.open && tafsirPanel.isSingleSplit
                   ? Math.round(tafsirPanel.panelWidth + 16 + (parent.width - tafsirPanel.panelWidth - 16) * 0.5)
                   : Math.round(parent.width * 0.5))
            x: Math.max(16, Math.min(parent.width - width - 16, Math.round(zoneCenterX - width * 0.5)))
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 16 + win.bottomStackOffset
            width: Math.min(parent.width - 40, toastLabel.implicitWidth + 28)
            height: 32
            radius: 16
            color: theme.surfaceRaised
            border.color: theme.surfaceBorder
            border.width: 1
            opacity: win.toastText !== "" ? 0.96 : 0
            visible: opacity > 0
            z: 140
            Behavior on x { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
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

        // Floating Audio Recitation Dock (Al-Minshawi Murattal Hafs) — single unified bottom bar when playing!
        AudioMiniPlayer {
            id: audioMiniPlayer
            anchors.fill: parent
            shown: win.audioBarShown
            tafsirOpen: tafsirPanel.open
            tafsirWideSpread: tafsirPanel.isWideSpread
            tafsirSingleSplit: tafsirPanel.isSingleSplit
            tafsirDockRight: tafsirPanel.dockRight
            tafsirPanelWidth: tafsirPanel.panelWidth
            verseBookmarked: (backend.bookmarks.length >= 0) && audio.currentKey !== "" && backend.isBookmarked(audio.currentKey)
            onJumpToActiveAyah: {
                win.userFlippedWhilePlaying = false
                if (audio.currentKey !== "")
                    backend.goToVerse(audio.currentKey)
            }
            onTafsirRequested: {
                if (tafsirPanel.open) {
                    tafsirPanel.close()
                } else {
                    if (audio.currentKey !== "")
                        backend.selectVerse(audio.currentKey)
                    win.openTafsir()
                }
            }
            onBookmarkRequested: {
                if (audio.currentKey !== "") {
                    const added = backend.toggleBookmark(audio.currentKey)
                    const ref = (translator.arabic && audio.currentArabicReference !== "")
                                ? audio.currentArabicReference
                                : (audio.currentReference || audio.currentKey)
                    win.showToast(added ? qsTr("Bookmarked %1").arg(ref)
                                        : qsTr("Bookmark removed"))
                }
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

        // Lean, actionable Quick Action HUD (revealed via Ctrl+. or Right-Click).
        QuickHud {
            id: quickHud
            anchors.fill: parent
            open: win.quickHudVisible && !win.fullModalOpen
            pageBookmarked: win.currentIsBookmarked
            tafsirOpen: tafsirPanel.open
            tafsirWideSpread: tafsirPanel.isWideSpread
            tafsirSingleSplit: tafsirPanel.isSingleSplit
            tafsirDockRight: tafsirPanel.dockRight
            tafsirPanelWidth: tafsirPanel.panelWidth
            audioPlaying: audio.playing
            onSearchRequested: win.openSearch("")
            onSurahsRequested: win.openSurahs()
            onBookmarksRequested: win.openBookmarks()
            onBookmarkToggleRequested: win.toggleBookmarkAction()
            onTafsirRequested: { if (tafsirPanel.open) tafsirPanel.close(); else win.openTafsir() }
            onListenRequested: win.toggleAudioAction()
            onSettingsRequested: win.openSettings(0)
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
            onCustomizeRequested: win.openSettings(3)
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
            onOpenLightingStudioRequested: win.openLightingStudio()
        }

        LightingStudio {
            id: lightingStudio
            anchors.fill: parent
            onToastRequested: (msg) => win.showToast(msg)
            onFreezeFlipRequested: (frozen, progress) => {
                if (frozen)
                    mushafBook.previewCurl(progress, 0.72)
                else
                    mushafBook.clearPreviewCurl()
            }
        }

        // Subtle, non-intrusive floating update pill when a newer GitHub Release is detected.
        // Clicking opens About (native window on macOS, Settings -> About on Windows/Linux).
        Rectangle {
            id: updatePill
            visible: updater.bannerVisible && !win.fullModalOpen && !aboutWindow.visible && !win.quickHudVisible
            z: 96
            anchors.bottom: parent.bottom
            anchors.right: parent.right
            anchors.bottomMargin: 16
            anchors.rightMargin: 20
            width: updPillRow.implicitWidth + 18
            height: 32
            radius: 16
            color: theme.surface
            border.color: Qt.alpha(theme.accent, 0.55)
            border.width: 1

            Row {
                id: updPillRow
                anchors.centerIn: parent
                spacing: 8

                Rectangle {
                    width: 7
                    height: 7
                    radius: 4
                    anchors.verticalCenter: parent.verticalCenter
                    color: updater.status === "readyToRestart" ? "#3b9a68" : theme.accent
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: updater.status === "readyToRestart"
                          ? qsTr("Update ready · Relaunch")
                          : qsTr("Update available · v%1").arg(updater.latestVersion)
                    color: theme.uiText
                    font.pixelSize: 12
                    font.bold: true
                }

                Rectangle {
                    width: 18
                    height: 18
                    radius: 9
                    anchors.verticalCenter: parent.verticalCenter
                    color: dismissPillH.hovered ? theme.surfaceRaised : "transparent"
                    HoverHandler { id: dismissPillH }

                    UiIcon {
                        anchors.centerIn: parent
                        name: "close"
                        size: 9
                        color: theme.uiMuted
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: (mouse) => {
                            mouse.accepted = true
                            updater.dismissBanner()
                        }
                    }
                }
            }

            MouseArea {
                anchors.fill: parent
                anchors.rightMargin: 26
                cursorShape: Qt.PointingHandCursor
                onClicked: win.openAbout()
            }
        }

        // Native popup About window (used by macOS menu bar "About Lucid Quran")
        AboutWindow {
            id: aboutWindow
            hostWindow: win
        }

        Connections {
            target: updater
            function onToastRequested(message) {
                win.showToast(message)
            }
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
