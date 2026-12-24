import QtQuick
import QtQuick.Layouts
import Cutora

// A titled, collapsible part of a panel.
ColumnLayout {
    id: s
    property string title
    property var resets: []        // parameters the reset button clears
    property bool open: true
    property Component extra       // shown at the right of the title
    default property alias body: content.data
    spacing: 0
    Layout.fillWidth: true
    Item {
        objectName: "section:" + s.title
        Layout.fillWidth: true
        implicitHeight: Theme.touch ? 44 : 32
        TapHandler { onTapped: s.open = !s.open }
        Icon { id: arrow; anchors.verticalCenter: parent.verticalCenter; name: s.open ? "chevronDown" : "chevronRight"; size: 13; color: Theme.faint }
        Label { x: 18; anchors.verticalCenter: parent.verticalCenter; text: s.title; font.weight: Font.DemiBold }
        Row {
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            Loader { sourceComponent: s.extra; anchors.verticalCenter: parent.verticalCenter }
            IconButton { visible: s.resets.length > 0; glyph: "rotateCw"; size: 13; tint: Theme.dim; tip: qsTr("Reset"); onClicked: Studio.resetParams(s.resets) }
        }
    }
    ColumnLayout {
        id: content
        visible: s.open
        spacing: 4
        Layout.fillWidth: true
        Layout.bottomMargin: 8
    }
    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
}
