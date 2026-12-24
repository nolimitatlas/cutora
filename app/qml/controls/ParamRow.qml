import QtQuick
import QtQuick.Layouts
import Cutora

// One adjustable property of the selected clips: name, slider, number, keyframe.
RowLayout {
    id: r
    property string pid
    property string label
    property real min: 0
    property real max: 1
    property real def: 0
    property real scale_: 1
    property string unit
    property bool keyable: true
    property real sliderMax: max
    readonly property real value: { Studio.valueTick; return Studio.param(pid) }
    readonly property int keyed: { Studio.valueTick; return keyable ? Studio.keyState(pid) : 0 }
    spacing: 6
    implicitHeight: Theme.touch ? 44 : 28

    Label {
        text: r.label
        color: Math.abs(r.value - r.def) > 1e-6 || r.keyed ? Theme.text : Theme.dim
        Layout.preferredWidth: 88
        TapHandler { onDoubleTapped: Studio.resetParams([r.pid]) }
        HoverHandler { id: over }
        Tip { visible: over.hovered; text: r.label + " · " + qsTr("double-click to reset") }
    }
    Slide {
        Layout.fillWidth: true
        from: r.min; to: r.sliderMax; origin: r.min < 0 ? 0 : r.def <= r.sliderMax ? r.def : r.min
        value: r.value
        onPressedChanged: pressed ? Studio.beginGesture() : Studio.endGesture()
        onMoved: { Studio.setParam(r.pid, value); value = Qt.binding(() => r.value) }
    }
    NumberBox {
        value: r.value; from: r.min; to: r.max; scale_: r.scale_; unit: r.unit
        onEdited: v => Studio.setParam(r.pid, v)
        onDragStarted: Studio.beginGesture()
        onDragEnded: Studio.endGesture()
    }
    KeyButton { visible: r.keyable; pid: r.pid }
    Item { visible: !r.keyable; implicitWidth: 20 }
}
