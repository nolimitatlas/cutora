import QtQuick
import Cutora

Item {
    id: c
    required property string clipId
    required property string kind
    required property string label
    required property string path
    required property string sourceKey
    required property string transition
    required property real transitionDuration
    required property int track
    required property real start
    required property real duration
    required property real speed
    required property real aspect
    required property bool selected
    required property bool muted
    required property bool missing
    required property bool reverse
    required property bool still
    required property bool audible
    required property int effects
    required property var keys
    property var line    // the Timeline
    objectName: "clip:" + clipId

    readonly property var lane: line.lanes[track] || { y: 0, h: 0, locked: false }
    readonly property bool inView: x < line.view.width && x + width > 0
    // The part that can be seen, in the clip's own coordinates
    readonly property real visL: Math.max(0, -x)
    readonly property real visR: Math.max(visL, Math.min(width, line.view.width - x))
    x: start * line.pps - line.scrollX
    y: line.pad + lane.y - line.scrollY
    z: selected ? 2 : 1
    width: Math.max(2, duration * line.pps)
    height: lane.h
    opacity: lane.locked ? 0.55 : 1

    Rectangle {
        id: body
        anchors { fill: parent; rightMargin: 1 }
        radius: 3
        color: c.missing ? "#7a2b2b" : Theme.kind(c.kind)
        clip: true
        visible: c.inView

        Loader { // filmstrip
            active: c.inView && c.kind === "video" && !c.missing
            anchors { fill: parent; topMargin: 15; bottomMargin: c.audible && c.height > 60 ? 14 : 0 }
            sourceComponent: Item {
                id: strip
                clip: true
                readonly property real tw: Math.max(16, Math.round(height * Math.max(0.3, Math.min(3, c.aspect))))
                readonly property int first: Math.floor(c.visL / tw)
                readonly property int count: Math.max(1, Math.ceil((c.visR - c.visL) / tw) + 1)
                // Rounded to steps, so that zooming can reuse pictures.
                readonly property real step: { const s = tw / c.line.pps * Math.max(0.05, c.speed); for (const n of [0.1, 0.25, 0.5, 1, 2, 5, 10, 20, 30, 60, 120, 300]) if (n >= s / 2) return n; return 600 }
                Repeater {
                    model: strip.count
                    Image {
                        required property int index
                        // Each picture keeps its slot while the strip scrolls.
                        readonly property int slot: strip.first + ((index - strip.first) % strip.count + strip.count) % strip.count
                        readonly property real t: { c.sourceKey; return c.still ? 0 : Math.floor(Studio.sourceTime(c.clipId, Math.min(c.duration, slot * strip.tw / c.line.pps)) / strip.step) * strip.step }
                        x: slot * strip.tw
                        width: strip.tw; height: strip.height
                        visible: x < c.width
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        retainWhileLoading: true
                        sourceSize.height: 64
                        source: "image://thumb/" + encodeURIComponent(c.path + "|" + (c.still ? "still" : "video") + "|" + Math.round(t * 1000))
                    }
                }
            }
        }
        Waveform {
            visible: (c.kind === "audio" || (c.audible && c.height > 60)) && !c.missing
            x: c.visL
            width: Math.min(c.visR, c.width - 1) - c.visL
            anchors.bottom: parent.bottom
            height: c.kind === "audio" ? parent.height - 15 : 14
            clipId: c.clipId
            path: visible && c.inView ? c.path : ""
            sourceKey: c.sourceKey
            offset: c.visL / c.line.pps
            scale: c.line.pps
            color: c.muted ? Theme.faint : c.kind === "audio" ? Theme.wave : (Theme.dark ? "#a9c4de" : "#31506e")
        }
        Row {
            id: title
            x: c.visL + 6
            y: c.height < 30 ? (c.height - height) / 2 : 1
            height: 14
            spacing: 4
            Icon { visible: c.missing; name: "triangleAlert"; size: 10; height: 14 }
            Icon { visible: c.muted; name: "volumeX"; size: 10; height: 14; color: titleText.color }
            Icon { visible: c.reverse; name: "rewind"; size: 10; height: 14; color: titleText.color }
            Icon { visible: c.effects > 0 && c.kind !== "effect"; name: "sparkles"; size: 10; height: 14; color: titleText.color }
            Label {
                id: titleText
                height: 14
                width: Math.max(0, Math.min(implicitWidth, c.visR - c.visL - 30))
                text: (Math.abs(c.speed - 1) > 0.005 && c.path !== "" ? c.speed.toFixed(c.speed < 10 ? 2 : 0).replace(/\.?0+$/, "") + "×  " : "") + c.label
                font.pixelSize: 10
                color: Theme.dark ? "#e8ffffff" : "#d0000000"
            }
        }
        Repeater { // keyframes
            model: c.keys
            Rectangle {
                required property var modelData
                x: modelData * c.line.pps - 3; y: c.height / 2 - 3
                width: 6; height: 6; rotation: 45; color: "white"; border.color: "#60000000"; antialiasing: true
                visible: c.selected
            }
        }
    }
    Rectangle { anchors { fill: parent; rightMargin: 1 } color: "transparent"; radius: 3; border.width: 2; border.color: Theme.dark ? "white" : Theme.accent; visible: c.selected }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        property string mode   // "", press, move, left, right
        property point from
        property real grab     // seconds between the clip's start and the pointer
        property real length
        property var lanes     // the layout when dragging began; targets refer to it
        property real scrollY0
        // A finger needs wider handles; they only grow on the selected clip, so they do not get in the way.
        readonly property real edge: Theme.touch && c.selected ? Math.min(20, c.width / 3) : Math.min(7, c.width / 4)
        property point pan0
        function zone(x) { return c.lane.locked ? "" : x < edge ? "left" : x > width - edge ? "right" : "" }
        cursorShape: mode === "move" ? Qt.ClosedHandCursor : (mode === "left" || mode === "right" || (mode === "" && containsMouse && zone(mouseX))) ? Qt.SizeHorCursor : Qt.ArrowCursor

        onPressed: m => {
            c.line.forceActiveFocus()
            if (m.button === Qt.RightButton) { if (!c.selected) Studio.select(c.clipId); return }
            if (!c.selected || (m.modifiers & (Qt.ControlModifier | Qt.ShiftModifier))) {
                Studio.select(c.clipId, m.modifiers & (Qt.ControlModifier | Qt.ShiftModifier))
                justSelected = true
            } else justSelected = false
            if (c.lane.locked) return
            const p = mapToItem(c.line.view, m.x, m.y)
            if (Theme.touch && justSelected) { // the first touch selects; dragging it scrolls, as on the empty part
                from = Qt.point(p.x, p.y); pan0 = Qt.point(c.line.scrollX, c.line.scrollY)
                mode = "pan"
                return
            }
            from = Qt.point(p.x, p.y)
            grab = c.line.timeAt(p.x) - c.start
            length = c.duration
            const z = zone(m.x)
            mode = z ? z : "press"
            if (z) begin()
        }
        property bool justSelected: false
        function begin() {
            Studio.beginGesture()
            lanes = c.line.lanes
            scrollY0 = c.line.scrollY
            c.line.frozenPad = c.line.pad
            c.line.dragging = true
        }
        function drag(p) {
            const t = c.line.timeAt(p.x)
            if (mode === "move") {
                const others = Studio.selection
                let to = Math.max(0, t - grab)
                // Either end may snap; the nearer one wins.
                const a = Studio.snap(to, 8 / c.line.pps, others), b = Studio.snap(to + length, 8 / c.line.pps, others)
                const da = a >= 0 ? Math.abs(a - to) : 1e9, db = b >= 0 ? Math.abs(b - to - length) : 1e9
                c.line.snapLine = da <= db ? a : b
                to = da <= db ? (a >= 0 ? a : to) : b - length
                Studio.dragClips(c.clipId, to, c.line.trackAt(p.y - c.line.pad + scrollY0, lanes))
                const g = c.line.ghost
                g.width = length * c.line.pps; g.height = c.height
                g.x = p.x - grab * c.line.pps; g.y = p.y - c.height / 2
                g.shown = true
            } else {
                Studio.trimClip(c.clipId, mode === "left", c.line.snapped(mode === "left" ? t : t, [c.clipId]))
            }
        }
        onPositionChanged: m => {
            if (mode === "" || !(m.buttons & Qt.LeftButton)) return
            const p = mapToItem(c.line.view, m.x, m.y)
            if (mode === "pan") {
                c.line.scrollX = Math.max(0, Math.min(c.line.maxX, pan0.x - (p.x - from.x)))
                c.line.scrollY = Math.max(0, Math.min(c.line.maxY, pan0.y - (p.y - from.y)))
                return
            }
            if (mode === "press") {
                if (Math.hypot(p.x - from.x, p.y - from.y) < 4) return
                mode = "move"
                begin()
            }
            drag(p)
            scroll.speed = p.x < 24 ? -1 : p.x > c.line.view.width - 24 ? 1 : 0
            scroll.point = p
        }
        function finish() {
            scroll.speed = 0
            if (mode !== "" && mode !== "press" && mode !== "pan") {
                c.line.dragging = false
                c.line.snapLine = -1
                c.line.ghost.shown = false
                Studio.endGesture()
            }
            mode = ""
        }
        onReleased: m => {
            const click = mode === "press"
            finish()
            if (click && m.button === Qt.LeftButton && !justSelected && !(m.modifiers & (Qt.ControlModifier | Qt.ShiftModifier))) Studio.select(c.clipId)
        }
        onCanceled: { Studio.cancelGesture(); finish() }
        onPressAndHold: m => { if (Theme.touch && (mode === "press" || mode === "pan" || mode === "")) { finish(); menu.active ? menu.item.popup() : (menu.active = true, menu.item.popup()) } }
        onClicked: m => { if (m.button === Qt.RightButton) menu.active ? menu.item.popup() : (menu.active = true, menu.item.popup()) }
        Timer { // keep going while the pointer rests at the edge
            id: scroll
            property int speed: 0
            property point point
            interval: 16; repeat: true
            running: speed !== 0 && area.mode !== "" && area.mode !== "press"
            onTriggered: {
                const x = Math.max(0, Math.min(c.line.maxX, c.line.scrollX + speed * 12))
                if (x !== c.line.scrollX) { c.line.scrollX = x; area.drag(point) }
            }
        }
    }

    Rectangle { // transition into this clip
        visible: c.transition !== "" && c.inView
        x: -width / 2
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(18, c.transitionDuration * c.line.pps); height: Math.min(22, c.height - 4)
        radius: 3
        color: Theme.dark ? "#e0e0e0e4" : "#f0ffffff"
        border.color: Theme.accent
        Icon { anchors.centerIn: parent; name: "blend"; size: 12; color: "#202024" }
        TapHandler { onTapped: Studio.select(c.clipId) }
    }

    Loader {
        id: menu
        active: false
        sourceComponent: PopMenu {
            PopItem { text: qsTr("Split at playhead"); action_: "split"; onTriggered: c.line.action("split") }
            PopItem { text: qsTr("Duplicate"); action_: "duplicate"; onTriggered: c.line.action("duplicate") }
            PopItem { text: qsTr("Copy"); action_: "copy"; onTriggered: c.line.action("copy") }
            PopItem { text: qsTr("Cut"); action_: "cut"; onTriggered: c.line.action("cut") }
            PopItem { text: qsTr("Paste look"); action_: "pasteLook"; enabled: Studio.canPaste; onTriggered: c.line.action("pasteLook") }
            PopLine {}
            PopItem { text: qsTr("Mute"); checkable: true; checked: c.muted; enabled: c.audible || c.kind === "audio"; onTriggered: Studio.set("muted", !c.muted) }
            PopItem { text: qsTr("Play backwards"); checkable: true; checked: c.reverse; enabled: c.path !== "" && !c.still; onTriggered: Studio.set("reverse", !c.reverse) }
            PopItem { text: qsTr("Freeze frame"); action_: "freeze"; enabled: c.kind === "video"; onTriggered: c.line.action("freeze") }
            PopItem { text: qsTr("Separate audio"); action_: "detachAudio"; enabled: c.audible && c.kind === "video"; onTriggered: c.line.action("detachAudio") }
            PopItem { text: qsTr("Unlink audio"); visible: Studio.current.linked === true; onTriggered: Studio.unlink() }
            PopMenu {
                title: qsTr("Smart tools")
                PopItem { text: qsTr("Split at scene changes"); enabled: c.kind === "video"; onTriggered: App.smart.splitAtCuts() }
                PopItem { text: qsTr("Mark the beats"); enabled: c.audible || c.kind === "audio"; onTriggered: App.smart.markBeats() }
                PopItem { text: qsTr("Remove pauses"); enabled: c.audible || c.kind === "audio"; onTriggered: App.smart.removeSilence(-38, 0.6) }
                PopItem { text: qsTr("Line up two clips by sound"); enabled: Studio.selection.length === 2; onTriggered: App.smart.lineUp() }
            }
            PopItem { text: qsTr("Group"); action_: "group"; enabled: Studio.selection.length > 1; onTriggered: c.line.action("group") }
            PopItem { text: qsTr("Ungroup"); action_: "ungroup"; visible: Studio.current.grouped === true; onTriggered: c.line.action("ungroup") }
            PopLine {}
            PopItem { text: qsTr("Show file in folder"); enabled: c.path !== "" && !c.missing; onTriggered: App.showInFolder(c.path) }
            PopItem { text: qsTr("Delete"); action_: "delete"; onTriggered: c.line.action("delete") }
            PopItem { text: qsTr("Delete and close gap"); action_: "rippleDelete"; danger: true; onTriggered: c.line.action("rippleDelete") }
        }
    }
}
