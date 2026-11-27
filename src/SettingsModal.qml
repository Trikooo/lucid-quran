import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Clean, unified Settings modal with two focused tabs:
// - General (Appearance, Tajweed, Study & Audio, Interface)
// - Shortcuts (live keycap remapping with instant conflict swap & reset)
Item {
    id: root
    visible: opacity > 0
    enabled: open
    opacity: open ? 1 : 0
    z: 120

    property bool open: false
    property bool quickHudVisible: false
    property bool perfHudVisible: false
    property bool isFullscreen: false
    property int activeTab: 0 // 0 = General, 1 = Shortcuts

    signal closed()
    signal toggleQuickHudRequested()
    signal togglePerfHudRequested()
    signal toggleFullscreenRequested()
    signal openShortcutsRequested()

    Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

    function show(tabIndex) {
        activeTab = (tabIndex === 1) ? 1 : 0
        keyRouter.cancelCapture()
        open = true
    }

    function close() {
        if (!open)
            return
        keyRouter.cancelCapture()
        open = false
        closed()
    }

    component SectionHeading: Text {
        property string label: ""
        text: label
        color: theme.uiMuted
        font.pixelSize: 10
        font.letterSpacing: 1.4
        font.bold: true
        Layout.topMargin: 4
    }

    component ToggleRow: Rectangle {
        id: rowItem
        property string title: ""
        property string subtitle: ""
        property var keys: []
        property bool checked: false
        property bool dimmed: false
        signal toggled()

        Layout.fillWidth: true
        Layout.preferredHeight: 46
        radius: 7
        color: rowHover.hovered ? theme.surfaceRaised : "transparent"
        opacity: dimmed ? 0.62 : 1.0

        HoverHandler { id: rowHover }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                RowLayout {
                    spacing: 8

                    Text {
                        text: rowItem.title
                        color: theme.uiText
                        font.pixelSize: 13
                        font.bold: true
                        Layout.alignment: Qt.AlignVCenter
                    }

                    Kbd {
                        visible: rowItem.keys && rowItem.keys.length > 0
                        keys: rowItem.keys
                        compact: true
                        Layout.alignment: Qt.AlignVCenter
                    }
                }

                Text {
                    visible: rowItem.subtitle !== ""
                    Layout.fillWidth: true
                    text: rowItem.subtitle
                    color: theme.uiMuted
                    font.pixelSize: 11
                    elide: Text.ElideRight
                }
            }

            Rectangle {
                Layout.preferredWidth: 40
                Layout.preferredHeight: 22
                radius: 11
                color: rowItem.checked ? theme.accent : theme.surfaceRaised
                border.color: rowItem.checked ? theme.accent : theme.surfaceBorder
                border.width: 1

                Behavior on color { ColorAnimation { duration: 140 } }

                Rectangle {
                    width: 16
                    height: 16
                    radius: 8
                    anchors.verticalCenter: parent.verticalCenter
                    x: rowItem.checked ? (parent.width - width - 3) : 3
                    color: rowItem.checked ? theme.accentForeground : theme.uiMuted

                    Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                }
            }
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: rowItem.toggled()
        }
    }

    // Scrim
    Rectangle {
        anchors.fill: parent
        color: theme.scrim
        opacity: 0.56

        MouseArea {
            anchors.fill: parent
            onClicked: root.close()
        }
    }

    // Centered Settings Card
    Rectangle {
        id: panel
        anchors.centerIn: parent
        width: Math.min(parent.width - 56, 580)
        height: Math.min(parent.height - 48, 720)
        radius: Math.max(10, Math.min(12, theme.panelRadius))
        color: theme.surface
        border.color: theme.surfaceBorder
        border.width: 1
        scale: root.open ? 1.0 : 0.96
        Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 12

            // Header with General / Shortcuts tabs + Close icon
            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                Text {
                    text: qsTr("Settings")
                    font.pixelSize: 18
                    font.bold: true
                    color: theme.uiText
                }

                // Clean segmented tab switcher
                Rectangle {
                    width: tabRow.implicitWidth + 6
                    height: 30
                    radius: 8
                    color: theme.surfaceRaised
                    border.color: theme.surfaceBorder
                    border.width: 1

                    Row {
                        id: tabRow
                        anchors.centerIn: parent
                        spacing: 3

                        Repeater {
                            model: [qsTr("General"), qsTr("Shortcuts")]

                            delegate: Rectangle {
                                id: tabBtn
                                required property string modelData
                                required property int index
                                readonly property bool selected: root.activeTab === index
                                width: tabLbl.implicitWidth + 18
                                height: 24
                                radius: 6
                                color: selected ? theme.surface : "transparent"
                                border.color: selected ? theme.surfaceBorder : "transparent"
                                border.width: selected ? 1 : 0

                                Text {
                                    id: tabLbl
                                    anchors.centerIn: parent
                                    text: tabBtn.modelData
                                    color: tabBtn.selected ? theme.uiText : theme.uiMuted
                                    font.pixelSize: 12
                                    font.bold: tabBtn.selected
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        keyRouter.cancelCapture()
                                        root.activeTab = tabBtn.index
                                    }
                                }
                            }
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                Rectangle {
                    width: 28
                    height: 28
                    radius: 7
                    color: closeHover.hovered ? theme.surfaceRaised : "transparent"
                    border.color: closeHover.hovered ? theme.surfaceBorder : "transparent"
                    border.width: 1

                    UiIcon {
                        anchors.centerIn: parent
                        name: "close"
                        size: 12
                        color: closeHover.hovered ? theme.uiText : theme.uiMuted
                    }

                    HoverHandler { id: closeHover }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.close()
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.surfaceBorder
            }

            // -------- TAB 0: GENERAL SETTINGS --------
            Flickable {
                visible: root.activeTab === 0
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: width
                contentHeight: bodyCol.implicitHeight + 8
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                ColumnLayout {
                    id: bodyCol
                    width: parent.width - 8
                    spacing: 6

                    SectionHeading { label: qsTr("APPEARANCE") }

                    // Paper Theme Selector
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12

                            Text { text: qsTr("Theme"); color: theme.uiText; font.pixelSize: 13; font.bold: true; Layout.alignment: Qt.AlignVCenter }
                            Item { Layout.fillWidth: true }
                            Kbd { keys: (keyRouter.shortcutEntries.length >= 0) ? keyRouter.keysFor("cycleTheme") : ["T"]; compact: true; Layout.alignment: Qt.AlignVCenter }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            spacing: 8

                            Repeater {
                                model: [
                                    { mode: 0, label: qsTr("Mushaf Paper"), swatch: "#f8f3e6", ring: "#cbb99a" },
                                    { mode: 2, label: qsTr("Warm Sepia"),   swatch: "#efe5cf", ring: "#bfa47b" },
                                    { mode: 1, label: qsTr("Night Ink"),    swatch: "#16181e", ring: "#3b4154" }
                                ]

                                delegate: Rectangle {
                                    id: palBtn
                                    required property var modelData
                                    readonly property bool selected: theme.paperMode === modelData.mode
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 36
                                    radius: 7
                                    color: selected ? theme.surfaceRaised : (palHover.hovered ? theme.surfaceRaised : "transparent")
                                    border.color: selected ? theme.accent : theme.surfaceBorder
                                    border.width: selected ? 1.5 : 1

                                    HoverHandler { id: palHover }

                                    Row {
                                        anchors.centerIn: parent
                                        spacing: 8

                                        Rectangle {
                                            width: 12; height: 12; radius: 6
                                            anchors.verticalCenter: parent.verticalCenter
                                            color: palBtn.modelData.swatch
                                            border.color: palBtn.modelData.ring
                                            border.width: 1
                                        }

                                        Text {
                                            anchors.verticalCenter: parent.verticalCenter
                                            text: palBtn.modelData.label
                                            color: palBtn.selected ? theme.uiText : theme.uiMuted
                                            font.pixelSize: 12
                                            font.bold: palBtn.selected
                                        }
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: theme.paperMode = palBtn.modelData.mode
                                    }
                                }
                            }
                        }
                    }

                    // Page Layout Selector
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 2
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12

                            Text { text: qsTr("Page layout"); color: theme.uiText; font.pixelSize: 13; font.bold: true; Layout.alignment: Qt.AlignVCenter }
                            Item { Layout.fillWidth: true }
                            Kbd { keys: (keyRouter.shortcutEntries.length >= 0) ? keyRouter.keysFor("toggleViewMode") : ["V"]; compact: true; Layout.alignment: Qt.AlignVCenter }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            spacing: 8

                            Repeater {
                                model: [
                                    { single: false, label: qsTr("Two-page spread") },
                                    { single: true,  label: qsTr("Single page") }
                                ]

                                delegate: Rectangle {
                                    id: layBtn
                                    required property var modelData
                                    readonly property bool selected: backend.singlePage === modelData.single
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 34
                                    radius: 7
                                    color: selected ? theme.surfaceRaised : (layHover.hovered ? theme.surfaceRaised : "transparent")
                                    border.color: selected ? theme.accent : theme.surfaceBorder
                                    border.width: selected ? 1.5 : 1

                                    HoverHandler { id: layHover }

                                    Text {
                                        anchors.centerIn: parent
                                        text: layBtn.modelData.label
                                        color: layBtn.selected ? theme.uiText : theme.uiMuted
                                        font.pixelSize: 12
                                        font.bold: layBtn.selected
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.singlePage = layBtn.modelData.single
                                    }
                                }
                            }
                        }
                    }

                    ToggleRow {
                        title: qsTr("Paper texture")
                        subtitle: qsTr("Subtle cotton-rag paper fibers and tooth")
                        checked: backend.paperTexture
                        onToggled: backend.togglePaperTexture()
                    }

                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; Layout.topMargin: 2; color: theme.surfaceBorder; opacity: 0.7 }

                    SectionHeading { label: qsTr("TAJWEED") }

                    ToggleRow {
                        title: qsTr("Tajweed colors")
                        subtitle: qsTr("Color-code Madd, Ghunnah, Qalqalah, and Tafkheem")
                        keys: (keyRouter.shortcutEntries.length >= 0) ? keyRouter.keysFor("toggleTajweed") : ["C"]
                        checked: backend.tajweed
                        onToggled: backend.toggleTajweed()
                    }

                    ToggleRow {
                        title: qsTr("Printed Tajweed legend")
                        subtitle: qsTr("Print rule key on the bottom margin of the pages")
                        keys: (keyRouter.shortcutEntries.length >= 0) ? keyRouter.keysFor("toggleTajweedLegend") : ["R"]
                        checked: backend.tajweedLegend
                        dimmed: !backend.tajweed
                        onToggled: backend.toggleTajweedLegend()
                    }

                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; Layout.topMargin: 2; color: theme.surfaceBorder; opacity: 0.7 }

                    SectionHeading { label: qsTr("STUDY & AUDIO") }

                    // Default Tafsir Edition
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 12
                        Layout.rightMargin: 12
                        Layout.topMargin: 2
                        spacing: 10

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            RowLayout {
                                spacing: 8
                                Text { text: qsTr("Default Tafsir"); color: theme.uiText; font.pixelSize: 13; font.bold: true; Layout.alignment: Qt.AlignVCenter }
                                Kbd { keys: (keyRouter.shortcutEntries.length >= 0) ? keyRouter.keysFor("openTafsir") : ["E"]; compact: true; Layout.alignment: Qt.AlignVCenter }
                            }

                            Text {
                                Layout.fillWidth: true
                                text: tafsir.activeEdition.fullName + " · " + tafsir.activeEdition.author
                                color: theme.uiMuted
                                font.pixelSize: 11
                                horizontalAlignment: Text.AlignLeft
                                elide: Text.ElideRight
                            }
                        }

                        Row {
                            spacing: 4
                            Rectangle {
                                width: 28; height: 28; radius: 7
                                color: ptH.hovered ? theme.surfaceRaised : "transparent"
                                border.color: theme.surfaceBorder; border.width: 1
                                HoverHandler { id: ptH }
                                UiIcon { anchors.centerIn: parent; name: "chevron-left"; size: 12; color: theme.uiText }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: tafsir.cycleEdition(-1) }
                            }
                            Rectangle {
                                width: 28; height: 28; radius: 7
                                color: ntH.hovered ? theme.surfaceRaised : "transparent"
                                border.color: theme.surfaceBorder; border.width: 1
                                HoverHandler { id: ntH }
                                UiIcon { anchors.centerIn: parent; name: "chevron-right"; size: 12; color: theme.uiText }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: tafsir.cycleEdition(1) }
                            }
                        }
                    }

                    // Recitation Playback Mode
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12

                            Text { text: qsTr("Recitation mode · Al-Minshawi (Murattal)"); color: theme.uiText; font.pixelSize: 13; font.bold: true; Layout.alignment: Qt.AlignVCenter }
                            Item { Layout.fillWidth: true }
                            Kbd { keys: (keyRouter.shortcutEntries.length >= 0) ? keyRouter.keysFor("cycleAudioMode") : ["A"]; compact: true; Layout.alignment: Qt.AlignVCenter }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            spacing: 8

                            Repeater {
                                model: [
                                    { mode: 0, label: qsTr("Single Ayah") },
                                    { mode: 1, label: qsTr("Continuous") },
                                    { mode: 2, label: qsTr("Repeat Ayah") }
                                ]

                                delegate: Rectangle {
                                    id: amBtn
                                    required property var modelData
                                    readonly property bool selected: audio.playbackMode === modelData.mode
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 34
                                    radius: 7
                                    color: selected ? theme.surfaceRaised : (amHover.hovered ? theme.surfaceRaised : "transparent")
                                    border.color: selected ? theme.accent : theme.surfaceBorder
                                    border.width: selected ? 1.5 : 1

                                    HoverHandler { id: amHover }

                                    Text {
                                        anchors.centerIn: parent
                                        text: amBtn.modelData.label
                                        color: amBtn.selected ? theme.uiText : theme.uiMuted
                                        font.pixelSize: 12
                                        font.bold: amBtn.selected
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: audio.setPlaybackMode(amBtn.modelData.mode)
                                    }
                                }
                            }
                        }
                    }

                    // Offline On-Demand Cache Management
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 12
                        Layout.rightMargin: 12
                        Layout.topMargin: 4
                        spacing: 10

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Text { text: qsTr("Offline cache"); color: theme.uiText; font.pixelSize: 13; font.bold: true }
                            Text {
                                text: qsTr("Tafsir: %1 · Audio: %2").arg(tafsir.cacheSummary).arg(audio.cacheSummary)
                                color: theme.uiMuted
                                font.pixelSize: 11
                            }
                        }

                        Rectangle {
                            readonly property bool hasCache: (tafsir.cacheBytes + audio.cacheBytes) > 0
                            width: clrLbl.implicitWidth + 18
                            height: 28
                            radius: 7
                            opacity: hasCache ? 1.0 : 0.45
                            color: clrH.hovered && hasCache ? theme.surfaceRaised : "transparent"
                            border.color: theme.surfaceBorder
                            border.width: 1
                            HoverHandler { id: clrH }

                            Text {
                                id: clrLbl
                                anchors.centerIn: parent
                                text: qsTr("Clear cache")
                                color: theme.uiText
                                font.pixelSize: 11
                            }

                            MouseArea {
                                anchors.fill: parent
                                enabled: parent.hasCache
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    tafsir.clearCache()
                                    audio.clearCache()
                                }
                            }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; Layout.topMargin: 2; color: theme.surfaceBorder; opacity: 0.7 }

                    SectionHeading { label: qsTr("INTERFACE") }

                    ToggleRow {
                        title: qsTr("Quick action bar")
                        subtitle: qsTr("Show floating controls along the bottom edge (or right-click)")
                        keys: (keyRouter.shortcutEntries.length >= 0) ? keyRouter.keysFor("toggleQuickHud") : ["Ctrl", "."]
                        checked: root.quickHudVisible
                        onToggled: root.toggleQuickHudRequested()
                    }

                    ToggleRow {
                        title: qsTr("Performance HUD")
                        subtitle: qsTr("Display live FPS and render timing telemetry")
                        keys: (keyRouter.shortcutEntries.length >= 0) ? keyRouter.keysFor("togglePerfHud") : ["F3"]
                        checked: root.perfHudVisible
                        onToggled: root.togglePerfHudRequested()
                    }

                    ToggleRow {
                        title: qsTr("Fullscreen")
                        subtitle: qsTr("Distraction-free fullscreen reading")
                        keys: (keyRouter.shortcutEntries.length >= 0) ? keyRouter.keysFor("toggleFullscreen") : ["F"]
                        checked: root.isFullscreen
                        onToggled: root.toggleFullscreenRequested()
                    }
                }
            }

            // -------- TAB 1: CUSTOMIZABLE KEYBOARD SHORTCUTS --------
            ColumnLayout {
                visible: root.activeTab === 1
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 8

                Text {
                    Layout.fillWidth: true
                    text: keyRouter.capturingAction !== ""
                          ? qsTr("Press any key combination to bind · Esc to cancel · Backspace to reset")
                          : qsTr("Click any shortcut to rebind it. Mouse right-click also toggles the quick action bar.")
                    color: keyRouter.capturingAction !== "" ? theme.accent : theme.uiMuted
                    font.pixelSize: 11
                    font.bold: keyRouter.capturingAction !== ""
                    wrapMode: Text.Wrap
                }

                ListView {
                    id: scList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 4
                    boundsBehavior: Flickable.StopAtBounds
                    model: keyRouter.shortcutEntries
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    delegate: Rectangle {
                        id: scRow
                        required property var modelData
                        required property int index
                        readonly property bool capturing: keyRouter.capturingAction === modelData.id

                        width: scList.width - 8
                        height: 40
                        radius: 7
                        color: capturing ? theme.surfaceRaised
                             : (scHover.hovered ? theme.surfaceRaised : "transparent")
                        border.color: capturing ? theme.accent : "transparent"
                        border.width: capturing ? 1.5 : 0

                        HoverHandler { id: scHover }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 10
                            spacing: 10

                            Text {
                                Layout.fillWidth: true
                                text: scRow.modelData.label
                                color: theme.uiText
                                font.pixelSize: 12
                                font.bold: scRow.capturing
                                elide: Text.ElideRight
                            }

                            // Per-shortcut reset button when customized
                            Rectangle {
                                visible: scRow.modelData.isCustom && !scRow.capturing
                                width: rstLbl.implicitWidth + 12
                                height: 22
                                radius: 5
                                color: rstH.hovered ? theme.surface : "transparent"
                                border.color: theme.surfaceBorder
                                border.width: 1
                                HoverHandler { id: rstH }

                                Text {
                                    id: rstLbl
                                    anchors.centerIn: parent
                                    text: qsTr("Reset")
                                    color: theme.uiMuted
                                    font.pixelSize: 10
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: keyRouter.resetShortcut(scRow.modelData.id)
                                }
                            }

                            // Keycap pill OR live "Press keys…" prompt
                            Rectangle {
                                visible: scRow.capturing
                                width: capTxt.implicitWidth + 16
                                height: 24
                                radius: 6
                                color: theme.accent

                                Text {
                                    id: capTxt
                                    anchors.centerIn: parent
                                    text: qsTr("Press keys…")
                                    color: theme.accentForeground
                                    font.pixelSize: 11
                                    font.bold: true
                                }
                            }

                            Kbd {
                                visible: !scRow.capturing
                                keys: scRow.modelData.keys
                                compact: true
                                Layout.alignment: Qt.AlignVCenter
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            anchors.rightMargin: scRow.modelData.isCustom && !scRow.capturing ? 58 : 0
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (scRow.capturing)
                                    keyRouter.cancelCapture()
                                else
                                    keyRouter.startCapture(scRow.modelData.id)
                            }
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.surfaceBorder
            }

            // Footer
            RowLayout {
                Layout.fillWidth: true

                Rectangle {
                    visible: root.activeTab === 0
                    width: scBtnRow.implicitWidth + 18
                    height: 32
                    radius: 7
                    color: scBtnHover.hovered ? theme.surfaceRaised : "transparent"
                    border.color: theme.surfaceBorder
                    border.width: 1

                    Row {
                        id: scBtnRow
                        anchors.centerIn: parent
                        spacing: 7

                        Kbd { text: "?"; compact: true; anchors.verticalCenter: parent.verticalCenter }
                        Text { text: qsTr("All shortcuts"); color: theme.uiText; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                    }

                    HoverHandler { id: scBtnHover }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.openShortcutsRequested()
                    }
                }

                Rectangle {
                    visible: root.activeTab === 1 && keyRouter.hasCustomShortcuts
                    width: rstAllLbl.implicitWidth + 18
                    height: 32
                    radius: 7
                    color: rstAllH.hovered ? theme.surfaceRaised : "transparent"
                    border.color: theme.surfaceBorder
                    border.width: 1
                    HoverHandler { id: rstAllH }

                    Text {
                        id: rstAllLbl
                        anchors.centerIn: parent
                        text: qsTr("Reset all to defaults")
                        color: theme.uiText
                        font.pixelSize: 12
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: keyRouter.resetAllShortcuts()
                    }
                }

                Item { Layout.fillWidth: true }

                Row {
                    spacing: 6
                    Layout.alignment: Qt.AlignVCenter

                    Kbd { text: "Esc"; compact: true; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("to close"); color: theme.uiMuted; font.pixelSize: 11; anchors.verticalCenter: parent.verticalCenter }
                }
            }
        }
    }
}
