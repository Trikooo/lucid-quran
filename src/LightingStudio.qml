import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Non-obscuring floating 360° Lighting & Material Studio drawer (toggle with F4 or Settings -> Appearance).
// Floats cleanly on the right edge with ZERO scrim over the Mushaf so every drag on the 360° Light Dome,
// Kelvin temperature bar, shadow softness, chiaroscuro shaft, or frozen page-flip preview renders live!
Item {
    id: root
    visible: opacity > 0
    enabled: open
    opacity: open ? 1 : 0
    z: 115
    LayoutMirroring.enabled: false

    property bool open: false
    property bool flipFrozen: false
    property real flipProgress: 0.46

    signal closed()
    signal toastRequested(string msg)
    signal freezeFlipRequested(bool frozen, real progress)

    Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

    function show() { open = true }
    function close() {
        if (!open)
            return
        if (flipFrozen) {
            flipFrozen = false
            freezeFlipRequested(false, flipProgress)
        }
        open = false
        closed()
    }
    function toggle() {
        if (open) close()
        else show()
    }

    // Visual Kelvin-to-color helper for the glowing sun orb on the 360° dome.
    function kelvinColor(k) {
        const t = Math.max(0, Math.min(1, (k - 2500) / (9000 - 2500)))
        if (t < 0.42) {
            const u = t / 0.42
            return Qt.rgba(1.0, 0.72 + 0.25 * u, 0.34 + 0.56 * u, 1.0)
        }
        const u = (t - 0.42) / 0.58
        return Qt.rgba(1.0 - 0.26 * u, 0.97 - 0.08 * u, 0.90 + 0.10 * u, 1.0)
    }

    // Compact studio slider with smooth 60fps thumb + coalesced live backend commits
    component StudioSlider: ColumnLayout {
        id: sItem
        property string label: ""
        property real value: 0.5
        property real minVal: 0.0
        property real maxVal: 1.0
        property real stepSize: 0.01
        property string valueText: ""
        property bool kelvinTrack: false
        property bool dimmed: false
        signal committed(real v)

        property real liveVal: value
        onValueChanged: {
            if (!sDrag.pressed)
                liveVal = value
        }

        Layout.fillWidth: true
        spacing: 3
        opacity: dimmed ? 0.42 : 1.0

        Timer {
            id: commitThrottle
            interval: 28
            repeat: false
            onTriggered: sItem.committed(sItem.liveVal)
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Text {
                text: sItem.label
                color: theme.uiText
                font.pixelSize: 12
                font.weight: Font.Medium
                Layout.fillWidth: true
                elide: Text.ElideRight
            }

            Text {
                text: sItem.valueText
                color: theme.uiMuted
                font.pixelSize: 11
                font.bold: true
            }
        }

        Item {
            id: trackBox
            Layout.fillWidth: true
            Layout.preferredHeight: 20

            readonly property real padX: 7
            readonly property real usableW: Math.max(1, width - padX * 2)
            readonly property real norm: Math.max(0, Math.min(1,
                (sItem.liveVal - sItem.minVal) / Math.max(1e-5, sItem.maxVal - sItem.minVal)))

            Rectangle {
                x: trackBox.padX
                y: (parent.height - height) * 0.5
                width: trackBox.usableW
                height: sItem.kelvinTrack ? 6 : 4
                radius: height * 0.5
                color: theme.surfaceRaised
                border.color: theme.surfaceBorder
                border.width: sItem.kelvinTrack ? 0.75 : 1

                gradient: sItem.kelvinTrack ? kelvinGrad : null

                Gradient {
                    id: kelvinGrad
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.00; color: "#ff9b3d" }
                    GradientStop { position: 0.30; color: "#ffd89b" }
                    GradientStop { position: 0.44; color: "#fffaf0" }
                    GradientStop { position: 0.72; color: "#d5e7ff" }
                    GradientStop { position: 1.00; color: "#8dbdff" }
                }

                Rectangle {
                    visible: !sItem.kelvinTrack
                    width: parent.width * trackBox.norm
                    height: parent.height
                    radius: parent.radius
                    color: theme.accent
                }
            }

            Rectangle {
                x: trackBox.padX + trackBox.usableW * trackBox.norm - width * 0.5
                y: (parent.height - height) * 0.5
                width: sDrag.pressed ? 15 : 13
                height: width
                radius: width * 0.5
                color: sItem.kelvinTrack ? root.kelvinColor(sItem.liveVal) : theme.surface
                border.color: sItem.kelvinTrack ? theme.uiText : theme.accent
                border.width: 1.8

                Behavior on width { NumberAnimation { duration: 80 } }
            }

            MouseArea {
                id: sDrag
                anchors.fill: parent
                enabled: !sItem.dimmed
                cursorShape: Qt.PointingHandCursor

                function valAt(mx) {
                    const raw = (mx - trackBox.padX) / trackBox.usableW
                    const clamped = Math.max(0, Math.min(1, raw))
                    const v = sItem.minVal + clamped * (sItem.maxVal - sItem.minVal)
                    return Math.round(v / sItem.stepSize) * sItem.stepSize
                }

                onPressed: (mouse) => {
                    sItem.liveVal = valAt(mouse.x)
                    sItem.committed(sItem.liveVal)
                }
                onPositionChanged: (mouse) => {
                    if (!pressed)
                        return
                    const nv = valAt(mouse.x)
                    if (Math.abs(nv - sItem.liveVal) >= sItem.stepSize * 0.5) {
                        sItem.liveVal = nv
                        if (!commitThrottle.running)
                            commitThrottle.start()
                    }
                }
                onReleased: {
                    commitThrottle.stop()
                    sItem.committed(sItem.liveVal)
                }
            }
        }
    }

    component SectionHeader: Text {
        Layout.fillWidth: true
        Layout.topMargin: 6
        color: theme.uiMuted
        font.pixelSize: 10
        font.bold: true
        font.letterSpacing: 0.9
    }

    // Floating right-docked Studio card (zero screen dimming so you see true book lighting!)
    Rectangle {
        id: panel
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        anchors.margins: 14
        width: Math.min(parent.width - 28, 326)
        radius: Math.max(10, Math.min(12, theme.panelRadius))
        color: Qt.alpha(theme.surface, theme.isDark ? 0.94 : 0.96)
        border.color: theme.surfaceBorder
        border.width: 1
        clip: true
        transform: Translate {
            x: root.open ? 0 : 28
            Behavior on x { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
        }

        // Prevent clicks inside the Studio panel from passing through to the book below.
        MouseArea { anchors.fill: parent }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // -------- TOP BAR --------
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 14
                Layout.rightMargin: 10
                Layout.topMargin: 11
                Layout.bottomMargin: 9
                spacing: 7

                Text {
                    text: qsTr("Lighting Studio")
                    color: theme.uiText
                    font.pixelSize: 14
                    font.bold: true
                }

                Kbd { keys: ["F4"]; compact: true }

                Item { Layout.fillWidth: true }

                // Freeze mid-flip preview button so user can inspect page-flip shadows live!
                Rectangle {
                    Layout.preferredWidth: freezeLbl.implicitWidth + 14
                    Layout.preferredHeight: 24
                    radius: 6
                    color: root.flipFrozen ? theme.accent : (freezeH.hovered ? theme.surfaceRaised : "transparent")
                    border.color: root.flipFrozen ? theme.accent : theme.surfaceBorder
                    border.width: 1
                    HoverHandler { id: freezeH }

                    Text {
                        id: freezeLbl
                        anchors.centerIn: parent
                        text: root.flipFrozen ? qsTr("Unfreeze") : qsTr("Freeze flip")
                        color: root.flipFrozen ? theme.accentForeground : theme.uiText
                        font.pixelSize: 11
                        font.bold: root.flipFrozen
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            root.flipFrozen = !root.flipFrozen
                            root.freezeFlipRequested(root.flipFrozen, root.flipProgress)
                        }
                    }
                }

                Rectangle {
                    Layout.preferredWidth: 26
                    Layout.preferredHeight: 26
                    radius: 6
                    color: closeH.hovered ? theme.surfaceRaised : "transparent"
                    border.color: closeH.hovered ? theme.surfaceBorder : "transparent"
                    border.width: 1
                    HoverHandler { id: closeH }

                    UiIcon {
                        anchors.centerIn: parent
                        name: "close"
                        size: 11
                        color: closeH.hovered ? theme.uiText : theme.uiMuted
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.close()
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.surfaceBorder; opacity: 0.75 }

            // -------- SCROLLABLE TUNER BODY --------
            Flickable {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: width
                contentHeight: bodyCol.implicitHeight + 24
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                ColumnLayout {
                    id: bodyCol
                    x: 14
                    y: 10
                    width: parent.width - 28
                    spacing: 9

                    // Optional frozen-flip scrubber when Freeze flip is ON
                    Rectangle {
                        visible: root.flipFrozen
                        Layout.fillWidth: true
                        Layout.preferredHeight: flipCol.implicitHeight + 14
                        radius: 8
                        color: theme.surfaceRaised
                        border.color: theme.accent
                        border.width: 1

                        ColumnLayout {
                            id: flipCol
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 2

                            StudioSlider {
                                label: qsTr("Frozen flip angle")
                                value: root.flipProgress
                                minVal: 0.08
                                maxVal: 0.92
                                stepSize: 0.01
                                valueText: Math.round(liveVal * 100) + "%"
                                onCommitted: (v) => {
                                    root.flipProgress = v
                                    root.freezeFlipRequested(true, v)
                                }
                            }
                        }
                    }

                    // -------- 1. 360° LIGHT DOME CIRCLE --------
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Text {
                            text: qsTr("LIGHT POSITION (360° DOME)")
                            color: theme.uiMuted
                            font.pixelSize: 10
                            font.bold: true
                            font.letterSpacing: 0.8
                            Layout.fillWidth: true
                        }

                        Text {
                            text: Math.round(domePad.liveAz) + "° · El " + Math.round(domePad.liveEl) + "°"
                            color: theme.uiText
                            font.pixelSize: 11
                            font.bold: true
                        }
                    }

                    Item {
                        id: domePad
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: 164
                        Layout.preferredHeight: 164

                        property real liveAz: backend.lightAzimuth
                        property real liveEl: backend.lightElevation

                        Connections {
                            target: backend
                            function onLightingChanged() {
                                if (!domeMouse.pressed) {
                                    domePad.liveAz = backend.lightAzimuth
                                    domePad.liveEl = backend.lightElevation
                                    domeCanvas.requestPaint()
                                }
                            }
                        }

                        Timer {
                            id: domeThrottle
                            interval: 28
                            repeat: false
                            onTriggered: backend.setLightAngles(domePad.liveAz, domePad.liveEl)
                        }

                        readonly property real cx: width * 0.5
                        readonly property real cy: height * 0.5
                        readonly property real maxR: width * 0.5 - 15
                        readonly property real rNorm: Math.max(0, Math.min(1, (85.0 - liveEl) / (85.0 - 12.0)))
                        readonly property real azRad: liveAz * Math.PI / 180.0
                        readonly property real orbX: cx + rNorm * maxR * Math.cos(azRad)
                        readonly property real orbY: cy + rNorm * maxR * Math.sin(azRad)
                        readonly property color orbColor: root.kelvinColor(backend.lightTemperature)

                        onOrbXChanged: domeCanvas.requestPaint()
                        onOrbYChanged: domeCanvas.requestPaint()
                        onOrbColorChanged: domeCanvas.requestPaint()

                        Canvas {
                            id: domeCanvas
                            anchors.fill: parent
                            onPaint: {
                                const ctx = getContext("2d")
                                ctx.clearRect(0, 0, width, height)
                                const cx = domePad.cx
                                const cy = domePad.cy
                                const R = domePad.maxR

                                // Subtle dome bowl fill
                                const grad = ctx.createRadialGradient(domePad.orbX, domePad.orbY, 2, cx, cy, R * 1.25)
                                const oc = domePad.orbColor
                                grad.addColorStop(0, Qt.rgba(oc.r, oc.g, oc.b, theme.isDark ? 0.28 : 0.24))
                                grad.addColorStop(0.55, Qt.rgba(oc.r, oc.g, oc.b, 0.05))
                                grad.addColorStop(1, theme.isDark ? "rgba(0,0,0,0.22)" : "rgba(0,0,0,0.05)")
                                ctx.beginPath()
                                ctx.arc(cx, cy, R, 0, Math.PI * 2)
                                ctx.fillStyle = grad
                                ctx.fill()

                                // Concentric elevation rings (overhead -> mid -> low raking)
                                ctx.strokeStyle = theme.isDark ? "rgba(255,255,255,0.14)" : "rgba(0,0,0,0.13)"
                                ctx.lineWidth = 1
                                for (let ring = 1; ring <= 3; ++ring) {
                                    ctx.beginPath()
                                    ctx.arc(cx, cy, R * (ring / 3.0), 0, Math.PI * 2)
                                    ctx.stroke()
                                }

                                // Hairline crosshairs
                                ctx.strokeStyle = theme.isDark ? "rgba(255,255,255,0.09)" : "rgba(0,0,0,0.09)"
                                ctx.beginPath()
                                ctx.moveTo(cx - R, cy); ctx.lineTo(cx + R, cy)
                                ctx.moveTo(cx, cy - R); ctx.lineTo(cx, cy + R)
                                ctx.stroke()

                                // Mini open-book icon at dome center
                                ctx.strokeStyle = theme.isDark ? "rgba(255,255,255,0.34)" : "rgba(0,0,0,0.32)"
                                ctx.lineWidth = 1.2
                                ctx.strokeRect(cx - 11, cy - 8, 11, 16)
                                ctx.strokeRect(cx, cy - 8, 11, 16)

                                // Direction ray from glowing orb toward book center
                                ctx.strokeStyle = Qt.rgba(oc.r, oc.g, oc.b, 0.85)
                                ctx.lineWidth = 1.8
                                ctx.beginPath()
                                ctx.moveTo(domePad.orbX, domePad.orbY)
                                ctx.lineTo(cx, cy)
                                ctx.stroke()
                            }
                        }

                        // Cardinal compass letters around rim
                        Text { text: "T"; anchors.horizontalCenter: parent.horizontalCenter; y: 0; color: theme.uiMuted; font.pixelSize: 9; font.bold: true }
                        Text { text: "B"; anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom; color: theme.uiMuted; font.pixelSize: 9; font.bold: true }
                        Text { text: "L"; x: 2; anchors.verticalCenter: parent.verticalCenter; color: theme.uiMuted; font.pixelSize: 9; font.bold: true }
                        Text { text: "R"; anchors.right: parent.right; anchors.rightMargin: 1; anchors.verticalCenter: parent.verticalCenter; color: theme.uiMuted; font.pixelSize: 9; font.bold: true }

                        // Draggable glowing sun orb
                        Rectangle {
                            x: domePad.orbX - width * 0.5
                            y: domePad.orbY - height * 0.5
                            width: domeMouse.pressed ? 20 : 17
                            height: width
                            radius: width * 0.5
                            color: domePad.orbColor
                            border.color: theme.isDark ? "#ffffff" : "#2c2720"
                            border.width: 2

                            Behavior on width { NumberAnimation { duration: 80 } }
                        }

                        MouseArea {
                            id: domeMouse
                            anchors.fill: parent
                            cursorShape: Qt.OpenHandCursor

                            function updateFromPoint(mx, my) {
                                const dx = mx - domePad.cx
                                const dy = my - domePad.cy
                                const dist = Math.hypot(dx, dy)
                                const rNorm = Math.max(0, Math.min(1, dist / domePad.maxR))
                                let az = Math.atan2(dy, dx) * 180.0 / Math.PI
                                if (az < 0) az += 360.0
                                const el = 85.0 - rNorm * (85.0 - 12.0)
                                domePad.liveAz = az
                                domePad.liveEl = el
                            }

                            onPressed: (mouse) => {
                                cursorShape = Qt.ClosedHandCursor
                                updateFromPoint(mouse.x, mouse.y)
                                backend.setLightAngles(domePad.liveAz, domePad.liveEl)
                            }
                            onPositionChanged: (mouse) => {
                                if (!pressed)
                                    return
                                updateFromPoint(mouse.x, mouse.y)
                                if (!domeThrottle.running)
                                    domeThrottle.start()
                            }
                            onReleased: {
                                cursorShape = Qt.OpenHandCursor
                                domeThrottle.stop()
                                backend.setLightAngles(domePad.liveAz, domePad.liveEl)
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Center = overhead · Outer rim = low side-raking shadows")
                        color: theme.uiMuted
                        font.pixelSize: 10
                        horizontalAlignment: Text.AlignHCenter
                    }

                    // Quick cardinal presets
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Repeater {
                            model: [
                                { dir: 1, label: "L" },
                                { dir: 0, label: "TL" },
                                { dir: 2, label: "Top" },
                                { dir: 4, label: "TR" },
                                { dir: 3, label: "R" }
                            ]

                            delegate: Rectangle {
                                id: pBtn
                                required property var modelData
                                readonly property bool selected: backend.lightDirection === modelData.dir
                                Layout.fillWidth: true
                                Layout.preferredHeight: 24
                                radius: 5
                                color: selected ? theme.accent : (pH.hovered ? theme.surfaceRaised : "transparent")
                                border.color: selected ? theme.accent : theme.surfaceBorder
                                border.width: 1
                                HoverHandler { id: pH }

                                Text {
                                    anchors.centerIn: parent
                                    text: pBtn.modelData.label
                                    color: pBtn.selected ? theme.accentForeground : theme.uiText
                                    font.pixelSize: 11
                                    font.bold: pBtn.selected
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.lightDirection = pBtn.modelData.dir
                                }
                            }
                        }
                    }

                    // -------- 2. COLOR & EXPOSURE --------
                    SectionHeader { text: qsTr("COLOR & EXPOSURE") }

                    StudioSlider {
                        label: qsTr("Light temperature")
                        value: backend.lightTemperature
                        minVal: 2500
                        maxVal: 9000
                        stepSize: 50
                        kelvinTrack: true
                        valueText: Math.round(liveVal) + "K"
                        onCommitted: (v) => backend.lightTemperature = v
                    }

                    StudioSlider {
                        label: qsTr("Direct intensity")
                        value: backend.directIntensity
                        minVal: 0.40
                        maxVal: 1.60
                        stepSize: 0.02
                        valueText: Math.round(liveVal * 100) + "%"
                        onCommitted: (v) => backend.directIntensity = v
                    }

                    StudioSlider {
                        label: qsTr("Ambient fill")
                        value: backend.ambientFill
                        minVal: 0.15
                        maxVal: 0.85
                        stepSize: 0.01
                        valueText: Math.round(liveVal * 100) + "%"
                        onCommitted: (v) => backend.ambientFill = v
                    }

                    // -------- 3. SHADOWS & SPINE 3D --------
                    SectionHeader { text: qsTr("SHADOWS & SPINE") }

                    StudioSlider {
                        label: qsTr("Shadow softness")
                        value: backend.shadowSoftness
                        minVal: 0.0
                        maxVal: 1.0
                        stepSize: 0.02
                        valueText: liveVal < 0.12 ? qsTr("Hard") : (liveVal > 0.88 ? qsTr("Soft") : Math.round(liveVal * 100) + "%")
                        onCommitted: (v) => backend.shadowSoftness = v
                    }

                    StudioSlider {
                        label: qsTr("Shadow warmth")
                        value: backend.shadowWarmth
                        minVal: 0.0
                        maxVal: 1.60
                        stepSize: 0.05
                        valueText: liveVal < 0.05 ? qsTr("Neutral") : Math.round(liveVal * 100) + "%"
                        onCommitted: (v) => backend.shadowWarmth = v
                    }

                    StudioSlider {
                        label: qsTr("Spine arch depth")
                        value: backend.spineDepth
                        minVal: 0.0
                        maxVal: 1.80
                        stepSize: 0.05
                        valueText: Math.round(liveVal * 100) + "%"
                        onCommitted: (v) => backend.spineDepth = v
                    }

                    StudioSlider {
                        label: qsTr("Crease darkness")
                        value: backend.creaseDarkness
                        minVal: 0.0
                        maxVal: 1.0
                        stepSize: 0.02
                        valueText: Math.round(liveVal * 100) + "%"
                        onCommitted: (v) => backend.creaseDarkness = v
                    }

                    StudioSlider {
                        label: qsTr("Inter-page bounce")
                        value: backend.interPageBounce
                        minVal: 0.0
                        maxVal: 1.60
                        stepSize: 0.05
                        valueText: Math.round(liveVal * 100) + "%"
                        onCommitted: (v) => backend.interPageBounce = v
                    }

                    // -------- 4. CHIAROSCURO WINDOW BEAM --------
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 6
                        spacing: 8

                        Text {
                            text: qsTr("CHIAROSCURO BEAM")
                            color: theme.uiMuted
                            font.pixelSize: 10
                            font.bold: true
                            font.letterSpacing: 0.8
                            Layout.fillWidth: true
                        }

                        Rectangle {
                            Layout.preferredWidth: 36
                            Layout.preferredHeight: 20
                            radius: 10
                            color: backend.chiaroscuro ? theme.accent : theme.surfaceRaised
                            border.color: backend.chiaroscuro ? theme.accent : theme.surfaceBorder
                            border.width: 1

                            Rectangle {
                                width: 14; height: 14; radius: 7
                                anchors.verticalCenter: parent.verticalCenter
                                x: backend.chiaroscuro ? (parent.width - width - 3) : 3
                                color: backend.chiaroscuro ? theme.accentForeground : theme.uiMuted
                                Behavior on x { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.toggleChiaroscuro()
                            }
                        }
                    }

                    StudioSlider {
                        label: qsTr("Beam contrast")
                        value: backend.beamContrast
                        minVal: 0.0
                        maxVal: 1.0
                        stepSize: 0.02
                        dimmed: !backend.chiaroscuro
                        valueText: Math.round(liveVal * 100) + "%"
                        onCommitted: (v) => backend.beamContrast = v
                    }

                    StudioSlider {
                        label: qsTr("Beam width")
                        value: backend.beamWidth
                        minVal: 0.08
                        maxVal: 0.65
                        stepSize: 0.01
                        dimmed: !backend.chiaroscuro
                        valueText: Math.round(liveVal * 100) + "%"
                        onCommitted: (v) => backend.beamWidth = v
                    }

                    StudioSlider {
                        label: qsTr("Beam edge softness")
                        value: backend.beamSoftness
                        minVal: 0.01
                        maxVal: 0.32
                        stepSize: 0.005
                        dimmed: !backend.chiaroscuro
                        valueText: Math.round(liveVal * 100) + "%"
                        onCommitted: (v) => backend.beamSoftness = v
                    }

                    StudioSlider {
                        label: qsTr("Beam position")
                        value: backend.beamOffset
                        minVal: -0.55
                        maxVal: 0.55
                        stepSize: 0.02
                        dimmed: !backend.chiaroscuro
                        valueText: (liveVal >= 0 ? "+" : "") + Math.round(liveVal * 100) + "%"
                        onCommitted: (v) => backend.beamOffset = v
                    }

                    // -------- 5. PAPER & SURFACE --------
                    SectionHeader { text: qsTr("PAPER & SURFACE") }

                    StudioSlider {
                        label: qsTr("Paper grain")
                        value: backend.paperTextureIntensity
                        minVal: 0.0
                        maxVal: 1.0
                        stepSize: 0.05
                        valueText: liveVal <= 0.005 ? qsTr("Off") : Math.round(liveVal * 100) + "%"
                        onCommitted: (v) => backend.paperTextureIntensity = v
                    }

                    StudioSlider {
                        label: qsTr("Paper sheen")
                        value: backend.paperSheen
                        minVal: 0.0
                        maxVal: 2.0
                        stepSize: 0.05
                        valueText: Math.round(liveVal * 100) + "%"
                        onCommitted: (v) => backend.paperSheen = v
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.surfaceBorder; opacity: 0.75 }

            // -------- STICKY FOOTER (RESET + COPY JSON) --------
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: 10
                spacing: 8

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 30
                    radius: 7
                    color: resetH.hovered ? theme.surfaceRaised : "transparent"
                    border.color: theme.surfaceBorder
                    border.width: 1
                    HoverHandler { id: resetH }

                    Text {
                        anchors.centerIn: parent
                        text: qsTr("Reset defaults")
                        color: theme.uiText
                        font.pixelSize: 12
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            backend.resetLightingDefaults()
                            root.toastRequested(qsTr("Lighting defaults restored"))
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 30
                    radius: 7
                    color: copyH.hovered ? Qt.lighter(theme.accent, 1.08) : theme.accent
                    HoverHandler { id: copyH }

                    Text {
                        anchors.centerIn: parent
                        text: qsTr("Copy preset JSON")
                        color: theme.accentForeground
                        font.pixelSize: 12
                        font.bold: true
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (backend.copyLightingPresetJson())
                                root.toastRequested(qsTr("Copied lighting preset JSON"))
                        }
                    }
                }
            }
        }
    }
}
