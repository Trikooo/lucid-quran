import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Fast slide-in 114-Surah navigator with instant keyboard filtering.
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

    Behavior on opacity { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }

    function show() {
        open = true
        filterInput.text = ""
        items = backend.surahs
        const activeSurah = backend.spread.surah || 1
        currentIndex = Math.max(0, activeSurah - 1)
        Qt.callLater(function() {
            filterInput.forceActiveFocus()
            list.positionViewAtIndex(currentIndex, ListView.Center)
        })
    }

    function close() {
        open = false
        closed()
    }

    function refreshFilter() {
        items = backend.filterSurahs(filterInput.text)
        currentIndex = items.length > 0 ? 0 : -1
        list.positionViewAtBeginning()
    }

    function activate(index) {
        if (index < 0 || index >= items.length)
            return
        const surah = items[index]
        backend.goToSurah(surah.number)
        close()
        jumped(surah.number + ". " + surah.name + " · " + qsTr("page %1").arg(surah.page))
    }

    Rectangle {
        anchors.fill: parent
        color: "#000000"
        opacity: 0.48

        MouseArea {
            anchors.fill: parent
            onClicked: root.close()
        }
    }

    Rectangle {
        id: drawer
        anchors { top: parent.top; bottom: parent.bottom; right: parent.right }
        width: Math.min(parent.width - 40, 380)
        color: theme.surface
        border.color: theme.surfaceBorder
        border.width: 1

        transform: Translate {
            x: root.open ? 0 : drawer.width * 0.28
            Behavior on x { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 18
            spacing: 12

            RowLayout {
                Layout.fillWidth: true

                Text {
                    text: qsTr("Surahs")
                    font.pixelSize: 17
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
                Layout.preferredHeight: 40
                color: theme.surfaceRaised
                border.color: filterInput.activeFocus ? theme.accent : theme.surfaceBorder
                border.width: 1
                radius: Math.min(5, theme.radius)

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    text: qsTr("Filter by name, number, or meaning…")
                    color: theme.uiMuted
                    font.pixelSize: 13
                    elide: Text.ElideRight
                    visible: filterInput.text.length === 0
                }

                TextInput {
                    id: filterInput
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    color: theme.uiText
                    selectionColor: theme.accent
                    selectedTextColor: theme.accentForeground
                    font.pixelSize: 13
                    selectByMouse: true
                    verticalAlignment: TextInput.AlignVCenter
                    clip: true

                    onTextChanged: root.refreshFilter()

                    Keys.onPressed: (event) => {
                        if (event.key === Qt.Key_Escape) {
                            root.close()
                            event.accepted = true
                        } else if (event.key === Qt.Key_Down || (event.key === Qt.Key_N && (event.modifiers & Qt.ControlModifier))) {
                            if (root.items.length > 0) {
                                root.currentIndex = Math.min(root.currentIndex + 1, root.items.length - 1)
                                list.positionViewAtIndex(root.currentIndex, ListView.Contain)
                            }
                            event.accepted = true
                        } else if (event.key === Qt.Key_Up || (event.key === Qt.Key_P && (event.modifiers & Qt.ControlModifier))) {
                            if (root.items.length > 0) {
                                root.currentIndex = Math.max(root.currentIndex - 1, 0)
                                list.positionViewAtIndex(root.currentIndex, ListView.Contain)
                            }
                            event.accepted = true
                        } else if (event.key === Qt.Key_PageDown) {
                            if (root.items.length > 0) {
                                root.currentIndex = Math.min(root.currentIndex + 10, root.items.length - 1)
                                list.positionViewAtIndex(root.currentIndex, ListView.Contain)
                            }
                            event.accepted = true
                        } else if (event.key === Qt.Key_PageUp) {
                            if (root.items.length > 0) {
                                root.currentIndex = Math.max(root.currentIndex - 10, 0)
                                list.positionViewAtIndex(root.currentIndex, ListView.Contain)
                            }
                            event.accepted = true
                        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                            root.activate(root.currentIndex)
                            event.accepted = true
                        }
                    }
                }
            }

            ListView {
                id: list
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 2
                model: root.items
                currentIndex: root.currentIndex
                boundsBehavior: Flickable.StopAtBounds

                delegate: Rectangle {
                    width: ListView.view.width
                    height: 54
                    radius: Math.min(4, theme.radius)
                    color: "transparent"

                    HoverHandler { id: rowHover }

                    Rectangle {
                        anchors.fill: parent
                        radius: parent.radius
                        color: ListView.isCurrentItem ? theme.accent : theme.uiText
                        opacity: ListView.isCurrentItem ? 0.15 : (rowHover.hovered ? 0.05 : 0)
                    }

                    Rectangle {
                        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                        width: 2
                        color: theme.accent
                        visible: ListView.isCurrentItem
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 10

                        Text {
                            text: modelData.number
                            color: ListView.isCurrentItem ? theme.accent : theme.uiMuted
                            font.pixelSize: 11
                            font.family: "monospace"
                            Layout.minimumWidth: 26
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1

                            Text {
                                text: modelData.name || ""
                                color: theme.uiText
                                font.pixelSize: 13
                                font.bold: ListView.isCurrentItem
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Text {
                                text: qsTr("%n verses", "", modelData.ayahs) + " · " + modelData.revelation + " · " + qsTr("page %1").arg(modelData.page)
                                color: theme.uiMuted
                                font.pixelSize: 10
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }

                        MadinaText {
                            text: modelData.arabic || ""
                            pixelSize: 22
                            color: ListView.isCurrentItem ? theme.accent : theme.uiText
                            horizontalAlignment: Text.AlignRight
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
                text: qsTr("↑ ↓ move · ↵ open · esc close")
                color: theme.uiMuted
                font.pixelSize: 10
                horizontalAlignment: Text.AlignHCenter
            }
        }
    }
}
