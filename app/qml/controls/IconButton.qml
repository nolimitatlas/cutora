import QtQuick
import QtQuick.Controls.Basic
import Cutora

AbstractButton {
    id: b
    property string glyph
    property string tip
    property string command   // looks up the shortcut shown in the tooltip
    property bool on: false
    property int size: 16
    property color tint: on ? Theme.accent : Theme.text
    implicitWidth: b.text ? row.implicitWidth + 18 : Theme.control
    implicitHeight: Theme.control
    focusPolicy: Qt.TabFocus
    hoverEnabled: true
    Accessible.name: tip || text
    opacity: enabled ? 1 : 0.35
    background: Rectangle {
        radius: Theme.radius
        color: b.down ? Theme.line : b.hovered || b.visualFocus ? Theme.hover : "transparent"
        border.color: b.visualFocus ? Theme.accent : "transparent"
        Behavior on color { ColorAnimation { duration: Theme.fast } }
    }
    contentItem: Item {
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 6
            Icon { name: b.glyph; size: b.size; color: b.tint; anchors.verticalCenter: parent.verticalCenter }
            Label { visible: b.text; text: b.text; color: b.tint; anchors.verticalCenter: parent.verticalCenter }
        }
    }
    Tip {
        visible: b.hovered && b.tip !== "" && !b.down
        text: {
            App.shortcuts
            const k = b.command ? App.shortcutFor(b.command) : ""
            return k ? b.tip + "   " + k : b.tip
        }
    }
}
