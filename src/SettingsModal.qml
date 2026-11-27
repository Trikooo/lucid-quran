import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Clean sidebar-driven Settings modal (macOS / Linear / Raycast architecture):
// 4 focused categories (Appearance, Reading, Shortcuts, System) with grouped inset cards,
// zero hidden scroll traps on preference panes, peer [English | العربية] language selector,
// and live keycap shortcut remapping.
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
    property int activeTab: 0 // 0=Appearance, 1=Reading, 2=Shortcuts, 3=System

    signal closed()
    signal toggleQuickHudRequested()
    signal togglePerfHudRequested()
    signal toggleFullscreenRequested()
    signal openShortcutsRequested()

    Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

    function show(tabIndex) {
        const idx = (typeof tabIndex === "number" && tabIndex >= 0 && tabIndex <= 3) ? tabIndex : 0
        activeTab = idx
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

    readonly property var navItems: [
        qsTr("Appearance"),
        qsTr("Reading"),
        qsTr("Shortcuts"),
        qsTr("System")
    ]

    // Grouped inset card (Law of Common Region)
    component GroupCard: Rectangle {
        default property alias content: innerCol.data
        Layout.fillWidth: true
        Layout.preferredHeight: innerCol.implicitHeight + 8
        radius: 10
        color: theme.isDark ? Qt.rgba(1, 1, 1, 0.025) : Qt.rgba(0, 0, 0, 0.018)
        border.color: theme.surfaceBorder
        border.width: 1

        ColumnLayout {
            id: innerCol
            anchors {
                left: parent.left
                right: parent.right
                top: parent.top
                topMargin: 4
                bottomMargin: 4
            }
            spacing: 0
        }
    }

    component CardDivider: Rectangle {
        Layout.fillWidth: true
        Layout.leftMargin: 14
        Layout.rightMargin: 14
        Layout.preferredHeight: 1
        color: theme.surfaceBorder
        opacity: 0.65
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
        Layout.preferredHeight: 54
        color: "transparent"
        opacity: dimmed ? 0.58 : 1.0

        Rectangle {
            anchors.fill: parent
            anchors.margins: 3
            radius: 7
            color: rowHover.hovered ? theme.surfaceRaised : "transparent"
        }

        HoverHandler { id: rowHover }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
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
                    horizontalAlignment: Text.AlignLeft
                    elide: Text.ElideRight
                }
            }

            Rectangle {
                LayoutMirroring.enabled: false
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

    // Dim backdrop
    Rectangle {
        anchors.fill: parent
        color: theme.scrim
        opacity: 0.56

        MouseArea {
            anchors.fill: parent
            onClicked: root.close()
        }
    }

    // Main 2-column Settings card
    Rectangle {
        id: card
        anchors.centerIn: parent
        width: Math.min(parent.width - 56, 720)
        height: Math.min(parent.height - 56, 510)
        radius: Math.max(10, Math.min(12, theme.panelRadius))
        color: theme.surface
        border.color: theme.surfaceBorder
        border.width: 1
        clip: true
        scale: root.open ? 1.0 : 0.96
        Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

        RowLayout {
            anchors.fill: parent
            spacing: 0

            // -------- LEFT CATEGORY SIDEBAR --------
            Rectangle {
                Layout.preferredWidth: 172
                Layout.fillHeight: true
                color: theme.surfaceRaised

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 4

                    Text {
                        Layout.fillWidth: true
                        Layout.leftMargin: 8
                        Layout.rightMargin: 8
                        Layout.topMargin: 4
                        Layout.bottomMargin: 10
                        text: qsTr("Settings")
                        color: theme.uiText
                        font.pixelSize: 16
                        font.bold: true
                        horizontalAlignment: Text.AlignLeft
                    }

                    Repeater {
                        model: root.navItems

                        delegate: Rectangle {
                            id: navBtn
                            required property string modelData
                            required property int index
                            readonly property bool selected: root.activeTab === index

                            Layout.fillWidth: true
                            Layout.preferredHeight: 34
                            radius: 7
                            color: selected ? theme.surface
                                 : (navH.hovered ? (theme.isDark ? Qt.rgba(1, 1, 1, 0.05) : Qt.rgba(0, 0, 0, 0.035)) : "transparent")
                            border.color: selected ? theme.surfaceBorder : "transparent"
                            border.width: selected ? 1 : 0

                            HoverHandler { id: navH }

                            // Crisp leading accent indicator on active category
                            Rectangle {
                                visible: navBtn.selected
                                width: 3
                                height: 16
                                radius: 1.5
                                anchors.left: parent.left
                                anchors.leftMargin: 4
                                anchors.verticalCenter: parent.verticalCenter
                                color: theme.accent
                            }

                            Text {
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: 10
                                verticalAlignment: Text.AlignVCenter
                                horizontalAlignment: Text.AlignLeft
                                text: navBtn.modelData
                                color: navBtn.selected ? theme.uiText : theme.uiMuted
                                font.pixelSize: 13
                                font.bold: navBtn.selected
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    keyRouter.cancelCapture()
                                    root.activeTab = navBtn.index
                                }
                            }
                        }
                    }

                    Item { Layout.fillHeight: true }

                    // Quiet bottom Esc hint
                    Row {
                        Layout.leftMargin: 8
                        Layout.bottomMargin: 2
                        spacing: 6
                        Kbd { text: "Esc"; compact: true; anchors.verticalCenter: parent.verticalCenter }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("to close")
                            color: theme.uiMuted
                            font.pixelSize: 11
                        }
                    }
                }
            }

            // Hairline vertical divider between sidebar and content pane
            Rectangle {
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                color: theme.surfaceBorder
            }

            // -------- RIGHT CONTENT PANE --------
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 20
                spacing: 14

                // Pane Header
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Text {
                        text: root.navItems[root.activeTab] || qsTr("Settings")
                        color: theme.uiText
                        font.pixelSize: 16
                        font.bold: true
                        Layout.alignment: Qt.AlignVCenter
                    }

                    Item { Layout.fillWidth: true }

                    // Reset all shortcuts button (only in Shortcuts pane when customized)
                    Rectangle {
                        visible: root.activeTab === 2 && keyRouter.hasCustomShortcuts
                        Layout.preferredWidth: rstAllLbl.implicitWidth + 16
                        Layout.preferredHeight: 28
                        radius: 7
                        color: rstAllH.hovered ? theme.surfaceRaised : "transparent"
                        border.color: theme.surfaceBorder
                        border.width: 1
                        HoverHandler { id: rstAllH }

                        Text {
                            id: rstAllLbl
                            anchors.centerIn: parent
                            text: qsTr("Reset all")
                            color: theme.uiText
                            font.pixelSize: 11
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: keyRouter.resetAllShortcuts()
                        }
                    }

                    // Uniform 28×28 Close button
                    Rectangle {
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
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

                // ============================================================
                // PANE 0: APPEARANCE (Zero scroll — fits cleanly with breathing room)
                // ============================================================
                ColumnLayout {
                    visible: root.activeTab === 0
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 12

                    GroupCard {
                        // Theme picker
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.margins: 14
                            Layout.topMargin: 10
                            Layout.bottomMargin: 12
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: qsTr("Theme"); color: theme.uiText; font.pixelSize: 13; font.bold: true; Layout.alignment: Qt.AlignVCenter }
                                Item { Layout.fillWidth: true }
                                Kbd { keys: (keyRouter.shortcutEntries.length >= 0) ? keyRouter.keysFor("cycleTheme") : ["T"]; compact: true; Layout.alignment: Qt.AlignVCenter }
                            }

                            RowLayout {
                                Layout.fillWidth: true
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
                                        color: selected ? theme.surface : (palH.hovered ? theme.surfaceRaised : "transparent")
                                        border.color: selected ? theme.accent : theme.surfaceBorder
                                        border.width: selected ? 1.5 : 1

                                        HoverHandler { id: palH }

                                        Row {
                                            anchors.centerIn: parent
                                            spacing: 7

                                            Rectangle {
                                                width: 11; height: 11; radius: 5.5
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

                        CardDivider {}

                        // Page layout picker
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.margins: 14
                            Layout.topMargin: 10
                            Layout.bottomMargin: 12
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: qsTr("Page layout"); color: theme.uiText; font.pixelSize: 13; font.bold: true; Layout.alignment: Qt.AlignVCenter }
                                Item { Layout.fillWidth: true }
                                Kbd { keys: (keyRouter.shortcutEntries.length >= 0) ? keyRouter.keysFor("toggleViewMode") : ["V"]; compact: true; Layout.alignment: Qt.AlignVCenter }
                            }

                            RowLayout {
                                Layout.fillWidth: true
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
                                        color: selected ? theme.surface : (layH.hovered ? theme.surfaceRaised : "transparent")
                                        border.color: selected ? theme.accent : theme.surfaceBorder
                                        border.width: selected ? 1.5 : 1

                                        HoverHandler { id: layH }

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

                        CardDivider {}

                        ToggleRow {
                            title: qsTr("Paper texture")
                            subtitle: qsTr("Subtle cotton-rag paper fibers and tooth")
                            checked: backend.paperTexture
                            onToggled: backend.togglePaperTexture()
                        }
                    }

                    // Peer Language Selector Card ([ English | العربية ])
                    GroupCard {
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.margins: 14
                            Layout.topMargin: 10
                            Layout.bottomMargin: 10
                            spacing: 12

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Text {
                                    text: qsTr("Language")
                                    color: theme.uiText
                                    font.pixelSize: 13
                                    font.bold: true
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: qsTr("Menus and reading controls")
                                    color: theme.uiMuted
                                    font.pixelSize: 11
                                    horizontalAlignment: Text.AlignLeft
                                }
                            }

                            // Peer segmented selector: always displays both native names!
                            Rectangle {
                                LayoutMirroring.enabled: false
                                Layout.preferredWidth: 172
                                Layout.preferredHeight: 32
                                radius: 7
                                color: theme.surfaceRaised
                                border.color: theme.surfaceBorder
                                border.width: 1

                                Row {
                                    anchors.fill: parent
                                    anchors.margins: 3
                                    spacing: 2

                                    Repeater {
                                        model: [
                                            { arabic: false, label: "English" },
                                            { arabic: true,  label: "العربية" }
                                        ]

                                        delegate: Rectangle {
                                            id: langSeg
                                            required property var modelData
                                            readonly property bool selected: translator.arabic === modelData.arabic
                                            width: (parent.width - 2) * 0.5
                                            height: parent.height
                                            radius: 5
                                            color: selected ? theme.surface : "transparent"
                                            border.color: selected ? theme.accent : "transparent"
                                            border.width: selected ? 1 : 0

                                            Text {
                                                anchors.centerIn: parent
                                                text: langSeg.modelData.label
                                                color: langSeg.selected ? theme.uiText : theme.uiMuted
                                                font.pixelSize: 12
                                                font.bold: langSeg.selected
                                            }

                                            MouseArea {
                                                anchors.fill: parent
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: translator.setArabic(langSeg.modelData.arabic)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Item { Layout.fillHeight: true }
                }

                // ============================================================
                // PANE 1: READING (Tajweed + Tafsir + Recitation — zero scroll!)
                // ============================================================
                ColumnLayout {
                    visible: root.activeTab === 1
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 12

                    GroupCard {
                        ToggleRow {
                            title: qsTr("Tajweed colors")
                            subtitle: qsTr("Color-code Madd, Ghunnah, Qalqalah, and Tafkheem")
                            keys: (keyRouter.shortcutEntries.length >= 0) ? keyRouter.keysFor("toggleTajweed") : ["C"]
                            checked: backend.tajweed
                            onToggled: backend.toggleTajweed()
                        }

                        CardDivider {}

                        ToggleRow {
                            title: qsTr("Printed Tajweed legend")
                            subtitle: qsTr("Print rule key on the bottom margin of the pages")
                            keys: (keyRouter.shortcutEntries.length >= 0) ? keyRouter.keysFor("toggleTajweedLegend") : ["R"]
                            checked: backend.tajweedLegend
                            dimmed: !backend.tajweed
                            onToggled: backend.toggleTajweedLegend()
                        }
                    }

                    GroupCard {
                        // Default Tafsir edition
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.margins: 14
                            Layout.topMargin: 10
                            Layout.bottomMargin: 10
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
                                LayoutMirroring.enabled: false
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

                        CardDivider {}

                        // Recitation playback mode
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.margins: 14
                            Layout.topMargin: 10
                            Layout.bottomMargin: 12
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: qsTr("Recitation mode · Al-Minshawi (Murattal)"); color: theme.uiText; font.pixelSize: 13; font.bold: true; Layout.alignment: Qt.AlignVCenter }
                                Item { Layout.fillWidth: true }
                                Kbd { keys: (keyRouter.shortcutEntries.length >= 0) ? keyRouter.keysFor("cycleAudioMode") : ["A"]; compact: true; Layout.alignment: Qt.AlignVCenter }
                            }

                            RowLayout {
                                Layout.fillWidth: true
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
                                        color: selected ? theme.surface : (amH.hovered ? theme.surfaceRaised : "transparent")
                                        border.color: selected ? theme.accent : theme.surfaceBorder
                                        border.width: selected ? 1.5 : 1

                                        HoverHandler { id: amH }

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
                    }

                    Item { Layout.fillHeight: true }
                }

                // ============================================================
                // PANE 2: SHORTCUTS (Live click-to-rebind table)
                // ============================================================
                ColumnLayout {
                    visible: root.activeTab === 2
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 10

                    Text {
                        Layout.fillWidth: true
                        text: keyRouter.capturingAction !== ""
                              ? qsTr("Press any key combination to bind · Esc to cancel · Backspace to reset")
                              : qsTr("Click any shortcut to rebind · Right-click toggles quick bar · Click empty space deselects")
                        color: keyRouter.capturingAction !== "" ? theme.accent : theme.uiMuted
                        font.pixelSize: 11
                        horizontalAlignment: Text.AlignLeft
                        wrapMode: Text.Wrap
                    }

                    ListView {
                        id: scList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 3
                        boundsBehavior: Flickable.StopAtBounds
                        model: keyRouter.shortcutEntries
                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                        delegate: Rectangle {
                            id: scRow
                            required property var modelData
                            required property int index
                            readonly property bool capturing: keyRouter.capturingAction === modelData.id

                            x: translator.isRtl ? 8 : 0
                            width: scList.width - 8
                            height: 38
                            radius: 7
                            color: capturing ? theme.surfaceRaised
                                 : (scHover.hovered ? theme.surfaceRaised : "transparent")
                            border.color: capturing ? theme.accent : "transparent"
                            border.width: capturing ? 1.5 : 0

                            HoverHandler { id: scHover }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 10

                                Text {
                                    Layout.fillWidth: true
                                    text: scRow.modelData.label
                                    color: theme.uiText
                                    font.pixelSize: 12
                                    font.bold: scRow.capturing
                                    horizontalAlignment: Text.AlignLeft
                                    elide: Text.ElideRight
                                }

                                Rectangle {
                                    visible: scRow.modelData.isCustom && !scRow.capturing
                                    Layout.preferredWidth: rstLbl.implicitWidth + 12
                                    Layout.preferredHeight: 22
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

                                Rectangle {
                                    visible: scRow.capturing
                                    Layout.preferredWidth: capTxt.implicitWidth + 16
                                    Layout.preferredHeight: 24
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

                // ============================================================
                // PANE 3: SYSTEM (Interface + Offline Storage — zero scroll!)
                // ============================================================
                ColumnLayout {
                    visible: root.activeTab === 3
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 12

                    GroupCard {
                        ToggleRow {
                            title: qsTr("Quick action bar")
                            subtitle: qsTr("Show floating controls along the bottom edge (or right-click)")
                            keys: (keyRouter.shortcutEntries.length >= 0) ? keyRouter.keysFor("toggleQuickHud") : ["Ctrl", "."]
                            checked: root.quickHudVisible
                            onToggled: root.toggleQuickHudRequested()
                        }

                        CardDivider {}

                        ToggleRow {
                            title: qsTr("Fullscreen")
                            subtitle: qsTr("Distraction-free fullscreen reading")
                            keys: (keyRouter.shortcutEntries.length >= 0) ? keyRouter.keysFor("toggleFullscreen") : ["F"]
                            checked: root.isFullscreen
                            onToggled: root.toggleFullscreenRequested()
                        }

                        CardDivider {}

                        ToggleRow {
                            title: qsTr("Performance HUD")
                            subtitle: qsTr("Display live FPS and render timing telemetry")
                            keys: (keyRouter.shortcutEntries.length >= 0) ? keyRouter.keysFor("togglePerfHud") : ["F3"]
                            checked: root.perfHudVisible
                            onToggled: root.togglePerfHudRequested()
                        }
                    }

                    GroupCard {
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.margins: 14
                            Layout.topMargin: 10
                            Layout.bottomMargin: 10
                            spacing: 12

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Text { text: qsTr("Offline cache"); color: theme.uiText; font.pixelSize: 13; font.bold: true }
                                Text {
                                    Layout.fillWidth: true
                                    text: qsTr("Tafsir: %1 · Audio: %2").arg(tafsir.cacheSummary).arg(audio.cacheSummary)
                                    color: theme.uiMuted
                                    font.pixelSize: 11
                                    horizontalAlignment: Text.AlignLeft
                                }
                            }

                            Rectangle {
                                readonly property bool hasCache: (tafsir.cacheBytes + audio.cacheBytes) > 0
                                Layout.preferredWidth: clrLbl.implicitWidth + 18
                                Layout.preferredHeight: 28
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
                    }

                    Item { Layout.fillHeight: true }
                }
            }
        }
    }
}
