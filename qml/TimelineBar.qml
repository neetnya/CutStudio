import QtQuick
import QtQuick.Controls

Item {
    id: root
    implicitHeight: zoom > 1.01 ? 82 : 68

    property double duration: 0
    property double currentTime: 0
    property var keyframes: []
    property double zoom: 1.0
    property double scrollOffset: 0.0

    signal scrubRequested(double seconds)
    signal seekCommitted(double seconds)

    property bool isDragging: dragMode !== 0
    property int dragMode: 0 // 0=None, 1=Seek, 2=ResizeStart, 3=ResizeEnd
    property double dragPreviewTime: 0
    property double lastScrubMs: 0
    property double seekLockTime: 0
    property double seekLockUntilMs: 0

    // Canvas ONLY repaints when static timeline geometry changes (ZERO repaints during playback!)
    onDurationChanged: canvas.requestPaint()
    onKeyframesChanged: canvas.requestPaint()
    onZoomChanged: {
        clampScroll()
        canvas.requestPaint()
    }
    onScrollOffsetChanged: canvas.requestPaint()
    onWidthChanged: canvas.requestPaint()

    Connections {
        target: app.segments
        function onSegmentsModified() { canvas.requestPaint() }
        function onSelectedIndexChanged() { canvas.requestPaint() }
        function onCountChanged() { canvas.requestPaint() }
    }

    function clampScroll() {
        var maxOff = Math.max(0.0, 1.0 - 1.0 / zoom)
        if (scrollOffset > maxOff) scrollOffset = maxOff
        if (scrollOffset < 0.0) scrollOffset = 0.0
    }

    function timeToX(sec) {
        if (duration <= 0) return 6
        var pad = 6
        var trackW = Math.max(1, width - pad * 2)
        var norm = sec / duration
        var viewSpan = 1.0 / zoom
        var rel = (norm - scrollOffset) / viewSpan
        return pad + rel * trackW
    }

    function xToTime(x) {
        if (duration <= 0) return 0
        var pad = 6
        var trackW = Math.max(1, width - pad * 2)
        var rel = Math.max(0, Math.min(1, (x - pad) / trackW))
        var norm = scrollOffset + rel / zoom
        return Math.max(0, Math.min(duration, norm * duration))
    }

    function fireThrottledScrub(sec) {
        var now = Date.now()
        if (now - lastScrubMs >= 75) {
            lastScrubMs = now
            scrubRequested(sec)
        }
    }

    // Static layer: ruler + track + keyframes + segments
    Canvas {
        id: canvas
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 64

        onPaint: {
            var ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)

            var pad = 6
            var trackTop = 18
            var trackH = 40
            var trackW = Math.max(1, width - pad * 2)

            // 1. Subtle time ruler
            if (duration > 0) {
                var ticks = Math.max(6, Math.min(14, Math.floor(trackW / 110)))
                ctx.font = "10px Consolas"
                ctx.fillStyle = "#6B768B"
                ctx.strokeStyle = "#242B3C"
                ctx.lineWidth = 1
                var viewStart = scrollOffset * duration
                var viewDur = duration / zoom
                for (var i = 0; i <= ticks; i++) {
                    var t = viewStart + (viewDur * i / ticks)
                    var x = pad + (trackW * i / ticks)
                    ctx.beginPath()
                    ctx.moveTo(x, 14)
                    ctx.lineTo(x, 18)
                    ctx.stroke()

                    var lbl = app.formatTime(t).substring(0, 8)
                    var tw = ctx.measureText(lbl).width
                    var drawX = Math.max(pad, Math.min(width - pad - tw, x - tw / 2))
                    ctx.fillText(lbl, drawX, 11)
                }
            }

            // 2. Track bed
            ctx.fillStyle = "#171B26"
            ctx.strokeStyle = "#262D3F"
            ctx.lineWidth = 1
            ctx.beginPath()
            ctx.roundedRect(pad, trackTop, trackW, trackH, 6, 6)
            ctx.fill()
            ctx.stroke()

            ctx.save()
            ctx.beginPath()
            ctx.roundedRect(pad, trackTop, trackW, trackH, 6, 6)
            ctx.clip()

            // 3. Keyframe ticks
            if (duration > 0 && keyframes && keyframes.length > 0) {
                ctx.strokeStyle = "rgba(250, 204, 21, 0.35)"
                ctx.lineWidth = 1
                var lastX = -10
                for (var k = 0; k < keyframes.length; k++) {
                    var kx = timeToX(keyframes[k])
                    if (kx < pad - 2 || kx > width - pad + 2) continue
                    if (kx - lastX < 3.0) continue
                    ctx.beginPath()
                    ctx.moveTo(kx, trackTop + 2)
                    ctx.lineTo(kx, trackTop + 9)
                    ctx.stroke()
                    lastX = kx
                }
            }

            // 4. Colored segments
            if (duration > 0) {
                var segs = app.segments.toVariantList()
                var selIdx = app.segments.selectedIndex
                for (var s = 0; s < segs.length; s++) {
                    var seg = segs[s]
                    var x1 = timeToX(seg.start)
                    var x2 = timeToX(seg.end)
                    if (x2 < pad || x1 > width - pad) continue
                    var sw = Math.max(4, x2 - x1)
                    var isSel = (s === selIdx)

                    ctx.globalAlpha = seg.enabled ? (isSel ? 0.42 : 0.22) : 0.08
                    ctx.fillStyle = seg.color
                    ctx.fillRect(x1, trackTop + 1, sw, trackH - 2)

                    // Top accent bar
                    ctx.globalAlpha = seg.enabled ? 0.95 : 0.35
                    ctx.fillStyle = seg.color
                    ctx.fillRect(x1, trackTop + 1, sw, isSel ? 3 : 2)

                    if (isSel) {
                        ctx.strokeStyle = "#E2E8F0"
                        ctx.lineWidth = 1.5
                        ctx.strokeRect(x1 + 0.5, trackTop + 1.5, sw - 1, trackH - 3)
                    }

                    if (sw > 42) {
                        ctx.fillStyle = "#F8FAFC"
                        ctx.font = "bold 11px 'Microsoft YaHei UI'"
                        ctx.fillText(seg.name, x1 + 8, trackTop + trackH / 2 + 4)
                    }

                    if (isSel) {
                        ctx.fillStyle = "#FFFFFF"
                        ctx.fillRect(x1 - 2, trackTop + 2, 4, trackH - 4)
                        ctx.fillRect(x2 - 2, trackTop + 2, 4, trackH - 4)
                    }
                    ctx.globalAlpha = 1.0
                }
            }

            ctx.restore()
        }
    }

    // GPU-accelerated Playhead (moves at 60fps with ZERO Canvas repaint!)
    Item {
        id: playhead
        visible: duration > 0 && px >= 4 && px <= root.width - 4
        property double activeTime: {
            if (root.isDragging) return root.dragPreviewTime
            if (Date.now() < root.seekLockUntilMs && Math.abs(root.currentTime - root.seekLockTime) > 0.35)
                return root.seekLockTime
            return root.currentTime
        }
        property double px: root.timeToX(activeTime)
        x: px - 6
        y: 12
        width: 12
        height: 50
        z: 5

        // Red cap
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            width: 10; height: 6; radius: 2
            color: "#EF4444"
        }
        // Crisp vertical needle
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top; anchors.topMargin: 5
            width: 2; height: 45
            color: "#EF4444"
        }
    }

    MouseArea {
        anchors.fill: canvas
        hoverEnabled: true
        cursorShape: {
            if (dragMode === 2 || dragMode === 3) return Qt.SizeHorCursor
            if (duration > 0 && app.segments.selectedIndex >= 0) {
                var segs = app.segments.toVariantList()
                var sel = segs[app.segments.selectedIndex]
                if (sel) {
                    var sx1 = timeToX(sel.start)
                    var sx2 = timeToX(sel.end)
                    if (Math.abs(mouseX - sx1) <= 8 || Math.abs(mouseX - sx2) <= 8)
                        return Qt.SizeHorCursor
                }
            }
            return Qt.PointingHandCursor
        }

        onWheel: (wheel) => {
            if (duration <= 0) return
            var mouseTime = xToTime(wheel.x)
            var factor = wheel.angleDelta.y > 0 ? 1.25 : 0.8
            var newZoom = Math.max(1.0, Math.min(30.0, zoom * factor))
            var pad = 6
            var trackW = Math.max(1, width - pad * 2)
            var rel = Math.max(0, Math.min(1, (wheel.x - pad) / trackW))
            zoom = newZoom
            scrollOffset = (mouseTime / duration) - rel / zoom
            clampScroll()
        }

        onPressed: (mouse) => {
            if (duration <= 0) return
            lastScrubMs = Date.now()
            var segs = app.segments.toVariantList()
            var selIdx = app.segments.selectedIndex

            if (selIdx >= 0 && selIdx < segs.length) {
                var sx1 = timeToX(segs[selIdx].start)
                var sx2 = timeToX(segs[selIdx].end)
                if (Math.abs(mouse.x - sx1) <= 8) {
                    dragMode = 2
                    dragPreviewTime = segs[selIdx].start
                    return
                }
                if (Math.abs(mouse.x - sx2) <= 8) {
                    dragMode = 3
                    dragPreviewTime = segs[selIdx].end
                    return
                }
            }

            var t = xToTime(mouse.x)
            for (var i = 0; i < segs.length; i++) {
                if (t >= segs[i].start && t <= segs[i].end && i !== selIdx) {
                    app.segments.selectedIndex = i
                    break
                }
            }

            dragMode = 1
            dragPreviewTime = t
        }

        onPositionChanged: (mouse) => {
            if (dragMode === 0 || duration <= 0) return
            var t = xToTime(mouse.x)
            if (dragMode === 1) {
                dragPreviewTime = t
                fireThrottledScrub(t)
            } else if (dragMode === 2) {
                app.segments.setSegmentStart(app.segments.selectedIndex, t)
                dragPreviewTime = t
                fireThrottledScrub(t)
            } else if (dragMode === 3) {
                app.segments.setSegmentEnd(app.segments.selectedIndex, t, duration)
                dragPreviewTime = t
                fireThrottledScrub(t)
            }
        }

        onReleased: {
            if (dragMode !== 0) {
                var commit = dragPreviewTime
                seekLockTime = commit
                seekLockUntilMs = Date.now() + 260
                dragMode = 0
                seekCommitted(commit)
            }
        }
    }

    // Sleek pan slider when zoomed in
    DarkSlider {
        visible: zoom > 1.01
        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
        anchors.leftMargin: 6; anchors.rightMargin: 6
        height: 14
        from: 0
        to: Math.max(0.001, 1.0 - 1.0 / zoom)
        value: scrollOffset
        onMoved: scrollOffset = value
    }
}
