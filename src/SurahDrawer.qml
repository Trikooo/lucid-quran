import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Fast slide-in 114-Surah navigator driven by the centralized KeyRouter.
Item {
    id: root
    visible: opacity > 0
    opacity: open ? 1 : 0
    z: 120

    property bool open: false
    property var items: []
    property int currentIndex: 0

    signal closed()
    signal jumped(string message)

    Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

    function surahGlyphCode(num) {
        if (!num || num < 1 || num > 114)
            return ""
        return "surah" + String(num).padStart(3, "0") + " surah-icon"
    }

    function show() {
        open = true
        filterInput.text = ""
        items = backend.surahs
        const activeSurah = backend.spread.surah || 1
        currentIndex = Math.max(0, Math.min(items.length - 1, activeSurah - 1))
        Qt.callLater(function() {
            if (!root.open)
                return
            filterInput.forceActiveFocus()
            list.positionViewAtIndex(currentIndex, ListView.Center)
        })
    }

    function close() {
        if (!open)
            return
        filterInput.focus = false
        open = false
        closed()
    }

    function refreshFilter() {
        items = backend.filterSurahs(filterInput.text)
        currentIndex = items.length > 0 ? 0 : -1
        list.positionViewAtBeginning()
    }

    function moveSelection(delta) {
        if (items.length === 0)
            return
        if (currentIndex < 0)
            currentIndex = 0
        else
            currentIndex = Math.max(0, Math.min(items.length - 1, currentIndex + delta))
        list.positionViewAtIndex(currentIndex, ListView.Contain)
    }

    function activate(index) {
        if (index < 0 || index >= items.length)
            return
        const surah = items[index]
        backend.goToSurah(surah.number)
        close()
        jumped(surah.number + ". " + surah.name + " · " + qsTr("page %1").arg(surah.page))
    }

    Connections {
        target: keyRouter
        enabled: root.open
        function onModalMove(delta)       { root.moveSelection(delta) }
        function onModalActivate()        { root.activate(root.currentIndex) }
        function onModalEnsureInputFocus(){ if (!filterInput.activeFocus) filterInput.forceActiveFocus() }
    }

    Rectangle {
        anchors.fill: parent
        color: theme.scrim
        opacity: 0.48

        MouseArea {
            anchors.fill: parent
            onClicked: root.close()
        }
    }

    Rectangle {
        id: drawer
        anchors { top: parent.top; bottom: parent.bottom; right: parent.right }
        width: Math.min(parent.width - 36, 430)
        color: theme.surface
        border.color: theme.surfaceBorder
        border.width: 1

        transform: Translate {
            x: root.open ? 0 : drawer.width * 0.24
            Behavior on x { NumberAnimation { duration: 190; easing.type: Easing.OutCubic } }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 14

            RowLayout {
                Layout.fillWidth: true

                Text {
                    text: qsTr("Surahs")
                    font.pixelSize: 18
                    font.bold: true
                    color: theme.uiText
                }

                Item { Layout.fillWidth: true }

                Text {
                    text: qsTr("%n surahs", "", root.items.length)
                    font.pixelSize: 11
                    color: theme.uiMuted
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 44
                color: theme.surfaceRaised
                border.color: filterInput.activeFocus ? theme.accent : theme.surfaceBorder
                border.width: 1
                radius: Math.max(6, Math.min(8, theme.panelRadius - 2))

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    text: qsTr("Filter by name, number, or meaning…")
                    color: theme.uiMuted
                    font.pixelSize: 13
                    elide: Text.ElideRight
                    visible: filterInput.text.length === 0
                }

                TextInput {
                    id: filterInput
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    color: theme.uiText
                    selectionColor: theme.accent
                    selectedTextColor: theme.accentForeground
                    font.pixelSize: 14
                    selectByMouse: true
                    verticalAlignment: TextInput.AlignVCenter
                    clip: true

                    onTextChanged: if (root.open) root.refreshFilter()
                }
            }

            ListView {
                id: list
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 4
                model: root.items
                currentIndex: root.currentIndex
                keyNavigationEnabled: false
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                delegate: Rectangle {
                    id: row
                    readonly property bool isCurrent: index === root.currentIndex
                    width: list.width - 6
                    height: 62
                    radius: Math.max(6, Math.min(8, theme.panelRadius - 2))
                    color: "transparent"

                    HoverHandler { id: rowHover }

                    Rectangle {
                        anchors.fill: parent
                        radius: parent.radius
                        color: row.isCurrent ? theme.accent : theme.uiText
                        opacity: row.isCurrent ? 0.16 : (rowHover.hovered ? 0.06 : 0)
                    }

                    Rectangle {
                        anchors { left: parent.left; top: parent.top; bottom: parent.bottom; topMargin: 8; bottomMargin: 8 }
                        width: 3
                        radius: 1.5
                        color: theme.accent
                        visible: row.isCurrent
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        spacing: 12

                        Text {
                            text: modelData.number
                            color: row.isCurrent ? theme.accent : theme.uiMuted
                            font.pixelSize: 12
                            font.family: "monospace"
                            font.bold: row.isCurrent
                            Layout.minimumWidth: 28
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3

                            Text {
                                text: modelData.name || ""
                                color: theme.uiText
                                font.pixelSize: 14
                                font.bold: row.isCurrent
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Text {
                                text: qsTr("%n verses", "", modelData.ayahs) + " · " + modelData.revelation + " · " + qsTr("page %1").arg(modelData.page)
                                color: theme.uiMuted
                                font.pixelSize: 11
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }

                        Text {
                            text: root.surahGlyphCode(modelData.number)
                            font.family: surahNameFontFamily
                            font.pixelSize: 28
                            color: row.isCurrent ? theme.accent : theme.uiText
                            horizontalAlignment: Text.AlignRight
                            verticalAlignment: Text.AlignVCenter
                            Layout.alignment: Qt.AlignVCenter
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            root.currentIndex = index
                            root.activate(index)
                        }
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                text: qsTr("↑ ↓ move · PgUp/PgDn jump · ↵ open · esc close")
                color: theme.uiMuted
                font.pixelSize: 11
                horizontalAlignment: Text.AlignHCenter
            }
        }
    }
}
