import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Cutora

Rectangle {
    id: tl
    objectName: "timeline"
    color: Theme.panel
    signal action(string id)

    property real pps: 60          // pixels per second
    property real scrollX: 0
    property real scrollY: 0
    property real snapLine: -1     // seconds; where something has snapped to
    property bool dragging: false
    property real frozenPad: 0
    readonly property bool narrow: width < 640 // a phone: smaller track heads, a tool row that scrolls
    readonly property real headW: narrow ? 44 : 104
    readonly property real minPps: Math.max(0.02, Math.min(60, (view.width - 40) / Math.max(1, Studio.duration) * 0.5))
    readonly property real maxPps: Studio.fps * 24
    readonly property real contentW: Studio.duration * pps + view.width * 0.6
    readonly property real maxX: Math.max(0, contentW - view.width)

    function heightOf(t) { return t.kind === "text" || t.kind === "effect" ? 26 : t.kind === "audio" ? 44 : t.main ? 66 : 50 }
    readonly property var lanes: {
        const out = []
        let y = 0
        for (const t of Studio.tracks) { const h = heightOf(t); out.push({ y: y, h: h, kind: t.kind, main: t.main, locked: t.locked }); y += h + 3 }
        return out
    }
    readonly property real lanesH: lanes.length ? lanes[lanes.length - 1].y + lanes[lanes.length - 1].h : 0
    readonly property real pad: dragging ? frozenPad : Math.max(10, (view.height - lanesH) / 2)
    readonly property real maxY: Math.max(0, lanesH + 24 - view.height)
    onMaxXChanged: scrollX = Math.min(scrollX, maxX)
    onMaxYChanged: scrollY = Math.min(scrollY, maxY)

    function trackAt(y, l) { // index, or -1 above the first and the count below the last
        for (let i = 0; i < l.length; ++i) if (y < l[i].y + l[i].h + 1.5) return y < l[0].y - 6 ? -1 : i
        return l.length
    }
    function timeAt(x) { return Math.max(0, (x + scrollX) / pps) }
    function zoomTo(p, x) {
        const t = (x + scrollX) / pps
        pps = Math.max(minPps, Math.min(maxPps, p))
        scrollX = Math.max(0, Math.min(maxX, t * pps - x))
    }
    function zoomBy(k) {
        const x = Studio.position * pps - scrollX
        zoomTo(pps * k, x >= 0 && x <= view.width ? x : view.width / 2)
    }
    function fit() { if (Studio.duration > 0) { pps = Math.max(minPps, Math.min(maxPps, (view.width - 60) / Studio.duration)); scrollX = 0 } }
    function reveal(t) {
        const x = t * pps - scrollX
        if (x < 0 || x > view.width - 20) scrollX = Math.max(0, Math.min(maxX, t * pps - view.width * 0.15))
    }
    // Snapped time for `t`, remembering where the guide line belongs.
    function snapped(t, except) {
        const s = Studio.snap(t, 8 / pps, except || [])
        snapLine = s
        return s >= 0 ? s : t
    }
    Connections {
        target: Studio
        function onPositionChanged() { if (!scrub.pressed && !tl.dragging) tl.reveal(Studio.position) }
    }

    // --- Toolbar ---------------------------------------------------------------
    Item {
        id: tools
        width: parent.width
        height: Theme.control + 8
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
        Flickable {
            id: toolFlick
            anchors.fill: parent
            clip: true
            contentWidth: toolRow.width + 18
            interactive: contentWidth > width
            boundsBehavior: Flickable.StopAtBounds
        RowLayout {
            id: toolRow
            x: 8
            width: Math.max(toolFlick.width - 18, implicitWidth)
            height: parent.height
            spacing: 2
            component Tool: IconButton { property bool needs: true; enabled: needs; onClicked: tl.action(command) }
            readonly property bool any: Studio.selection.length > 0
            Tool { objectName: "split"; glyph: "squareSplitHorizontal"; tip: qsTr("Split"); command: "split"; needs: Studio.duration > 0 }
            Tool { glyph: "panelLeft"; tip: qsTr("Trim start to playhead"); command: "trimLeft"; needs: Studio.duration > 0 }
            Tool { glyph: "panelLeft"; rotation: 180; tip: qsTr("Trim end to playhead"); command: "trimRight"; needs: Studio.duration > 0 }
            Tool { glyph: "trash2"; tip: qsTr("Delete"); command: "delete"; needs: parent.any }
            Tool { glyph: "copy"; tip: qsTr("Duplicate"); command: "duplicate"; needs: parent.any }
            Tool { glyph: "snowflake"; tip: qsTr("Freeze frame"); command: "freeze"; needs: Studio.duration > 0 }
            Tool { glyph: "bookmark"; tip: qsTr("Marker"); command: "marker"; needs: Studio.duration > 0 }
            Item { Layout.fillWidth: true }
            RowLayout { // what the smart tools are doing
                objectName: "smartBusy"
                visible: App.smart.busy
                spacing: 8
                Layout.rightMargin: 14
                Label { text: App.smart.label; color: Theme.dim }
                Rectangle { implicitWidth: 90; implicitHeight: 4; radius: 2; color: Theme.field; Rectangle { height: 4; radius: 2; width: parent.width * App.smart.progress; color: Theme.accent } }
                IconButton { glyph: "x"; size: 12; tip: qsTr("Stop"); onClicked: App.smart.cancel() }
            }
            Tool { glyph: "magnet"; tip: qsTr("Main track magnet: no gaps between main clips"); command: "magnet"; on: Studio.magnet }
            Tool { glyph: "crosshair"; tip: qsTr("Snapping"); command: "snapping"; on: Studio.snapping }
            Tool { glyph: "link2"; tip: qsTr("Overlays move with the main clip below them"); command: "linkage"; on: Studio.linkage }
            Rectangle { implicitWidth: 1; implicitHeight: 18; color: Theme.line; Layout.margins: 4 }
            Tool { glyph: "zoomOut"; tip: qsTr("Zoom out"); command: "zoomOut" }
            Slide {
                visible: !tl.narrow // two fingers zoom on a phone
                implicitWidth: 110
                from: Math.log(tl.minPps); to: Math.log(tl.maxPps); origin: from
                value: Math.log(tl.pps)
                onMoved: { const p = Math.exp(value); tl.zoomBy(p / tl.pps); value = Qt.binding(() => Math.log(tl.pps)) }
            }
            Tool { glyph: "zoomIn"; tip: qsTr("Zoom in"); command: "zoomIn" }
            Tool { glyph: "maximize"; tip: qsTr("Fit everything"); command: "zoomFit" }
        }
        }
    }

    // --- Track heads --------------------------------------------------------------
    Item {
        id: heads
        anchors { left: parent.left; top: ruler.bottom; bottom: parent.bottom }
        width: tl.headW
        clip: true
        Repeater {
            model: Studio.tracks
            Item {
                id: head
                required property var modelData
                required property int index
                readonly property var lane: tl.lanes[index] || { y: 0, h: 0 }
                y: tl.pad + lane.y - tl.scrollY
                width: tl.headW
                height: lane.h
                Rectangle { anchors { fill: parent; rightMargin: 1 } color: over.hovered ? Theme.hover : "transparent" }
                HoverHandler { id: over }
                Icon { x: tl.narrow ? (tl.headW - 15) / 2 : 9; anchors.verticalCenter: parent.verticalCenter; size: tl.narrow ? 15 : 13; color: Theme.faint; name: ({ video: head.modelData.main ? "film" : "layers", text: "type", effect: "sparkles", audio: "music" })[head.modelData.kind] }
                MouseArea { // a phone has no room for the flags: they move into a menu
                    objectName: "trackHead:" + head.index
                    anchors.fill: parent
                    visible: tl.narrow
                    onClicked: flags.popup()
                    PopMenu {
                        id: flags
                        PopItem { text: head.modelData.locked ? qsTr("Unlock track") : qsTr("Lock track"); onTriggered: Studio.setTrack(head.index, "locked", !head.modelData.locked) }
                        PopItem { visible: head.modelData.kind !== "audio"; text: head.modelData.hidden ? qsTr("Show track") : qsTr("Hide track"); onTriggered: Studio.setTrack(head.index, "hidden", !head.modelData.hidden) }
                        PopItem { visible: head.modelData.kind === "audio" || head.modelData.kind === "video"; text: head.modelData.muted ? qsTr("Unmute track") : qsTr("Mute track"); onTriggered: Studio.setTrack(head.index, "muted", !head.modelData.muted) }
                    }
                }
                Rectangle { // what the hidden flags would show
                    visible: tl.narrow && (head.modelData.locked || head.modelData.hidden || head.modelData.muted)
                    anchors { right: parent.right; rightMargin: 5; top: parent.top; topMargin: 5 }
                    width: 6; height: 6; radius: 3; color: Theme.accent
                }
                Row {
                    visible: !tl.narrow
                    anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter }
                    component Flag: IconButton { implicitWidth: 21; implicitHeight: 22; size: 13 }
                    Flag {
                        glyph: head.modelData.locked ? "lock" : "lockOpen"; tint: head.modelData.locked ? Theme.accent : Theme.faint
                        tip: head.modelData.locked ? qsTr("Unlock track") : qsTr("Lock track")
                        onClicked: Studio.setTrack(head.index, "locked", !head.modelData.locked)
                    }
                    Flag {
                        visible: head.modelData.kind !== "audio"
                        glyph: head.modelData.hidden ? "eyeOff" : "eye"; tint: head.modelData.hidden ? Theme.accent : Theme.faint
                        tip: head.modelData.hidden ? qsTr("Show track") : qsTr("Hide track")
                        onClicked: Studio.setTrack(head.index, "hidden", !head.modelData.hidden)
                    }
                    Flag {
                        visible: head.modelData.kind === "audio" || head.modelData.kind === "video"
                        glyph: head.modelData.muted ? "volumeX" : "volume2"; tint: head.modelData.muted ? Theme.accent : Theme.faint
                        tip: head.modelData.muted ? qsTr("Unmute track") : qsTr("Mute track")
                        onClicked: Studio.setTrack(head.index, "muted", !head.modelData.muted)
                    }
                }
            }
        }
    }
    Rectangle { x: tl.headW - 1; anchors { top: tools.bottom; bottom: parent.bottom } width: 1; color: Theme.line; z: 3 }

    // --- Ruler ----------------------------------------------------------------------
    Item {
        id: ruler
        anchors { left: parent.left; leftMargin: tl.headW; right: parent.right; top: tools.bottom }
        height: 24
        clip: true
        readonly property real step: {
            for (const s of [1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 900, 1800, 3600]) if (s * tl.pps >= 74) return s
            return 7200
        }
        readonly property real frames: { // below one second, count in frames
            if (tl.pps < 148) return 0
            for (const f of [1, 2, 5, 10, 15]) if (f / Studio.fps * tl.pps >= 74) return f
            return 0
        }
        readonly property real unit: frames ? frames / Studio.fps : step
        readonly property int first: Math.floor(tl.scrollX / (unit * tl.pps))
        Repeater {
            model: Math.min(200, Math.ceil(ruler.width / (ruler.unit * tl.pps)) + 1)
            Item {
                id: mark
                required property int index
                readonly property real t: (ruler.first + index) * ruler.unit
                x: t * tl.pps - tl.scrollX
                height: ruler.height
                Rectangle { y: 14; width: 1; height: 10; color: Theme.faint }
                Label {
                    x: 4; y: 4
                    font.pixelSize: 10
                    color: Theme.dim
                    text: ruler.frames && Math.abs(mark.t - Math.round(mark.t)) > 1e-6 ? Math.round((mark.t - Math.floor(mark.t + 1e-6)) * Studio.fps) + "f" : Theme.clock(mark.t)
                }
                Repeater {
                    model: 4
                    Rectangle { required property int index; x: (index + 1) * ruler.unit * tl.pps / 5; y: 19; width: 1; height: 5; color: Theme.outline }
                }
            }
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
        Repeater {
            model: Studio.markers
            Item {
                id: flag
                required property var modelData
                x: modelData.t * tl.pps - tl.scrollX
                Rectangle { x: -3; y: 13; width: 7; height: 7; rotation: 45; color: flag.modelData.beat ? Theme.good : Theme.accent; antialiasing: true }
                MouseArea {
                    id: flagArea
                    x: -6; y: 9; width: 12; height: 15; hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: m => m.button === Qt.RightButton ? markerMenu.popup() : Studio.seek(flag.modelData.t)
                }
                Tip { visible: flagArea.containsMouse && flag.modelData.label !== ""; text: flag.modelData.label }
                PopMenu { id: markerMenu; PopItem { text: qsTr("Remove marker"); onTriggered: Studio.removeMarker(flag.modelData.t) } }
            }
        }
        MouseArea {
            id: scrub
            objectName: "ruler"
            anchors.fill: parent
            z: -1
            function go(x) { Studio.seek(tl.timeAt(Math.max(0, Math.min(width, x)))) }
            onPressed: m => { Studio.pause(); go(m.x) }
            onPositionChanged: m => go(m.x)
        }
    }

    // --- Tracks -----------------------------------------------------------------------
    Item {
        id: view
        objectName: "tracks"
        anchors { left: ruler.left; right: parent.right; top: ruler.bottom; bottom: parent.bottom }
        clip: true

        MouseArea { // empty space: move the playhead, or drag a selection frame
            id: empty
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            property point from
            property bool framing: false
            property bool panning: false
            property point at0
            property point scroll0
            onPressed: m => { tl.forceActiveFocus(); from = Qt.point(m.x + tl.scrollX, m.y); at0 = Qt.point(m.x, m.y); scroll0 = Qt.point(tl.scrollX, tl.scrollY); framing = false; panning = false }
            onPositionChanged: m => {
                if (!(m.buttons & Qt.LeftButton)) return
                if (!framing && !panning && Math.hypot(m.x - at0.x, m.y - at0.y) < (Theme.touch ? 10 : 5)) return
                if (Theme.touch) { // a finger scrolls; a mouse draws a selection frame
                    panning = true
                    tl.scrollX = Math.max(0, Math.min(tl.maxX, scroll0.x - (m.x - at0.x)))
                    tl.scrollY = Math.max(0, Math.min(tl.maxY, scroll0.y - (m.y - at0.y)))
                    return
                }
                framing = true
                frame.a = from.x - tl.scrollX; frame.b = m.x; frame.c = from.y; frame.d = m.y
                const y0 = Math.min(from.y, m.y) - tl.pad + tl.scrollY, y1 = Math.max(from.y, m.y) - tl.pad + tl.scrollY
                let first = 1e9, last = -1
                tl.lanes.forEach((l, i) => { if (l.y < y1 && l.y + l.h > y0) { first = Math.min(first, i); last = Math.max(last, i) } })
                Studio.selectArea(tl.timeAt(Math.min(frame.a, frame.b)), tl.timeAt(Math.max(frame.a, frame.b)), first, last)
            }
            onReleased: framing = false
            onPressAndHold: m => { if (Theme.touch && !panning) emptyMenu.popup() }
            onClicked: m => {
                if (framing || panning) return
                Studio.clearSelection()
                Studio.pause()
                Studio.seek(tl.timeAt(m.x))
                if (m.button === Qt.RightButton) emptyMenu.popup()
            }
        }
        PopMenu {
            id: emptyMenu
            PopItem { text: qsTr("Paste"); action_: "paste"; enabled: Studio.canPaste; onTriggered: tl.action("paste") }
            PopItem { text: qsTr("Add text"); action_: "text"; onTriggered: tl.action("text") }
            PopItem { text: qsTr("Add marker"); action_: "marker"; onTriggered: tl.action("marker") }
            PopLine {}
            PopItem { text: qsTr("Import media…"); action_: "import"; onTriggered: tl.action("import") }
        }

        Repeater { // lane backgrounds
            model: tl.lanes
            Rectangle {
                required property var modelData
                x: 0; y: tl.pad + modelData.y - tl.scrollY
                width: view.width; height: modelData.h
                color: Theme.dark ? "#0affffff" : "#0a000000"
                z: -1
            }
        }
        Repeater {
            id: clips
            model: Studio.clips
            TimelineClip { line: tl }
        }
        Rectangle { // what is being dragged, following the pointer
            id: ghost
            property bool shown: false
            visible: shown
            z: 20
            radius: 3
            color: "#30ffffff"
            border.color: Theme.accent
        }
        Rectangle {
            id: frame
            property real a; property real b; property real c; property real d
            visible: empty.framing
            x: Math.min(a, b); y: Math.min(c, d); width: Math.abs(a - b); height: Math.abs(c - d)
            color: "#22ff6b3d"; border.color: Theme.accent
            z: 25
        }
        Rectangle { // snap guide
            visible: tl.snapLine >= 0
            x: Math.round(tl.snapLine * tl.pps - tl.scrollX); width: 1; height: view.height
            color: Theme.accent
            z: 30
        }
        Column {
            anchors.centerIn: parent
            visible: Studio.duration === 0 && !drop.containsDrag
            spacing: 6
            Label { anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("Drag media here to start"); color: Theme.dim; font.pixelSize: Theme.large }
        }

        DropArea {
            id: drop
            anchors.fill: parent
            property real at: 0
            property int track: -1
            function aim(e) {
                const t = tl.timeAt(e.x)
                track = tl.trackAt(e.y - tl.pad + tl.scrollY, tl.lanes)
                at = tl.snapped(t)
            }
            onPositionChanged: e => aim(e)
            onEntered: e => aim(e)
            onExited: tl.snapLine = -1
            onDropped: e => {
                aim(e)
                tl.snapLine = -1
                const s = e.source, lane = track >= tl.lanes.length ? -1 : track
                if (!s || !s.payload) {
                    if (e.hasUrls) App.importFiles(e.urls, true, at)
                    return
                }
                const p = s.payload
                if (p.media) Studio.addMedia(p.media, at, lane)
                else if (p.text) Studio.addText(p.text, at, lane)
                else if (p.effect || p.filter || p.transition) {
                    const id = view.clipUnder(e.x, e.y)
                    if (p.effect) id ? Studio.addEffect(p.effect, id) : Studio.addEffectClip(p.effect, at)
                    else if (p.filter) id ? Studio.addFilter(p.label, p.filter, id) : Studio.addFilterClip(p.label, p.filter, at)
                    else Studio.addTransition(p.transition, Studio.cutNear(tl.timeAt(e.x), 40 / tl.pps, lane))
                }
            }
        }
        function clipUnder(x, y) {
            for (let i = clips.count - 1; i >= 0; --i) { const c = clips.itemAt(i); if (c && x >= c.x && x < c.x + c.width && y >= c.y && y < c.y + c.height) return c.clipId }
            return ""
        }
        Rectangle { // where a drop will land
            visible: drop.containsDrag
            x: drop.at * tl.pps - tl.scrollX - 1; width: 2; height: view.height
            color: Theme.accent
            z: 31
        }
    }

    // Playhead, over ruler and tracks
    Item {
        anchors { left: ruler.left; right: parent.right; top: ruler.top; bottom: parent.bottom }
        clip: true
        z: 5
        Item {
            objectName: "playhead"
            x: Math.round(Studio.position * tl.pps - tl.scrollX)
            height: parent.height
            Rectangle { x: 0; y: 10; width: 1; height: parent.height; color: Theme.playhead }
            Rectangle { x: -4; y: 6; width: 9; height: 11; radius: 2; color: Theme.playhead }
        }
    }

    PinchHandler { // two fingers zoom around the point between them
        objectName: "pinch"
        target: null
        property real pps0
        onActiveChanged: if (active) pps0 = tl.pps
        onActiveScaleChanged: if (active) tl.zoomTo(pps0 * activeScale, Math.max(0, centroid.position.x - tl.headW))
    }
    WheelHandler {
        acceptedModifiers: Qt.KeyboardModifierMask
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        target: null
        orientation: Qt.Vertical
        onWheel: e => {
            const x = point.position.x - tl.headW, dy = e.angleDelta.y, dx = e.angleDelta.x
            if (e.modifiers & Qt.ControlModifier) tl.zoomTo(tl.pps * Math.pow(1.0018, dy), Math.max(0, x))
            else if (dx || (e.modifiers & (Qt.ShiftModifier | Qt.AltModifier)) || tl.maxY <= 0) tl.scrollX = Math.max(0, Math.min(tl.maxX, tl.scrollX - (dx || dy) * 0.8))
            else tl.scrollY = Math.max(0, Math.min(tl.maxY, tl.scrollY - dy * 0.4))
        }
    }
    ScrollBar {
        id: hbar
        orientation: Qt.Horizontal
        anchors { left: ruler.left; right: parent.right; bottom: parent.bottom }
        z: 6
        size: view.width / Math.max(view.width, tl.contentW)
        policy: size < 0.999 ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
        active: true
        position: tl.scrollX / Math.max(1, tl.contentW)
        onPositionChanged: if (pressed) tl.scrollX = position * tl.contentW
        onPressedChanged: if (!pressed) position = Qt.binding(() => tl.scrollX / Math.max(1, tl.contentW))
        padding: 2
        contentItem: Rectangle { implicitHeight: 6; radius: 3; color: hbar.pressed ? Theme.dim : Theme.outline }
        background: null
    }

    property alias ghost: ghost
    property alias view: view
}
