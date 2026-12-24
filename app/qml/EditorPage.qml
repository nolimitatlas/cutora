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

    // The Android back button: undoes the last thing opened. False when there is nothing left to close.
    function back() {
        if (preview.fullscreen) { preview.fullscreen = false; return true }
        if (tray !== "") { tray = ""; return true }
        if (Studio.selection.length) { Studio.clearSelection(); return true }
        return false
    }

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
        height: Theme.touch ? 52 : 44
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
                    PopItem { visible: !Theme.touch; text: qsTr("Save as…"); onTriggered: saveDialog.open() }
                    PopItem { text: qsTr("Rename…"); onTriggered: rename.open() }
                    PopItem { text: qsTr("Earlier versions…"); onTriggered: versions.open() }
                    PopItem { visible: !Theme.touch; text: qsTr("Collect project and media in a folder…"); onTriggered: packageDialog.open() }
                    PopLine {}
                    PopItem { text: Theme.dark ? qsTr("Light theme") : qsTr("Dark theme"); onTriggered: App.setSetting("dark", !Theme.dark) }
                    PopItem { text: qsTr("Settings…"); onTriggered: { settings.tab = "general"; settings.open() } }
                    PopItem { visible: !Theme.touch; text: qsTr("Keyboard shortcuts…"); action_: "shortcuts"; onTriggered: page.run("shortcuts") }
                }
            }
            Rectangle { implicitWidth: 1; implicitHeight: 20; color: Theme.line }
            IconButton { objectName: "undo"; glyph: "undo2"; command: "undo"; tip: Studio.canUndo ? qsTr("Undo: %1").arg(Studio.undoLabel) : qsTr("Undo"); enabled: Studio.canUndo; onClicked: page.run("undo") }
            IconButton { objectName: "redo"; glyph: "redo2"; command: "redo"; tip: Studio.canRedo ? qsTr("Redo: %1").arg(Studio.redoLabel) : qsTr("Redo"); enabled: Studio.canRedo; onClicked: page.run("redo") }
            Item { Layout.fillWidth: true }
            Label { text: Studio.name; visible: page.width > 560; elide: Text.ElideRight; font.weight: Font.DemiBold; Layout.maximumWidth: 360; TapHandler { onDoubleTapped: rename.open() } }
            Label {
                visible: page.width > 460
                text: App.saveState === "saved" ? qsTr("Saved") : App.saveState === "error" ? qsTr("Not saved!") : qsTr("Saving…")
                color: App.saveState === "error" ? Theme.danger : Theme.faint
                font.pixelSize: Theme.small
                Layout.preferredWidth: 60
            }
            Item { Layout.fillWidth: true }
            PushButton { visible: App.missingCount > 0; glyph: "triangleAlert"; danger: true; text: page.compact ? "" + App.missingCount : App.missingCount === 1 ? qsTr("1 file missing") : qsTr("%1 files missing").arg(App.missingCount); onClicked: relinkFolder.open() }
            IconButton { visible: !page.compact; glyph: Theme.dark ? "sun" : "moon"; tip: Theme.dark ? qsTr("Light theme") : qsTr("Dark theme"); onClicked: App.setSetting("dark", !Theme.dark) }
            PushButton { objectName: "export"; primary: true; glyph: "upload"; text: page.width > 400 ? qsTr("Export") : ""; onClicked: page.run("export") }
        }
    }

    component Grip: Rectangle {
        property bool vertical: true
        implicitWidth: 5
        implicitHeight: 5
        color: SplitHandle.pressed || SplitHandle.hovered ? Theme.outline : Theme.window
    }

    // Two arrangements of the same four panels. Wide screens get panels side by side; phones, tablets
    // held upright and small windows get the picture on top, the timeline below and a tool bar, with
    // the library or the inspector sliding up over the timeline. Each panel exists once and only
    // changes parent, so nothing is lost when the screen turns.
    readonly property bool compact: width < 840 || height < 560
    readonly property bool sideways: compact && width > height * 1.25
    property string tray: "" // "", "library", "inspector"
    onCompactChanged: tray = ""
    function openLibrary(pg) { library.page = pg; tray = "library" }

    SplitView {
        id: rows
        visible: !page.compact
        anchors { left: parent.left; right: parent.right; top: bar.bottom; bottom: parent.bottom }
        orientation: Qt.Vertical
        handle: Grip {}
        SplitView {
            id: columns
            SplitView.fillHeight: true
            SplitView.minimumHeight: 240
            orientation: Qt.Horizontal
            handle: Grip {}
            Item { id: librarySlot; SplitView.preferredWidth: 380; SplitView.minimumWidth: 250 }
            Item { id: previewSlot; SplitView.fillWidth: true; SplitView.minimumWidth: 300 }
            Item { id: inspectorSlot; SplitView.preferredWidth: 330; SplitView.minimumWidth: 280; SplitView.maximumWidth: 520 }
        }
        Item { id: timelineSlot; SplitView.preferredHeight: 310; SplitView.minimumHeight: 150 }
        Component.onCompleted: { const s = App.setting("rows"); if (s) restoreState(s); const c = App.setting("columns"); if (c) columns.restoreState(c) }
        Component.onDestruction: { App.setSetting("rows", saveState()); App.setSetting("columns", columns.saveState()) }
    }

    Item {
        id: phone
        objectName: "phone"
        visible: page.compact
        anchors { left: parent.left; right: parent.right; top: bar.bottom; bottom: parent.bottom }
        Item {
            id: previewHome
            x: page.sideways ? toolbar.width : 0
            // Sideways, an open tray takes the right side: the picture moves left of it, to stay in view.
            width: (page.sideways && page.tray !== "" ? trayBox.x : parent.width) - x
            height: Math.round(parent.height * (page.sideways ? 0.5 : 0.42))
        }
        Rectangle { y: previewHome.height; x: previewHome.x; width: previewHome.width; height: 1; color: Theme.line }
        Item {
            id: timelineHome
            x: previewHome.x
            y: previewHome.height + 1
            width: previewHome.width
            height: parent.height - y - (page.sideways ? 0 : toolbar.height)
        }

        Rectangle { // the tool bar: what can be added, or what can be done to the selected clips
            id: toolbar
            objectName: "toolbar"
            readonly property bool picked: (Studio.current.kind || "") !== ""
            width: page.sideways ? 76 : parent.width
            height: page.sideways ? parent.height : 64
            y: page.sideways ? 0 : parent.height - height
            color: Theme.panel
            Rectangle { width: page.sideways ? 1 : parent.width; height: page.sideways ? parent.height : 1; x: page.sideways ? parent.width - 1 : 0; color: Theme.line }
            component Tool: AbstractButton {
                id: tb
                property string glyph
                property bool on: false
                objectName: "tool:" + text
                // As many as fit, each at least a finger wide; the rest scroll.
                width: page.sideways ? toolbar.width : Math.max(56, toolbar.width / tools.count)
                height: page.sideways ? Math.max(50, toolbar.height / tools.count) : toolbar.height
                Accessible.name: text
                background: Rectangle { color: tb.down ? Theme.hover : "transparent" }
                contentItem: Column {
                    topPadding: Math.max(4, (tb.height - 44) / 2)
                    spacing: 4
                    Icon { anchors.horizontalCenter: parent.horizontalCenter; name: tb.glyph; size: 22; color: tb.on ? Theme.accent : Theme.text }
                    Label { anchors.horizontalCenter: parent.horizontalCenter; width: tb.width - 4; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; text: tb.text; font.pixelSize: Theme.small; color: tb.on ? Theme.accent : Theme.dim }
                }
            }
            Flickable {
                anchors.fill: parent
                clip: true
                contentWidth: page.sideways ? width : tools.width
                contentHeight: page.sideways ? tools.height : height
                boundsBehavior: Flickable.StopAtBounds
                Grid {
                    id: tools
                    readonly property int count: toolbar.picked ? 6 : 7
                    columns: page.sideways ? 1 : 20
                    Tool { visible: !toolbar.picked; glyph: "film"; text: qsTr("Media"); on: page.tray === "library" && library.page === "media"; onClicked: page.openLibrary("media") }
                    Tool { visible: !toolbar.picked; glyph: "music"; text: qsTr("Audio"); on: page.tray === "library" && library.page === "audio"; onClicked: page.openLibrary("audio") }
                    Tool { visible: !toolbar.picked; glyph: "type"; text: qsTr("Text"); on: page.tray === "library" && library.page === "text"; onClicked: page.openLibrary("text") }
                    Tool { visible: !toolbar.picked; glyph: "sparkles"; text: qsTr("Effects"); on: page.tray === "library" && library.page === "effects"; onClicked: page.openLibrary("effects") }
                    Tool { visible: !toolbar.picked; glyph: "blend"; text: qsTr("Transitions"); on: page.tray === "library" && library.page === "transitions"; onClicked: page.openLibrary("transitions") }
                    Tool { visible: !toolbar.picked; glyph: "palette"; text: qsTr("Filters"); on: page.tray === "library" && library.page === "filters"; onClicked: page.openLibrary("filters") }
                    Tool { visible: !toolbar.picked; glyph: "settings"; text: qsTr("Project"); on: page.tray === "inspector"; onClicked: page.tray = "inspector" }
                    Tool { visible: toolbar.picked; glyph: "slidersHorizontal"; text: qsTr("Edit"); on: page.tray === "inspector"; onClicked: page.tray = page.tray === "inspector" ? "" : "inspector" }
                    Tool { visible: toolbar.picked; glyph: "scissors"; text: qsTr("Split"); onClicked: page.run("split") }
                    Tool { visible: toolbar.picked; glyph: "copy"; text: qsTr("Duplicate"); onClicked: page.run("duplicate") }
                    Tool { visible: toolbar.picked; glyph: "trash2"; text: qsTr("Delete"); onClicked: page.run("delete") }
                    Tool { visible: toolbar.picked; glyph: "snowflake"; text: qsTr("Freeze"); onClicked: page.run("freeze") }
                    Tool { visible: toolbar.picked; glyph: "check"; text: qsTr("Done"); onClicked: { page.tray = ""; Studio.clearSelection() } }
                }
            }
        }

        Rectangle { // slides up over the timeline
            id: trayBox
            objectName: "tray"
            readonly property real openY: page.sideways ? 0 : previewHome.height + 1
            x: page.sideways ? Math.round(parent.width * 0.42) : 0
            width: parent.width - x
            height: page.sideways ? parent.height : parent.height - openY - toolbar.height
            y: page.tray !== "" ? openY : parent.height
            visible: y < parent.height
            Behavior on y { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
            color: Theme.panel
            Rectangle { width: parent.width; height: 1; color: Theme.outline }
            Rectangle { visible: page.sideways; width: 1; height: parent.height; color: Theme.outline }
            MouseArea { anchors.fill: parent } // keeps touches from reaching the timeline below
            IconButton {
                objectName: "closeTray"
                anchors { right: parent.right; top: parent.top; margins: 2 }
                z: 2
                glyph: "chevronDown"; tip: qsTr("Close")
                onClicked: page.tray = ""
            }
            Item { id: trayBody; anchors { fill: parent; topMargin: 1; leftMargin: page.sideways ? 1 : 0 } }
        }
    }

    LibraryPanel {
        id: library
        parent: page.compact ? trayBody : librarySlot
        anchors { fill: parent; rightMargin: page.compact ? Theme.control + 4 : 0 }
        visible: !page.compact || page.tray === "library"
        onImportWanted: importDialog.open()
    }
    PreviewPanel { id: preview; parent: page.compact ? previewHome : previewSlot; anchors.fill: parent; onAction: id => page.run(id) }
    Inspector {
        id: inspector
        parent: page.compact ? trayBody : inspectorSlot
        anchors { fill: parent; rightMargin: page.compact ? Theme.control + 4 : 0 }
        visible: !page.compact || page.tray === "inspector"
        aim: preview.aimed
    }
    Timeline { id: timeline; parent: page.compact ? timelineHome : timelineSlot; anchors.fill: parent; onAction: id => page.run(id) }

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
