import QtQuick
import QtQuick.Layouts

// Classic Dar Al-Ma'rifah printed-Mushaf compact 2-row Tajweed color legend bar
// docked cleanly along the bottom margin (toggled with R or Shift+C).
// Non-blocking: stays paper-matched and lets you keep reading & turning pages naturally!
Item {
    id: root
    visible: opacity > 0
    opacity: open ? 1 : 0
    z: 92

    property bool open: false
    readonly property var rules: backend.tajweedLegend(theme.paperMode)
    readonly property bool isNight: theme.paperMode === 1
    readonly property bool isSepia: theme.paperMode === 2

    signal closed()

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

    function toggle() {
        if (open)
            close()
        else
            show()
    }

    function ruleAt(row, col) {
        for (let i = 0; i < rules.length; ++i) {
            if (rules[i].row === row && rules[i].col === col)
                return rules[i]
        }
        return ({ color: "#888888", arabic: "", english: "" })
    }

    component LegendCell: RowLayout {
        id: cell
        property var rule: ({ color: "#888888", arabic: "" })
        spacing: 6
        layoutDirection: Qt.RightToLeft

        Rectangle {
            Layout.preferredWidth: 8
            Layout.preferredHeight: 8
            Layout.alignment: Qt.AlignVCenter
            radius: 4
            color: cell.rule.color || "#888888"
        }

        Text {
            Layout.alignment: Qt.AlignVCenter
            text: cell.rule.arabic || ""
            color: root.isNight ? "#dde0e8" : "#2b2318"
            font.family: "Amiri"
            font.pixelSize: 12
            lineHeight: 0.85
            horizontalAlignment: Text.AlignRight
        }
    }

    Rectangle {
        id: strip
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: open ? 6 : 0
        width: Math.min(parent.width - 40, Math.max(580, grid.implicitWidth + 32))
        height: grid.implicitHeight + 12
        radius: Math.max(5, Math.min(8, theme.radius))
        color: root.isNight ? Qt.rgba(0.09, 0.10, 0.13, 0.96)
             : (root.isSepia ? Qt.rgba(0.925, 0.875, 0.773, 0.97)
                             : Qt.rgba(0.973, 0.953, 0.902, 0.97))
        border.color: root.isNight ? "#32384a"
                    : (root.isSepia ? "#bca37d" : "#cbb898")
        border.width: 1

        Behavior on anchors.bottomMargin { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

        // Subtle inner double-rule frame echoing the classic printed Mushaf bottom key!
        Rectangle {
            anchors.fill: parent
            anchors.margins: 2
            radius: Math.max(3, parent.radius - 2)
            color: "transparent"
            border.color: root.isNight ? Qt.rgba(0.76, 0.62, 0.36, 0.22)
                        : Qt.rgba(0.56, 0.41, 0.22, 0.28)
            border.width: 1
        }

        GridLayout {
            id: grid
            anchors.centerIn: parent
            columns: 4
            rowSpacing: 0
            columnSpacing: 22
            layoutDirection: Qt.RightToLeft

            // Row 0 (RTL: col 0 rightmost -> col 3 leftmost)
            LegendCell { rule: root.ruleAt(0, 0); Layout.alignment: Qt.AlignRight | Qt.AlignVCenter }
            LegendCell { rule: root.ruleAt(0, 1); Layout.alignment: Qt.AlignRight | Qt.AlignVCenter }
            LegendCell { rule: root.ruleAt(0, 2); Layout.alignment: Qt.AlignRight | Qt.AlignVCenter }
            LegendCell { rule: root.ruleAt(0, 3); Layout.alignment: Qt.AlignRight | Qt.AlignVCenter }

            // Row 1 (RTL: col 0 rightmost -> col 3 leftmost)
            LegendCell { rule: root.ruleAt(1, 0); Layout.alignment: Qt.AlignRight | Qt.AlignVCenter }
            LegendCell { rule: root.ruleAt(1, 1); Layout.alignment: Qt.AlignRight | Qt.AlignVCenter }
            LegendCell { rule: root.ruleAt(1, 2); Layout.alignment: Qt.AlignRight | Qt.AlignVCenter }
            LegendCell { rule: root.ruleAt(1, 3); Layout.alignment: Qt.AlignRight | Qt.AlignVCenter }
        }
    }
}
