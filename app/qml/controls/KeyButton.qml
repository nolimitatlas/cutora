import QtQuick
import QtQuick.Controls.Basic
import Cutora

// Keyframe diamond. Click: add or remove a key at the playhead. Right-click: more.
Item {
    id: k
    property string pid
    readonly property int state_: { Studio.valueTick; return Studio.keyState(pid.split(",")[0]) }
    implicitWidth: 20
    implicitHeight: 24
    Rectangle {
        anchors.centerIn: parent
        width: 8; height: 8; rotation: 45
        color: k.state_ === 2 ? Theme.accent : "transparent"
        border.color: k.state_ > 0 ? Theme.accent : area.containsMouse ? Theme.text : Theme.faint
        border.width: 1.5
        antialiasing: true
    }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: m => m.button === Qt.RightButton ? menu.popup() : Studio.toggleKey(k.pid)
    }
    Tip { visible: area.containsMouse && !menu.visible; text: k.state_ === 2 ? qsTr("Remove keyframe") : qsTr("Add keyframe") }
    PopMenu {
        id: menu
        PopItem { text: qsTr("Previous keyframe"); enabled: k.state_ > 0; onTriggered: Studio.toKey(k.pid, -1) }
        PopItem { text: qsTr("Next keyframe"); enabled: k.state_ > 0; onTriggered: Studio.toKey(k.pid, 1) }
        PopLine {}
        Repeater {
            model: [["easeInOut", qsTr("Smooth")], ["linear", qsTr("Steady")], ["easeIn", qsTr("Start slowly")], ["easeOut", qsTr("End slowly")], ["hold", qsTr("Hold, then jump")]]
            PopItem {
                required property var modelData
                text: modelData[1]
                enabled: k.state_ === 2
                checkable: true
                checked: { Studio.valueTick; return Studio.keyEasing(k.pid) === modelData[0] }
                onTriggered: Studio.setKeyEasing(k.pid, modelData[0])
            }
        }
        PopLine {}
        PopItem { text: qsTr("Remove all keyframes of this clip"); enabled: k.state_ > 0; onTriggered: Studio.clearKeys() }
    }
}
