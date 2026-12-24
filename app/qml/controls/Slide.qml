import QtQuick
import QtQuick.Controls.Basic
import Cutora

Slider {
    id: s
    property real origin: from // where the coloured part starts
    implicitHeight: Theme.touch ? 36 : 20
    implicitWidth: 120
    padding: 0
    focusPolicy: Qt.TabFocus
    readonly property real zero: Math.max(0, Math.min(1, (origin - from) / (to - from)))
    background: Rectangle {
        x: 6; y: s.height / 2 - 1.5
        width: s.width - 12; height: 3; radius: 1.5
        color: Theme.outline
        Rectangle {
            x: Math.min(s.zero, s.position) * parent.width
            width: Math.abs(s.position - s.zero) * parent.width
            height: 3; radius: 1.5
            color: s.enabled ? Theme.accent : Theme.faint
        }
    }
    handle: Rectangle {
        x: s.position * (s.width - width); y: s.height / 2 - r
        readonly property real r: Theme.touch ? 10 : 6
        width: 2 * r; height: 2 * r; radius: r
        color: Theme.dark ? "#f2f2f4" : "#ffffff"
        border.color: s.visualFocus || s.pressed ? Theme.accent : Theme.outline
        border.width: s.visualFocus || s.pressed ? 2 : 1
    }
}
