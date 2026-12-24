import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Cutora

Item {
    id: d
    property string filter
    readonly property var shown: App.projects.filter(p => p.name.toLowerCase().includes(filter.toLowerCase()))

    RowLayout {
        id: top
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 28; topMargin: 22 }
        spacing: 10
        Mark {}
        Label { text: "Cutora"; font.pixelSize: 20; font.weight: Font.Bold }
        Item { Layout.fillWidth: true }
        TextBox { id: search; objectName: "search"; Layout.preferredWidth: 220; placeholderText: qsTr("Search projects"); onTextChanged: d.filter = text; visible: App.projects.length > 0 }
        IconButton { glyph: Theme.dark ? "sun" : "moon"; tip: Theme.dark ? qsTr("Light theme") : qsTr("Dark theme"); onClicked: App.setSetting("dark", !Theme.dark) }
        IconButton { glyph: "settings"; tip: qsTr("Settings"); onClicked: settings.open() }
    }

    Rectangle {
        id: rescue
        visible: App.recovery.path !== undefined
        anchors { left: parent.left; right: parent.right; top: top.bottom; margins: 28; topMargin: 16 }
        height: visible ? 44 : 0
        color: Theme.panel
        border.color: Theme.accent
        radius: Theme.radius
        RowLayout {
            anchors { fill: parent; leftMargin: 14; rightMargin: 8 }
            Label { Layout.fillWidth: true; text: qsTr("Cutora did not close properly. “%1” was last saved %2.").arg(App.recovery.name || "").arg(App.recovery.when || "") }
            PushButton { primary: true; text: qsTr("Continue editing"); onClicked: App.openProject(App.recovery.path) }
            IconButton { glyph: "x"; tip: qsTr("Dismiss"); onClicked: App.dismissRecovery() }
        }
    }

    RowLayout {
        id: actions
        anchors { left: parent.left; right: parent.right; top: rescue.bottom; margins: 28; topMargin: rescue.visible ? 16 : 6 }
        spacing: 10
        PushButton { objectName: "newProject"; primary: true; glyph: "plus"; text: qsTr("New project"); implicitHeight: 36; onClicked: fresh.open() }
        PushButton { visible: !Theme.touch; glyph: "folderOpen"; text: qsTr("Open file"); implicitHeight: 36; onClicked: openDialog.open() }
        Item { Layout.fillWidth: true }
        Label { visible: App.projects.length > 0; text: d.shown.length === 1 ? qsTr("1 project") : qsTr("%1 projects").arg(d.shown.length); color: Theme.dim }
    }

    GridView {
        id: grid
        anchors { left: parent.left; right: parent.right; top: actions.bottom; bottom: parent.bottom; leftMargin: 28; rightMargin: 16; topMargin: 18 }
        clip: true
        readonly property int columns: Math.max(2, Math.floor(width / 232))
        cellWidth: Math.floor(width / columns)
        cellHeight: Math.round((cellWidth - 14) * 9 / 16) + 62
        model: d.shown
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: Bar {}
        delegate: Item {
            id: card
            required property var modelData
            width: grid.cellWidth
            height: grid.cellHeight
            Rectangle {
                id: cover
                width: parent.width - 14
                height: Math.round(width * 9 / 16)
                radius: Theme.radius
                color: Theme.field
                border.color: area.containsMouse ? Theme.accent : Theme.line
                clip: true
                Image { anchors { fill: parent; margins: 1 } source: card.modelData.cover; fillMode: Image.PreserveAspectFit; asynchronous: true; cache: false }
                Icon { anchors.centerIn: parent; visible: !card.modelData.cover; name: card.modelData.damaged ? "triangleAlert" : "film"; size: 28; color: Theme.faint }
                Rectangle {
                    anchors { right: parent.right; bottom: parent.bottom; margins: 6 }
                    visible: card.modelData.duration > 0
                    width: len.implicitWidth + 10; height: 18; radius: 3; color: "#b0000000"
                    Label { id: len; anchors.centerIn: parent; text: Theme.clock(card.modelData.duration); color: "white"; font.pixelSize: Theme.small }
                }
            }
            Label { anchors { left: cover.left; right: more.left; top: cover.bottom; topMargin: 7 } text: card.modelData.name; font.weight: Font.DemiBold }
            Label { anchors { left: cover.left; right: more.left; top: cover.bottom; topMargin: 25 } text: card.modelData.damaged ? qsTr("Damaged file") : card.modelData.when + "  ·  " + card.modelData.size; color: Theme.dim; font.pixelSize: Theme.small }
            MouseArea {
                id: area
                anchors.fill: cover
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                cursorShape: Qt.PointingHandCursor
                onClicked: m => m.button === Qt.RightButton ? menu.popup() : App.openProject(card.modelData.path)
            }
            IconButton { id: more; anchors { right: cover.right; top: cover.bottom; topMargin: 6 } glyph: "ellipsis"; tip: qsTr("More"); onClicked: menu.popup() }
            PopMenu {
                id: menu
                PopItem { text: qsTr("Open"); onTriggered: App.openProject(card.modelData.path) }
                PopItem { text: qsTr("Rename…"); onTriggered: { rename.path = card.modelData.path; rename.old = card.modelData.name; rename.open() } }
                PopItem { text: qsTr("Duplicate"); onTriggered: App.duplicateProject(card.modelData.path) }
                PopItem { visible: !Theme.touch; text: qsTr("Show in folder"); onTriggered: App.showInFolder(card.modelData.path) }
                PopLine {}
                PopItem { text: qsTr("Move to recycle bin"); danger: true; onTriggered: App.deleteProject(card.modelData.path) }
            }
        }
    }
    Column {
        anchors.centerIn: parent
        visible: App.projects.length === 0
        spacing: 8
        Icon { anchors.horizontalCenter: parent.horizontalCenter; name: "film"; size: 40; color: Theme.faint }
        Label { anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("No projects yet"); font.pixelSize: 16; font.weight: Font.DemiBold }
        Label { anchors.horizontalCenter: parent.horizontalCenter; text: Theme.touch ? qsTr("Tap New project to start.") : qsTr("Start a new one, or drop videos, pictures and sound here."); color: Theme.dim }
    }

    DropArea {
        anchors.fill: parent
        onDropped: e => {
            if (!e.hasUrls) return
            const p = e.urls.find(u => u.toString().toLowerCase().endsWith(".cutora"))
            if (p) App.openProject(p.toString())
            else if (App.newProject(qsTr("Untitled"), 1920, 1080, 30, 1, true)) App.importFiles(e.urls, true, 0)
        }
    }
    FileDialog { id: openDialog; nameFilters: [qsTr("Cutora projects (*.cutora)")]; onAccepted: App.openProject(selectedFile.toString()) }
    NewProjectSheet { id: fresh }
    SettingsSheet { id: settings }
    Sheet {
        id: rename
        property string path
        property string old
        title: qsTr("Rename project")
        width: 380; height: 160
        onOpened: { name.text = old; name.forceActiveFocus(); name.selectAll() }
        TextBox { id: name; width: parent.width; onAccepted: if (App.renameProject(rename.path, text)) rename.close() }
        PushButton { anchors { right: parent.right; bottom: parent.bottom } primary: true; text: qsTr("Rename"); onClicked: if (App.renameProject(rename.path, name.text)) rename.close() }
    }
}
