import QtQuick
import QtQuick.Layouts
import Cutora

// Says that there is a newer version, without getting in the way.
Rectangle {
    id: n
    objectName: "updateNotice"
    property bool open: false
    anchors { right: parent.right; bottom: parent.bottom; margins: 16 }
    z: 900
    width: 340
    height: body.implicitHeight + 24
    visible: App.updates.version !== "" && !Studio.playing && !Exporter.running
    color: Theme.raised
    border.color: Theme.outline
    radius: Theme.radius + 1
    opacity: visible ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: 160 } }
    MouseArea { anchors.fill: parent } // clicks do not reach what is below
    ColumnLayout {
        id: body
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 12 }
        spacing: 8
        RowLayout {
            Label { Layout.fillWidth: true; text: qsTr("Cutora %1 is available").arg(App.updates.version); font.weight: Font.DemiBold }
            IconButton { objectName: "updateLater"; glyph: "x"; size: 13; tip: qsTr("Remind me next time"); onClicked: App.updates.later() }
        }
        Label { Layout.fillWidth: true; text: qsTr("You have %1. Your projects stay as they are.").arg(App.version); color: Theme.dim; wrapMode: Text.WordWrap }
        Flickable {
            visible: n.open
            Layout.fillWidth: true
            implicitHeight: Math.min(180, list.implicitHeight)
            contentHeight: list.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            // Text from the internet: never interpreted as markup
            Label { id: list; width: parent.width; text: App.updates.notes; textFormat: Text.PlainText; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
        RowLayout {
            spacing: 6
            PushButton { objectName: "updateGet"; primary: true; text: qsTr("Get it"); onClicked: App.updates.openPage() }
            PushButton { objectName: "updateNotes"; visible: App.updates.notes !== ""; text: n.open ? qsTr("Less") : qsTr("What's new"); onClicked: n.open = !n.open }
            Item { Layout.fillWidth: true }
            PushButton { objectName: "updateSkip"; text: qsTr("Skip this one"); onClicked: App.updates.skip() }
        }
    }
}
