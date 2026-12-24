import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Window
import Cutora
import "Shapes.js" as Shapes

Rectangle {
    id: p
    property bool fullscreen: false
    readonly property alias aimed: aim.area
    signal action(string id)
    readonly property bool narrow: width < 560
    readonly property string mono: Qt.platform.os === "windows" ? "Consolas" : "monospace"
    color: Theme.panel

    Item { id: home; anchors.fill: parent }
    Window {
        id: big
        // A second window on a desktop; a phone shows the picture over the whole app instead.
        visible: p.fullscreen && !Theme.touch
        visibility: visible ? Window.FullScreen : Window.Hidden
        color: "black"
        transientParent: null
        onClosing: p.fullscreen = false
        Item {
            id: bigHome
            anchors.fill: parent
            focus: true
            Keys.onEscapePressed: p.fullscreen = false
            Keys.onSpacePressed: Studio.togglePlay()
        }
    }

    Item {
        id: all
        parent: !p.fullscreen ? home : Theme.touch ? p.Overlay.overlay : bigHome
        anchors.fill: parent
        Rectangle { anchors.fill: parent; color: "black"; visible: p.fullscreen && Theme.touch }

        Item {
            id: stage
            objectName: "stage"
            anchors { fill: parent; bottomMargin: controls.height; margins: p.fullscreen ? 0 : 10 }
            readonly property real k: Math.min(width / Studio.canvasWidth, height / Studio.canvasHeight)
            readonly property real cw: Studio.canvasWidth * k
            readonly property real ch: Studio.canvasHeight * k
            readonly property real ox: (width - cw) / 2
            readonly property real oy: (height - ch) / 2

            Preview {
                id: picture
                anchors.fill: parent
                outside: p.fullscreen ? "black" : Theme.panel
                quality: { App.settingsTick; return Number(App.setting("previewQuality", 0)) }
            }
            Rectangle { x: stage.ox - 1; y: stage.oy - 1; width: stage.cw + 2; height: stage.ch + 2; color: "transparent"; border.color: Theme.line; visible: !p.fullscreen }

            MouseArea { // pick and move clips on the picture
                id: pick
                objectName: "pick"
                anchors.fill: parent
                visible: !p.fullscreen && !App.smart.aiming
                property point from
                property real x0
                property real y0
                property bool moving: false
                onPressed: m => {
                    const u = (m.x - stage.ox) / stage.cw, v = (m.y - stage.oy) / stage.ch, id = Studio.clipAt(u, v)
                    Studio.pause()
                    if (!id) { Studio.clearSelection(); m.accepted = true; from = Qt.point(-1, -1); return }
                    if (!Studio.isSelected(id)) Studio.select(id)
                    from = Qt.point(m.x, m.y); x0 = Studio.param("x"); y0 = Studio.param("y"); moving = false
                }
                onPositionChanged: m => {
                    if (from.x < 0 || !(m.buttons & Qt.LeftButton)) return
                    if (!moving) { if (Math.hypot(m.x - from.x, m.y - from.y) < 4) return; moving = true; Studio.beginGesture() }
                    let x = x0 + (m.x - from.x) / stage.cw, y = y0 + (m.y - from.y) / stage.ch
                    const near = 7
                    guides.v = Math.abs(x) * stage.cw < near; guides.h = Math.abs(y) * stage.ch < near
                    if (guides.v) x = 0
                    if (guides.h) y = 0
                    Studio.setParams({ x: x, y: y })
                }
                onReleased: { if (moving) Studio.endGesture(); moving = false; guides.v = guides.h = false }
                onDoubleClicked: if (Studio.current.kind === "text") p.action("editText")
            }
            Item {
                id: guides
                property bool v: false
                property bool h: false
                Rectangle { visible: guides.v; x: stage.ox + stage.cw / 2; y: stage.oy; width: 1; height: stage.ch; color: Theme.accent }
                Rectangle { visible: guides.h; x: stage.ox; y: stage.oy + stage.ch / 2; width: stage.cw; height: 1; color: Theme.accent }
            }

            Item { // marks what a clip should follow
                id: aim
                objectName: "aimBox"
                visible: App.smart.aiming && !p.fullscreen
                readonly property rect area: Qt.rect((x - stage.ox) / stage.cw, (y - stage.oy) / stage.ch, width / stage.cw, height / stage.ch)
                onVisibleChanged: if (visible) { width = height = Math.round(stage.ch * 0.25); x = stage.ox + (stage.cw - width) / 2; y = stage.oy + (stage.ch - height) / 2 }
                Rectangle { anchors.fill: parent; color: "#20ffffff"; border.color: Theme.accent; border.width: 2 }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.SizeAllCursor
                    drag { target: aim; threshold: 0; minimumX: stage.ox - aim.width / 2; maximumX: stage.ox + stage.cw - aim.width / 2; minimumY: stage.oy - aim.height / 2; maximumY: stage.oy + stage.ch - aim.height / 2 }
                }
                Rectangle {
                    x: parent.width - 7; y: parent.height - 7; width: 14; height: 14; radius: 7; color: Theme.accent
                    MouseArea {
                        objectName: "aimSize"
                        anchors { fill: parent; margins: -5 }
                        cursorShape: Qt.SizeFDiagCursor
                        onPositionChanged: m => { const q = mapToItem(aim, m.x, m.y); aim.width = Math.max(24, Math.min(stage.cw, q.x)); aim.height = Math.max(24, Math.min(stage.ch, q.y)) }
                    }
                }
            }
            Item { // frame around the selected clip
                id: handles
                readonly property var b: { Studio.valueTick; Studio.position; Studio.revision; return Studio.playing || p.fullscreen ? ({}) : Studio.box() }
                visible: b.w !== undefined && !b.locked && !App.smart.aiming
                readonly property real s: b.scale || 1
                width: (b.w || 0) * stage.cw * s
                height: (b.h || 0) * stage.ch * s
                x: stage.ox + (0.5 + (b.x || 0)) * stage.cw - width / 2
                y: stage.oy + (0.5 + (b.y || 0)) * stage.ch - height / 2
                rotation: b.rotation || 0
                Rectangle { anchors.fill: parent; anchors.margins: -1; color: "transparent"; border.color: "white"; border.width: 1.5; antialiasing: true }
                Repeater {
                    model: 4
                    Rectangle {
                        id: corner
                        required property int index
                        x: (index % 2 ? handles.width : 0) - 5; y: (index > 1 ? handles.height : 0) - 5
                        width: 10; height: 10; radius: 5; color: "white"; border.color: "#70000000"
                        MouseArea {
                            objectName: "corner" + corner.index
                            anchors { fill: parent; margins: -5 }
                            cursorShape: corner.index === 0 || corner.index === 3 ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
                            property real r0
                            property real s0
                            function dist(m) { const q = mapToItem(stage, m.x, m.y); return Math.hypot(q.x - handles.x - handles.width / 2, q.y - handles.y - handles.height / 2) }
                            onPressed: m => { r0 = Math.max(1, dist(m)); s0 = handles.s; Studio.beginGesture() }
                            onPositionChanged: m => { let s = Math.max(0.02, Math.min(5, s0 * dist(m) / r0)); if (Math.abs(s - 1) < 0.015) s = 1; Studio.setParams({ scale: s }) }
                            onReleased: Studio.endGesture()
                        }
                    }
                }
                Rectangle {
                    // Inside the frame when there is no room below it
                    readonly property bool below: handles.y + handles.height + 40 < stage.height
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: below ? parent.height + 14 : parent.height - 34
                    width: 20; height: 20; radius: 10; color: "white"; border.color: "#70000000"
                    Icon { anchors.centerIn: parent; name: "rotateCw"; size: 12; color: "#202024" }
                    MouseArea {
                        objectName: "rotate"
                        anchors.fill: parent
                        property real a0
                        property real r0
                        function angle(m) { const q = mapToItem(stage, m.x, m.y); return Math.atan2(q.y - handles.y - handles.height / 2, q.x - handles.x - handles.width / 2) * 180 / Math.PI }
                        onPressed: m => { a0 = angle(m); r0 = handles.rotation; Studio.beginGesture() }
                        onPositionChanged: m => {
                            let r = r0 + ((angle(m) - a0 + 540) % 360) - 180
                            const q = Math.round(r / 45) * 45
                            if (Math.abs(r - q) < 3) r = q
                            Studio.setParams({ rotation: ((r + 180) % 360 + 360) % 360 - 180 })
                        }
                        onReleased: Studio.endGesture()
                    }
                }
            }
        }

        Rectangle {
            id: controls
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: Theme.touch ? 48 : 40
            color: p.fullscreen ? "#cc101012" : "transparent"
            opacity: !p.fullscreen || rest.containsMouse ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 160 } }
            MouseArea { id: rest; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton }
            Row {
                anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
                spacing: 6
                Label { objectName: "timecode"; text: { Studio.revision; return Studio.timecode(Studio.position) } color: p.fullscreen ? "white" : Theme.text; font.family: p.mono; font.pixelSize: 13 }
                Label { visible: !p.narrow; text: "/  " + (Studio.revision, Studio.timecode(Studio.duration)); color: p.fullscreen ? "#a0a0a0" : Theme.dim; font.family: p.mono; font.pixelSize: 13 }
            }
            Row {
                anchors.centerIn: parent
                spacing: 2
                component Ctl: IconButton { tint: p.fullscreen ? "white" : Theme.text; onClicked: p.action(command) }
                Ctl { visible: !p.narrow; glyph: "stepBack"; tip: qsTr("One frame back"); command: "frameBack"; size: 14 }
                Ctl { objectName: "playButton"; glyph: Studio.playing ? "pause" : "play"; tip: Studio.playing ? qsTr("Pause") : qsTr("Play"); command: "play"; size: 19; implicitWidth: 38 }
                Ctl { visible: !p.narrow; glyph: "stepForward"; tip: qsTr("One frame forward"); command: "frameForward"; size: 14 }
            }
            Row {
                anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                spacing: 2
                Label { visible: Studio.playing && Studio.rate !== 1; text: Studio.rate + "×"; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter; rightPadding: 6 }
                Item { // loudness
                    width: 5; height: 22; anchors.verticalCenter: parent.verticalCenter
                    Rectangle { anchors.fill: parent; radius: 2; color: Theme.field }
                    Rectangle { readonly property real l: Studio.playing ? Math.max(0, 1 + Math.log10(Math.max(0.001, Studio.level)) / 2.4) : 0; anchors.bottom: parent.bottom; width: 5; height: 22 * l; radius: 2; color: Studio.level > 0.97 ? Theme.danger : Theme.good }
                }
                IconButton {
                    id: q
                    readonly property real now: { App.settingsTick; return Number(App.setting("previewQuality", 0)) }
                    readonly property var levels: [[0, qsTr("Automatic")], [1, qsTr("Full")], [0.5, qsTr("Half")], [0.25, qsTr("Quarter")]]
                    text: p.narrow ? "" : (levels.find(a => a[0] === now) || levels[0])[1]
                    visible: p.width > 380
                    glyph: "monitor"; size: 13; tint: Theme.dim
                    tip: qsTr("Preview quality. Exports are always full quality.")
                    onClicked: qualityMenu.popup()
                    PopMenu { id: qualityMenu; Repeater { model: q.levels; PopItem { required property var modelData; text: modelData[1]; checkable: true; checked: q.now === modelData[0]; onTriggered: App.setSetting("previewQuality", modelData[0]) } } }
                }
                IconButton {
                    visible: !p.fullscreen
                    readonly property string ratio: Shapes.ratioId(Studio.canvasWidth, Studio.canvasHeight)
                    text: ratio === "custom" ? Studio.canvasWidth + "×" + Studio.canvasHeight : ratio
                    glyph: "crop"; size: 13; tint: Theme.dim; tip: qsTr("Canvas shape")
                    onClicked: shapeMenu.popup()
                    PopMenu {
                        id: shapeMenu
                        Repeater { model: Shapes.canvases; PopItem { required property var modelData; text: modelData.label + "   " + modelData.hint; checkable: true; checked: Shapes.ratioId(Studio.canvasWidth, Studio.canvasHeight) === modelData.id; onTriggered: Studio.setCanvas(modelData.w, modelData.h) } }
                    }
                }
                IconButton { glyph: "maximize"; size: 14; tint: p.fullscreen ? "white" : Theme.dim; tip: qsTr("Full screen"); command: "fullscreen"; onClicked: p.fullscreen = !p.fullscreen }
            }
        }
    }
}
