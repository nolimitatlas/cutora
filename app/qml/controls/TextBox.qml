import QtQuick
import QtQuick.Controls.Basic
import Cutora

TextField {
    id: f
    property bool error: false
    implicitHeight: Theme.control
    leftPadding: 8
    rightPadding: 8
    color: Theme.text
    placeholderTextColor: Theme.faint
    selectionColor: Theme.accent
    selectedTextColor: Theme.accentInk
    font.pixelSize: Theme.normal
    selectByMouse: true
    background: Rectangle {
        color: Theme.field
        radius: Theme.radius
        border.color: f.error ? Theme.danger : f.activeFocus ? Theme.accent : Theme.outline
    }
    Keys.onEscapePressed: e => { focus = false; e.accepted = false }
}
