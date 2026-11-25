import QtQuick

// The centerpiece of the app: a fullscreen physical open-book Mushaf with a
// GPU-accelerated 3D page-turn animation, dynamic paper lighting, and cast shadows.
Item {
    id: book
    property string selectedKey: ""
    property var bookmarkKeys: []
    signal verseClicked(string key)

    readonly property bool singleMode: backend.singlePage
    readonly property real pageRatio: 0.69
    readonly property real marginV: Math.max(18, Math.round(height * 0.026))
    readonly property real marginH: Math.max(24, Math.round(width * 0.028))

    readonly property real leafWidth: singleMode
        ? Math.floor(Math.min(width - marginH * 2, (height - marginV * 2) * pageRatio))
        : Math.floor(Math.min((width - marginH * 2) / 2, (height - marginV * 2) * pageRatio))
    readonly property real leafHeight: Math.floor(leafWidth / pageRatio)

    // Current committed pages.
    property var curRight: ({})
    property var curLeft: ({})

    // Snapshot pages held during a 3D flip.
    property var oldRight: ({})
    property var oldLeft: ({})
    property var newRight: ({})
    property var newLeft: ({})

    property bool flipping: false
    property int flipDir: 1 // +1 forward (next), -1 backward (previous)
    property real flipProgress: 0.0
    property int flipDuration: 460
    property bool previewFrozen: false

    function syncImmediate() {
        flipAnim.stop()
        flipping = false
        previewFrozen = false
        flipProgress = 0.0
        const sp = backend.spread
        curRight = sp.right || ({})
        curLeft = sp.left || ({})
    }

    function startFlip(fromPage, toPage, direction) {
        if (previewFrozen)
            return

        const rapid = flipping
        if (rapid) {
            flipAnim.stop()
            curRight = newRight
            curLeft = newLeft
        }

        if (singleMode) {
            oldRight = rapid ? curRight : backend.pageData(fromPage)
            newRight = backend.pageData(toPage)
            oldLeft = ({})
            newLeft = ({})
        } else {
            const oldStart = backend.spreadStartFor(fromPage)
            const newStart = backend.spreadStartFor(toPage)
            if (oldStart === newStart) {
                syncImmediate()
                return
            }
            oldRight = rapid ? curRight : backend.pageData(oldStart)
            oldLeft = rapid ? curLeft : (oldStart + 1 <= backend.totalPages ? backend.pageData(oldStart + 1) : ({}))
            newRight = backend.pageData(newStart)
            newLeft = newStart + 1 <= backend.totalPages ? backend.pageData(newStart + 1) : ({})
        }

        flipDir = direction >= 0 ? 1 : -1
        flipDuration = rapid ? 250 : 460
        flipProgress = 0.0
        flipping = true
        flipAnim.restart()
    }

    // Freeze a mid-flip frame for offscreen screenshot verification.
    function previewFlipAt(t) {
        const curStart = backend.spreadStartFor(backend.page)
        const nextStart = Math.min(backend.totalPages - 1, curStart + 2)
        if (singleMode) {
            oldRight = backend.pageData(backend.page)
            newRight = backend.pageData(Math.min(backend.totalPages, backend.page + 1))
        } else {
            oldRight = backend.pageData(curStart)
            oldLeft = backend.pageData(curStart + 1)
            newRight = backend.pageData(nextStart)
            newLeft = backend.pageData(nextStart + 1)
        }
        flipAnim.stop()
        previewFrozen = true
        flipDir = 1
        flipping = true
        flipProgress = Math.max(0.0, Math.min(1.0, t))
    }

    NumberAnimation {
        id: flipAnim
        target: book
        property: "flipProgress"
        from: 0.0
        to: 1.0
        duration: book.flipDuration
        easing.type: Easing.InOutCubic
        onFinished: {
            book.curRight = book.newRight
            book.curLeft = book.newLeft
            book.flipping = false
            book.flipProgress = 0.0
        }
    }

    Component.onCompleted: syncImmediate()

    Connections {
        target: backend
        function onTurned(fromPage, toPage, direction) {
            book.startFlip(fromPage, toPage, direction)
        }
        function onViewModeChanged() {
            book.syncImmediate()
        }
        function onBookmarksChanged() {
            if (!book.flipping)
                book.syncImmediate()
        }
    }

    // Never mirror the physical book spread even when UI chrome is RTL:
    // odd pages are always the right leaf, even pages are always the left leaf.
    Item {
        id: stage
        anchors.centerIn: parent
        width: book.singleMode ? book.leafWidth : book.leafWidth * 2
        height: book.leafHeight
        LayoutMirroring.enabled: false
        LayoutMirroring.childrenInherit: true

        // Soft physical desk shadow under the book.
        Rectangle {
            x: 0
            y: 12
            width: parent.width
            height: parent.height
            radius: 3
            color: "#000000"
            opacity: theme.paperMode === 1 ? 0.52 : 0.40
        }
        Rectangle {
            x: -6
            y: 18
            width: parent.width + 12
            height: parent.height - 4
            radius: 6
            color: "#000000"
            opacity: theme.paperMode === 1 ? 0.28 : 0.18
        }

        // ==================== TWO-PAGE OPEN-BOOK SPREAD ====================
        Item {
            id: spreadView
            anchors.fill: parent
            visible: !book.singleMode

            // Base LEFT leaf: shows incoming left page during a forward flip,
            // old left page during a backward flip, or current left page at rest.
            MushafLeaf {
                id: baseLeft
                x: 0
                y: 0
                width: book.leafWidth
                height: book.leafHeight
                spineSide: "right"
                page: !book.flipping ? book.curLeft
                    : (book.flipDir > 0 ? book.newLeft : book.oldLeft)
                selectedKey: book.flipping ? "" : book.selectedKey
                bookmarkKeys: book.bookmarkKeys
                interactive: !book.flipping
                onVerseClicked: (key) => book.verseClicked(key)
            }

            // Dynamic shadow cast onto the left leaf by the turning sheet.
            Rectangle {
                id: leftShade
                visible: book.flipping
                x: 0
                y: 0
                width: book.leafWidth
                height: book.leafHeight
                z: 5
                readonly property real shade: book.flipDir > 0
                    ? Math.max(0, 1.0 - book.flipProgress * 2.15) * 0.34
                    : Math.max(0, (book.flipProgress - 0.45) * 1.85) * 0.32
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Qt.rgba(0, 0, 0, leftShade.shade * 0.12) }
                    GradientStop { position: 0.55; color: Qt.rgba(0, 0, 0, leftShade.shade * 0.52) }
                    GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, leftShade.shade) }
                }
            }

            // Base RIGHT leaf: keeps old right page during a forward flip until landing,
            // shows incoming right page during a backward flip, or current right at rest.
            MushafLeaf {
                id: baseRight
                x: book.leafWidth
                y: 0
                width: book.leafWidth
                height: book.leafHeight
                spineSide: "left"
                page: !book.flipping ? book.curRight
                    : (book.flipDir > 0 ? book.oldRight : book.newRight)
                selectedKey: book.flipping ? "" : book.selectedKey
                bookmarkKeys: book.bookmarkKeys
                interactive: !book.flipping
                onVerseClicked: (key) => book.verseClicked(key)
            }

            // Dynamic shadow cast onto the right leaf by the turning sheet.
            Rectangle {
                id: rightShade
                visible: book.flipping
                x: book.leafWidth
                y: 0
                width: book.leafWidth
                height: book.leafHeight
                z: 5
                readonly property real shade: book.flipDir > 0
                    ? Math.max(0, (book.flipProgress - 0.45) * 1.85) * 0.32
                    : Math.max(0, 1.0 - book.flipProgress * 2.15) * 0.34
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Qt.rgba(0, 0, 0, rightShade.shade) }
                    GradientStop { position: 0.45; color: Qt.rgba(0, 0, 0, rightShade.shade * 0.52) }
                    GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, rightShade.shade * 0.12) }
                }
            }

            // THE 3D TURNING LEAF (hinged at the center spine).
            Item {
                id: turningLeaf
                visible: book.flipping
                z: 20

                readonly property bool firstHalf: book.flipProgress < 0.5
                readonly property bool onLeftSide: (book.flipDir > 0 && firstHalf) || (book.flipDir < 0 && !firstHalf)

                x: onLeftSide ? 0 : book.leafWidth
                y: 0
                width: book.leafWidth
                height: book.leafHeight

                // Smooth 3D perspective lift toward the viewer across the spine.
                readonly property real rotAngle: {
                    if (book.flipDir > 0)
                        return firstHalf ? (book.flipProgress * 180.0) : (-(1.0 - book.flipProgress) * 180.0)
                    return firstHalf ? (-book.flipProgress * 180.0) : ((1.0 - book.flipProgress) * 180.0)
                }

                // Gentle foreshortening arc so the turning sheet stays cleanly
                // framed within the viewport as its outer edge lifts toward the viewer.
                readonly property real liftCurve: Math.sin(book.flipProgress * Math.PI)

                transform: [
                    Scale {
                        origin.x: turningLeaf.onLeftSide ? book.leafWidth : 0
                        origin.y: book.leafHeight / 2
                        xScale: 1.0 - 0.12 * turningLeaf.liftCurve
                        yScale: 1.0 - 0.16 * turningLeaf.liftCurve
                    },
                    Rotation {
                        origin.x: turningLeaf.onLeftSide ? book.leafWidth : 0
                        origin.y: book.leafHeight / 2
                        axis { x: 0; y: 1; z: 0 }
                        angle: turningLeaf.rotAngle
                    }
                ]

                MushafLeaf {
                    anchors.fill: parent
                    spineSide: turningLeaf.onLeftSide ? "right" : "left"
                    page: {
                        if (book.flipDir > 0)
                            return turningLeaf.firstHalf ? book.oldLeft : book.newRight
                        return turningLeaf.firstHalf ? book.oldRight : book.newLeft
                    }
                    bookmarkKeys: book.bookmarkKeys
                    interactive: false
                }

                // Dynamic directional paper curvature sheen & shading.
                Rectangle {
                    id: leafSheen
                    anchors.fill: parent
                    readonly property real intensity: turningLeaf.liftCurve
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop {
                            position: 0.0
                            color: turningLeaf.onLeftSide
                                   ? Qt.rgba(1, 0.99, 0.95, leafSheen.intensity * 0.12)
                                   : Qt.rgba(0, 0, 0, leafSheen.intensity * 0.22)
                        }
                        GradientStop {
                            position: 0.45
                            color: Qt.rgba(1, 0.99, 0.96, leafSheen.intensity * 0.08)
                        }
                        GradientStop {
                            position: 1.0
                            color: turningLeaf.onLeftSide
                                   ? Qt.rgba(0, 0, 0, leafSheen.intensity * 0.22)
                                   : Qt.rgba(1, 0.99, 0.95, leafSheen.intensity * 0.12)
                        }
                    }
                }

                // Crisp outer paper edge catching light while airborne.
                Rectangle {
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    x: turningLeaf.onLeftSide ? 0 : parent.width - 2
                    width: 2
                    color: theme.paperMode === 1 ? "#3a3d47" : "#cbbda0"
                    opacity: turningLeaf.liftCurve * 0.85
                }
            }

            // Center hairline crease at the spine.
            Rectangle {
                x: book.leafWidth - 1
                y: 0
                width: 2
                height: book.leafHeight
                z: 25
                color: theme.spineShade
                opacity: theme.paperMode === 1 ? 0.55 : 0.22
            }
        }

        // ==================== SINGLE FULLSCREEN PAGE MODE ====================
        Item {
            id: singleView
            anchors.fill: parent
            visible: book.singleMode

            // Underneath leaf.
            MushafLeaf {
                id: singleBase
                anchors.fill: parent
                spineSide: "right"
                page: !book.flipping ? book.curRight
                    : (book.flipDir > 0 ? book.newRight : book.oldRight)
                selectedKey: book.flipping ? "" : book.selectedKey
                bookmarkKeys: book.bookmarkKeys
                interactive: !book.flipping
                onVerseClicked: (key) => book.verseClicked(key)
                scale: book.flipping
                       ? (book.flipDir > 0 ? 0.985 + 0.015 * book.flipProgress : 1.0 - 0.015 * book.flipProgress)
                       : 1.0
            }

            // Shadow cast onto the underneath page in single-page mode.
            Rectangle {
                id: singleShade
                anchors.fill: parent
                visible: book.flipping
                z: 5
                readonly property real shade: book.flipDir > 0
                    ? (1.0 - book.flipProgress) * 0.34
                    : book.flipProgress * 0.34
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Qt.rgba(0, 0, 0, singleShade.shade * 0.25) }
                    GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, singleShade.shade) }
                }
            }

            // 3D lifting / landing sheet hinged at the right spine.
            Item {
                id: singleTurnLeaf
                anchors.fill: parent
                visible: book.flipping
                z: 20

                readonly property real angleValue: book.flipDir > 0
                    ? book.flipProgress * 92.0
                    : (1.0 - book.flipProgress) * 92.0
                readonly property real curve: Math.sin((angleValue / 92.0) * Math.PI * 0.5)

                transform: [
                    Scale {
                        origin.x: book.leafWidth
                        origin.y: book.leafHeight / 2
                        xScale: 1.0 - 0.10 * singleTurnLeaf.curve
                        yScale: 1.0 - 0.14 * singleTurnLeaf.curve
                    },
                    Rotation {
                        origin.x: book.leafWidth
                        origin.y: book.leafHeight / 2
                        axis { x: 0; y: 1; z: 0 }
                        angle: singleTurnLeaf.angleValue
                    }
                ]

                MushafLeaf {
                    anchors.fill: parent
                    spineSide: "right"
                    page: book.flipDir > 0 ? book.oldRight : book.newRight
                    bookmarkKeys: book.bookmarkKeys
                    interactive: false
                }

                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: Qt.rgba(1, 0.99, 0.95, singleTurnLeaf.curve * 0.12) }
                        GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, singleTurnLeaf.curve * 0.28) }
                    }
                }
            }
        }
    }
}
