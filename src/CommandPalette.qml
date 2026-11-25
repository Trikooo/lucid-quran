import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Animated omni-search palette: jump to page numbers, verse refs (2:255),
// surahs, juz (j3), or search Arabic text across the entire Quran.
Item {
    id: root
    visible: opacity > 0
    opacity: open ? 1 : 0
    z: 120

    property bool open: false
    property var results: []
    property int currentIndex: -1

    signal closed()
    signal jumped(string message)

    Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

    function show(prefix) {
        open = true
        input.text = prefix || ""
        runSearch()
        Qt.callLater(function() {
            input.forceActiveFocus()
            input.cursorPosition = input.text.length
        })
    }

    function close() {
        open = false
        results = []
        currentIndex = -1
        input.text = ""
        closed()
    }

    function runSearch() {
        results = backend.search(input.text)
        currentIndex = results.length > 0 ? 0 : -1
        list.positionViewAtBeginning()
    }

    function activate(index) {
        if (index < 0 || index >= results.length)
            return
        const item = results[index]
        let message = ""
        if (item.kind === "verse") {
            backend.goToVerse(item.key)
            message = item.surahName + " " + item.key
        } else if (item.kind === "surah") {
            backend.goToSurah(item.surah)
            message = item.title + " · " + qsTr("page %1").arg(item.page)
        } else if (item.kind === "juz") {
            backend.goToJuz(item.juz)
            message = qsTr("Juz %1").arg(item.juz) + " · " + qsTr("page %1").arg(item.page)
        } else {
            backend.goToPage(item.page)
            message = qsTr("Page %1").arg(item.page)
        }
        close()
        jumped(message)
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
        id: panel
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.max(48, Math.round(parent.height * 0.11))
        width: Math.min(parent.width - 64, 720)
        height: Math.min(parent.height - y - 48, 560)
        radius: Math.max(0, Math.min(10, theme.radius))
        color: theme.surface
        border.color: theme.surfaceBorder
        border.width: 1
        scale: root.open ? 1.0 : 0.96
        Behavior on scale { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 18
            spacing: 12

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 46
                color: theme.surfaceRaised
                border.color: input.activeFocus ? theme.accent : theme.surfaceBorder
                border.width: 1
                radius: Math.min(6, theme.radius)

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    text: qsTr("Page, 2:255, surah, j3, or Arabic text…")
                    color: theme.uiMuted
                    font.pixelSize: 15
                    elide: Text.ElideRight
                    visible: input.text.length === 0
                }

                TextInput {
                    id: input
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    color: theme.uiText
                    selectionColor: theme.accent
                    selectedTextColor: theme.accentForeground
                    font.pixelSize: 16
                    selectByMouse: true
                    verticalAlignment: TextInput.AlignVCenter
                    clip: true

                    onTextChanged: debounce.restart()

                    Keys.onPressed: (event) => {
                        if (event.key === Qt.Key_Escape) {
                            root.close()
                            event.accepted = true
                        } else if (event.key === Qt.Key_Down || (event.key === Qt.Key_N && (event.modifiers & Qt.ControlModifier))) {
                            if (root.results.length > 0) {
                                root.currentIndex = Math.min(root.currentIndex + 1, root.results.length - 1)
                                list.positionViewAtIndex(root.currentIndex, ListView.Contain)
                            }
                            event.accepted = true
                        } else if (event.key === Qt.Key_Up || (event.key === Qt.Key_P && (event.modifiers & Qt.ControlModifier))) {
                            if (root.results.length > 0) {
                                root.currentIndex = Math.max(root.currentIndex - 1, 0)
                                list.positionViewAtIndex(root.currentIndex, ListView.Contain)
                            }
                            event.accepted = true
                        } else if (event.key === Qt.Key_PageDown) {
                            if (root.results.length > 0) {
                                root.currentIndex = Math.min(root.currentIndex + 6, root.results.length - 1)
                                list.positionViewAtIndex(root.currentIndex, ListView.Contain)
                            }
                            event.accepted = true
                        } else if (event.key === Qt.Key_PageUp) {
                            if (root.results.length > 0) {
                                root.currentIndex = Math.max(root.currentIndex - 6, 0)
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

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                ListView {
                    id: list
                    anchors.fill: parent
                    clip: true
                    spacing: 2
                    model: root.results
                    currentIndex: root.currentIndex
                    boundsBehavior: Flickable.StopAtBounds

                    delegate: Rectangle {
                        width: ListView.view.width
                        height: modelData.kind === "verse" ? 96 : 64
                        radius: Math.min(4, theme.radius)
                        color: "transparent"
                        clip: true

                        HoverHandler { id: rowHover }

                        Rectangle {
                            anchors.fill: parent
                            radius: parent.radius
                            color: ListView.isCurrentItem ? theme.accent : theme.uiText
                            opacity: ListView.isCurrentItem ? 0.14 : (rowHover.hovered ? 0.05 : 0)
                        }

                        Rectangle {
                            anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                            width: 2
                            color: theme.accent
                            visible: ListView.isCurrentItem
                        }

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 12
                            anchors.topMargin: 7
                            anchors.bottomMargin: 7
                            spacing: 2

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Text {
                                    text: modelData.kind === "verse"
                                          ? (modelData.surahName + " · " + modelData.key)
                                          : (modelData.title || "")
                                    color: modelData.kind === "verse" ? theme.accent : theme.uiText
                                    font.pixelSize: 12
                                    font.bold: true
                                }

                                Item { Layout.fillWidth: true }

                                Text {
                                    text: modelData.page ? qsTr("page %1").arg(modelData.page) : ""
                                    color: theme.uiMuted
                                    font.pixelSize: 10
                                }
                            }

                            MadinaText {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 54
                                visible: modelData.kind === "verse"
                                text: modelData.snippet || ""
                                pixelSize: 20
                                color: theme.uiText
                                horizontalAlignment: Text.AlignRight
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                clip: true
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                visible: modelData.kind !== "verse"
                                spacing: 10

                                MadinaText {
                                    visible: Boolean(modelData.arabic)
                                    text: modelData.arabic || ""
                                    pixelSize: 22
                                    color: theme.accent
                                    horizontalAlignment: Text.AlignRight
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: modelData.subtitle || ""
                                    color: theme.uiMuted
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                }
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

                Column {
                    anchors.centerIn: parent
                    width: parent.width - 48
                    spacing: 8
                    visible: root.results.length === 0

                    Text {
                        width: parent.width
                        text: input.text.trim() === ""
                              ? qsTr("Jump to a page, surah, juz, or search verses")
                              : qsTr("No matches")
                        color: theme.uiText
                        font.pixelSize: 16
                        horizontalAlignment: Text.AlignHCenter
                    }

                    Text {
                        width: parent.width
                        text: qsTr("Type a page number, 2:255, a surah name, j3, or Arabic text without diacritics.")
                        color: theme.uiMuted
                        font.pixelSize: 12
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    text: root.results.length >= 100
                          ? qsTr("%n matches", "", 100) + "+"
                          : qsTr("%n matches", "", root.results.length)
                    color: theme.uiMuted
                    font.pixelSize: 10
                }

                Item { Layout.fillWidth: true }

                Text {
                    text: qsTr("↑ ↓ move · ↵ open · esc close")
                    color: theme.uiMuted
                    font.pixelSize: 10
                }
            }
        }
    }

    Timer {
        id: debounce
        interval: 90
        onTriggered: root.runSearch()
    }
}
