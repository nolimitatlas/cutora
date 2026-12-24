import QtQuick
import QtQuick.Controls.Basic
import Cutora

AbstractButton {
    id: t
    checkable: true
    implicitWidth: 32 + (text ? label.implicitWidth + 8 : 0)
    implicitHeight: Theme.touch ? 36 : 26
    focusPolicy: Qt.TabFocus
    opacity: enabled ? 1 : 0.4
    contentItem: Item {
        Rectangle {
            width: 30; height: 16; radius: 8
            anchors.verticalCenter: parent.verticalCenter
            color: t.checked ? Theme.accent : Theme.outline
            border.color: t.visualFocus ? Theme.text : "transparent"
            Behavior on color { ColorAnimation { duration: Theme.fast } }
            Rectangle {
                x: t.checked ? 16 : 2; y: 2; width: 12; height: 12; radius: 6; color: "#ffffff"
                Behavior on x { NumberAnimation { duration: Theme.fast } }
            }
        }
        Label { id: label; x: 38; anchors.verticalCenter: parent.verticalCenter; text: t.text }
    }
}
