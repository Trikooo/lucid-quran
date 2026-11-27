import QtQuick
import QtQuick.Layouts

// Bilingual Ahkam al-Tajweed rules legend modal (opened with R or Shift+C), driven by KeyRouter.
// Uses Backend.tajweedLegend(theme.paperMode) so every color swatch matches the exact
// FreeType2 COLR/CPAL pigment rendered on the Mushaf pages across Cream, Sepia, and Night modes.
Item {
    id: root
    visible: opacity > 0
    opacity: open ? 1 : 0
    z: 120

    property bool open: false
    readonly property var rules: backend.tajweedLegend(theme.paperMode)
    readonly property var maddRules: rules.filter(function(r) { return r.group === "madd" })
    readonly property var consRules: rules.filter(function(r) { return r.group === "cons" })

    signal closed()
    signal toggleTajweedRequested()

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

    component SectionLabel: RowLayout {
        property string en: ""
        property string ar: ""
        Layout.fillWidth: true
        spacing: 8

        Text {
            text: en
            color: theme.uiMuted
            font.pixelSize: 10
            font.letterSpacing: 1.4
            font.bold: true
        }

        Item { Layout.fillWidth: true }

        Text {
            text: ar
            color: "#d4aa62"
            font.pixelSize: 13
            font.bold: true
        }
    }

    component RuleCard: Rectangle {
        id: card
        property var rule: ({})
        Layout.fillWidth: true
        implicitHeight: cardCol.implicitHeight + 20
        radius: Math.max(5, Math.min(8, theme.radius))
        color: theme.surfaceRaised
        border.color: theme.surfaceBorder
        border.width: 1

        RowLayout {
            id: cardRow
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            anchors.topMargin: 10
            anchors.bottomMargin: 10
            spacing: 12

            // Left accent bar in the exact live Tajweed pigment.
            Rectangle {
                Layout.preferredWidth: 4
                Layout.fillHeight: true
                radius: 2
                color: card.rule.color || "#d4aa62"
            }

            ColumnLayout {
                id: cardCol
                Layout.fillWidth: true
                spacing: 4

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Text {
                        text: card.rule.title || ""
                        color: theme.uiText
                        font.pixelSize: 13
                        font.bold: true
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    Rectangle {
                        height: 20
                        width: badgeTxt.implicitWidth + 12
                        radius: 4
                        color: Qt.rgba(0.83, 0.67, 0.38, 0.14)
                        border.color: Qt.rgba(0.83, 0.67, 0.38, 0.32)
                        border.width: 1

                        Text {
                            id: badgeTxt
                            anchors.centerIn: parent
                            text: card.rule.counts || ""
                            color: "#d4aa62"
                            font.pixelSize: 10
                            font.bold: true
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: card.rule.arabic || ""
                    color: theme.uiText
                    opacity: 0.92
                    font.pixelSize: 13
                    horizontalAlignment: Text.AlignRight
                }

                Text {
                    Layout.fillWidth: true
                    text: card.rule.detail || ""
                    color: theme.uiMuted
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                    lineHeight: 1.25
                }
            }

            // Authentic live-paper swatch pill showing the exact Tajweed pigment on current paper.
            Rectangle {
                Layout.preferredWidth: 96
                Layout.preferredHeight: 50
                Layout.alignment: Qt.AlignVCenter
                radius: Math.max(4, Math.min(7, theme.radius))
                color: theme.paper
                border.color: theme.paperMode === 1 ? "#2c3140" : "#d8ccb6"
                border.width: 1

                MadinaText {
                    anchors.centerIn: parent
                    width: parent.width - 8
                    text: card.rule.example || ""
                    color: card.rule.color || theme.ink
                    pixelSize: 21
                    horizontalAlignment: Text.AlignHCenter
                }
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "#000000"
        opacity: 0.56

        MouseArea {
            anchors.fill: parent
            onClicked: root.close()
        }
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 980)
        height: Math.min(parent.height - 44, 640)
        radius: Math.max(6, Math.min(12, theme.radius))
        color: theme.surface
        border.color: theme.surfaceBorder
        border.width: 1
        scale: root.open ? 1.0 : 0.96
        Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 24
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                ColumnLayout {
                    spacing: 2

                    Text {
                        text: qsTr("Ahkam al-Tajweed · أحكام التجويد")
                        font.pixelSize: 18
                        font.bold: true
                        color: theme.uiText
                    }

                    Text {
                        text: qsTr("Standardized Mushaf color code tuned for %1").arg(theme.paperModeName)
                        font.pixelSize: 11
                        color: theme.uiMuted
                    }
                }

                Item { Layout.fillWidth: true }

                // Live Tajweed ON/OFF toggle button inside the legend.
                Rectangle {
                    height: 30
                    width: toggleRow.implicitWidth + 22
                    radius: 15
                    color: backend.tajweed ? Qt.rgba(0.16, 0.58, 0.34, 0.24) : theme.surfaceRaised
                    border.color: backend.tajweed ? "#4cd47e" : theme.surfaceBorder
                    border.width: 1

                    Row {
                        id: toggleRow
                        anchors.centerIn: parent
                        spacing: 7

                        Rectangle {
                            width: 7
                            height: 7
                            radius: 3.5
                            anchors.verticalCenter: parent.verticalCenter
                            color: backend.tajweed ? "#4cd47e" : theme.uiMuted
                        }

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: backend.tajweed ? qsTr("Colors ON (C)") : qsTr("Colors OFF (C)")
                            color: backend.tajweed ? "#86efac" : theme.uiText
                            font.pixelSize: 11
                            font.bold: true
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.toggleTajweedRequested()
                    }
                }

                Text {
                    text: "Esc"
                    font.pixelSize: 11
                    color: theme.uiMuted
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 18

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.alignment: Qt.AlignTop
                    spacing: 9

                    SectionLabel { en: qsTr("ELONGATION (MADD)"); ar: "المُدُود" }

                    Repeater {
                        model: root.maddRules
                        delegate: RuleCard { rule: modelData }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.alignment: Qt.AlignTop
                    spacing: 9

                    SectionLabel { en: qsTr("ARTICULATION & CONSONANTS"); ar: "أَحْكَام الحُرُوف" }

                    Repeater {
                        model: root.consRules
                        delegate: RuleCard { rule: modelData }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    text: qsTr("C toggle Tajweed · T cycle paper · R or Esc close")
                    color: theme.uiMuted
                    font.pixelSize: 11
                }

                Item { Layout.fillWidth: true }

                Text {
                    text: qsTr("Dar Al-Ma'rifah / KFGQPC Standard")
                    color: theme.uiMuted
                    font.pixelSize: 11
                }
            }
        }
    }
}
