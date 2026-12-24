import QtQuick
import QtQuick.Layouts
import Cutora

// A row of choices: [{id, label | glyph, tip}]
Rectangle {
    id: s
    property var options: []
    property var current
    signal picked(var id)
    implicitHeight: Theme.control
    implicitWidth: row.implicitWidth + 4
    radius: Theme.radius
    color: Theme.field
    border.color: Theme.outline
    RowLayout {
        id: row
        anchors { fill: parent; margins: 2 }
        spacing: 2
        Repeater {
            model: s.options
            Rectangle {
                id: seg
                required property var modelData
                readonly property bool on: s.current === modelData.id
                Layout.fillWidth: true
                Layout.fillHeight: true
                implicitWidth: (modelData.glyph ? 18 : l.implicitWidth) + 14
                radius: 3
                color: on ? Theme.hover : "transparent"
                Label { id: l; anchors.centerIn: parent; visible: !seg.modelData.glyph; text: seg.modelData.label || ""; color: seg.on ? Theme.text : Theme.dim }
                Icon { anchors.centerIn: parent; visible: !!seg.modelData.glyph; name: seg.modelData.glyph || ""; size: 14; color: seg.on ? Theme.accent : Theme.dim }
                MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: s.picked(seg.modelData.id) }
                Tip { visible: area.containsMouse && !!seg.modelData.tip; text: seg.modelData.tip || "" }
            }
        }
    }
}
