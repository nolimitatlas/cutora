import QtQuick
import QtQuick.Controls.Basic
import Cutora

ApplicationWindow {
    id: win
    objectName: "main"
    width: 1360
    height: 820
    minimumWidth: 960
    minimumHeight: 600
    visible: true
    title: App.projectOpen ? Studio.name + " – Cutora" : "Cutora"
    color: Theme.window
    font.pixelSize: Theme.normal

    property bool quitting: false
    onClosing: e => {
        if (Exporter.running && !quitting) { e.accepted = false; stopExport.open(); return }
        App.setSetting("window", { w: width, h: height, max: visibility === Window.Maximized })
        App.closeProject()
    }
    Component.onCompleted: {
        const s = App.setting("window")
        if (s && s.w) { width = Math.min(s.w, Screen.desktopAvailableWidth); height = Math.min(s.h, Screen.desktopAvailableHeight) }
        if (s && (s.max === true || s.max === "true")) showMaximized()
    }

    Loader {
        anchors.fill: parent
        source: App.projectOpen ? "EditorPage.qml" : "Dashboard.qml"
        onLoaded: fadeIn.restart()
        NumberAnimation on opacity { id: fadeIn; from: 0; to: 1; duration: 140 }
    }
    UpdateNotice {}
    Toasts { id: toasts; anchors.fill: parent }
    Connections { target: App; function onToast(message, error) { toasts.show(message, error) } }
    Connections { target: Studio; function onToast(message) { toasts.show(message, false) } }

    Sheet {
        id: stopExport
        title: qsTr("An export is still running")
        width: 380; height: 150
        Label { width: parent.width; wrapMode: Text.WordWrap; text: qsTr("Closing Cutora now stops it. The unfinished file is removed.") }
        Row {
            anchors { right: parent.right; bottom: parent.bottom }
            spacing: 8
            PushButton { text: qsTr("Keep exporting"); primary: true; onClicked: stopExport.close() }
            PushButton { text: qsTr("Stop and close"); onClicked: { Exporter.cancel(); win.quitting = true; win.close() } }
        }
    }
}
