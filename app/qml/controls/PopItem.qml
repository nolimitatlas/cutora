import QtQuick
import QtQuick.Controls.Basic
import Cutora

MenuItem {
    id: i
    objectName: "item:" + text
    property string action_   // shortcut to show
    property bool danger: false
    implicitHeight: visible ? (Theme.touch ? 44 : 28) : 0
    implicitWidth: label.implicitWidth + keys.implicitWidth + 60
    contentItem: Item {
        Label {
            id: label
            x: 18
            anchors.verticalCenter: parent.verticalCenter
            text: i.text
            color: i.danger ? Theme.danger : Theme.text
            opacity: i.enabled ? 1 : 0.4
        }
        Label {
            id: keys
            anchors { right: parent.right; rightMargin: i.subMenu ? 16 : 2; verticalCenter: parent.verticalCenter }
            text: i.action_ ? App.shortcutFor(i.action_) : ""
            color: Theme.faint
            font.pixelSize: Theme.small
        }
    }
    indicator: Icon { x: 6; anchors.verticalCenter: parent.verticalCenter; name: "check"; size: 13; visible: i.checked; color: Theme.accent }
    arrow: Icon { anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter } name: "chevronRight"; size: 13; visible: i.subMenu; color: Theme.dim }
    background: Rectangle { radius: 3; color: i.highlighted && i.enabled ? Theme.hover : "transparent" }
}
