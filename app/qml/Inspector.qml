import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Cutora
import "Shapes.js" as Shapes
import "Presets.js" as Presets

Rectangle {
    id: ins
    objectName: "inspector"
    property rect aim // chosen in the preview, as fractions of the canvas
    color: Theme.panel
    readonly property var cur: Studio.current
    readonly property string kind: cur.kind || ""
    readonly property bool visual: kind === "video" || kind === "image" || kind === "text"
    property string wanted: "picture"
    property string wantedText: "text"
    readonly property var tabs: {
        if (!kind) return []
        const t = []
        if (kind === "text") t.push({ id: "text", label: qsTr("Text") })
        if (visual) t.push({ id: "picture", label: kind === "text" ? qsTr("Position") : qsTr("Picture") })
        if (kind === "video" || kind === "image") t.push({ id: "colour", label: qsTr("Colour") })
        if (cur.audible) t.push({ id: "audio", label: qsTr("Audio") })
        if (kind === "video" || kind === "audio") t.push({ id: "speed", label: qsTr("Speed") })
        if (visual) t.push({ id: "motion", label: qsTr("Animation") })
        if (kind !== "audio") t.push({ id: "effects", label: qsTr("Effects") })
        if (cur.transition) t.push({ id: "transition", label: qsTr("Transition") })
        return t
    }
    readonly property string tab: kind === "text" && tabs.some(t => t.id === wantedText) ? wantedText : kind !== "text" && tabs.some(t => t.id === wanted) ? wanted : tabs.length ? tabs[0].id : ""

    Tabs { id: strip; width: parent.width; tabs: ins.tabs; current: ins.tab; onPicked: id => { if (ins.kind === "text") ins.wantedText = id; else ins.wanted = id } visible: ins.kind !== "" }
    Label { visible: ins.kind === ""; x: 12; height: strip.implicitHeight; text: qsTr("Project"); font.weight: Font.DemiBold }
    Rectangle { visible: ins.kind === ""; y: strip.implicitHeight - 1; width: parent.width; height: 1; color: Theme.line }
    Loader {
        anchors { fill: parent; topMargin: strip.implicitHeight }
        sourceComponent: ins.kind === "" ? project : ({ picture: picture, colour: colour, audio: audio, speed: speed, motion: motion, effects: effects, transition: transition, text: words })[ins.tab]
    }

    component Params: Repeater {
        property string group
        property var only: null
        property var skip: []
        model: Studio.paramSpecs(group).filter(s => (!only || only.includes(s.id)) && !skip.includes(s.id))
        ParamRow {
            required property var modelData
            Layout.fillWidth: true
            pid: modelData.id; label: modelData.label; min: modelData.min; max: modelData.max; def: modelData.def; scale_: modelData.scale; unit: modelData.unit; keyable: modelData.keyable
            sliderMax: modelData.id === "scale" ? 3 : modelData.id === "volume" ? 2 : modelData.id.startsWith("fade") && modelData.group !== "color" && modelData.max > 1 ? 5 : modelData.max
        }
    }
    function ids(group) { return Studio.paramSpecs(group).map(s => s.id) }
    // A slider bound to a plain field rather than a keyframable parameter.
    component FieldSlider: RowLayout {
        id: fs
        property string field
        property string label
        property real from: 0
        property real to: 1
        property real scale_: 100
        property string unit: "%"
        readonly property real value: Number(ins.cur[field]) || 0
        Layout.fillWidth: true
        spacing: 6
        Label { text: fs.label; color: Theme.dim; Layout.preferredWidth: 88 }
        Slide { Layout.fillWidth: true; from: fs.from; to: fs.to; origin: fs.from < 0 ? 0 : fs.from; value: fs.value; onPressedChanged: pressed ? Studio.beginGesture() : Studio.endGesture(); onMoved: { Studio.set(fs.field, value); value = Qt.binding(() => fs.value) } }
        NumberBox { value: fs.value; from: fs.from; to: fs.to; scale_: fs.scale_; unit: fs.unit; onEdited: v => Studio.set(fs.field, v); onDragStarted: Studio.beginGesture(); onDragEnded: Studio.endGesture() }
    }
    component FieldColor: Field {
        id: fc
        property string field
        property string value: ins.cur[field] || "#ffffffff"
        ColorButton { value: fc.value; onEdited: v => Studio.set(fc.field, v); onGestureStarted: Studio.beginGesture(); onGestureEnded: Studio.endGesture() }
        Item { Layout.fillWidth: true }
    }
    component FieldToggle: Toggle { property string field; checked: !!ins.cur[field]; onToggled: { Studio.set(field, checked); checked = Qt.binding(() => !!ins.cur[field]) } }

    // --- Nothing selected -----------------------------------------------------------
    Component {
        id: project
        Scroller {
            Field { label: qsTr("Name"); Label { text: Studio.name; Layout.fillWidth: true } }
            Field { label: qsTr("Length"); Label { text: (Studio.revision, Studio.timecode(Studio.duration)); Layout.fillWidth: true } }
            Field {
                label: qsTr("Shape")
                Combo {
                    Layout.fillWidth: true
                    options: Shapes.canvases.map(c => ({ id: c.id, label: c.label + "  –  " + c.hint })).concat(Shapes.ratioId(Studio.canvasWidth, Studio.canvasHeight) === "custom" ? [{ id: "custom", label: qsTr("Custom") }] : [])
                    current: Shapes.ratioId(Studio.canvasWidth, Studio.canvasHeight)
                    onPicked: id => { const c = Shapes.canvases.find(c => c.id === id); if (c) Studio.setCanvas(c.w, c.h) }
                }
            }
            Field {
                label: qsTr("Size")
                TextBox { id: w; Layout.fillWidth: true; text: Studio.canvasWidth; validator: IntValidator { bottom: 16; top: 7680 } onAccepted: Studio.setCanvas(Number(text), Studio.canvasHeight) }
                Label { text: "×"; color: Theme.dim }
                TextBox { Layout.fillWidth: true; text: Studio.canvasHeight; validator: IntValidator { bottom: 16; top: 7680 } onAccepted: Studio.setCanvas(Studio.canvasWidth, Number(text)) }
            }
            Field {
                label: qsTr("Frame rate")
                Combo { Layout.fillWidth: true; options: Shapes.rates; current: Shapes.rateId(Studio.fps); onPicked: id => { const [n, d] = id.split("/"); Studio.setFps(Number(n), Number(d)) } }
            }
            Field {
                label: qsTr("Background")
                ColorButton { alpha: false; value: Studio.background; onEdited: v => Studio.background = v; onGestureStarted: Studio.beginGesture(); onGestureEnded: Studio.endGesture() }
                Item { Layout.fillWidth: true }
            }
            Label { Layout.fillWidth: true; Layout.topMargin: 12; wrapMode: Text.WordWrap; color: Theme.faint; font.pixelSize: Theme.small; text: qsTr("Select a clip to change its picture, sound, speed and effects.") }
        }
    }

    // --- Picture --------------------------------------------------------------------
    Component {
        id: picture
        Scroller {
            Section {
                title: qsTr("Position and size")
                resets: ["x", "y", "scale", "rotation"]
                extra: Component { KeyButton { pid: "x,y,scale,rotation" } }
                Params { group: "transform"; only: ["x", "y", "scale", "rotation"] }
                RowLayout {
                    spacing: 6
                    Label { text: qsTr("Quick"); color: Theme.dim; Layout.preferredWidth: 88 }
                    PushButton { text: qsTr("Fill"); implicitHeight: 26; visible: ins.kind !== "text"; onClicked: { const b = Studio.box(); if (b.w) Studio.setParams({ x: 0, y: 0, scale: Math.max(1 / b.w, 1 / b.h) }) } }
                    PushButton { text: qsTr("Centre"); implicitHeight: 26; onClicked: Studio.setParams({ x: 0, y: 0 }) }
                    IconButton { glyph: "flipHorizontal2"; on: !!ins.cur.flipH; tip: qsTr("Mirror"); onClicked: Studio.set("flipH", !ins.cur.flipH) }
                    IconButton { glyph: "flipVertical2"; on: !!ins.cur.flipV; tip: qsTr("Upside down"); onClicked: Studio.set("flipV", !ins.cur.flipV) }
                }
            }
            Section {
                visible: ins.kind === "video"
                title: qsTr("Steady picture"); resets: ["stabilise"]
                Params { group: "stabilise" }
                Label { Layout.fillWidth: true; visible: Studio.valueTick >= 0 && Studio.param("stabilise") > 0; wrapMode: Text.WordWrap; color: Theme.dim; font.pixelSize: Theme.small; text: qsTr("Calms a shaky camera. The picture is enlarged a little to hide its moving edges.") }
            }
            Section {
                title: qsTr("Follow an object"); open: App.smart.aiming
                Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.dim; font.pixelSize: Theme.small; text: App.smart.aiming ? qsTr("Drag the box in the preview onto the object, then press Follow.") : qsTr("This clip moves along with something in the video below it.") }
                Toggle { id: followSize; text: qsTr("Match its size"); checked: true }
                Toggle { id: followTurn; text: qsTr("Match its rotation") }
                RowLayout {
                    PushButton { objectName: "aim"; visible: !App.smart.aiming; text: qsTr("Choose object"); glyph: "crosshair"; enabled: !App.smart.busy; onClicked: App.smart.aiming = true }
                    PushButton { objectName: "follow"; visible: App.smart.aiming; primary: true; text: qsTr("Follow"); onClicked: App.smart.follow(ins.aim, followSize.checked, followTurn.checked) }
                    PushButton { visible: App.smart.aiming; text: qsTr("Cancel"); onClicked: App.smart.aiming = false }
                }
            }
            Section {
                title: qsTr("Blending")
                resets: ["opacity", "motionBlur"]
                Field { label: qsTr("Mode"); Combo { Layout.fillWidth: true; options: Presets.blends; current: ins.cur.blend; onPicked: id => Studio.set("blend", id) } }
                Params { group: "transform"; only: ["opacity", "motionBlur"] }
            }
            Section { visible: ins.kind !== "text"; title: qsTr("Crop"); open: false; resets: ins.ids("crop"); Params { group: "crop" } }
            Section {
                title: qsTr("Mask"); open: !!ins.cur.maskType; resets: ins.ids("mask")
                Field {
                    label: qsTr("Shape")
                    Combo { Layout.fillWidth: true; current: ins.cur.maskType; onPicked: id => Studio.set("maskType", id)
                        options: [["", qsTr("None")], ["linear", qsTr("Line")], ["mirror", qsTr("Band")], ["rect", qsTr("Rectangle")], ["ellipse", qsTr("Ellipse")], ["heart", qsTr("Heart")], ["star", qsTr("Star")]].map(o => ({ id: o[0], label: o[1] })) }
                }
                ColumnLayout {
                    visible: !!ins.cur.maskType
                    spacing: 4
                    FieldToggle { field: "maskInvert"; text: qsTr("Invert") }
                    Params { group: "mask"; skip: ins.cur.maskType === "rect" ? [] : ["maskRound"] }
                }
            }
            Section {
                visible: ins.kind !== "text"
                title: qsTr("Remove background colour"); open: !!ins.cur.chromaKey; resets: ins.ids("chroma")
                FieldToggle { field: "chromaKey"; text: qsTr("Make one colour transparent") }
                ColumnLayout {
                    visible: !!ins.cur.chromaKey
                    spacing: 4
                    FieldColor { label: qsTr("Colour"); field: "chromaColor" }
                    PushButton { text: qsTr("Detect from the edges"); glyph: "pipette"; onClicked: Studio.detectKeyColor() }
                    Params { group: "chroma" }
                }
            }
        }
    }

    // --- Colour ----------------------------------------------------------------------
    Component {
        id: colour
        Scroller {
            Section { title: qsTr("Basics"); resets: ins.ids("color"); Params { group: "color" } }
            Section {
                id: curves
                property string channel: "rgb"
                title: qsTr("Curves")
                open: ["rgb", "r", "g", "b"].some(c => ins.cur["curve." + c])
                Segments { Layout.fillWidth: true; current: curves.channel; onPicked: id => curves.channel = id
                    options: [{ id: "rgb", label: qsTr("All") }, { id: "r", label: qsTr("Red") }, { id: "g", label: qsTr("Green") }, { id: "b", label: qsTr("Blue") }] }
                CurveEditor {
                    objectName: "colourCurve"
                    Layout.fillWidth: true
                    implicitHeight: width * 0.75
                    ink: ({ rgb: Theme.text, r: "#ff5a5a", g: "#4fd07a", b: "#5a9bff" })[curves.channel]
                    points: { const s = ins.cur["curve." + curves.channel]; return s ? s.split(";").map(p => ({ x: Number(p.split(",")[0]), y: Number(p.split(",")[1]) })) : [{ x: 0, y: 0 }, { x: 1, y: 1 }] }
                    onEdited: p => Studio.set("curve." + curves.channel, p.map(q => q.x.toFixed(4) + "," + q.y.toFixed(4)).join(";"))
                    onGestureStarted: Studio.beginGesture()
                    onGestureEnded: Studio.endGesture()
                }
                PushButton { text: qsTr("Reset this curve"); implicitHeight: 26; onClicked: Studio.set("curve." + curves.channel, "") }
            }
            Section {
                title: qsTr("Colour wheels"); open: false
                resets: ins.ids("lift").concat(ins.ids("gamma"), ins.ids("gain"))
                RowLayout {
                    spacing: 8
                    ColorWheel { pid: "lift"; label: qsTr("Shadows"); Layout.fillWidth: true }
                    ColorWheel { pid: "gamma"; label: qsTr("Midtones"); Layout.fillWidth: true }
                    ColorWheel { pid: "gain"; label: qsTr("Highlights"); Layout.fillWidth: true }
                }
            }
            Section {
                id: hsl
                property string band: "Red"
                title: qsTr("Single colours"); open: false; resets: ins.ids("hsl")
                RowLayout {
                    spacing: 6
                    Repeater {
                        model: [["Red", "#f04848"], ["Orange", "#f59a3c"], ["Yellow", "#f2dc4a"], ["Green", "#53c257"], ["Aqua", "#46cfcf"], ["Blue", "#4a78f0"], ["Purple", "#8d56ea"], ["Magenta", "#e04fc0"]]
                        Rectangle {
                            required property var modelData
                            implicitWidth: 22; implicitHeight: 22; radius: 11
                            color: modelData[1]; border.width: 2; border.color: hsl.band === modelData[0] ? Theme.text : "transparent"
                            TapHandler { onTapped: hsl.band = modelData[0] }
                        }
                    }
                }
                Repeater {
                    model: [["Hue", qsTr("Hue")], ["Sat", qsTr("Saturation")], ["Lum", qsTr("Lightness")]]
                    ParamRow { required property var modelData; Layout.fillWidth: true; pid: "hsl" + hsl.band + modelData[0]; label: modelData[1]; min: -1; max: 1; scale_: 100 }
                }
            }
            Section {
                title: qsTr("LUT"); open: !!ins.cur.lut
                RowLayout {
                    Label { Layout.fillWidth: true; text: ins.cur.lut ? ins.cur.lut.split(/[\\/]/).pop() : qsTr("No LUT loaded"); color: Theme.dim }
                    IconButton { visible: !!ins.cur.lut; glyph: "x"; tip: qsTr("Remove"); onClicked: Studio.set("lut", "") }
                    PushButton { text: qsTr("Load…"); implicitHeight: 26; onClicked: lutDialog.open() }
                }
                Params { group: "lut" }
                FileDialog { id: lutDialog; nameFilters: [qsTr("Colour tables (*.cube)")]; onAccepted: App.loadLut(selectedFile) }
            }
        }
    }

    // --- Audio ------------------------------------------------------------------------
    Component {
        id: audio
        Scroller {
            Section { title: qsTr("Level"); resets: ["volume", "pan", "fadeIn", "fadeOut"]; FieldToggle { field: "muted"; text: qsTr("Mute") } Params { group: "audio"; only: ["volume", "pan", "fadeIn", "fadeOut"] } }
            Section { title: qsTr("Clean up"); resets: ["denoise", "enhance", "compress"]; Params { group: "audio"; only: ["denoise", "enhance", "compress"] } }
            Section {
                title: qsTr("Beat and pauses"); open: false
                RowLayout {
                    spacing: 6
                    PushButton { objectName: "beats"; text: qsTr("Mark the beats"); enabled: !App.smart.busy; onClicked: App.smart.markBeats(every.current) }
                    Combo { id: every; Layout.fillWidth: true; property int picked: 1; current: picked; options: [{ id: 1, label: qsTr("every beat") }, { id: 2, label: qsTr("every 2nd") }, { id: 4, label: qsTr("every 4th") }]; onPicked: id => picked = id }
                }
                Rectangle { Layout.fillWidth: true; Layout.topMargin: 4; Layout.bottomMargin: 4; implicitHeight: 1; color: Theme.line }
                RowLayout {
                    Label { text: qsTr("Quieter than"); color: Theme.dim; Layout.preferredWidth: 88 }
                    Slide { id: quiet; Layout.fillWidth: true; from: -60; to: -20; origin: -60; value: -38 }
                    Label { text: Math.round(quiet.value) + " dB"; Layout.preferredWidth: 46; horizontalAlignment: Text.AlignRight }
                }
                RowLayout {
                    Label { text: qsTr("Longer than"); color: Theme.dim; Layout.preferredWidth: 88 }
                    Slide { id: longer; Layout.fillWidth: true; from: 0.2; to: 3; origin: 0.2; value: 0.6 }
                    Label { text: longer.value.toFixed(1) + " s"; Layout.preferredWidth: 46; horizontalAlignment: Text.AlignRight }
                }
                PushButton { objectName: "pauses"; text: qsTr("Remove pauses"); enabled: !App.smart.busy; onClicked: App.smart.removeSilence(quiet.value, longer.value) }
            }
            Section { title: qsTr("Tone"); resets: ["pitch", "eqLow", "eqMid", "eqHigh"]; Params { group: "audio"; only: ["pitch", "eqLow", "eqMid", "eqHigh"] } }
        }
    }

    // --- Speed -------------------------------------------------------------------------
    Component {
        id: speed
        Scroller {
            id: sp
            readonly property bool curved: (ins.cur.speedCurve || []).length > 1
            Segments { Layout.fillWidth: true; current: sp.curved ? "curve" : "even"; options: [{ id: "even", label: qsTr("Even") }, { id: "curve", label: qsTr("Curve") }]
                onPicked: id => Studio.setSpeedCurve(id === "curve" ? Presets.speedCurves[0].points.map(p => Qt.point(p[0], p[1])) : []) }
            RowLayout {
                visible: !sp.curved
                Label { text: qsTr("Speed"); color: Theme.dim; Layout.preferredWidth: 88 }
                Slide { Layout.fillWidth: true; from: Math.log(0.1); to: Math.log(10); origin: 0; value: Math.log(ins.cur.speed || 1); onPressedChanged: pressed ? Studio.beginGesture() : Studio.endGesture()
                    onMoved: { let v = Math.exp(value); if (Math.abs(v - 1) < 0.04) v = 1; Studio.setSpeed(Math.round(v * 100) / 100); value = Qt.binding(() => Math.log(ins.cur.speed || 1)) } }
                NumberBox { value: ins.cur.speed || 1; from: 0.05; to: 100; scale_: 1.0; unit: "×"; decimals: 2; onEdited: v => Studio.setSpeed(v); onDragStarted: Studio.beginGesture(); onDragEnded: Studio.endGesture() }
            }
            ColumnLayout {
                visible: sp.curved
                spacing: 6
                Flow {
                    Layout.fillWidth: true
                    spacing: 6
                    Repeater { model: Presets.speedCurves; PushButton { required property var modelData; implicitHeight: 26; text: modelData.label; onClicked: Studio.setSpeedCurve(modelData.points.map(p => Qt.point(p[0], p[1]))) } }
                }
                CurveEditor {
                    objectName: "speedCurve"
                    Layout.fillWidth: true
                    from: 0.1; to: 10; logarithmic: true; smooth_: false
                    points: ins.cur.speedCurve || []
                    marker: ins.cur.duration ? (Studio.position - ins.cur.start) / ins.cur.duration : -1
                    onEdited: p => Studio.setSpeedCurve(p.map(q => Qt.point(q.x, q.y)))
                    onGestureStarted: Studio.beginGesture()
                    onGestureEnded: Studio.endGesture()
                }
                Label { text: qsTr("Middle line: normal speed. Average: %1×").arg((ins.cur.averageSpeed || 1).toFixed(2)); color: Theme.dim; font.pixelSize: Theme.small }
            }
            Field { label: qsTr("Length"); Label { text: (Studio.revision, Studio.timecode(ins.cur.duration || 0)); Layout.fillWidth: true } }
            FieldToggle { visible: !!ins.cur.audible; field: "keepPitch"; text: qsTr("Keep the pitch of the sound") }
            FieldToggle { field: "reverse"; text: qsTr("Play backwards") }
        }
    }

    // --- Animation -----------------------------------------------------------------------
    Component {
        id: motion
        Scroller {
            Repeater {
                model: [["in", "animIn", qsTr("At the start")], ["out", "animOut", qsTr("At the end")], ["loop", "animLoop", qsTr("All the time")]]
                Section {
                    id: part
                    required property var modelData
                    title: modelData[2]
                    Combo { Layout.fillWidth: true; options: Studio.animationCatalog(part.modelData[0], ins.kind === "text"); current: ins.cur[part.modelData[1]] || ""; onPicked: id => { Studio.set(part.modelData[1], id); part.demo() } }
                    FieldSlider { visible: !!ins.cur[part.modelData[1]]; field: part.modelData[1] + "Duration"; label: part.modelData[0] === "loop" ? qsTr("Pace") : qsTr("Duration"); from: 0.1; to: 3; scale_: 1; unit: "s" }
                    function demo() { // show it right away
                        if (part.modelData[0] === "out") Studio.seek(ins.cur.start + ins.cur.duration - ins.cur.animOutDuration - 0.2)
                        else Studio.seek(ins.cur.start)
                        Studio.play(1)
                    }
                }
            }
        }
    }

    // --- Effects ---------------------------------------------------------------------------
    Component {
        id: effects
        Scroller {
            Label { visible: Studio.effectStack.length === 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.dim; text: qsTr("No effects yet. Pick one under Effects or Filters on the left, or drag it onto the clip.") }
            Repeater {
                model: Studio.effectStack
                Section {
                    id: fx
                    required property var modelData
                    required property int index
                    title: modelData.name || modelData.label
                    extra: Component {
                        Row {
                            IconButton { glyph: "arrowUp"; size: 13; tint: Theme.dim; enabled: fx.index > 0; tip: qsTr("Earlier"); onClicked: Studio.moveEffect(fx.modelData.uid, -1) }
                            IconButton { glyph: fx.modelData.enabled ? "eye" : "eyeOff"; size: 13; tint: fx.modelData.enabled ? Theme.dim : Theme.accent; tip: fx.modelData.enabled ? qsTr("Turn off") : qsTr("Turn on"); onClicked: Studio.enableEffect(fx.modelData.uid, !fx.modelData.enabled) }
                            IconButton { glyph: "trash2"; size: 13; tint: Theme.dim; tip: qsTr("Remove"); onClicked: Studio.removeEffect(fx.modelData.uid) }
                        }
                    }
                    Repeater {
                        model: fx.modelData.params
                        ParamRow { required property var modelData; Layout.fillWidth: true; pid: "fx:" + fx.modelData.uid + ":" + modelData.id; label: modelData.label; min: modelData.min; max: modelData.max; def: modelData.def; scale_: modelData.scale; unit: modelData.unit; keyable: modelData.keyable }
                    }
                    Repeater {
                        model: fx.modelData.colors
                        Field { required property var modelData; label: modelData.label; ColorButton { value: modelData.value; onEdited: v => Studio.setEffectColor(fx.modelData.uid, modelData.id, v) } Item { Layout.fillWidth: true } }
                    }
                }
            }
        }
    }
    Component {
        id: transition
        Scroller {
            id: tr
            readonly property var info: Studio.effectInfo(ins.cur.transition || "", true)
            Section {
                title: tr.info.label || ""
                extra: Component { IconButton { glyph: "trash2"; size: 13; tint: Theme.dim; tip: qsTr("Remove"); onClicked: Studio.set("transition", "") } }
                FieldSlider { field: "transitionDuration"; label: qsTr("Duration"); from: 0.1; to: 3; scale_: 1; unit: "s" }
                Repeater {
                    model: tr.info.params || []
                    ParamRow { required property var modelData; Layout.fillWidth: true; pid: "tr:" + modelData.id; label: modelData.label; min: modelData.min; max: modelData.max; def: modelData.def; scale_: modelData.scale; unit: modelData.unit; keyable: false }
                }
                Repeater {
                    model: tr.info.colors || []
                    Field { required property var modelData; label: modelData.label; ColorButton { value: (ins.cur.transitionColors || {})[modelData.id] || modelData.value; onEdited: v => Studio.setEffectColor("tr", modelData.id, v) } Item { Layout.fillWidth: true } }
                }
                PushButton { Layout.fillWidth: true; text: qsTr("Use on every cut of this track"); onClicked: Studio.transitionToAll() }
            }
        }
    }

    // --- Text ------------------------------------------------------------------------------
    Component {
        id: words
        Scroller {
            ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: 84
                TextArea {
                    id: edit
                    objectName: "textEdit"
                    color: Theme.text
                    wrapMode: TextArea.Wrap
                    selectByMouse: true
                    selectionColor: Theme.accent
                    background: Rectangle { color: Theme.field; radius: Theme.radius; border.color: edit.activeFocus ? Theme.accent : Theme.outline }
                    property string shown: ins.cur["text.text"] || ""
                    onShownChanged: if (shown !== text) text = shown
                    Component.onCompleted: text = shown
                    onTextChanged: if (activeFocus && text !== shown) Studio.set("text.text", text)
                    onActiveFocusChanged: activeFocus ? Studio.beginGesture() : Studio.endGesture() // typing is one step
                    Keys.onEscapePressed: focus = false
                }
            }
            RowLayout {
                spacing: 6
                Combo { Layout.fillWidth: true; showFonts: true; options: (App.settingsTick, App.fonts()).map(f => ({ id: f, label: f })); current: ins.cur["text.font"]; onPicked: id => Studio.set("text.font", id) }
                IconButton { glyph: "plus"; tip: qsTr("Add a font file"); onClicked: fontDialog.open() }
                FileDialog { id: fontDialog; nameFilters: [qsTr("Fonts (*.ttf *.otf *.ttc)")]; onAccepted: { const f = App.addFont(selectedFile); if (f) Studio.set("text.font", f) } }
            }
            RowLayout {
                spacing: 2
                Repeater {
                    model: [["bold", "bold", qsTr("Bold")], ["italic", "italic", qsTr("Italic")], ["underline", "underline", qsTr("Underline")], ["uppercase", "caseUpper", qsTr("Capitals")]]
                    IconButton { required property var modelData; glyph: modelData[1]; tip: modelData[2]; on: !!ins.cur["text." + modelData[0]]; onClicked: Studio.set("text." + modelData[0], !on) }
                }
                Item { Layout.fillWidth: true }
                Segments { current: ins.cur["text.align"]; onPicked: id => Studio.set("text.align", id); options: [{ id: "left", glyph: "textAlignStart" }, { id: "center", glyph: "textAlignCenter" }, { id: "right", glyph: "textAlignEnd" }] }
            }
            Section {
                title: qsTr("Letters")
                FieldSlider { field: "text.size"; label: qsTr("Size"); from: 0.01; to: 0.4; scale_: 1000; unit: "" }
                FieldColor { label: qsTr("Colour"); field: "text.color" }
                Field {
                    label: qsTr("Gradient")
                    Toggle { checked: !!ins.cur["text.color2"]; onToggled: Studio.set("text.color2", checked ? "#ffff6b3d" : "") }
                    ColorButton { visible: !!ins.cur["text.color2"]; value: ins.cur["text.color2"] || "#ffffffff"; onEdited: v => Studio.set("text.color2", v); onGestureStarted: Studio.beginGesture(); onGestureEnded: Studio.endGesture() }
                    Item { Layout.fillWidth: true }
                }
                FieldSlider { field: "text.letterSpacing"; label: qsTr("Letter gap"); from: -0.1; to: 0.6 }
                FieldSlider { field: "text.lineSpacing"; label: qsTr("Line gap"); from: 0.7; to: 2.5 }
                FieldSlider { field: "text.maxWidth"; label: qsTr("Line width"); from: 0.1; to: 1.5 }
            }
            Section { title: qsTr("Outline"); open: ins.cur["text.strokeWidth"] > 0; FieldSlider { field: "text.strokeWidth"; label: qsTr("Width"); from: 0; to: 0.4 } FieldColor { label: qsTr("Colour"); field: "text.strokeColor" } }
            Section {
                title: qsTr("Background"); open: ins.cur["text.bgOpacity"] > 0
                FieldSlider { field: "text.bgOpacity"; label: qsTr("Opacity") }
                FieldColor { label: qsTr("Colour"); field: "text.bgColor" }
                FieldSlider { field: "text.bgRadius"; label: qsTr("Corners") }
                FieldSlider { field: "text.bgPadding"; label: qsTr("Margin"); to: 1.5 }
            }
            Section {
                title: qsTr("Shadow"); open: ins.cur["text.shadowOpacity"] > 0
                FieldSlider { field: "text.shadowOpacity"; label: qsTr("Opacity") }
                FieldColor { label: qsTr("Colour"); field: "text.shadowColor" }
                FieldSlider { field: "text.shadowDistance"; label: qsTr("Distance"); to: 0.5 }
                FieldSlider { field: "text.shadowBlur"; label: qsTr("Softness"); to: 0.5 }
                FieldSlider { field: "text.shadowAngle"; label: qsTr("Direction"); from: -180; to: 180; scale_: 1; unit: "°" }
            }
            Section { title: qsTr("Glow"); open: ins.cur["text.glow"] > 0; FieldSlider { field: "text.glow"; label: qsTr("Strength") } FieldColor { label: qsTr("Colour"); field: "text.glowColor" } }
            Section {
                visible: !!ins.cur["text.timed"]
                title: qsTr("Spoken words")
                Field { label: qsTr("Style"); Combo { Layout.fillWidth: true; current: ins.cur["text.wordMode"]; onPicked: id => Studio.set("text.wordMode", id)
                    options: [["", qsTr("Plain")], ["highlight", qsTr("Colour the word")], ["box", qsTr("Box behind the word")], ["karaoke", qsTr("Karaoke")], ["reveal", qsTr("Appear as spoken")]].map(o => ({ id: o[0], label: o[1] })) } }
                FieldColor { label: qsTr("Colour"); field: "text.highlightColor" }
            }
        }
    }
}
