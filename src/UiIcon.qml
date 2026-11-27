import QtQuick

// Crisp, mathematically centered HiDPI vector icons rendered with uniform stroke weight
// and optical alignment across the entire app (zero font glyph or emoji inconsistencies).
Item {
    id: root
    property string name: ""
    property color color: theme.uiText
    property int size: 14
    property real strokeWidth: 1.65

    width: size
    height: size

    onNameChanged: canvas.requestPaint()
    onColorChanged: canvas.requestPaint()
    onSizeChanged: canvas.requestPaint()
    onStrokeWidthChanged: canvas.requestPaint()

    // Smooth continuous rotation when displaying the "loading" arc.
    RotationAnimator {
        target: canvas
        from: 0
        to: 360
        duration: 850
        loops: Animation.Infinite
        running: root.visible && root.name === "loading"
        onRunningChanged: {
            if (!running)
                canvas.rotation = 0
        }
    }

    Canvas {
        id: canvas
        anchors.fill: parent
        antialiasing: true
        renderTarget: Canvas.Image

        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()

        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            var w = width
            var h = height
            if (w <= 0 || h <= 0)
                return

            ctx.strokeStyle = root.color.toString()
            ctx.fillStyle = root.color.toString()
            ctx.lineWidth = root.strokeWidth
            ctx.lineCap = "round"
            ctx.lineJoin = "round"

            var cx = w * 0.5
            var cy = h * 0.5

            if (root.name === "play") {
                // Optically centered filled play triangle (+6% right nudge so mass centers in circles).
                var r = Math.min(w, h) * 0.44
                var ox = cx + r * 0.14
                ctx.beginPath()
                ctx.moveTo(ox - r * 0.72, cy - r * 0.86)
                ctx.lineTo(ox + r * 0.92, cy)
                ctx.lineTo(ox - r * 0.72, cy + r * 0.86)
                ctx.closePath()
                ctx.fill()
            } else if (root.name === "pause") {
                // Two crisp mathematically centered rounded vertical bars.
                var barW = Math.max(2.4, w * 0.22)
                var barH = Math.max(8, h * 0.76)
                var gap = Math.max(2.4, w * 0.20)
                var rad = barW * 0.35
                var leftX = cx - gap * 0.5 - barW
                var rightX = cx + gap * 0.5
                var topY = cy - barH * 0.5
                ctx.beginPath()
                ctx.roundedRect(leftX, topY, barW, barH, rad, rad)
                ctx.roundedRect(rightX, topY, barW, barH, rad, rad)
                ctx.fill()
            } else if (root.name === "chevron-left") {
                var d = Math.min(w, h) * 0.26
                ctx.beginPath()
                ctx.moveTo(cx + d * 0.55, cy - d * 1.25)
                ctx.lineTo(cx - d * 0.70, cy)
                ctx.lineTo(cx + d * 0.55, cy + d * 1.25)
                ctx.stroke()
            } else if (root.name === "chevron-right") {
                var d2 = Math.min(w, h) * 0.26
                ctx.beginPath()
                ctx.moveTo(cx - d2 * 0.55, cy - d2 * 1.25)
                ctx.lineTo(cx + d2 * 0.70, cy)
                ctx.lineTo(cx - d2 * 0.55, cy + d2 * 1.25)
                ctx.stroke()
            } else if (root.name === "arrow-left") {
                var a = Math.min(w, h) * 0.32
                ctx.beginPath()
                ctx.moveTo(cx + a, cy)
                ctx.lineTo(cx - a, cy)
                ctx.moveTo(cx - a * 0.15, cy - a * 0.85)
                ctx.lineTo(cx - a, cy)
                ctx.lineTo(cx - a * 0.15, cy + a * 0.85)
                ctx.stroke()
            } else if (root.name === "arrow-right") {
                var a2 = Math.min(w, h) * 0.32
                ctx.beginPath()
                ctx.moveTo(cx - a2, cy)
                ctx.lineTo(cx + a2, cy)
                ctx.moveTo(cx + a2 * 0.15, cy - a2 * 0.85)
                ctx.lineTo(cx + a2, cy)
                ctx.lineTo(cx + a2 * 0.15, cy + a2 * 0.85)
                ctx.stroke()
            } else if (root.name === "close") {
                var c = Math.min(w, h) * 0.29
                ctx.beginPath()
                ctx.moveTo(cx - c, cy - c)
                ctx.lineTo(cx + c, cy + c)
                ctx.moveTo(cx + c, cy - c)
                ctx.lineTo(cx - c, cy + c)
                ctx.stroke()
            } else if (root.name === "star" || root.name === "star-filled") {
                var outerR = Math.min(w, h) * 0.44
                var innerR = outerR * 0.45
                ctx.beginPath()
                for (var i = 0; i < 10; ++i) {
                    var ang = -Math.PI * 0.5 + i * Math.PI / 5.0
                    var rr = (i % 2 === 0) ? outerR : innerR
                    var px = cx + Math.cos(ang) * rr
                    var py = cy + Math.sin(ang) * rr
                    if (i === 0) ctx.moveTo(px, py)
                    else ctx.lineTo(px, py)
                }
                ctx.closePath()
                if (root.name === "star-filled") {
                    ctx.fill()
                } else {
                    ctx.lineWidth = Math.max(1.25, root.strokeWidth * 0.85)
                    ctx.stroke()
                }
            } else if (root.name === "loading") {
                var lr = Math.min(w, h) * 0.36
                ctx.beginPath()
                ctx.arc(cx, cy, lr, 0, Math.PI * 1.45, false)
                ctx.stroke()
            }
        }
    }
}
