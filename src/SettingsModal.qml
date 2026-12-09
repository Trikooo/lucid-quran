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
    property int activeTab: 0 // 0=Appearance, 1=Reading, 2=Offline, 3=Shortcuts, 4=System, 5=About

    signal closed()
    signal toggleQuickHudRequested()
    signal togglePerfHudRequested()
    signal toggleFullscreenRequested()
    signal openShortcutsRequested()
    signal openLightingStudioRequested()

    Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

    function show(tabIndex) {
        const idx = (typeof tabIndex === "number" && tabIndex >= 0 && tabIndex <= 5) ? tabIndex : 0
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
        qsTr("Offline"),
        qsTr("Shortcuts"),
        qsTr("System"),
        qsTr("About")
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
        width: Math.min(parent.width - 24, 720)
        height: Math.min(parent.height - 24, 596)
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
                Layout.preferredWidth: card.width < 600 ? 128 : 172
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
                                anchors.rightMargin: (navBtn.index === 5 && updater.updateAvailable) ? 24 : 10
                                verticalAlignment: Text.AlignVCenter
                                horizontalAlignment: Text.AlignLeft
                                text: navBtn.modelData
                                color: navBtn.selected ? theme.uiText : theme.uiMuted
                                font.pixelSize: 13
                                font.bold: navBtn.selected
                            }

                            // Subtle notification dot on About when an update is available
                            Rectangle {
                                visible: navBtn.index === 5 && updater.updateAvailable
                                width: 7
                                height: 7
                                radius: 4
                                anchors.right: parent.right
                                anchors.rightMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                color: theme.accent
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

                    // Clear all offline data button (only in Offline pane when cache > 0)
                    Rectangle {
                        visible: root.activeTab === 2 && (tafsir.cacheBytes + audio.cacheBytes) > 0 && !tafsir.bulkDownloading && !audio.bulkDownloading
                        Layout.preferredWidth: clrAllLbl.implicitWidth + 16
                        Layout.preferredHeight: 28
                        radius: 7
                        color: clrAllH.hovered ? theme.surfaceRaised : "transparent"
                        border.color: theme.surfaceBorder
                        border.width: 1
                        HoverHandler { id: clrAllH }

                        Text {
                            id: clrAllLbl
                            anchors.centerIn: parent
                            text: qsTr("Clear all")
                            color: theme.uiText
                            font.pixelSize: 11
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                tafsir.clearCache()
                                audio.clearCache()
                            }
                        }
                    }

                    // Reset all shortcuts button (only in Shortcuts pane when customized)
                    Rectangle {
                        visible: root.activeTab === 3 && keyRouter.hasCustomShortcuts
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
                // PANE 0: APPEARANCE
                // ============================================================
                Flickable {
                    visible: root.activeTab === 0
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: width
                    contentHeight: appearanceCol.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    ColumnLayout {
                        id: appearanceCol
                        width: parent.width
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
                                        readonly property bool selected: backend.userSinglePage === modelData.single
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

                            Text {
                                visible: backend.compactViewport && !backend.userSinglePage
                                Layout.fillWidth: true
                                text: qsTr("Window is narrow — showing single page automatically.")
                                color: theme.uiMuted
                                font.pixelSize: 11
                                wrapMode: Text.Wrap
                            }
                        }

                        CardDivider {}

                        // Paper grain intensity slider (0%–100%, default 65%)
                        ColumnLayout {
                            id: grainRow
                            Layout.fillWidth: true
                            Layout.margins: 14
                            Layout.topMargin: 10
                            Layout.bottomMargin: 12
                            spacing: 6

                            property real liveVal: backend.paperTextureIntensity
                            Connections {
                                target: backend
                                function onPaperTextureChanged() {
                                    if (!grainDrag.pressed)
                                        grainRow.liveVal = backend.paperTextureIntensity
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Text {
                                        text: qsTr("Paper texture")
                                        color: theme.uiText
                                        font.pixelSize: 13
                                        font.bold: true
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: qsTr("Cotton-rag paper fiber depth and relief")
                                        color: theme.uiMuted
                                        font.pixelSize: 11
                                        horizontalAlignment: Text.AlignLeft
                                        elide: Text.ElideRight
                                    }
                                }

                                Rectangle {
                                    Layout.preferredWidth: grainPctLbl.implicitWidth + 14
                                    Layout.preferredHeight: 22
                                    radius: 6
                                    color: theme.surfaceRaised
                                    border.color: theme.surfaceBorder
                                    border.width: 1

                                    Text {
                                        id: grainPctLbl
                                        anchors.centerIn: parent
                                        text: grainRow.liveVal <= 0.005 ? qsTr("Off") : Math.round(grainRow.liveVal * 100) + "%"
                                        color: grainRow.liveVal <= 0.005 ? theme.uiMuted : theme.uiText
                                        font.pixelSize: 11
                                        font.bold: true
                                    }
                                }
                            }

                            Item {
                                id: grainTrackBox
                                LayoutMirroring.enabled: false
                                Layout.fillWidth: true
                                Layout.preferredHeight: 24

                                readonly property real padX: 8
                                readonly property real usableW: Math.max(1, width - padX * 2)
                                readonly property real norm: Math.max(0, Math.min(1, grainRow.liveVal))

                                Rectangle {
                                    x: grainTrackBox.padX
                                    y: (parent.height - height) * 0.5
                                    width: grainTrackBox.usableW
                                    height: 5
                                    radius: 2.5
                                    color: theme.surfaceRaised
                                    border.color: theme.surfaceBorder
                                    border.width: 1

                                    Rectangle {
                                        width: parent.width * grainTrackBox.norm
                                        height: parent.height
                                        radius: parent.radius
                                        color: theme.accent
                                    }
                                }

                                Rectangle {
                                    x: grainTrackBox.padX + grainTrackBox.usableW * grainTrackBox.norm - width * 0.5
                                    y: (parent.height - height) * 0.5
                                    width: grainDrag.pressed ? 17 : 15
                                    height: width
                                    radius: width * 0.5
                                    color: theme.surface
                                    border.color: theme.accent
                                    border.width: 2

                                    Behavior on width { NumberAnimation { duration: 90 } }
                                }

                                MouseArea {
                                    id: grainDrag
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    property real lastCommitted: backend.paperTextureIntensity

                                    function valueForX(mx) {
                                        const raw = (mx - grainTrackBox.padX) / grainTrackBox.usableW
                                        const clamped = Math.max(0, Math.min(1, raw))
                                        return Math.round(clamped * 20) / 20 // clean 5% steps
                                    }

                                    onPressed: (mouse) => {
                                        const v = valueForX(mouse.x)
                                        grainRow.liveVal = v
                                        lastCommitted = v
                                        backend.paperTextureIntensity = v
                                    }
                                    onPositionChanged: (mouse) => {
                                        if (!pressed)
                                            return
                                        const v = valueForX(mouse.x)
                                        grainRow.liveVal = v
                                        if (Math.abs(v - lastCommitted) >= 0.049) {
                                            lastCommitted = v
                                            backend.paperTextureIntensity = v
                                        }
                                    }
                                    onReleased: {
                                        backend.paperTextureIntensity = grainRow.liveVal
                                    }
                                }
                            }
                        }
                    }

                    // Lighting Card (3D Directional Light + Chiaroscuro Sunlight Shaft)
                    GroupCard {
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.margins: 14
                            Layout.topMargin: 10
                            Layout.bottomMargin: 12
                            spacing: 8

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Text {
                                    text: qsTr("Light direction")
                                    color: theme.uiText
                                    font.pixelSize: 13
                                    font.bold: true
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: qsTr("Asymmetric 3D illumination across the spine, pages, and grain")
                                    color: theme.uiMuted
                                    font.pixelSize: 11
                                    horizontalAlignment: Text.AlignLeft
                                    elide: Text.ElideRight
                                }
                            }

                            RowLayout {
                                LayoutMirroring.enabled: false
                                Layout.fillWidth: true
                                spacing: 6

                                Repeater {
                                    model: [
                                        { dir: 1, label: qsTr("Left") },
                                        { dir: 0, label: qsTr("Top-Left") },
                                        { dir: 2, label: qsTr("Top") },
                                        { dir: 4, label: qsTr("Top-Right") },
                                        { dir: 3, label: qsTr("Right") }
                                    ]

                                    delegate: Rectangle {
                                        id: dirBtn
                                        required property var modelData
                                        readonly property bool selected: backend.lightDirection === modelData.dir
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 32
                                        radius: 7
                                        color: selected ? theme.surface : (dirH.hovered ? theme.surfaceRaised : "transparent")
                                        border.color: selected ? theme.accent : theme.surfaceBorder
                                        border.width: selected ? 1.5 : 1

                                        HoverHandler { id: dirH }

                                        Text {
                                            anchors.centerIn: parent
                                            text: dirBtn.modelData.label
                                            color: dirBtn.selected ? theme.uiText : theme.uiMuted
                                            font.pixelSize: 11
                                            font.bold: dirBtn.selected
                                        }

                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: backend.lightDirection = dirBtn.modelData.dir
                                        }
                                    }
                                }
                            }
                        }

                        CardDivider {}

                        ToggleRow {
                            title: qsTr("Chiaroscuro sunlight")
                            subtitle: qsTr("Dramatic diagonal window light beam across the open book")
                            checked: backend.chiaroscuro
                            onToggled: backend.toggleChiaroscuro()
                        }

                        CardDivider {}

                        // Open floating 360° Lighting Studio tuner
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 50
                            color: "transparent"

                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: 3
                                radius: 7
                                color: studioRowH.hovered ? theme.surfaceRaised : "transparent"
                            }

                            HoverHandler { id: studioRowH }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: 14
                                spacing: 10

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    RowLayout {
                                        spacing: 8
                                        Text {
                                            text: qsTr("Lighting Studio")
                                            color: theme.uiText
                                            font.pixelSize: 13
                                            font.bold: true
                                        }
                                        Kbd { keys: ["F4"]; compact: true }
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: qsTr("360° light dome, temperature, shadow softness, beam & flip tuner")
                                        color: theme.uiMuted
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                    }
                                }

                                Rectangle {
                                    Layout.preferredWidth: openStuLbl.implicitWidth + 18
                                    Layout.preferredHeight: 28
                                    radius: 7
                                    color: studioRowH.hovered ? theme.accent : theme.surface
                                    border.color: studioRowH.hovered ? theme.accent : theme.surfaceBorder
                                    border.width: 1

                                    Text {
                                        id: openStuLbl
                                        anchors.centerIn: parent
                                        text: qsTr("Open Studio")
                                        color: studioRowH.hovered ? theme.accentForeground : theme.uiText
                                        font.pixelSize: 12
                                        font.bold: true
                                    }
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    root.close()
                                    root.openLightingStudioRequested()
                                }
                            }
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

                    Item { Layout.preferredHeight: 4 }
                    }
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
                // PANE 2: OFFLINE (Recitation + Tafasir downloads with sizes, progress, speed & ETA)
                // ============================================================
                ColumnLayout {
                    visible: root.activeTab === 2
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 12

                    // Card 1: Full-Quran Al-Minshawi Recitation Offline Download
                    GroupCard {
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.margins: 14
                            Layout.topMargin: 10
                            Layout.bottomMargin: 10
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    RowLayout {
                                        spacing: 8
                                        Text {
                                            text: qsTr("Al-Minshawi · Murattal")
                                            color: theme.uiText
                                            font.pixelSize: 13
                                            font.bold: true
                                            Layout.alignment: Qt.AlignVCenter
                                        }
                                        Rectangle {
                                            visible: audio.offlineComplete
                                            Layout.preferredWidth: offBadgeTxt.implicitWidth + 10
                                            Layout.preferredHeight: 18
                                            radius: 9
                                            color: theme.accent
                                            Text {
                                                id: offBadgeTxt
                                                anchors.centerIn: parent
                                                text: qsTr("Offline")
                                                color: theme.accentForeground
                                                font.pixelSize: 10
                                                font.bold: true
                                            }
                                        }
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: audio.bulkDownloading
                                              ? qsTr("Downloading full Quran · 6,236 ayahs")
                                              : (audio.offlineComplete
                                                 ? qsTr("All 6,236 ayahs stored locally · %1").arg(audio.cacheSummary)
                                                 : (audio.cachedAyahCount > 0
                                                    ? qsTr("%1 / 6,236 ayahs cached (%2) · %3 remaining").arg(audio.cachedAyahCount).arg(audio.cacheSummary).arg(audio.estimatedOfflineSize)
                                                    : qsTr("Full Quran (6,236 ayahs) · %1").arg(audio.estimatedOfflineSize)))
                                        color: theme.uiMuted
                                        font.pixelSize: 11
                                        horizontalAlignment: Text.AlignLeft
                                        elide: Text.ElideRight
                                    }
                                }

                                // Delete cached audio button
                                Rectangle {
                                    visible: audio.cacheBytes > 0 && !audio.bulkDownloading
                                    Layout.preferredWidth: 28
                                    Layout.preferredHeight: 28
                                    radius: 7
                                    color: delAudH.hovered ? theme.surfaceRaised : "transparent"
                                    border.color: delAudH.hovered ? theme.surfaceBorder : "transparent"
                                    border.width: 1
                                    HoverHandler { id: delAudH }
                                    UiIcon { anchors.centerIn: parent; name: "close"; size: 12; color: delAudH.hovered ? theme.uiText : theme.uiMuted }
                                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: audio.clearCache() }
                                }

                                // Primary Download / Resume / Cancel button
                                Rectangle {
                                    visible: !audio.offlineComplete || audio.bulkDownloading
                                    Layout.preferredWidth: audActLbl.implicitWidth + 20
                                    Layout.preferredHeight: 28
                                    radius: 7
                                    color: audio.bulkDownloading
                                           ? (audActH.hovered ? theme.surfaceRaised : "transparent")
                                           : theme.accent
                                    border.color: audio.bulkDownloading ? theme.surfaceBorder : theme.accent
                                    border.width: 1
                                    HoverHandler { id: audActH }

                                    Text {
                                        id: audActLbl
                                        anchors.centerIn: parent
                                        text: audio.bulkDownloading
                                              ? qsTr("Cancel")
                                              : (audio.cachedAyahCount > 0 ? qsTr("Resume") : qsTr("Download"))
                                        color: audio.bulkDownloading ? theme.uiText : theme.accentForeground
                                        font.pixelSize: 11
                                        font.bold: !audio.bulkDownloading
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            if (audio.bulkDownloading)
                                                audio.cancelOfflineDownload()
                                            else
                                                audio.downloadAllOffline()
                                        }
                                    }
                                }
                            }

                            // Live Audio Download Progress + Speed + ETA bar
                            ColumnLayout {
                                visible: audio.bulkDownloading || audio.bulkError !== ""
                                Layout.fillWidth: true
                                spacing: 5

                                Item {
                                    LayoutMirroring.enabled: false
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 5

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: 2.5
                                        color: theme.surfaceBorder
                                        opacity: 0.65
                                    }

                                    Rectangle {
                                        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                                        width: Math.max(0, Math.min(parent.width, parent.width * audio.bulkProgress))
                                        radius: 2.5
                                        color: theme.accent
                                        Behavior on width { NumberAnimation { duration: 140 } }
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Text {
                                        Layout.fillWidth: true
                                        text: audio.bulkError !== ""
                                              ? audio.bulkError
                                              : (Math.round(audio.bulkProgress * 100) + "% · " + audio.bulkDone + " / " + audio.bulkTotal)
                                        color: audio.bulkError !== "" ? "#c44536" : theme.uiMuted
                                        font.family: audio.bulkError !== "" ? "" : "monospace"
                                        font.pixelSize: 11
                                        horizontalAlignment: Text.AlignLeft
                                        elide: Text.ElideRight
                                    }

                                    Text {
                                        visible: audio.bulkDownloading
                                        text: audio.bulkEtaLabel !== ""
                                              ? (audio.bulkSpeedLabel + " · " + audio.bulkEtaLabel)
                                              : audio.bulkSpeedLabel
                                        color: theme.accent
                                        font.family: "monospace"
                                        font.pixelSize: 11
                                        font.bold: true
                                    }
                                }
                            }
                        }
                    }

                    // Card 2: Official Tafasir Offline Downloads (10 Editions)
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: 10
                        color: theme.isDark ? Qt.rgba(1, 1, 1, 0.025) : Qt.rgba(0, 0, 0, 0.018)
                        border.color: theme.surfaceBorder
                        border.width: 1
                        clip: true

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.leftMargin: 4
                                Layout.rightMargin: 4

                                Text {
                                    text: qsTr("Tafasir")
                                    color: theme.uiText
                                    font.pixelSize: 12
                                    font.bold: true
                                }

                                Item { Layout.fillWidth: true }

                                Text {
                                    text: tafsir.cacheSummary
                                    color: theme.uiMuted
                                    font.family: "monospace"
                                    font.pixelSize: 11
                                }
                            }

                            ListView {
                                id: tafOffList
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                spacing: 4
                                boundsBehavior: Flickable.StopAtBounds
                                model: tafsir.offlineEditions
                                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                                delegate: Rectangle {
                                    id: tRow
                                    required property var modelData
                                    readonly property bool downloadingThis: tafsir.bulkDownloading && tafsir.bulkSlug === modelData.slug
                                    readonly property bool isOffline: modelData.isOffline && !downloadingThis
                                    readonly property bool isPartial: modelData.isPartial && !downloadingThis

                                    x: translator.isRtl ? 8 : 0
                                    width: tafOffList.width - 8
                                    height: downloadingThis ? 76 : 48
                                    radius: 7
                                    color: downloadingThis ? theme.surfaceRaised
                                         : (tRowH.hovered ? theme.surfaceRaised : "transparent")
                                    border.color: downloadingThis ? theme.accent : "transparent"
                                    border.width: downloadingThis ? 1 : 0

                                    HoverHandler { id: tRowH }

                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        anchors.topMargin: 6
                                        anchors.bottomMargin: 6
                                        spacing: 6

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 8

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 1

                                                RowLayout {
                                                    spacing: 6
                                                    Text {
                                                        text: tRow.modelData.fullName
                                                        color: theme.uiText
                                                        font.pixelSize: 12
                                                        font.bold: true
                                                        horizontalAlignment: Text.AlignLeft
                                                        elide: Text.ElideRight
                                                        Layout.maximumWidth: 260
                                                    }
                                                    Rectangle {
                                                        visible: tRow.isOffline
                                                        Layout.preferredWidth: tOffLbl.implicitWidth + 8
                                                        Layout.preferredHeight: 16
                                                        radius: 8
                                                        color: theme.accent
                                                        Text {
                                                            id: tOffLbl
                                                            anchors.centerIn: parent
                                                            text: qsTr("Offline")
                                                            color: theme.accentForeground
                                                            font.pixelSize: 9
                                                            font.bold: true
                                                        }
                                                    }
                                                }

                                                Text {
                                                    Layout.fillWidth: true
                                                    text: tRow.isOffline
                                                          ? (tRow.modelData.cachedLabel + " · " + tRow.modelData.sourceLabel)
                                                          : (tRow.isPartial
                                                             ? (tRow.modelData.cachedSurahs + "/114 · " + tRow.modelData.cachedLabel + " (" + tRow.modelData.remainingLabel + " " + qsTr("left") + ")")
                                                             : (tRow.modelData.estimatedLabel + " · " + tRow.modelData.sourceLabel))
                                                    color: theme.uiMuted
                                                    font.pixelSize: 10
                                                    horizontalAlignment: Text.AlignLeft
                                                    elide: Text.ElideRight
                                                }
                                            }

                                            // Per-edition delete cache button
                                            Rectangle {
                                                visible: tRow.modelData.cachedBytes > 0 && !tRow.downloadingThis
                                                Layout.preferredWidth: 26
                                                Layout.preferredHeight: 26
                                                radius: 6
                                                color: tDelH.hovered ? theme.surface : "transparent"
                                                border.color: tDelH.hovered ? theme.surfaceBorder : "transparent"
                                                border.width: 1
                                                HoverHandler { id: tDelH }
                                                UiIcon { anchors.centerIn: parent; name: "close"; size: 11; color: tDelH.hovered ? theme.uiText : theme.uiMuted }
                                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: tafsir.deleteEditionCache(tRow.modelData.slug) }
                                            }

                                            // Download / Resume / Cancel button
                                            Rectangle {
                                                visible: !tRow.isOffline || tRow.downloadingThis
                                                Layout.preferredWidth: tActTxt.implicitWidth + 16
                                                Layout.preferredHeight: 26
                                                radius: 6
                                                color: tRow.downloadingThis
                                                       ? (tActH.hovered ? theme.surface : "transparent")
                                                       : (tActH.hovered ? theme.accent : theme.surface)
                                                border.color: tRow.downloadingThis ? theme.surfaceBorder : theme.accent
                                                border.width: 1
                                                HoverHandler { id: tActH }

                                                Text {
                                                    id: tActTxt
                                                    anchors.centerIn: parent
                                                    text: tRow.downloadingThis
                                                          ? qsTr("Cancel")
                                                          : (tRow.isPartial ? qsTr("Resume") : qsTr("Download"))
                                                    color: tRow.downloadingThis
                                                           ? theme.uiText
                                                           : (tActH.hovered ? theme.accentForeground : theme.accent)
                                                    font.pixelSize: 11
                                                    font.bold: !tRow.downloadingThis
                                                }

                                                MouseArea {
                                                    anchors.fill: parent
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: {
                                                        if (tRow.downloadingThis)
                                                            tafsir.cancelOfflineDownload()
                                                        else
                                                            tafsir.downloadEditionOffline(tRow.modelData.slug)
                                                    }
                                                }
                                            }
                                        }

                                        // Live progress bar + speed + ETA for active Tafsir download
                                        ColumnLayout {
                                            visible: tRow.downloadingThis
                                            Layout.fillWidth: true
                                            spacing: 3

                                            Item {
                                                LayoutMirroring.enabled: false
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 4

                                                Rectangle {
                                                    anchors.fill: parent
                                                    radius: 2
                                                    color: theme.surfaceBorder
                                                    opacity: 0.65
                                                }

                                                Rectangle {
                                                    anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                                                    width: Math.max(0, Math.min(parent.width, parent.width * tafsir.bulkProgress))
                                                    radius: 2
                                                    color: theme.accent
                                                    Behavior on width { NumberAnimation { duration: 120 } }
                                                }
                                            }

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 8

                                                Text {
                                                    Layout.fillWidth: true
                                                    text: Math.round(tafsir.bulkProgress * 100) + "% · " + tafsir.bulkDone + " / " + tafsir.bulkTotal
                                                    color: theme.uiMuted
                                                    font.family: "monospace"
                                                    font.pixelSize: 10
                                                    horizontalAlignment: Text.AlignLeft
                                                }

                                                Text {
                                                    text: tafsir.bulkEtaLabel !== ""
                                                          ? (tafsir.bulkSpeedLabel + " · " + tafsir.bulkEtaLabel)
                                                          : tafsir.bulkSpeedLabel
                                                    color: theme.accent
                                                    font.family: "monospace"
                                                    font.pixelSize: 10
                                                    font.bold: true
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            Text {
                                visible: tafsir.bulkError !== "" && !tafsir.bulkDownloading
                                Layout.fillWidth: true
                                Layout.leftMargin: 4
                                text: tafsir.bulkError
                                color: "#c44536"
                                font.pixelSize: 11
                                horizontalAlignment: Text.AlignLeft
                                elide: Text.ElideRight
                            }
                        }
                    }
                }

                // ============================================================
                // PANE 3: SHORTCUTS (Live click-to-rebind table)
                // ============================================================
                ColumnLayout {
                    visible: root.activeTab === 3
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
                // PANE 4: SYSTEM (Interface — zero scroll!)
                // ============================================================
                ColumnLayout {
                    visible: root.activeTab === 4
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

                    Item { Layout.fillHeight: true }
                }

                // ============================================================
                // PANE 5: ABOUT & APP UPDATES
                // ============================================================
                Flickable {
                    visible: root.activeTab === 5
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: width
                    contentHeight: aboutPaneCol.implicitHeight + 6
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    ColumnLayout {
                        id: aboutPaneCol
                        width: parent.width - 4
                        spacing: 12

                        // App identity hero card
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: heroRow.implicitHeight + 28
                            radius: 10
                            color: theme.isDark ? Qt.rgba(1, 1, 1, 0.025) : Qt.rgba(0, 0, 0, 0.018)
                            border.color: theme.surfaceBorder
                            border.width: 1

                            RowLayout {
                                id: heroRow
                                anchors {
                                    left: parent.left
                                    right: parent.right
                                    verticalCenter: parent.verticalCenter
                                    leftMargin: 16
                                    rightMargin: 16
                                }
                                spacing: 14

                                Image {
                                    source: "qrc:/assets/app_icon.svg"
                                    sourceSize: Qt.size(128, 128)
                                    Layout.preferredWidth: 56
                                    Layout.preferredHeight: 56
                                    Layout.alignment: Qt.AlignVCenter
                                    smooth: true
                                    mipmap: true
                                    fillMode: Image.PreserveAspectFit
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 4

                                    RowLayout {
                                        spacing: 8

                                        Text {
                                            text: qsTr("Lucid Quran")
                                            color: theme.uiText
                                            font.pixelSize: 16
                                            font.bold: true
                                            Layout.alignment: Qt.AlignVCenter
                                        }

                                        Rectangle {
                                            Layout.preferredWidth: verBadgeTxt.implicitWidth + 14
                                            Layout.preferredHeight: 20
                                            Layout.alignment: Qt.AlignVCenter
                                            radius: 10
                                            color: theme.surfaceRaised
                                            border.color: theme.surfaceBorder
                                            border.width: 1

                                            Text {
                                                id: verBadgeTxt
                                                anchors.centerIn: parent
                                                text: "v" + updater.currentVersion
                                                color: theme.uiText
                                                font.family: "monospace"
                                                font.pixelSize: 11
                                            }
                                        }
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: qsTr("Fullscreen keyboard-driven Madinah mushaf reader")
                                        color: theme.uiMuted
                                        font.pixelSize: 12
                                        elide: Text.ElideRight
                                    }

                                    RowLayout {
                                        spacing: 10
                                        Layout.topMargin: 2

                                        Text {
                                            text: updater.platformLabel
                                            color: theme.uiMuted
                                            font.pixelSize: 11
                                        }

                                        Text {
                                            text: "·"
                                            color: theme.uiMuted
                                            font.pixelSize: 11
                                        }

                                        Text {
                                            text: qsTr("GitHub")
                                            color: ghLinkH.hovered ? theme.accent : theme.uiMuted
                                            font.pixelSize: 11
                                            font.underline: ghLinkH.hovered
                                            HoverHandler { id: ghLinkH }
                                            MouseArea {
                                                anchors.fill: parent
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: updater.openRepoPage()
                                            }
                                        }

                                        Text {
                                            text: "·"
                                            color: theme.uiMuted
                                            font.pixelSize: 11
                                        }

                                        Text {
                                            text: qsTr("Releases")
                                            color: relLinkH.hovered ? theme.accent : theme.uiMuted
                                            font.pixelSize: 11
                                            font.underline: relLinkH.hovered
                                            HoverHandler { id: relLinkH }
                                            MouseArea {
                                                anchors.fill: parent
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: updater.openReleasePage()
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Software Updates Card
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: updCol.implicitHeight + 28
                            radius: 10
                            color: updater.updateAvailable
                                   ? Qt.alpha(theme.accent, theme.isDark ? 0.10 : 0.07)
                                   : (theme.isDark ? Qt.rgba(1, 1, 1, 0.025) : Qt.rgba(0, 0, 0, 0.018))
                            border.color: updater.updateAvailable
                                          ? Qt.alpha(theme.accent, 0.45)
                                          : theme.surfaceBorder
                            border.width: 1

                            ColumnLayout {
                                id: updCol
                                anchors {
                                    left: parent.left
                                    right: parent.right
                                    top: parent.top
                                    margins: 14
                                }
                                spacing: 10

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 10

                                    UiIcon {
                                        visible: updater.status === "checking" || updater.status === "installing"
                                        name: "loading"
                                        size: 14
                                        color: theme.accent
                                        Layout.alignment: Qt.AlignVCenter
                                    }

                                    Rectangle {
                                        visible: updater.status !== "checking" && updater.status !== "installing"
                                        width: 8
                                        height: 8
                                        radius: 4
                                        Layout.alignment: Qt.AlignVCenter
                                        color: updater.status === "error" ? "#c44536"
                                             : (updater.status === "upToDate" || updater.status === "readyToRestart") ? "#3b9a68"
                                             : updater.updateAvailable ? theme.accent
                                             : theme.uiMuted
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2

                                        Text {
                                            Layout.fillWidth: true
                                            text: updater.status === "checking"
                                                  ? qsTr("Checking for updates…")
                                                  : updater.status === "downloading"
                                                    ? qsTr("Downloading version %1…").arg(updater.latestVersion)
                                                    : updater.status === "readyToRestart"
                                                      ? qsTr("Update ready — v%1").arg(updater.latestVersion)
                                                      : updater.status === "installing"
                                                        ? qsTr("Installing update & relaunching…")
                                                        : updater.updateAvailable
                                                          ? qsTr("Update available — v%1").arg(updater.latestVersion)
                                                          : updater.status === "upToDate"
                                                            ? qsTr("Lucid Quran is up to date")
                                                            : updater.status === "error"
                                                              ? qsTr("Could not check for updates")
                                                              : qsTr("App Updates")
                                            color: theme.uiText
                                            font.pixelSize: 13
                                            font.bold: true
                                            horizontalAlignment: Text.AlignLeft
                                            elide: Text.ElideRight
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: updater.status === "error" && updater.errorMessage !== ""
                                                  ? updater.errorMessage
                                                  : updater.status === "readyToRestart"
                                                    ? qsTr("Downloaded inside app — relaunch to finish updating")
                                                    : updater.updateAvailable && updater.assetName !== ""
                                                      ? (updater.assetSizeLabel !== ""
                                                         ? updater.assetName + " · " + updater.assetSizeLabel
                                                         : updater.assetName)
                                                      : updater.lastCheckedLabel
                                            color: updater.status === "error" ? "#c44536" : theme.uiMuted
                                            font.pixelSize: 11
                                            horizontalAlignment: Text.AlignLeft
                                            wrapMode: Text.Wrap
                                            maximumLineCount: 2
                                            elide: Text.ElideRight
                                        }
                                    }

                                    // Primary update / check button
                                    Rectangle {
                                        id: updBtn
                                        Layout.preferredWidth: updBtnTxt.implicitWidth + 24
                                        Layout.preferredHeight: 32
                                        Layout.alignment: Qt.AlignVCenter
                                        radius: 7
                                        enabled: updater.status !== "checking" && updater.status !== "installing"
                                        opacity: enabled ? 1.0 : 0.65
                                        color: updater.status === "downloading"
                                               ? theme.surfaceRaised
                                               : updater.updateAvailable
                                                 ? (updBtnH.hovered ? Qt.lighter(theme.accent, 1.08) : theme.accent)
                                                 : (updBtnH.hovered ? theme.surfaceRaised : theme.surface)
                                        border.color: updater.updateAvailable && updater.status !== "downloading"
                                                      ? theme.accent
                                                      : theme.surfaceBorder
                                        border.width: 1

                                        HoverHandler { id: updBtnH }

                                        Text {
                                            id: updBtnTxt
                                            anchors.centerIn: parent
                                            text: updater.status === "downloading"
                                                  ? qsTr("Cancel")
                                                  : updater.primaryActionLabel
                                            color: updater.updateAvailable && updater.status !== "downloading"
                                                   ? theme.accentForeground
                                                   : theme.uiText
                                            font.pixelSize: 12
                                            font.bold: true
                                        }

                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: updBtn.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                            onClicked: {
                                                if (updater.status === "downloading")
                                                    updater.cancelDownload()
                                                else
                                                    updater.startUpdate()
                                            }
                                        }
                                    }
                                }

                                // Live download progress bar
                                ColumnLayout {
                                    visible: updater.status === "downloading" || updater.status === "installing"
                                    Layout.fillWidth: true
                                    spacing: 4

                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 5
                                        radius: 3
                                        color: theme.surfaceRaised
                                        clip: true

                                        Rectangle {
                                            width: Math.max(8, parent.width * updater.downloadProgress)
                                            height: parent.height
                                            radius: 3
                                            color: theme.accent
                                            Behavior on width { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        Text {
                                            Layout.fillWidth: true
                                            text: updater.downloadDetail
                                            color: theme.uiMuted
                                            font.family: "monospace"
                                            font.pixelSize: 10
                                            elide: Text.ElideRight
                                        }
                                        Text {
                                            text: Math.round(updater.downloadProgress * 100) + "%"
                                            color: theme.accent
                                            font.family: "monospace"
                                            font.pixelSize: 10
                                            font.bold: true
                                        }
                                    }
                                }

                                // Release notes box
                                Rectangle {
                                    visible: updater.updateAvailable && updater.releaseNotes !== ""
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: Math.min(130, relNotesBody.implicitHeight + 18)
                                    radius: 7
                                    color: theme.surface
                                    border.color: theme.surfaceBorder
                                    border.width: 1
                                    clip: true

                                    Flickable {
                                        anchors.fill: parent
                                        anchors.margins: 9
                                        contentHeight: relNotesBody.implicitHeight
                                        boundsBehavior: Flickable.StopAtBounds
                                        clip: true

                                        Text {
                                            id: relNotesBody
                                            width: parent.width
                                            text: updater.releaseNotes
                                            color: theme.uiText
                                            font.pixelSize: 12
                                            lineHeight: 1.4
                                            wrapMode: Text.Wrap
                                        }
                                    }
                                }

                                // Linux terminal fallback command (only shown when automatic self-update is unavailable)
                                Rectangle {
                                    visible: updater.updateAvailable && !updater.canSelfUpdate && updater.fallbackCommand !== ""
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 34
                                    radius: 7
                                    color: theme.surface
                                    border.color: theme.surfaceBorder
                                    border.width: 1

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 6
                                        spacing: 8

                                        Text {
                                            Layout.fillWidth: true
                                            text: updater.fallbackCommand
                                            color: theme.uiMuted
                                            font.family: "monospace"
                                            font.pixelSize: 10
                                            elide: Text.ElideMiddle
                                        }

                                        Rectangle {
                                            Layout.preferredWidth: cpCmdTxt.implicitWidth + 14
                                            Layout.preferredHeight: 22
                                            radius: 5
                                            color: cpCmdH.hovered ? theme.surfaceRaised : "transparent"
                                            border.color: theme.surfaceBorder
                                            border.width: 1
                                            HoverHandler { id: cpCmdH }

                                            Text {
                                                id: cpCmdTxt
                                                anchors.centerIn: parent
                                                text: qsTr("Copy")
                                                color: theme.uiText
                                                font.pixelSize: 10
                                            }

                                            MouseArea {
                                                anchors.fill: parent
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: updater.copyFallbackCommand()
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Update preferences
                        GroupCard {
                            ToggleRow {
                                title: qsTr("Check for updates automatically")
                                subtitle: qsTr("Check GitHub Releases on launch and show a badge for new versions")
                                checked: updater.autoCheck
                                onToggled: updater.autoCheck = !updater.autoCheck
                            }
                        }
                    }
                }
            }
        }
    }
}
