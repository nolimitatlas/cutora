import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Cutora
import "Shapes.js" as Shapes

Sheet {
    id: ex
    title: Exporter.running ? qsTr("Exporting…") : qsTr("Export")
    width: 560
    height: 500
    canClose: !Exporter.running

    readonly property var formats: Exporter.formats()
    property string format: "mp4"
    readonly property var f: formats.find(x => x.id === format)
    property string codec: "h264"
    property string sound: "aac"
    property string preset: ""
    property int short_: 1080      // shorter side
    property string rate: ""       // empty: like the project
    property real mbit: 0          // 0: recommended
    property bool alpha: false
    property bool hardware: true
    property string folder
    readonly property bool picture: codec !== "none"
    readonly property real k: short_ / Math.min(Studio.canvasWidth, Studio.canvasHeight)
    readonly property int outW: Math.round(Studio.canvasWidth * k / 2) * 2
    readonly property int outH: Math.round(Studio.canvasHeight * k / 2) * 2
    readonly property real fpsNow: rate ? rate.split("/")[0] / rate.split("/")[1] : Studio.fps
    readonly property var settings: ({
        path: folder + "/" + name.text + "." + f.extension, width: outW, height: outH,
        fpsNum: rate ? Number(rate.split("/")[0]) : 0, fpsDen: rate ? Number(rate.split("/")[1]) : 1,
        video: codec, audio: sound, videoMbit: mbit, hardware: hardware, transparent: alpha && f.transparent && (codec === "vp9" || codec === "prores")
    })
    readonly property var presets: [
        { id: "youtube", label: "YouTube", short_: 1080, k: 1.5 }, { id: "shorts", label: "TikTok / Reels / Shorts", short_: 1080, k: 1.2 },
        { id: "instagram", label: "Instagram", short_: 1080, k: 0.8 }, { id: "small", label: qsTr("Small file"), short_: 720, k: 0.5 }, { id: "4k", label: "4K", short_: 2160, k: 1 }
    ]
    readonly property var codecNames: ({ h264: qsTr("H.264 – plays everywhere"), hevc: qsTr("HEVC (H.265) – smaller"), av1: qsTr("AV1 – smallest, slower"), vp9: "VP9", prores: qsTr("ProRes – for further editing") })
    readonly property var soundNames: ({ aac: "AAC", opus: "Opus", pcm: qsTr("Uncompressed"), mp3: "MP3", flac: "FLAC", none: qsTr("No sound") })

    function setFormat(id) {
        format = id
        const n = formats.find(x => x.id === id)
        if (!n.video.includes(codec)) codec = n.video[0]
        if (!n.audio.includes(sound)) sound = n.audio[0]
        if (!n.transparent) alpha = false
    }
    function freshName() { const p = Exporter.freeName(folder, Studio.name, f.extension); name.text = p.slice(folder.length + 1, -f.extension.length - 1) }
    onAboutToShow: {
        Exporter.reset()
        if (!folder) folder = App.setting("exportFolder", "") || Exporter.defaultFolder()
        const s = App.setting("export")
        if (s && s.format) { setFormat(s.format); codec = f.video.includes(s.codec) ? s.codec : codec; short_ = Number(s.short_) || 1080 }
        freshName()
    }
    function go() {
        App.setSetting("export", { format: format, codec: codec, short_: short_ })
        App.setSetting("exportFolder", folder)
        Exporter.start(settings)
    }

    ColumnLayout { // choices
        anchors.fill: parent
        visible: !Exporter.running && Exporter.result.path === undefined
        spacing: 6
        Field {
            label: qsTr("Name")
            TextBox { id: name; objectName: "exportName"; Layout.fillWidth: true; validator: RegularExpressionValidator { regularExpression: /[^\\/:*?"<>|]+/ } }
        }
        Field { // a phone puts finished videos in its gallery (Movies/Cutora) instead
            visible: !Theme.touch
            label: qsTr("Folder")
            Label { Layout.fillWidth: true; text: ex.folder; elide: Text.ElideMiddle }
            PushButton { text: qsTr("Change…"); implicitHeight: Theme.touch ? Theme.button : 26; onClicked: folderDialog.open() }
            FolderDialog { id: folderDialog; onAccepted: { ex.folder = App.localPath(selectedFolder); ex.freshName() } }
        }
        Flow {
            Layout.fillWidth: true
            Layout.topMargin: 4
            Layout.bottomMargin: 4
            spacing: 6
            Repeater {
                model: ex.presets
                PushButton {
                    required property var modelData
                    implicitHeight: 26
                    text: modelData.label
                    onClicked: {
                        ex.setFormat("mp4"); ex.codec = "h264"; ex.sound = "aac"; ex.short_ = modelData.short_; ex.rate = ""
                        ex.mbit = Math.round(Exporter.suggestedMbit(ex.outW, ex.outH, ex.fpsNow, "h264") * modelData.k * 10) / 10
                    }
                }
            }
        }
        Field { label: qsTr("Format"); Combo { objectName: "exportFormat"; Layout.fillWidth: true; options: ex.formats; current: ex.format; onPicked: id => { ex.setFormat(id); ex.freshName() } } }
        Field { visible: ex.picture; label: qsTr("Compression"); Combo { Layout.fillWidth: true; options: ex.f.video.map(v => ({ id: v, label: ex.codecNames[v] })); current: ex.codec; onPicked: id => { ex.codec = id; ex.mbit = 0 } } }
        Field {
            visible: ex.picture
            label: qsTr("Resolution")
            Combo { Layout.fillWidth: true; options: [480, 720, 1080, 1440, 2160].concat([480, 720, 1080, 1440, 2160].includes(ex.short_) ? [] : [ex.short_]).map(s => ({ id: s, label: s === 2160 ? "4K (2160p)" : s === 1440 ? "2K (1440p)" : s + "p" })); current: ex.short_; onPicked: s => { ex.short_ = s; ex.mbit = 0 } }
            Label { text: ex.outW + " × " + ex.outH; color: Theme.dim; Layout.preferredWidth: 90 }
        }
        Field {
            visible: ex.picture
            label: qsTr("Frame rate")
            Combo { Layout.fillWidth: true; options: [{ id: "", label: qsTr("Like the project (%1)").arg(Number(Studio.fps.toFixed(3))) }].concat(Shapes.rates); current: ex.rate; onPicked: id => ex.rate = id }
        }
        Field {
            visible: ex.picture && ex.codec !== "prores"
            label: qsTr("Bit rate")
            Combo {
                Layout.fillWidth: true
                readonly property real base: Exporter.suggestedMbit(ex.outW, ex.outH, ex.fpsNow, ex.codec)
                options: [{ id: 0, label: qsTr("Recommended (%1 Mbit/s)").arg(base.toFixed(1)) }, { id: base / 2, label: qsTr("Lower (%1 Mbit/s)").arg((base / 2).toFixed(1)) }, { id: base * 2, label: qsTr("Higher (%1 Mbit/s)").arg((base * 2).toFixed(1)) }]
                    .concat(![0, base / 2, base * 2].includes(ex.mbit) ? [{ id: ex.mbit, label: ex.mbit + " Mbit/s" }] : [])
                current: ex.mbit
                onPicked: id => ex.mbit = id
            }
        }
        Field { visible: ex.f.audio.length > 1; label: qsTr("Sound"); Combo { Layout.fillWidth: true; options: ex.f.audio.map(a => ({ id: a, label: ex.soundNames[a] })); current: ex.sound; onPicked: id => ex.sound = id } }
        RowLayout {
            Toggle { visible: ex.picture; text: qsTr("Use the graphics chip when possible"); checked: ex.hardware; onToggled: ex.hardware = checked }
            Item { implicitWidth: 12 }
            Toggle { visible: ex.f.transparent && (ex.codec === "vp9" || ex.codec === "prores"); text: qsTr("Transparent background"); checked: ex.alpha; onToggled: ex.alpha = checked }
        }
        Item { Layout.fillHeight: true }
        RowLayout {
            Label { Layout.fillWidth: true; color: Theme.dim; text: (Studio.revision, qsTr("%1 long · about %2").arg(Theme.clock(Studio.duration)).arg(App.fileSize(Exporter.estimate(ex.settings)))) }
            PushButton { text: qsTr("Cancel"); onClicked: ex.close() }
            PushButton { objectName: "startExport"; primary: true; text: qsTr("Export"); enabled: Studio.duration > 0 && name.acceptableInput; onClicked: App.exists(ex.settings.path) ? overwrite.open() : ex.go() }
        }
    }
    ColumnLayout { // working
        anchors.fill: parent
        visible: Exporter.running
        spacing: 10
        Item { Layout.fillHeight: true }
        Label { Layout.alignment: Qt.AlignHCenter; text: Math.floor(Exporter.progress * 100) + " %"; font.pixelSize: 34; font.weight: Font.Bold }
        Rectangle {
            Layout.fillWidth: true; implicitHeight: 6; radius: 3; color: Theme.field
            Rectangle { height: 6; radius: 3; width: parent.width * Exporter.progress; color: Theme.accent }
        }
        Label {
            Layout.alignment: Qt.AlignHCenter; color: Theme.dim
            text: Exporter.secondsLeft < 0 ? qsTr("Estimating the time…") : Exporter.secondsLeft < 60 ? qsTr("About %1 s left").arg(Math.max(1, Math.ceil(Exporter.secondsLeft))) : qsTr("About %1 left").arg(Theme.clock(Exporter.secondsLeft))
        }
        Item { Layout.fillHeight: true }
        PushButton { Layout.alignment: Qt.AlignRight; text: qsTr("Stop"); onClicked: Exporter.cancel() }
    }
    ColumnLayout { // done
        id: done
        readonly property var r: Exporter.result
        anchors.fill: parent
        visible: !Exporter.running && r.path !== undefined
        spacing: 10
        Item { Layout.fillHeight: true }
        Icon { Layout.alignment: Qt.AlignHCenter; name: done.r.ok ? "check" : done.r.cancelled ? "x" : "triangleAlert"; size: 40; color: done.r.ok ? Theme.good : done.r.cancelled ? Theme.dim : Theme.danger }
        Label { objectName: "exportOutcome"; Layout.alignment: Qt.AlignHCenter; font.pixelSize: 16; font.weight: Font.DemiBold; text: done.r.ok ? qsTr("Your video is ready") : done.r.cancelled ? qsTr("Export stopped") : qsTr("The export did not work") }
        Label {
            Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; color: Theme.dim
            text: done.r.ok ? App.fileSize(done.r.bytes) + " · " + qsTr("%1 s to make").arg(done.r.seconds.toFixed(1)) + (done.r.encoder ? " · " + done.r.encoder : "") + "\n" + done.r.path : (done.r.error || "")
        }
        Item { Layout.fillHeight: true }
        RowLayout {
            Item { Layout.fillWidth: true }
            PushButton { text: qsTr("Back"); onClicked: { Exporter.reset(); ex.freshName() } }
            PushButton { visible: !!done.r.ok && !Theme.touch; text: qsTr("Show in folder"); onClicked: App.showInFolder(done.r.path) }
            PushButton { visible: !!done.r.ok && Qt.platform.os !== "ios"; primary: true; text: qsTr("Play"); onClicked: Qt.openUrlExternally(done.r.open.startsWith("content:") ? done.r.open : App.fileUrl(done.r.open)) }
        }
    }
    Sheet {
        id: overwrite
        title: qsTr("Replace the existing file?")
        width: 360; height: 140
        Label { width: parent.width; text: name.text + "." + ex.f.extension; color: Theme.dim }
        Row {
            anchors { right: parent.right; bottom: parent.bottom }
            spacing: 8
            PushButton { text: qsTr("Cancel"); onClicked: overwrite.close() }
            PushButton { text: qsTr("Replace"); danger: true; onClicked: { overwrite.close(); ex.go() } }
        }
    }
}
