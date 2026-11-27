import QtQuick

// Tactile keycap badge(s) following the unified bespoke Mushaf theme.
// Accepts either a single key (`text: "C"`), a single chord (`keys: ["Ctrl", "."]`),
// or multiple alternative chords (`chords: [["/"], ["Ctrl", "K"]]`).
Row {
    id: root
    LayoutMirroring.enabled: false
    LayoutMirroring.childrenInherit: true
    property string text: ""
    property var keys: []
    property var chords: []
    property bool compact: false

    readonly property var resolvedChords: {
        if (chords && chords.length > 0)
            return chords
        if (keys && keys.length > 0)
            return [keys]
        if (text !== "")
            return [[text]]
        return []
    }

    spacing: compact ? 11 : 12

    Repeater {
        model: root.resolvedChords

        delegate: Row {
            id: chordRow
            required property var modelData
            spacing: 3
            anchors.verticalCenter: parent.verticalCenter

            Repeater {
                model: chordRow.modelData

                delegate: Item {
                    id: capWrap
                    required property string modelData
                    readonly property int capH: root.compact ? 21 : 24
                    readonly property int padX: modelData.length <= 1 ? 6 : 7
                    width: Math.max(capH, lbl.implicitWidth + padX * 2)
                    height: capH + 1

                    // Subtle bottom keycap bevel rim for tactile depth.
                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: capWrap.capH
                        radius: root.compact ? 5 : 6
                        color: theme.surfaceBorder
                        opacity: theme.isDark ? 0.85 : 0.95
                    }

                    // Keycap top face.
                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        height: capWrap.capH - 1
                        radius: root.compact ? 5 : 6
                        color: theme.surfaceRaised
                        border.color: theme.surfaceBorder
                        border.width: 1

                        Text {
                            id: lbl
                            anchors.centerIn: parent
                            text: capWrap.modelData
                            color: theme.uiText
                            opacity: 0.88
                            font.pixelSize: root.compact ? 10 : 11
                            font.weight: Font.Medium
                        }
                    }
                }
            }
        }
    }
}
