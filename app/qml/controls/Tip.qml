import QtQuick
import QtQuick.Controls.Basic
import Cutora

ToolTip {
    id: tip
    delay: 500
    padding: 6
    leftPadding: 8
    rightPadding: 8
    contentItem: Label { text: tip.text; font.pixelSize: Theme.small }
    background: Rectangle { color: Theme.raised; border.color: Theme.outline; radius: Theme.radius }
}
