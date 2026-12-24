import QtQuick
import Cutora

// The Cutora mark: a frame cut on the slant, the right half shifted down.
Canvas {
    id: m
    property color ink: Theme.accent
    implicitWidth: 26
    implicitHeight: 26
    onInkChanged: requestPaint()
    onPaint: {
        const g = getContext("2d"), s = width / 26
        g.reset()
        g.scale(s, s)
        g.fillStyle = ink
        g.beginPath(); g.moveTo(2, 3); g.lineTo(15, 3); g.lineTo(9, 20); g.lineTo(2, 20); g.closePath(); g.fill()
        g.fillStyle = Theme.text
        g.beginPath(); g.moveTo(18, 6); g.lineTo(24, 6); g.lineTo(24, 23); g.lineTo(12, 23); g.closePath(); g.fill()
    }
    Connections { target: Theme; function onDarkChanged() { m.requestPaint() } }
}
