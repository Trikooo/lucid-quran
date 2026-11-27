import QtQuick

// Minimalist floating recitation dock for Sheikh Al-Minshawi (Murattal, Hafs 'an 'Asim).
// Appears ONLY when audio is active; automatically shifts to the opposite side when Tafsir
// is open on wide screens and stacks cleanly above QuickHud — zero overlaps ever!
Item {
    id: root
    visible: opacity > 0
    opacity: shown ? 1 : 0
    z: 94

    property bool shown: false
    property bool quickHudVisible: false
    property bool tafsirOpen: false
    property bool tafsirWideSpread: false
    property bool tafsirSingleSplit: false
    property bool tafsirDockRight: false
    property int tafsirPanelWidth: 0

    signal jumpToActiveAyah()

    readonly property int barWidth: Math.min(availableZoneWidth - 24, Math.max(340, row.implicitWidth + 22))
    readonly property int availableZoneWidth: tafsirOpen && tafsirWideSpread
                                              ? Math.round(width * 0.5)
                                              : (tafsirOpen && tafsirSingleSplit
                                                 ? Math.max(360, width - tafsirPanelWidth - 24)
                                                 : width)
    readonly property int zoneCenterX: tafsirOpen && tafsirWideSpread
                                       ? (tafsirDockRight ? Math.round(width * 0.25) : Math.round(width * 0.75))
                                       : (tafsirOpen && tafsirSingleSplit
                                          ? Math.round(tafsirPanelWidth + 16 + (width - tafsirPanelWidth - 16) * 0.5)
                                          : Math.round(width * 0.5))

    Behavior on opacity { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }

    Rectangle {
        id: dock
        x: Math.max(12, Math.min(parent.width - width - 12, root.zoneCenterX - width * 0.5))
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.quickHudVisible ? 58 : 10
        width: root.barWidth
        height: 40
        radius: Math.max(8, Math.min(12, theme.panelRadius))
        color: theme.surface
        border.color: theme.surfaceBorder
        border.width: 1
        clip: true

        Behavior on x { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
        Behavior on anchors.bottomMargin { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

        // Swallow clicks so they don't pass through to the Mushaf underneath.
        MouseArea {
            anchors.fill: parent
            onClicked: (mouse) => { mouse.accepted = true }
        }

        Row {
            id: row
            anchors.centerIn: parent
            spacing: 6

            // Previous Ayah
            Rectangle {
                width: 26; height: 26; radius: 6
                anchors.verticalCenter: parent.verticalCenter
                color: prevH.hovered ? theme.surfaceRaised : "transparent"
                HoverHandler { id: prevH }
                Text { anchors.centerIn: parent; text: "‹"; color: theme.uiText; font.pixelSize: 16 }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: audio.playPreviousAyah() }
            }

            // Play / Pause / Loading button
            Rectangle {
                width: 28; height: 28; radius: 14
                anchors.verticalCenter: parent.verticalCenter
                color: theme.accent
                Text {
                    anchors.centerIn: parent
                    text: audio.loading ? "…" : (audio.playing ? "❚❚" : "▸")
                    color: theme.accentForeground
                    font.pixelSize: audio.loading ? 13 : (audio.playing ? 9 : 14)
                    font.bold: true
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: audio.togglePlayPause(audio.currentKey)
                }
            }

            // Next Ayah
            Rectangle {
                width: 26; height: 26; radius: 6
                anchors.verticalCenter: parent.verticalCenter
                color: nextH.hovered ? theme.surfaceRaised : "transparent"
                HoverHandler { id: nextH }
                Text { anchors.centerIn: parent; text: "›"; color: theme.uiText; font.pixelSize: 16 }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: audio.playNextAyah() }
            }

            Rectangle { width: 1; height: 18; anchors.verticalCenter: parent.verticalCenter; color: theme.surfaceBorder }

            // Active Ayah + Reciter readout (clickable to snap back to reciting Ayah if user flipped away)
            Rectangle {
                width: infoRow.implicitWidth + 12
                height: 26
                radius: 6
                anchors.verticalCenter: parent.verticalCenter
                color: infoH.hovered ? theme.surfaceRaised : "transparent"
                HoverHandler { id: infoH }

                Row {
                    id: infoRow
                    anchors.centerIn: parent
                    spacing: 6

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: audio.error !== ""
                              ? audio.error
                              : (audio.currentReference !== "" ? audio.currentReference : audio.currentKey)
                        color: audio.error !== "" ? "#c44536" : theme.uiText
                        font.pixelSize: 12
                        font.bold: true
                    }

                    Text {
                        visible: audio.error === "" && root.availableZoneWidth >= 500
                        anchors.verticalCenter: parent.verticalCenter
                        text: "· " + audio.reciterName
                        color: theme.uiMuted
                        font.pixelSize: 11
                    }

                    // Quiet Surah caching indicator (vanishes once surah is cached on disk!)
                    Text {
                        visible: audio.cachingSurah && audio.error === ""
                        anchors.verticalCenter: parent.verticalCenter
                        text: "· " + audio.cachingDone + "/" + audio.cachingTotal
                        color: theme.accent
                        font.family: "monospace"
                        font.pixelSize: 10
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.jumpToActiveAyah()
                }
            }

            Rectangle { width: 1; height: 18; anchors.verticalCenter: parent.verticalCenter; color: theme.surfaceBorder }

            // Playback mode pill: Single Ayah / Continuous / Repeat
            Rectangle {
                width: modeTxt.implicitWidth + 14
                height: 24
                radius: 6
                anchors.verticalCenter: parent.verticalCenter
                color: audio.playbackMode !== 0 ? theme.surfaceRaised : (modeH.hovered ? theme.surfaceRaised : "transparent")
                border.color: audio.playbackMode !== 0 ? theme.accent : (modeH.hovered ? theme.surfaceBorder : "transparent")
                border.width: 1
                HoverHandler { id: modeH }

                Text {
                    id: modeTxt
                    anchors.centerIn: parent
                    text: audio.playbackModeLabel
                    color: audio.playbackMode !== 0 ? theme.accent : theme.uiMuted
                    font.pixelSize: 11
                    font.bold: audio.playbackMode !== 0
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: audio.cyclePlaybackMode()
                }
            }

            // Stop & close button
            Rectangle {
                width: 24; height: 24; radius: 6
                anchors.verticalCenter: parent.verticalCenter
                color: stopH.hovered ? theme.surfaceRaised : "transparent"
                HoverHandler { id: stopH }
                Text { anchors.centerIn: parent; text: "×"; color: stopH.hovered ? theme.uiText : theme.uiMuted; font.pixelSize: 15 }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: audio.stop() }
            }
        }

        // Sleek 2.5px playback progress hairline along the bottom edge (clickable to seek!)
        Rectangle {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 3
            color: theme.surfaceBorder
            opacity: 0.45
        }

        Rectangle {
            anchors { left: parent.left; bottom: parent.bottom }
            width: parent.width * audio.progress
            height: 3
            color: theme.accent
            Behavior on width { NumberAnimation { duration: 120 } }
        }

        MouseArea {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 7
            cursorShape: Qt.PointingHandCursor
            onClicked: (mouse) => {
                if (width > 0)
                    audio.seekFraction(mouse.x / width)
            }
        }
    }
}
