import QtQuick
import Cutora

// `tabs`: [{id, label}]
Item {
    id: t
    property var tabs: []
    property string current
    signal picked(string id)
    implicitHeight: Theme.touch ? 44 : 34
    clip: true
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
    Flickable {
        anchors.fill: parent
        contentWidth: row.width
        boundsBehavior: Flickable.StopAtBounds
        Row {
            id: row
            height: parent.height
            leftPadding: 4
            Repeater {
                model: t.tabs
                Item {
                    id: tab
                    required property var modelData
                    readonly property bool on: t.current === modelData.id
                    width: l.implicitWidth + 15
                    height: t.height
                    Label { id: l; anchors.centerIn: parent; text: tab.modelData.label; color: tab.on ? Theme.text : area.containsMouse ? Theme.text : Theme.dim }
                    Rectangle { anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter } width: l.implicitWidth; height: 2; color: Theme.accent; visible: tab.on }
                    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: t.picked(tab.modelData.id) }
                }
            }
        }
    }
}
