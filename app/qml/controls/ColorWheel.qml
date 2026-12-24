import QtQuick
import QtQuick.Layouts
import Cutora

// Colour balance for one brightness range, stored as three offsets.
ColumnLayout {
    id: w
    property string pid          // lift, gamma or gain
    property string label
    readonly property var rgb: { Studio.valueTick; return ["R", "G", "B"].map(c => Studio.param(pid + c)) }
    readonly property real level: (rgb[0] + rgb[1] + rgb[2]) / 3
    readonly property real cx: rgb[0] - (rgb[1] + rgb[2]) / 2
    readonly property real cy: (rgb[1] - rgb[2]) * 0.866
    spacing: 2
    function push(level, x, y) {
        const v = {}, clip = n => Math.max(-1, Math.min(1, n))
        v[pid + "R"] = clip(level + x * 2 / 3)
        v[pid + "G"] = clip(level - x / 3 + y / 1.732)
        v[pid + "B"] = clip(level - x / 3 - y / 1.732)
        Studio.setParams(v)
    }
    Label { text: w.label; color: Theme.dim; font.pixelSize: Theme.small; Layout.alignment: Qt.AlignHCenter }
    Item {
        id: disc
        objectName: "wheel:" + w.pid
        Layout.alignment: Qt.AlignHCenter
        implicitWidth: 76; implicitHeight: 76
        Canvas {
            anchors.fill: parent
            onPaint: {
                const g = getContext("2d"), r = width / 2
                for (let a = 0; a < 360; a += 3) {
                    g.beginPath(); g.moveTo(r, r); g.arc(r, r, r - 1, -(a + 3.5) * Math.PI / 180, -a * Math.PI / 180); g.closePath()
                    g.fillStyle = Qt.hsva(a / 360, 0.75, 0.75, 1); g.fill()
                }
                g.beginPath(); g.arc(r, r, r - 5, 0, 7); g.fillStyle = Theme.field; g.fill()
            }
            Connections { target: Theme; function onDarkChanged() { parent.requestPaint() } }
        }
        Rectangle {
            x: disc.width / 2 + w.cx * 62 - 5; y: disc.height / 2 - w.cy * 62 - 5
            width: 10; height: 10; radius: 5
            color: Theme.panel; border.color: Theme.text; border.width: 1.5
        }
        MouseArea {
            preventStealing: true // the panel around it scrolls
            anchors.fill: parent
            function go(m) {
                let x = (m.x - width / 2) / 62, y = (height / 2 - m.y) / 62
                const l = Math.hypot(x, y)
                if (l > 0.5) { x *= 0.5 / l; y *= 0.5 / l }
                w.push(w.level, x, y)
            }
            onPressed: m => { Studio.beginGesture(); go(m) }
            onPositionChanged: m => go(m)
            onReleased: Studio.endGesture()
            onDoubleClicked: Studio.resetParams([w.pid + "R", w.pid + "G", w.pid + "B"])
        }
    }
    Slide {
        Layout.fillWidth: true
        from: -0.6; to: 0.6; origin: 0; value: w.level
        onPressedChanged: pressed ? Studio.beginGesture() : Studio.endGesture()
        onMoved: { w.push(value, w.cx, w.cy); value = Qt.binding(() => w.level) }
    }
}
