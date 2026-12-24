import QtQuick
import Cutora

// Editable curve through points {x: 0..1, y: from..to}. Click adds a point,
// double-click removes it, dragging moves it.
Item {
    id: c
    property var points: []
    property real from: 0
    property real to: 1
    property bool logarithmic: false
    property bool smooth_: true
    property color ink: Theme.accent
    property real marker: -1     // 0..1, a vertical line
    property var samples: null   // function(x) -> y for drawing, optional
    signal edited(var points)
    signal gestureStarted()
    signal gestureEnded()
    implicitHeight: 150

    function toUnit(v) { return logarithmic ? Math.log(v / from) / Math.log(to / from) : (v - from) / (to - from) }
    function toValue(u) { return logarithmic ? from * Math.pow(to / from, u) : from + u * (to - from) }
    function px(p) { return Qt.point(p.x * width, (1 - toUnit(p.y)) * height) }
    onPointsChanged: view.requestPaint()
    onInkChanged: view.requestPaint()
    onMarkerChanged: view.requestPaint()

    Rectangle { anchors.fill: parent; color: Theme.field; radius: 3; border.color: Theme.line }
    Canvas {
        id: view
        anchors.fill: parent
        function curve(p) { // monotone cubic, like the engine
            const n = p.length, d = [], m = []
            for (let i = 0; i < n - 1; ++i) d.push((p[i + 1].y - p[i].y) / Math.max(1e-6, p[i + 1].x - p[i].x))
            for (let i = 0; i < n; ++i) m.push(i === 0 ? d[0] : i === n - 1 ? d[n - 2] : d[i - 1] * d[i] <= 0 ? 0 : 2 * d[i - 1] * d[i] / (d[i - 1] + d[i]))
            return x => {
                if (x <= p[0].x) return p[0].y
                if (x >= p[n - 1].x) return p[n - 1].y
                let i = 0
                while (x > p[i + 1].x) ++i
                const h = p[i + 1].x - p[i].x, t = (x - p[i].x) / h
                return (1 + 2 * t) * (1 - t) * (1 - t) * p[i].y + t * (1 - t) * (1 - t) * h * m[i] + t * t * (3 - 2 * t) * p[i + 1].y + t * t * (t - 1) * h * m[i + 1]
            }
        }
        onPaint: {
            const g = getContext("2d")
            g.reset()
            g.strokeStyle = Theme.line
            g.lineWidth = 1
            for (let i = 1; i < 4; ++i) {
                g.beginPath(); g.moveTo(Math.round(width * i / 4) + .5, 0); g.lineTo(Math.round(width * i / 4) + .5, height); g.stroke()
                g.beginPath(); g.moveTo(0, Math.round(height * i / 4) + .5); g.lineTo(width, Math.round(height * i / 4) + .5); g.stroke()
            }
            if (c.marker >= 0) { g.strokeStyle = Theme.faint; g.beginPath(); g.moveTo(c.marker * width, 0); g.lineTo(c.marker * width, height); g.stroke() }
            const p = c.points
            if (!p || p.length < 2) return
            g.strokeStyle = c.ink
            g.lineWidth = 1.6
            g.beginPath()
            const f = c.smooth_ ? curve(p) : null
            if (f) for (let x = 0; x <= width; x += 2) { const y = (1 - c.toUnit(f(x / width))) * height; x ? g.lineTo(x, y) : g.moveTo(x, y) }
            else { g.moveTo(0, c.px(p[0]).y); for (const q of p) g.lineTo(c.px(q).x, c.px(q).y); g.lineTo(width, c.px(p[p.length - 1]).y) }
            g.stroke()
        }
        Connections { target: Theme; function onDarkChanged() { view.requestPaint() } }
    }
    Repeater {
        model: c.points ? c.points.length : 0
        Rectangle {
            required property int index
            readonly property point at: index < c.points.length ? c.px(c.points[index]) : Qt.point(0, 0)
            x: at.x - 4.5; y: at.y - 4.5; width: 9; height: 9; radius: 4.5
            color: area.held === index ? c.ink : Theme.panel
            border.color: c.ink; border.width: 1.5
        }
    }
    MouseArea {
        id: area
        preventStealing: true // the panel around it scrolls
        anchors.fill: parent
        anchors.margins: -4
        property int held: -1
        function copy() { return c.points.map(p => ({ x: p.x, y: p.y })) }
        function nearest(m) {
            let best = -1, d = 11
            for (let i = 0; i < c.points.length; ++i) {
                const p = c.px(c.points[i]), e = Math.hypot(p.x - (m.x - 4), p.y - (m.y - 4))
                if (e < d) { d = e; best = i }
            }
            return best
        }
        onPressed: m => {
            c.gestureStarted()
            held = nearest(m)
            if (held < 0) {
                const p = copy(), x = Math.max(0, Math.min(1, (m.x - 4) / c.width))
                let i = 0
                while (i < p.length && p[i].x < x) ++i
                p.splice(i, 0, { x: x, y: c.toValue(Math.max(0, Math.min(1, 1 - (m.y - 4) / c.height))) })
                held = i
                c.edited(p)
            }
        }
        onPositionChanged: m => {
            if (held < 0) return
            const p = copy()
            const lo = held > 0 ? p[held - 1].x + 0.01 : 0, hi = held < p.length - 1 ? p[held + 1].x - 0.01 : 1
            // The ends stay at the edges.
            p[held].x = held === 0 ? 0 : held === p.length - 1 ? 1 : Math.max(lo, Math.min(hi, (m.x - 4) / c.width))
            p[held].y = c.toValue(Math.max(0, Math.min(1, 1 - (m.y - 4) / c.height)))
            c.edited(p)
        }
        onReleased: { held = -1; c.gestureEnded() }
        onDoubleClicked: m => {
            const i = nearest(m)
            if (i > 0 && i < c.points.length - 1) { const p = copy(); p.splice(i, 1); c.edited(p) }
        }
    }
}
