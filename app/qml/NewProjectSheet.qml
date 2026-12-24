import QtQuick
import QtQuick.Layouts
import Cutora
import "Shapes.js" as Shapes

Sheet {
    id: s
    property string ratio: "auto"
    property string rate: "30/1"
    title: qsTr("New project")
    width: 520
    height: 336
    onOpened: { name.text = Qt.formatDate(new Date(), "d MMMM"); name.forceActiveFocus(); name.selectAll() }
    function make() {
        const c = Shapes.canvases.find(c => c.id === ratio) || Shapes.canvases[0], [n, d] = rate.split("/")
        if (App.newProject(name.text, c.w, c.h, Number(n), Number(d), ratio === "auto")) close()
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 12
        TextBox { id: name; objectName: "projectName"; Layout.fillWidth: true; placeholderText: qsTr("Project name"); onAccepted: s.make() }
        RowLayout {
            spacing: 8
            Repeater {
                model: [{ id: "auto", label: qsTr("Auto"), w: 16, h: 9, hint: qsTr("First clip") }].concat(Shapes.canvases)
                Rectangle {
                    id: tile
                    required property var modelData
                    readonly property bool on: s.ratio === modelData.id
                    Layout.fillWidth: true
                    implicitHeight: 104
                    implicitWidth: 60
                    radius: Theme.radius
                    color: area.containsMouse ? Theme.hover : Theme.raised
                    border.color: on ? Theme.accent : Theme.line
                    Rectangle {
                        readonly property real k: 34 / Math.max(tile.modelData.w, tile.modelData.h)
                        anchors { horizontalCenter: parent.horizontalCenter; verticalCenter: parent.top; verticalCenterOffset: 34 }
                        width: tile.modelData.w * k; height: tile.modelData.h * k; radius: 2
                        color: "transparent"; border.color: tile.on ? Theme.accent : Theme.dim; border.width: 1.5
                        Icon { anchors.centerIn: parent; visible: tile.modelData.id === "auto"; name: "sparkles"; size: 11; color: tile.on ? Theme.accent : Theme.dim }
                    }
                    Label { anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 60 } text: tile.modelData.label; font.weight: Font.DemiBold }
                    Label { anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 7 } width: parent.width - 6; horizontalAlignment: Text.AlignHCenter; text: tile.modelData.hint; color: Theme.dim; font.pixelSize: 9; elide: Text.ElideRight }
                    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: s.ratio = tile.modelData.id }
                }
            }
        }
        Field {
            label: qsTr("Frame rate")
            Combo { Layout.preferredWidth: 110; options: Shapes.rates; current: s.rate; enabled: s.ratio !== "auto"; onPicked: id => s.rate = id }
            Label { text: s.ratio === "auto" ? qsTr("taken from the first clip you add") : qsTr("frames per second"); color: Theme.dim; Layout.fillWidth: true }
        }
        Item { Layout.fillHeight: true }
        RowLayout {
            Item { Layout.fillWidth: true }
            PushButton { text: qsTr("Cancel"); onClicked: s.close() }
            PushButton { objectName: "createProject"; text: qsTr("Create"); primary: true; onClicked: s.make() }
        }
    }
}
