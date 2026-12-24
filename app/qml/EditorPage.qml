import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Cutora

Item {
    id: page
    objectName: "editor"
    readonly property bool blocked: exporter.visible || settings.visible || versions.visible || rename.visible
    property alias timeline: timeline
    property alias library: library

    // Everything a shortcut, menu or button can ask for.
    function run(id) {
        switch (id) {
        case "play": Studio.togglePlay(); break
        case "pause": Studio.pause(); break
        case "shuttleBack": Studio.shuttle(-1); break
        case "shuttleForward": Studio.shuttle(1); break
        case "frameBack": Studio.step(-1); break
        case "frameForward": Studio.step(1); break
        case "tenBack": Studio.step(-10); break
        case "tenForward": Studio.step(10); break
        case "previousEdit": Studio.toEdit(-1); break
        case "nextEdit": Studio.toEdit(1); break
        case "toStart": Studio.seek(0); timeline.reveal(0); break
        case "toEnd": Studio.seek(Studio.duration); timeline.reveal(Studio.duration); break
        case "fullscreen": preview.fullscreen = !preview.fullscreen; break
        case "split": Studio.split(); break
        case "splitAll": Studio.split(true); break
        case "trimLeft": Studio.trimToPlayhead(true); break
        case "trimRight": Studio.trimToPlayhead(false); break
        case "delete": Studio.remove(); break
        case "rippleDelete": Studio.remove(true); break
        case "duplicate": Studio.duplicate(); break
        case "copy": Studio.copy(); break
        case "cut": Studio.cut(); break
        case "paste": Studio.paste(); break
        case "pasteLook": Studio.pasteAttributes(); break
        case "selectAll": Studio.selectAll(); break
        case "deselect": if (preview.fullscreen) preview.fullscreen = false; else Studio.clearSelection(); break
        case "group": Studio.group(true); break
        case "ungroup": Studio.group(false); break
        case "freeze": Studio.freezeFrame(); break
        case "detachAudio": Studio.detachAudio(); break
        case "marker": Studio.addMarker(); break
        case "text": Studio.addText({}); break
        case "undo": Studio.undo(); break
        case "redo": Studio.redo(); break
        case "magnet": Studio.magnet = !Studio.magnet; break
        case "snapping": Studio.snapping = !Studio.snapping; break
        case "linkage": Studio.linkage = !Studio.linkage; break
        case "zoomIn": timeline.zoomBy(1.4); break
        case "zoomOut": timeline.zoomBy(1 / 1.4); break
        case "zoomFit": timeline.fit(); break
        case "import": importDialog.open(); break
        case "export": exporter.open(); break
        case "save": if (App.save()) App.toast(qsTr("Saved")); break
        case "shortcuts": settings.tab = "keys"; settings.open(); break
        }
    }
    Instantiator {
        model: App.shortcuts
        Shortcut {
            required property var modelData
            sequence: modelData.keys
            enabled: !page.blocked && modelData.keys !== ""
            onActivated: page.run(modelData.id)
            onActivatedAmbiguously: page.run(modelData.id)
        }
    }

    Rectangle {
        id: bar
        width: parent.width
        height: 44
        color: Theme.panel
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
        RowLayout {
            anchors { fill: parent; leftMargin: 8; rightMargin: 10 }
            spacing: 4
            IconButton { objectName: "home"; glyph: "house"; tip: qsTr("All projects"); onClicked: App.closeProject() }
            IconButton {
                glyph: "chevronDown"; text: qsTr("Menu"); size: 13
                onClicked: menu.popup(0, height + 2)
                PopMenu {
                    id: menu
                    PopItem { text: qsTr("Import media…"); action_: "import"; onTriggered: page.run("import") }
                    PopItem { text: qsTr("Export…"); action_: "export"; onTriggered: page.run("export") }
                    PopLine {}
                    PopItem { text: qsTr("Save now"); action_: "save"; onTriggered: page.run("save") }
                    PopItem { text: qsTr("Save as…"); onTriggered: saveDialog.open() }
                    PopItem { text: qsTr("Rename…"); onTriggered: rename.open() }
                    PopItem { text: qsTr("Earlier versions…"); onTriggered: versions.open() }
                    PopItem { text: qsTr("Collect project and media in a folder…"); onTriggered: packageDialog.open() }
                    PopLine {}
                    PopItem { text: qsTr("Settings…"); onTriggered: { settings.tab = "general"; settings.open() } }
                    PopItem { text: qsTr("Keyboard shortcuts…"); action_: "shortcuts"; onTriggered: page.run("shortcuts") }
                }
            }
            Rectangle { implicitWidth: 1; implicitHeight: 20; color: Theme.line }
            IconButton { objectName: "undo"; glyph: "undo2"; command: "undo"; tip: Studio.canUndo ? qsTr("Undo: %1").arg(Studio.undoLabel) : qsTr("Undo"); enabled: Studio.canUndo; onClicked: page.run("undo") }
            IconButton { objectName: "redo"; glyph: "redo2"; command: "redo"; tip: Studio.canRedo ? qsTr("Redo: %1").arg(Studio.redoLabel) : qsTr("Redo"); enabled: Studio.canRedo; onClicked: page.run("redo") }
            Item { Layout.fillWidth: true }
            Label { text: Studio.name; font.weight: Font.DemiBold; Layout.maximumWidth: 360; TapHandler { onDoubleTapped: rename.open() } }
            Label {
                text: App.saveState === "saved" ? qsTr("Saved") : App.saveState === "error" ? qsTr("Not saved!") : qsTr("Saving…")
                color: App.saveState === "error" ? Theme.danger : Theme.faint
                font.pixelSize: Theme.small
                Layout.preferredWidth: 60
            }
            Item { Layout.fillWidth: true }
            PushButton { visible: App.missingCount > 0; glyph: "triangleAlert"; danger: true; text: App.missingCount === 1 ? qsTr("1 file missing") : qsTr("%1 files missing").arg(App.missingCount); onClicked: relinkFolder.open() }
            IconButton { glyph: Theme.dark ? "sun" : "moon"; tip: Theme.dark ? qsTr("Light theme") : qsTr("Dark theme"); onClicked: App.setSetting("dark", !Theme.dark) }
            PushButton { objectName: "export"; primary: true; glyph: "upload"; text: qsTr("Export"); onClicked: page.run("export") }
        }
    }

    component Grip: Rectangle {
        property bool vertical: true
        implicitWidth: 5
        implicitHeight: 5
        color: SplitHandle.pressed || SplitHandle.hovered ? Theme.outline : Theme.window
    }
    SplitView {
        id: rows
        anchors { left: parent.left; right: parent.right; top: bar.bottom; bottom: parent.bottom }
        orientation: Qt.Vertical
        handle: Grip {}
        SplitView {
            id: columns
            SplitView.fillHeight: true
            SplitView.minimumHeight: 240
            orientation: Qt.Horizontal
            handle: Grip {}
            LibraryPanel { id: library; SplitView.preferredWidth: 380; SplitView.minimumWidth: 250; onImportWanted: importDialog.open() }
            PreviewPanel { id: preview; SplitView.fillWidth: true; SplitView.minimumWidth: 300; onAction: id => page.run(id) }
            Inspector { id: inspector; aim: preview.aimed; SplitView.preferredWidth: 330; SplitView.minimumWidth: 280; SplitView.maximumWidth: 520 }
        }
        Timeline { id: timeline; SplitView.preferredHeight: 310; SplitView.minimumHeight: 150; onAction: id => page.run(id) }
        Component.onCompleted: { const s = App.setting("rows"); if (s) restoreState(s); const c = App.setting("columns"); if (c) columns.restoreState(c) }
        Component.onDestruction: { App.setSetting("rows", saveState()); App.setSetting("columns", columns.saveState()) }
    }

    FileDialog { id: importDialog; fileMode: FileDialog.OpenFiles; title: qsTr("Import media"); nameFilters: App.mediaFilters; onAccepted: App.importFiles(selectedFiles) }
    FileDialog { id: saveDialog; fileMode: FileDialog.SaveFile; defaultSuffix: "cutora"; nameFilters: [qsTr("Cutora projects (*.cutora)")]; onAccepted: App.saveAs(selectedFile) }
    FolderDialog { id: packageDialog; title: qsTr("Where should the folder go?"); onAccepted: App.exportPackage(selectedFolder) }
    FolderDialog { id: relinkFolder; title: qsTr("Folder that contains the missing files"); onAccepted: App.relinkFolder(selectedFolder) }

    ExportSheet { id: exporter }
    SettingsSheet { id: settings }
    Sheet {
        id: rename
        title: qsTr("Rename project")
        width: 380; height: 160
        onOpened: { newName.text = Studio.name; newName.forceActiveFocus(); newName.selectAll() }
        TextBox { id: newName; width: parent.width; onAccepted: if (App.renameProject(App.projectPath, text)) rename.close() }
        PushButton { anchors { right: parent.right; bottom: parent.bottom } primary: true; text: qsTr("Rename"); onClicked: if (App.renameProject(App.projectPath, newName.text)) rename.close() }
    }
    Sheet {
        id: versions
        property var list: []
        title: qsTr("Earlier versions")
        width: 420; height: 380
        onAboutToShow: list = App.backups()
        ListView {
            id: view
            anchors.fill: parent
            clip: true
            model: versions.list
            ScrollBar.vertical: Bar {}
            delegate: RowLayout {
                required property var modelData
                width: view.width - 10
                height: 36
                Label { text: modelData.when; Layout.fillWidth: true }
                Label { text: modelData.ago; color: Theme.dim }
                PushButton { text: qsTr("Restore"); onClicked: { if (App.restoreBackup(modelData.file)) versions.close() } }
            }
            Label { anchors.centerIn: parent; visible: versions.list.length === 0; color: Theme.dim; text: qsTr("Versions are kept every few minutes while you edit.") }
        }
    }
}
