import QtQuick
import Cutora

// Shows value * scale. Type a number, use the arrow keys or the wheel, or drag sideways.
TextBox {
    id: n
    property real value: 0
    property real from: 0
    property real to: 1
    property real scale_: 1
    property string unit
    property int decimals: scale_ >= 100 || to - from >= 100 ? 0 : to - from <= 1 && scale_ === 1 ? 2 : 1
    signal edited(real v)
    signal dragStarted()
    signal dragEnded()

    function shown(v) {
        const s = (v * scale_).toFixed(decimals)
        return (Number(s) === 0 ? (0).toFixed(decimals) : s) + (unit === "" ? "" : unit === "%" || unit === "°" ? unit : " " + unit)
    }
    function commit(v) { edited(Math.max(from, Math.min(to, v))) }
    implicitWidth: 58
    implicitHeight: 24
    leftPadding: 4
    rightPadding: 4
    horizontalAlignment: Text.AlignHCenter
    font.pixelSize: Theme.small
    text: shown(value)
    Binding on text { when: !n.activeFocus; value: n.shown(n.value) }
    onActiveFocusChanged: if (activeFocus) selectAll()
    onAccepted: {
        const v = parseFloat(text.replace(",", "."))
        if (!isNaN(v)) commit(v / scale_)
        focus = false
    }
    onEditingFinished: text = Qt.binding(() => shown(value))
    readonly property real nudge: Math.pow(10, -decimals) / scale_
    Keys.onUpPressed: commit(value + nudge)
    Keys.onDownPressed: commit(value - nudge)
    MouseArea {
        anchors.fill: parent
        visible: !n.activeFocus
        cursorShape: Qt.SizeHorCursor
        property real startX
        property real startValue
        property bool moved
        onPressed: m => { startX = m.x; startValue = n.value; moved = false }
        onPositionChanged: m => {
            if (!moved && Math.abs(m.x - startX) > 3) { moved = true; n.dragStarted() }
            if (moved) n.commit(startValue + (m.x - startX) * n.nudge * (m.modifiers & Qt.ShiftModifier ? 10 : 1))
        }
        onReleased: { if (moved) n.dragEnded(); else n.forceActiveFocus() }
        onCanceled: if (moved) n.dragEnded()
        onWheel: w => w.accepted = false
    }
}
