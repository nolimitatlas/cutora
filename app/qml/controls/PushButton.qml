import QtQuick
import QtQuick.Controls.Basic
import Cutora

AbstractButton {
    id: b
    property bool primary: false
    property bool danger: false
    property string glyph
    readonly property color ink: primary ? Theme.accentInk : danger ? Theme.danger : Theme.text
    implicitHeight: Theme.button
    implicitWidth: row.implicitWidth + 26
    focusPolicy: Qt.TabFocus
    hoverEnabled: true
    opacity: enabled ? 1 : 0.4
    background: Rectangle {
        radius: Theme.radius
        color: b.primary ? (b.down ? Qt.darker(Theme.accent, 1.2) : b.hovered ? Qt.lighter(Theme.accent, 1.08) : Theme.accent)
                         : (b.down ? Theme.line : b.hovered ? Theme.hover : Theme.raised)
        border.color: b.visualFocus ? Theme.text : b.primary ? "transparent" : Theme.outline
        Behavior on color { ColorAnimation { duration: Theme.fast } }
    }
    contentItem: Item {
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 7
            Icon { visible: b.glyph !== ""; name: b.glyph; size: 14; color: b.ink; anchors.verticalCenter: parent.verticalCenter }
            Label { text: b.text; color: b.ink; font.weight: b.primary ? Font.DemiBold : Font.Normal; anchors.verticalCenter: parent.verticalCenter }
        }
    }
}
