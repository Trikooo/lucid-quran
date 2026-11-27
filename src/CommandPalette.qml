import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Animated omni-search palette driven by the centralized KeyRouter:
// jump to page numbers, verse refs (2:255), surahs, juz (j3), or Arabic text.
Item {
    id: root
    visible: opacity > 0
    enabled: open
    opacity: open ? 1 : 0
    z: 120

    property bool open: false
    property var results: []
    property int currentIndex: -1

    signal closed()
    signal jumped(string message)

    Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

    function surahGlyphCode(num) {
        if (!num || num < 1 || num > 114)
            return ""
        return "surah" + String(num).padStart(3, "0") + " surah-icon"
    }

    function show(prefix) {
        open = true
        input.text = prefix || ""
        runSearch()
        Qt.callLater(function() {
            if (!root.open)
                return
            input.forceActiveFocus()
            input.cursorPosition = input.text.length
        })
    }

    function close() {
        if (!open)
            return
        debounce.stop()
        input.focus = false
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

    function moveSelection(delta) {
        if (results.length === 0)
            return
        if (currentIndex < 0)
            currentIndex = 0
        else
            currentIndex = Math.max(0, Math.min(results.length - 1, currentIndex + delta))
        list.positionViewAtIndex(currentIndex, ListView.Contain)
    }

    function activate(index) {
        if (index < 0 || index >= results.length)
            return
        const item = results[index]
        let message = ""
        if (item.kind === "verse") {
            backend.goToVerse(item.key)
            message = (translator.arabic && item.surahArabic ? item.surahArabic : item.surahName) + " " + item.key
        } else if (item.kind === "surah") {
            backend.goToSurah(item.surah)
            const sTitle = (translator.arabic && item.arabic) ? item.arabic : item.title
            message = sTitle + " · " + qsTr("page %1").arg(item.page)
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

    Connections {
        target: keyRouter
        enabled: root.open
        function onModalMove(delta)       { root.moveSelection(delta) }
        function onModalActivate()        { root.activate(root.currentIndex) }
        function onModalEnsureInputFocus(){ if (!input.activeFocus) input.forceActiveFocus() }
    }

    Rectangle {
        anchors.fill: parent
        color: theme.scrim
        opacity: 0.56

        MouseArea {
            anchors.fill: parent
            onClicked: root.close()
        }
    }

    Rectangle {
        id: panel
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.max(40, Math.round(parent.height * 0.08))
        width: Math.min(parent.width - 56, 780)
        height: Math.min(parent.height - y - 40, 620)
        radius: Math.max(8, Math.min(12, theme.panelRadius))
        color: theme.surface
        border.color: theme.surfaceBorder
        border.width: 1
        scale: root.open ? 1.0 : 0.96
        Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 14

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 48
                color: theme.surfaceRaised
                border.color: input.activeFocus ? theme.accent : theme.surfaceBorder
                border.width: 1
                radius: Math.max(6, Math.min(8, theme.panelRadius - 2))

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    text: qsTr("Page, 2:255, surah, j3, or Arabic text…")
                    color: theme.uiMuted
                    font.pixelSize: 15
                    horizontalAlignment: Text.AlignLeft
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
                    horizontalAlignment: Text.AlignLeft
                    verticalAlignment: TextInput.AlignVCenter
                    clip: true

                    onTextChanged: if (root.open) debounce.restart()
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                ListView {
                    id: list
                    anchors.fill: parent
                    clip: true
                    spacing: 4
                    model: root.results
                    currentIndex: root.currentIndex
                    keyNavigationEnabled: false
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    delegate: Rectangle {
                        id: row
                        readonly property bool isCurrent: index === root.currentIndex
                        x: translator.isRtl ? 8 : 0
                        width: list.width - 8
                        height: modelData.kind === "verse" ? 94 : 68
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

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 16
                            anchors.rightMargin: 16
                            anchors.topMargin: 8
                            anchors.bottomMargin: 8
                            spacing: 2

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10

                                Text {
                                    text: modelData.kind === "verse"
                                          ? ((translator.arabic && modelData.surahArabic ? modelData.surahArabic : modelData.surahName) + " · " + modelData.key)
                                          : (modelData.kind === "surah" && translator.arabic && modelData.arabic
                                             ? (modelData.surah + ". " + modelData.arabic)
                                             : (modelData.title || ""))
                                    color: modelData.kind === "verse" ? theme.accent : theme.uiText
                                    font.pixelSize: 13
                                    font.bold: true
                                    horizontalAlignment: Text.AlignLeft
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                Text {
                                    text: modelData.page ? qsTr("page %1").arg(modelData.page) : ""
                                    color: theme.uiMuted
                                    font.pixelSize: 11
                                }
                            }

                            MadinaText {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                visible: modelData.kind === "verse"
                                text: modelData.snippet || ""
                                pixelSize: 20
                                lineHeight: 0.78
                                color: theme.uiText
                                horizontalAlignment: Text.AlignRight
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                visible: modelData.kind !== "verse"
                                spacing: 12

                                Text {
                                    Layout.fillWidth: true
                                    text: modelData.subtitle || ""
                                    color: theme.uiMuted
                                    font.pixelSize: 12
                                    horizontalAlignment: Text.AlignLeft
                                    elide: Text.ElideRight
                                    verticalAlignment: Text.AlignVCenter
                                }

                                Text {
                                    LayoutMirroring.enabled: false
                                    visible: modelData.kind === "surah" && Boolean(modelData.surah)
                                    text: root.surahGlyphCode(modelData.surah)
                                    font.family: surahNameFontFamily
                                    font.pixelSize: 28
                                    color: theme.accent
                                    horizontalAlignment: Text.AlignRight
                                    verticalAlignment: Text.AlignVCenter
                                }

                                MadinaText {
                                    visible: modelData.kind !== "surah" && Boolean(modelData.arabic)
                                    text: modelData.arabic || ""
                                    pixelSize: 20
                                    color: theme.accent
                                    horizontalAlignment: Text.AlignRight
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

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.surfaceBorder
                opacity: 0.7
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                Text {
                    text: root.results.length >= 100
                          ? qsTr("%n matches", "", 100) + "+"
                          : qsTr("%n matches", "", root.results.length)
                    color: theme.uiMuted
                    font.pixelSize: 11
                }

                Item { Layout.fillWidth: true }

                Row {
                    spacing: 5
                    Kbd { keys: ["↑", "↓"]; compact: true; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("Move"); color: theme.uiMuted; font.pixelSize: 11; anchors.verticalCenter: parent.verticalCenter }
                }

                Row {
                    spacing: 5
                    Kbd { text: "Enter"; compact: true; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("Open"); color: theme.uiMuted; font.pixelSize: 11; anchors.verticalCenter: parent.verticalCenter }
                }

                Kbd { text: "Esc"; compact: true }
            }
        }
    }

    Timer {
        id: debounce
        interval: 15
        onTriggered: root.runSearch()
    }
}
