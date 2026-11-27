import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Clean, straightforward Settings modal (opened with , or Ctrl+, or via Quick HUD).
// Styled 100% with the unified bespoke Mushaf theme across Paper, Sepia, and Night modes.
Item {
    id: root
    visible: opacity > 0
    opacity: open ? 1 : 0
    z: 120

    property bool open: false
    property bool quickHudVisible: false
    property bool perfHudVisible: false
    property bool isFullscreen: false

    signal closed()
    signal toggleQuickHudRequested()
    signal togglePerfHudRequested()
    signal toggleFullscreenRequested()
    signal openShortcutsRequested()

    Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

    function show() {
        open = true
    }

    function close() {
        if (!open)
            return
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
        property string shortcut: ""
        property bool checked: false
        property bool dimmed: false
        signal toggled()

        Layout.fillWidth: true
        Layout.preferredHeight: 46
        radius: Math.max(6, Math.min(8, theme.panelRadius - 2))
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
                    }

                    Rectangle {
                        visible: rowItem.shortcut !== ""
                        width: keyLbl.implicitWidth + 10
                        height: 18
                        radius: 4
                        color: theme.surfaceRaised
                        border.color: theme.surfaceBorder
                        border.width: 1

                        Text {
                            id: keyLbl
                            anchors.centerIn: parent
                            text: rowItem.shortcut
                            color: theme.uiMuted
                            font.family: "monospace"
                            font.pixelSize: 10
                        }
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

            // Crisp custom toggle switch using unified theme colors.
            Rectangle {
                id: track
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

    // Centered Settings Card (auto-sized to fit all 3 sections cleanly with zero clipping!)
    Rectangle {
        id: panel
        anchors.centerIn: parent
        width: Math.min(parent.width - 56, 560)
        height: Math.min(parent.height - 48, bodyCol.implicitHeight + 158)
        radius: Math.max(8, Math.min(12, theme.panelRadius))
        color: theme.surface
        border.color: theme.surfaceBorder
        border.width: 1
        scale: root.open ? 1.0 : 0.96
        Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 12

            // Header
            RowLayout {
                Layout.fillWidth: true

                Text {
                    text: qsTr("Settings")
                    font.pixelSize: 18
                    font.bold: true
                    color: theme.uiText
                }

                Item { Layout.fillWidth: true }

                Rectangle {
                    width: 28
                    height: 28
                    radius: 6
                    color: closeHover.hovered ? theme.surfaceRaised : "transparent"

                    Text {
                        anchors.centerIn: parent
                        text: "×"
                        font.pixelSize: 18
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

            // Scrollable Settings Body (guarantees zero overlap/clipping even on minimum-height windows)
            Flickable {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: width
                contentHeight: bodyCol.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                ColumnLayout {
                    id: bodyCol
                    width: parent.width - 6
                    spacing: 6

                    // -------- APPEARANCE --------
                    SectionHeading { label: qsTr("APPEARANCE") }

                    // Paper Theme Selector (3 unified presets)
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12

                            Text {
                                text: qsTr("Theme")
                                color: theme.uiText
                                font.pixelSize: 13
                                font.bold: true
                            }

                            Item { Layout.fillWidth: true }

                            Text {
                                text: "T"
                                color: theme.uiMuted
                                font.family: "monospace"
                                font.pixelSize: 10
                            }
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
                                    readonly property bool selected: theme.paperMode === modelData.mode
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 38
                                    radius: Math.max(6, Math.min(8, theme.panelRadius - 2))
                                    color: selected ? theme.surfaceRaised : (palHover.hovered ? theme.surfaceRaised : "transparent")
                                    border.color: selected ? theme.accent : theme.surfaceBorder
                                    border.width: selected ? 1.5 : 1

                                    HoverHandler { id: palHover }

                                    Row {
                                        anchors.centerIn: parent
                                        spacing: 8

                                        Rectangle {
                                            width: 13
                                            height: 13
                                            radius: 6.5
                                            anchors.verticalCenter: parent.verticalCenter
                                            color: modelData.swatch
                                            border.color: modelData.ring
                                            border.width: 1
                                        }

                                        Text {
                                            anchors.verticalCenter: parent.verticalCenter
                                            text: modelData.label
                                            color: palBtn.selected ? theme.uiText : theme.uiMuted
                                            font.pixelSize: 12
                                            font.bold: palBtn.selected
                                        }
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: theme.paperMode = modelData.mode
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

                            Text {
                                text: qsTr("Page layout")
                                color: theme.uiText
                                font.pixelSize: 13
                                font.bold: true
                            }

                            Item { Layout.fillWidth: true }

                            Text {
                                text: "V"
                                color: theme.uiMuted
                                font.family: "monospace"
                                font.pixelSize: 10
                            }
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
                                    readonly property bool selected: backend.singlePage === modelData.single
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 36
                                    radius: Math.max(6, Math.min(8, theme.panelRadius - 2))
                                    color: selected ? theme.surfaceRaised : (layHover.hovered ? theme.surfaceRaised : "transparent")
                                    border.color: selected ? theme.accent : theme.surfaceBorder
                                    border.width: selected ? 1.5 : 1

                                    HoverHandler { id: layHover }

                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.label
                                        color: layBtn.selected ? theme.uiText : theme.uiMuted
                                        font.pixelSize: 12
                                        font.bold: layBtn.selected
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.singlePage = modelData.single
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

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        Layout.topMargin: 2
                        color: theme.surfaceBorder
                        opacity: 0.7
                    }

                    // -------- TAJWEED --------
                    SectionHeading { label: qsTr("TAJWEED") }

                    ToggleRow {
                        title: qsTr("Tajweed colors")
                        subtitle: qsTr("Color-code Madd, Ghunnah, Qalqalah, and Tafkheem")
                        shortcut: "C"
                        checked: backend.tajweed
                        onToggled: backend.toggleTajweed()
                    }

                    ToggleRow {
                        title: qsTr("Printed Tajweed legend")
                        subtitle: qsTr("Print rule key on the bottom margin of the pages")
                        shortcut: "R"
                        checked: backend.tajweedLegend
                        dimmed: !backend.tajweed
                        onToggled: backend.toggleTajweedLegend()
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        Layout.topMargin: 2
                        color: theme.surfaceBorder
                        opacity: 0.7
                    }

                    // -------- INTERFACE --------
                    SectionHeading { label: qsTr("INTERFACE") }

                    ToggleRow {
                        title: qsTr("Quick action bar")
                        subtitle: qsTr("Show floating controls along the bottom edge")
                        shortcut: "Ctrl+."
                        checked: root.quickHudVisible
                        onToggled: root.toggleQuickHudRequested()
                    }

                    ToggleRow {
                        title: qsTr("Performance HUD")
                        subtitle: qsTr("Display live FPS and render timing telemetry")
                        shortcut: "F3"
                        checked: root.perfHudVisible
                        onToggled: root.togglePerfHudRequested()
                    }

                    ToggleRow {
                        title: qsTr("Fullscreen")
                        subtitle: qsTr("Distraction-free fullscreen reading")
                        shortcut: "F11"
                        checked: root.isFullscreen
                        onToggled: root.toggleFullscreenRequested()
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
                    width: scRow.implicitWidth + 18
                    height: 30
                    radius: Math.max(5, Math.min(7, theme.panelRadius - 3))
                    color: scHover.hovered ? theme.surfaceRaised : "transparent"
                    border.color: theme.surfaceBorder
                    border.width: 1

                    Row {
                        id: scRow
                        anchors.centerIn: parent
                        spacing: 6

                        Text {
                            text: "?"
                            color: theme.accent
                            font.family: "monospace"
                            font.bold: true
                            font.pixelSize: 12
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        Text {
                            text: qsTr("Keyboard shortcuts")
                            color: theme.uiText
                            font.pixelSize: 12
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    HoverHandler { id: scHover }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.openShortcutsRequested()
                    }
                }

                Item { Layout.fillWidth: true }

                Text {
                    text: qsTr("Esc or , to close")
                    color: theme.uiMuted
                    font.pixelSize: 11
                }
            }
        }
    }
}
