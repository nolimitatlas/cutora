import QtQuick
import QtQuick.Controls.Basic
import Cutora

ScrollBar {
    id: b
    padding: 2
    policy: size < 0.999 ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
    contentItem: Rectangle {
        implicitWidth: 6; implicitHeight: 6; radius: 3
        color: b.pressed ? Theme.dim : b.hovered ? Theme.faint : Theme.outline
    }
    background: null
}
