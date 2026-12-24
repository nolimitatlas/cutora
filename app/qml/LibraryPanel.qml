import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Cutora
import "Presets.js" as Presets

Rectangle {
    id: lib
    objectName: "library"
    color: Theme.panel
    property string page: "media"
    signal importWanted()

    readonly property var pages: [
        { id: "media", glyph: "film", label: qsTr("Media") },
        { id: "audio", glyph: "music", label: qsTr("Audio") },
        { id: "text", glyph: "type", label: qsTr("Text") },
        { id: "effects", glyph: "sparkles", label: qsTr("Effects") },
        { id: "transitions", glyph: "blend", label: qsTr("Transitions") },
        { id: "filters", glyph: "palette", label: qsTr("Filters") }
    ]
    Row {
        id: rail
        x: 4
        height: 50
        Repeater {
            model: lib.pages
            Item {
                id: tab
                required property var modelData
                readonly property bool on: lib.page === modelData.id
                objectName: "tab:" + modelData.id
                width: Math.min(62, (lib.width - 8) / lib.pages.length)
                height: rail.height
                Icon { anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 9 } name: tab.modelData.glyph; size: 17; color: tab.on ? Theme.accent : area.containsMouse ? Theme.text : Theme.dim }
                Label { anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 6 } width: parent.width; horizontalAlignment: Text.AlignHCenter; text: tab.modelData.label; font.pixelSize: 10; color: tab.on ? Theme.text : Theme.dim }
                MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: lib.page = tab.modelData.id }
            }
        }
    }
    Rectangle { y: rail.height; width: parent.width; height: 1; color: Theme.line }
    Loader {
        anchors { fill: parent; topMargin: rail.height + 1 }
        sourceComponent: ({ media: media, audio: media, text: texts, effects: effects, transitions: effects, filters: filters })[lib.page]
    }

    // A tile that can be dragged to the timeline.
    component Tile: Item {
        id: tile
        objectName: "tile:" + label
        property var payload
        property string label
        property bool selected: false
        default property alias art: art.data
        signal activated()      // plus button or double-click
        signal chosen(var modifiers)
        signal menuWanted()
        property alias hovered: over.hovered
        Rectangle { id: art; width: parent.width; height: parent.height - 18; radius: Theme.radius; color: Theme.field; clip: true }
        Rectangle { anchors.fill: art; radius: Theme.radius; color: "transparent"; border.width: tile.selected ? 2 : 1; border.color: tile.selected ? Theme.accent : over.hovered ? Theme.outline : Theme.line }
        Label { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 16; text: tile.label; font.pixelSize: Theme.small; color: Theme.dim }
        HoverHandler { id: over }
        Item { // travels with the pointer during a drag
            id: carried
            property var payload: tile.payload
            property bool held: false
            parent: held ? tile.Overlay.overlay : tile
            width: art.width; height: art.height
            visible: held
            opacity: 0.85
            Drag.active: held
            Rectangle { anchors { fill: parent; margins: 1 } radius: Theme.radius; color: Theme.raised; border.color: Theme.accent; Label { anchors.centerIn: parent; width: parent.width - 12; horizontalAlignment: Text.AlignHCenter; text: tile.label } }
        }
        MouseArea {
            id: mouse
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            preventStealing: !Theme.touch // a finger dragging over the tiles scrolls them instead
            property point grab
            onPressed: m => grab = Qt.point(m.x, m.y)
            onPositionChanged: m => {
                if (Theme.touch || !(m.buttons & Qt.LeftButton) || (!carried.held && Math.hypot(m.x - grab.x, m.y - grab.y) < 6)) return
                const p = mapToItem(tile.Overlay.overlay, m.x, m.y)
                carried.Drag.hotSpot = grab
                carried.x = p.x - grab.x; carried.y = p.y - grab.y
                carried.held = true
            }
            onReleased: if (carried.held) { carried.Drag.drop(); carried.held = false }
            onCanceled: if (carried.held) { carried.Drag.cancel(); carried.held = false }
            onClicked: m => m.button === Qt.RightButton ? tile.menuWanted() : tile.chosen(m.modifiers)
            onDoubleClicked: m => { if (m.button === Qt.LeftButton) tile.activated() }
            onPressAndHold: if (Theme.touch) tile.menuWanted()
        }
        Rectangle {
            anchors { right: art.right; bottom: art.bottom; margins: 5 }
            visible: over.hovered || Theme.touch
            readonly property int d: Theme.touch ? 32 : 22
            width: d; height: d; radius: d / 2; color: Theme.accent
            Icon { anchors.centerIn: parent; name: "plus"; size: 14; color: Theme.accentInk }
            MouseArea { objectName: "add:" + tile.label; anchors.fill: parent; onClicked: tile.activated() }
        }
    }

    Component {
        id: media
        Item {
            id: m
            property var picked: []
            property string find
            readonly property bool sound: lib.page === "audio"
            RowLayout {
                id: head
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: 10 }
                spacing: 6
                PushButton { objectName: "import"; glyph: "plus"; text: qsTr("Import"); onClicked: lib.importWanted() }
                PushButton {
                    visible: m.sound
                    glyph: Recorder.recording ? "square" : "mic"
                    danger: Recorder.recording
                    text: Recorder.recording ? Theme.clock(Recorder.seconds) : qsTr("Record")
                    onClicked: Recorder.recording ? Recorder.stop() : Recorder.start()
                }
                TextBox { Layout.fillWidth: true; placeholderText: qsTr("Search"); onTextChanged: m.find = text.toLowerCase() }
            }
            Label { id: busy; anchors { left: head.left; right: head.right; top: head.bottom; topMargin: 6 } visible: App.importing > 0 || copying; height: visible ? 20 : 0; color: Theme.dim
                readonly property bool copying: App.proxies.waiting > 0
                text: App.importing > 0 ? qsTr("Reading files… %1 left").arg(App.importing) : qsTr("Preparing smooth preview") + " " + Math.round(App.proxies.progress * 100) + " %" + (App.proxies.waiting > 1 ? "  ·  " + qsTr("%1 to go").arg(App.proxies.waiting) : "")
                Tip { visible: busyHover.hovered && busy.copying; text: qsTr("Small copies of large videos make playback smooth.\nYou can keep editing; exports use the originals.") }
                HoverHandler { id: busyHover }
            }
            Flickable {
                anchors { fill: parent; topMargin: head.height + 20 + busy.height; leftMargin: 10; rightMargin: 4 }
                contentHeight: flow.height + 10
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: Bar {}
                Flow {
                    id: flow
                    width: parent.width - 6
                    spacing: 8
                    readonly property int cols: Math.max(2, Math.floor((width + 8) / 118))
                    readonly property real tile: Math.floor((width - (cols - 1) * 8) / cols)
                    Repeater {
                        model: Studio.media
                        Tile {
                            id: t
                            required property string mediaId
                            required property string kind
                            required property string name
                            required property string path
                            required property string info
                            required property real duration
                            required property bool used
                            required property bool missing
                            objectName: "media:" + name
                            visible: (m.sound ? kind === "audio" : true) && name.toLowerCase().includes(m.find)
                            width: flow.tile
                            height: Math.round(flow.tile * 0.62) + 18
                            label: name
                            payload: ({ media: mediaId })
                            selected: m.picked.includes(mediaId)
                            onChosen: mod => { m.picked = mod & Qt.ControlModifier ? (selected ? m.picked.filter(i => i !== mediaId) : m.picked.concat([mediaId])) : [mediaId] }
                            onActivated: Studio.addMedia(mediaId)
                            onMenuWanted: { if (!selected) m.picked = [mediaId]; mediaMenu.target = t; mediaMenu.popup() }
                            Image {
                                anchors.fill: parent
                                visible: t.kind !== "audio" && !t.missing
                                source: visible ? "image://thumb/" + encodeURIComponent(t.path + "|" + (t.kind === "image" ? "still" : "video") + "|" + Math.round(Math.min(1, t.duration / 4) * 1000)) : ""
                                sourceSize.height: 128
                                fillMode: Image.PreserveAspectFit
                                asynchronous: true
                            }
                            Icon { anchors.centerIn: parent; visible: t.kind === "audio" || t.missing; name: t.missing ? "triangleAlert" : "music"; size: 24; color: t.missing ? Theme.danger : Theme.wave }
                            Rectangle {
                                anchors { left: parent.left; bottom: parent.bottom; margins: 5 }
                                visible: t.duration > 0
                                width: dur.implicitWidth + 8; height: 16; radius: 3; color: "#b0000000"
                                Label { id: dur; anchors.centerIn: parent; text: Theme.clock(t.duration); font.pixelSize: 10; color: "white" }
                            }
                            Rectangle { anchors { left: parent.left; top: parent.top; margins: 5 } visible: t.used; width: 6; height: 6; radius: 3; color: Theme.accent }
                            Tip { visible: t.hovered; delay: 900; text: t.missing ? qsTr("File not found: %1").arg(t.path) : t.name + "\n" + t.info + (t.used ? "\n" + qsTr("Used in this project") : "") }
                        }
                    }
                }
            }
            PopMenu {
                id: mediaMenu
                property var target
                PopItem { text: qsTr("Add to timeline"); onTriggered: Studio.addMediaList(m.picked) }
                PopItem { text: qsTr("Replace selected clip"); enabled: Studio.current.path !== undefined && Studio.current.path !== ""; onTriggered: Studio.replaceMedia(mediaMenu.target.mediaId) }
                PopItem { text: qsTr("Find missing file…"); visible: !!mediaMenu.target && mediaMenu.target.missing; onTriggered: { relink.mediaId = mediaMenu.target.mediaId; relink.open() } }
                PopItem { text: qsTr("Show in folder"); onTriggered: App.showInFolder(mediaMenu.target.path) }
                PopLine {}
                PopItem { text: qsTr("Remove from project"); danger: true; onTriggered: { Studio.removeMedia(m.picked); m.picked = [] } }
            }
            RelinkDialog { id: relink }
            Column {
                anchors.centerIn: parent
                spacing: 6
                visible: flow.children.length <= 1 && App.importing === 0
                Icon { anchors.horizontalCenter: parent.horizontalCenter; name: "upload"; size: 26; color: Theme.faint }
                Label { text: qsTr("Import or drop files here"); color: Theme.dim }
            }
            DropArea { anchors.fill: parent; onDropped: e => { if (e.hasUrls) App.importFiles(e.urls) } }
        }
    }

    Component {
        id: texts
        Scroller {
            PushButton { Layout.fillWidth: true; glyph: "plus"; text: qsTr("Add plain text"); onClicked: Studio.addText({}) }
            Label { text: qsTr("Styles"); font.weight: Font.DemiBold; Layout.topMargin: 8 }
            Flow {
                id: styles
                Layout.fillWidth: true
                spacing: 8
                readonly property int cols: Math.max(2, Math.floor((width + 8) / 118))
                Repeater {
                    model: Presets.texts
                    Tile {
                        required property var modelData
                        width: Math.floor((styles.width - (styles.cols - 1) * 8) / styles.cols)
                        height: Math.round(width * 0.62) + 18
                        label: modelData.label
                        payload: ({ text: modelData.style })
                        onActivated: Studio.addText(modelData.style)
                        Image { anchors.fill: parent; source: "image://fx/text/" + encodeURIComponent(JSON.stringify(modelData.style)); fillMode: Image.PreserveAspectFit; asynchronous: true }
                    }
                }
            }
            Label { text: qsTr("Subtitles"); font.weight: Font.DemiBold; Layout.topMargin: 10 }
            RowLayout {
                SubtitleDialogs { id: subs }
                PushButton { Layout.fillWidth: true; glyph: "download"; text: qsTr("Import SRT"); onClicked: subs.openImport() }
                PushButton { Layout.fillWidth: true; glyph: "upload"; text: qsTr("Export SRT"); enabled: Studio.duration > 0; onClicked: subs.openExport() }
            }
        }
    }

    Component {
        id: effects
        Item {
            id: fx
            readonly property bool trans: lib.page === "transitions"
            readonly property var all: Studio.effectCatalog(trans)
            property string category: ""
            property string find
            readonly property var categories: [...new Set(all.map(e => e.category))]
            Column {
                id: top
                x: 10; y: 10
                width: parent.width - 20
                spacing: 6
                TextBox { width: parent.width; placeholderText: qsTr("Search"); onTextChanged: fx.find = text.toLowerCase() }
                Flow {
                    width: parent.width
                    spacing: 4
                    Repeater {
                        model: [""].concat(fx.categories)
                        Rectangle {
                            required property string modelData
                            readonly property bool on: fx.category === modelData
                            width: cat.implicitWidth + 14; height: 22; radius: 3
                            color: on ? Theme.hover : "transparent"
                            Label { id: cat; anchors.centerIn: parent; text: modelData || qsTr("All"); font.pixelSize: Theme.small; color: parent.on ? Theme.text : Theme.dim }
                            TapHandler { onTapped: fx.category = modelData }
                        }
                    }
                }
            }
            GridView {
                id: g
                anchors { fill: parent; topMargin: top.height + 18; leftMargin: 10; rightMargin: 4 }
                clip: true
                readonly property int cols: Math.max(2, Math.floor(width / 112))
                cellWidth: Math.floor((width - 6) / cols)
                cellHeight: Math.round((cellWidth - 8) * 0.62) + 26
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: Bar {}
                model: fx.all.filter(e => (!fx.category || e.category === fx.category) && e.label.toLowerCase().includes(fx.find))
                delegate: Item {
                    required property var modelData
                    width: g.cellWidth; height: g.cellHeight
                    Tile {
                        id: tile
                        property int phase: 5
                        width: parent.width - 8; height: parent.height - 8
                        label: modelData.label
                        payload: fx.trans ? ({ transition: modelData.id }) : ({ effect: modelData.id })
                        onActivated: fx.trans ? Studio.addTransition(modelData.id) : Studio.addEffect(modelData.id)
                        Image {
                            anchors.fill: parent
                            source: "image://fx/" + (fx.trans ? "transition/" : "effect/") + modelData.id + "/" + tile.phase
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            retainWhileLoading: true
                        }
                        Timer { running: tile.hovered; interval: 70; repeat: true; onTriggered: tile.phase = (tile.phase + 1) % 11; onRunningChanged: if (!running) tile.phase = 5 }
                    }
                }
            }
        }
    }

    Component {
        id: filters
        Scroller {
            id: sc
            readonly property var own: { App.settingsTick; const t = App.setting("looks", ""); try { return t ? JSON.parse(t) : [] } catch (e) { return [] } }
            PushButton {
                Layout.fillWidth: true
                glyph: "save"
                text: qsTr("Save colours of the selected clip")
                enabled: { Studio.valueTick; return Object.keys(Studio.currentLook()).length > 0 }
                onClicked: { const l = sc.own.concat([{ label: qsTr("My look %1").arg(sc.own.length + 1), look: Studio.currentLook() }]); App.setSetting("looks", JSON.stringify(l)) }
            }
            Repeater {
                model: [{ name: qsTr("My looks"), looks: sc.own, own: true }].concat(Presets.filterGroups).filter(s => s.looks.length > 0)
                ColumnLayout {
                    id: set
                    required property var modelData
                    Layout.fillWidth: true
                    Label { text: set.modelData.name; font.weight: Font.DemiBold; Layout.topMargin: 8 }
                    Flow {
                        id: fl
                        Layout.fillWidth: true
                        spacing: 8
                        readonly property int cols: Math.max(2, Math.floor((width + 8) / 112))
                        Repeater {
                            model: set.modelData.looks
                            Tile {
                                id: lt
                                required property var modelData
                                required property int index
                                width: Math.floor((fl.width - (fl.cols - 1) * 8) / fl.cols)
                                height: Math.round(width * 0.62) + 18
                                label: modelData.label
                                payload: ({ filter: modelData.look, label: modelData.label })
                                onActivated: Studio.addFilter(modelData.label, modelData.look)
                                onMenuWanted: if (set.modelData.own) ownMenu.popup()
                                Image { anchors.fill: parent; source: "image://fx/look/" + encodeURIComponent(JSON.stringify(lt.modelData.look)); fillMode: Image.PreserveAspectCrop; asynchronous: true }
                                PopMenu { id: ownMenu; PopItem { text: qsTr("Delete"); danger: true; onTriggered: App.setSetting("looks", JSON.stringify(sc.own.filter((l, i) => i !== lt.index))) } }
                            }
                        }
                    }
                }
            }
        }
    }
}
