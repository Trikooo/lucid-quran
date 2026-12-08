import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Keyboard-driven scholarly Tafsir reader panel.
// Layout strategy (researched & user-approved):
// - Two-page spread (>= 1000px): docks cleanly as an opposite-page book leaf over the
//   inactive facing page, keeping the highlighted Ayah 100% full-size & untouched beside it!
// - Single-page mode (>= 1020px): docks on the left while the Mushaf shifts smoothly right.
// - Narrow windows (< 1000px): centered reading sheet with the quoted Ayah pinned in header.
Item {
    id: root
    visible: opacity > 0
    enabled: open
    opacity: open ? 1 : 0
    z: 105

    property bool open: false

    readonly property bool isWideSpread: !backend.singlePage && width >= 1000
    readonly property bool isSingleSplit: backend.singlePage && width >= 1020
    readonly property int bookOuterWidth: Math.round(Math.min(width, height * 1.64))
    readonly property int bookLeftX: Math.round((width - bookOuterWidth) * 0.5)
    readonly property int activePageNum: (backend.selectedVerse && backend.selectedVerse.page)
                                         ? backend.selectedVerse.page : backend.page
    readonly property bool dockRight: isWideSpread && (activePageNum % 2 === 0)
    readonly property int panelWidth: isWideSpread ? Math.max(320, Math.round(bookOuterWidth * 0.5) - 24)
                                    : (isSingleSplit ? Math.min(540, Math.round(width * 0.44))
                                                     : Math.min(width - 24, 640))
    readonly property int panelX: isWideSpread
                                  ? (dockRight ? (Math.round(width * 0.5) + 8) : (bookLeftX + 16))
                                  : (isSingleSplit ? 16 : Math.round((width - panelWidth) * 0.5))

    signal closed()
    signal toastRequested(string message)
    signal listenRequested()
    signal prevAyahRequested()
    signal nextAyahRequested()

    Behavior on opacity { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }

    function show() {
        open = true
        syncToSelection()
    }

    function close() {
        if (!open)
            return
        open = false
        closed()
    }

    function syncToSelection() {
        if (!open)
            return
        if (backend.selectedKey !== "")
            tafsir.loadForVerse(backend.selectedKey)
    }

    function scrollLines(lines) {
        const maxY = Math.max(0, bodyFlick.contentHeight - bodyFlick.height)
        if (maxY <= 0)
            return
        const step = lines * (tafsir.fontSize * 2.4)
        const target = Math.max(0, Math.min(maxY, bodyFlick.contentY + step))
        scrollAnim.to = target
        scrollAnim.restart()
    }

    function copyTafsir() {
        const v = backend.selectedVerse
        const ref = v && v.reference ? v.reference : backend.selectedKey
        const txt = v && v.text ? v.text : ""
        if (tafsir.copyCurrent(ref, txt))
            toastRequested(qsTr("Copied Tafsir for %1").arg(ref))
    }

    // Keep Tafsir synced whenever the user steps Ayahs while open,
    // and close Tafsir cleanly whenever the verse selection is cleared!
    Connections {
        target: backend
        function onSelectionChanged() {
            if (!root.open)
                return
            if (backend.selectedKey === "") {
                root.close()
            } else {
                tafsir.loadForVerse(backend.selectedKey)
                bodyFlick.contentY = 0
            }
        }
    }

    Connections {
        target: tafsir
        function onEditionChanged() {
            bodyFlick.contentY = 0
            // Keep active Tafsir tab visible in the horizontal strip.
            for (let i = 0; i < tafsir.editions.length; ++i) {
                if (tafsir.editions[i].slug === tafsir.activeSlug) {
                    editionList.positionViewAtIndex(i, ListView.Contain)
                    break
                }
            }
        }
        function onContentChanged() {
            if (!tafsir.loading)
                bodyFlick.contentY = 0
        }
    }

    Connections {
        target: keyRouter
        enabled: root.open
        function onTafsirScroll(lines)       { root.scrollLines(lines) }
        function onTafsirNextAyah()          { root.nextAyahRequested() }
        function onTafsirPrevAyah()          { root.prevAyahRequested() }
        function onTafsirSwitchEdition(d)    { tafsir.cycleEdition(d) }
        function onTafsirSelectEdition(idx)  { tafsir.selectEditionByIndex(idx) }
        function onTafsirZoom(d)             { tafsir.adjustFontSize(d) }
        function onTafsirCopy()              { root.copyTafsir() }
    }

    NumberAnimation {
        id: scrollAnim
        target: bodyFlick
        property: "contentY"
        duration: 120
        easing.type: Easing.OutCubic
    }

    // Narrow-screen subtle scrim ONLY when covering the page; wide spread & single-split stay non-blocking!
    Rectangle {
        anchors.fill: parent
        color: theme.scrim
        opacity: (!root.isWideSpread && !root.isSingleSplit) ? 0.45 : 0
        visible: opacity > 0
        MouseArea {
            anchors.fill: parent
            onClicked: root.close()
        }
    }

    // Scholarly Tafsir Reading Leaf
    Rectangle {
        id: leaf
        x: root.panelX
        y: 12
        width: root.panelWidth
        height: parent.height - 24
        radius: Math.max(8, Math.min(12, theme.panelRadius))
        color: theme.surface
        border.color: theme.surfaceBorder
        border.width: 1
        clip: true

        Behavior on x { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }

        // Swallow clicks inside the Tafsir leaf so they don't pass through to the Mushaf underneath.
        MouseArea {
            anchors.fill: parent
            onClicked: (mouse) => { mouse.accepted = true }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 18
            spacing: 12

            // -------- TOP HEADER BAR --------
            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                // Previous Ayah button
                Rectangle {
                    width: 28; height: 28; radius: 7
                    color: prevHover.hovered ? theme.surfaceRaised : "transparent"
                    border.color: prevHover.hovered ? theme.surfaceBorder : "transparent"
                    border.width: 1
                    HoverHandler { id: prevHover }
                    UiIcon { anchors.centerIn: parent; name: "arrow-left"; size: 13; color: theme.uiText }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.prevAyahRequested() }
                }

                // Next Ayah button
                Rectangle {
                    width: 28; height: 28; radius: 7
                    color: nextHover.hovered ? theme.surfaceRaised : "transparent"
                    border.color: nextHover.hovered ? theme.surfaceBorder : "transparent"
                    border.width: 1
                    HoverHandler { id: nextHover }
                    UiIcon { anchors.centerIn: parent; name: "arrow-right"; size: 13; color: theme.uiText }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.nextAyahRequested() }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 4
                    spacing: 1

                    Text {
                        Layout.fillWidth: true
                        text: (backend.selectedVerse && backend.selectedVerse.reference)
                              ? (translator.arabic && backend.selectedVerse.referenceArabic
                                 ? backend.selectedVerse.referenceArabic
                                 : backend.selectedVerse.reference)
                              : qsTr("Tafsir")
                        color: theme.uiText
                        font.pixelSize: 15
                        font.bold: true
                        horizontalAlignment: Text.AlignLeft
                        elide: Text.ElideRight
                    }

                    Text {
                        Layout.fillWidth: true
                        text: tafsir.activeEdition.fullName + " · " + tafsir.activeEdition.sourceLabel
                        color: theme.uiMuted
                        font.pixelSize: 11
                        horizontalAlignment: Text.AlignLeft
                        elide: Text.ElideRight
                    }
                }

                // Listen button (Al-Minshawi Murattal on active Ayah)
                Rectangle {
                    readonly property bool playingThis: audio.playing && audio.currentKey === backend.selectedKey
                    width: listenRow.implicitWidth + 16
                    height: 28
                    radius: 7
                    color: playingThis ? theme.accent : (listenHover.hovered ? theme.surfaceRaised : "transparent")
                    border.color: playingThis ? theme.accent : theme.surfaceBorder
                    border.width: 1
                    HoverHandler { id: listenHover }

                    Row {
                        id: listenRow
                        anchors.centerIn: parent
                        spacing: 6
                        UiIcon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: parent.parent.playingThis ? "pause" : "play"
                            size: 11
                            color: parent.parent.playingThis ? theme.accentForeground : theme.accent
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: parent.parent.playingThis ? qsTr("Pause") : qsTr("Listen")
                            color: parent.parent.playingThis ? theme.accentForeground : theme.uiText
                            font.pixelSize: 11
                            font.bold: parent.parent.playingThis
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.listenRequested()
                    }
                }

                // Font size A- / A+
                Rectangle {
                    width: 28; height: 28; radius: 7
                    color: zmHover.hovered ? theme.surfaceRaised : "transparent"
                    border.color: zmHover.hovered ? theme.surfaceBorder : "transparent"
                    border.width: 1
                    HoverHandler { id: zmHover }
                    Text { anchors.centerIn: parent; text: "A−"; color: theme.uiMuted; font.pixelSize: 10; font.bold: true }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: tafsir.adjustFontSize(-1) }
                }

                Rectangle {
                    width: 28; height: 28; radius: 7
                    color: zpHover.hovered ? theme.surfaceRaised : "transparent"
                    border.color: zpHover.hovered ? theme.surfaceBorder : "transparent"
                    border.width: 1
                    HoverHandler { id: zpHover }
                    Text { anchors.centerIn: parent; text: "A+"; color: theme.uiMuted; font.pixelSize: 10; font.bold: true }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: tafsir.adjustFontSize(1) }
                }

                // Close button
                Rectangle {
                    width: 28; height: 28; radius: 7
                    color: closeHover.hovered ? theme.surfaceRaised : "transparent"
                    border.color: closeHover.hovered ? theme.surfaceBorder : "transparent"
                    border.width: 1
                    HoverHandler { id: closeHover }
                    UiIcon { anchors.centerIn: parent; name: "close"; size: 12; color: closeHover.hovered ? theme.uiText : theme.uiMuted }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.close() }
                }
            }

            // -------- TAFSIR EDITION SWITCHER STRIP --------
            ListView {
                id: editionList
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                orientation: ListView.Horizontal
                spacing: 6
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: tafsir.editions

                delegate: Rectangle {
                    id: edPill
                    required property var modelData
                    required property int index
                    readonly property bool selected: tafsir.activeSlug === modelData.slug
                    readonly property bool cached: (tafsir.cacheBytes >= 0) && tafsir.isCachedForVerse(modelData.slug, backend.selectedKey)

                    width: edRow.implicitWidth + 18
                    height: 30
                    radius: 7
                    color: selected ? theme.surfaceRaised : (edHover.hovered ? theme.surfaceRaised : "transparent")
                    border.color: selected ? theme.accent : theme.surfaceBorder
                    border.width: selected ? 1.5 : 1

                    HoverHandler { id: edHover }

                    Row {
                        id: edRow
                        anchors.centerIn: parent
                        spacing: 5

                        Rectangle {
                            visible: edPill.cached
                            width: 5
                            height: 5
                            radius: 2.5
                            anchors.verticalCenter: parent.verticalCenter
                            color: theme.accent
                        }

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: edPill.modelData.shortName
                            color: edPill.selected ? theme.uiText : theme.uiMuted
                            font.family: edPill.modelData.rtl ? "Amiri" : "sans-serif"
                            font.pixelSize: edPill.modelData.rtl ? 13 : 11
                            font.bold: edPill.selected
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: tafsir.selectEdition(edPill.modelData.slug)
                    }
                }
            }

            // -------- PINNED HIGHLIGHTED AYAH QUOTE CARD --------
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(136, ayahCol.implicitHeight + 18)
                radius: Math.max(6, Math.min(8, theme.panelRadius - 2))
                color: theme.surfaceRaised
                border.color: theme.surfaceBorder
                border.width: 1
                visible: backend.selectedKey !== ""
                clip: true

                // Subtle vertical antique-gold accent bar on the right (RTL reading edge)
                Rectangle {
                    anchors { right: parent.right; top: parent.top; bottom: parent.bottom; margins: 6 }
                    width: 3
                    radius: 1.5
                    color: theme.accent
                }

                ColumnLayout {
                    id: ayahCol
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 10; rightMargin: 16 }
                    spacing: 4

                    MadinaText {
                        Layout.fillWidth: true
                        text: (backend.selectedVerse && backend.selectedVerse.text) ? backend.selectedVerse.text : ""
                        pixelSize: 21
                        lineHeight: 0.92
                        color: theme.uiText
                        horizontalAlignment: Text.AlignRight
                        wrapMode: Text.Wrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                    }

                    Text {
                        visible: tafsir.verseRangeLabel !== ""
                        Layout.fillWidth: true
                        text: tafsir.verseRangeLabel
                        color: theme.accent
                        font.family: tafsir.activeEdition.rtl ? "Amiri" : "sans-serif"
                        font.pixelSize: 12
                        font.bold: true
                        horizontalAlignment: tafsir.activeEdition.rtl ? Text.AlignRight : Text.AlignLeft
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.surfaceBorder
                opacity: 0.7
            }

            // -------- SCROLLABLE TAFSIR COMMENTARY BODY --------
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                Flickable {
                    id: bodyFlick
                    anchors.fill: parent
                    clip: true
                    contentWidth: width
                    contentHeight: tafsirBodyText.implicitHeight + 24
                    boundsBehavior: Flickable.StopAtBounds
                    visible: !tafsir.loading && tafsir.error === "" && tafsir.rawHtml !== ""
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    Text {
                        id: tafsirBodyText
                        width: bodyFlick.width - 14
                        x: 4
                        y: 4
                        textFormat: Text.RichText
                        wrapMode: Text.Wrap
                        horizontalAlignment: tafsir.activeEdition.rtl ? Text.AlignRight : Text.AlignLeft
                        text: tafsir.rawHtml !== "" ? tafsir.formattedHtml(theme.isDark, theme.paperMode) : ""
                        renderType: Text.NativeRendering
                    }
                }

                // Subtle loading indicator (on-demand download)
                Column {
                    anchors.centerIn: parent
                    spacing: 10
                    visible: tafsir.loading

                    BusyIndicator {
                        anchors.horizontalCenter: parent.horizontalCenter
                        running: tafsir.loading
                        width: 28
                        height: 28
                    }

                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: qsTr("Downloading %1…").arg(tafsir.activeEdition.fullName)
                        color: theme.uiMuted
                        font.pixelSize: 12
                    }
                }

                // Graceful offline / error state with Retry button
                Column {
                    anchors.centerIn: parent
                    width: parent.width - 48
                    spacing: 12
                    visible: !tafsir.loading && tafsir.error !== ""

                    Text {
                        width: parent.width
                        text: tafsir.error
                        color: theme.uiMuted
                        font.pixelSize: 13
                        wrapMode: Text.Wrap
                        horizontalAlignment: Text.AlignHCenter
                    }

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: retryLbl.implicitWidth + 28
                        height: 32
                        radius: 7
                        color: theme.accent

                        Text {
                            id: retryLbl
                            anchors.centerIn: parent
                            text: qsTr("Retry")
                            color: theme.accentForeground
                            font.pixelSize: 12
                            font.bold: true
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: tafsir.retry()
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.surfaceBorder
                opacity: 0.7
            }

            // -------- COMPACT KEYCAP FOOTER --------
            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Row {
                    spacing: 5
                    Kbd { keys: ["J", "K"]; compact: true; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("Scroll"); color: theme.uiMuted; font.pixelSize: 11; anchors.verticalCenter: parent.verticalCenter }
                }

                Row {
                    spacing: 5
                    Kbd { keys: ["←", "→"]; compact: true; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("Ayah"); color: theme.uiMuted; font.pixelSize: 11; anchors.verticalCenter: parent.verticalCenter }
                }

                Row {
                    spacing: 5
                    Kbd { text: "Tab"; compact: true; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("Tafsir"); color: theme.uiMuted; font.pixelSize: 11; anchors.verticalCenter: parent.verticalCenter }
                }

                Row {
                    visible: root.panelWidth >= 460
                    spacing: 5
                    Kbd { keys: (keyRouter.shortcutEntries.length >= 0) ? keyRouter.keysFor("toggleAudio") : ["P"]; compact: true; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("Listen"); color: theme.uiMuted; font.pixelSize: 11; anchors.verticalCenter: parent.verticalCenter }
                }

                Item { Layout.fillWidth: true }

                Kbd { text: "Esc"; compact: true }
            }
        }
    }
}
