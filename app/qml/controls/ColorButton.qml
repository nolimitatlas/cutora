import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Cutora

// Shows a colour ("#aarrggbb") and opens a picker.
Item {
    id: c
    property string value: "#ffffffff"
    property bool alpha: true
    signal edited(string v)
    signal gestureStarted()
    signal gestureEnded()
    implicitWidth: 44
    implicitHeight: 24

    function hex(col) {
        const h = x => ("0" + Math.round(x * 255).toString(16)).slice(-2)
        return "#" + h(col.a) + h(col.r) + h(col.g) + h(col.b)
    }
    component Checker: Canvas {
        onPaint: {
            const g = getContext("2d")
            for (let y = 0; y < height; y += 6) for (let x = 0; x < width; x += 6) {
                g.fillStyle = (x + y) % 12 ? "#8a8a8a" : "#c8c8c8"
                g.fillRect(x, y, 6, 6)
            }
        }
    }
    Checker { anchors.fill: parent; anchors.margins: 1 }
    Rectangle { anchors.fill: parent; color: c.value; radius: 3; border.color: area.containsMouse ? Theme.text : Theme.outline }
    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; onClicked: { pop.load(); pop.open() } }

    Popup {
        id: pop
        y: c.height + 4
        x: Math.min(0, c.width - width)
        margins: 8
        padding: 10
        width: 224
        background: Rectangle { color: Theme.raised; border.color: Theme.outline; radius: Theme.radius + 1 }
        property real h: 0
        property real s: 0
        property real v: 1
        property real a: 1
        function load() {
            const col = Qt.color(c.value)
            if (col.hsvHue >= 0) h = col.hsvHue
            s = col.hsvSaturation; v = col.hsvValue; a = col.a
        }
        function push() { c.edited(c.hex(Qt.hsva(h, s, v, a))) }
        contentItem: ColumnLayout {
            spacing: 8
            Item {
                Layout.fillWidth: true
                implicitHeight: 130
                Rectangle { anchors.fill: parent; gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: "white" } GradientStop { position: 1; color: Qt.hsva(pop.h, 1, 1, 1) } } }
                Rectangle { anchors.fill: parent; gradient: Gradient { GradientStop { position: 0; color: "transparent" } GradientStop { position: 1; color: "black" } } }
                Rectangle { x: pop.s * parent.width - 6; y: (1 - pop.v) * parent.height - 6; width: 12; height: 12; radius: 6; color: "transparent"; border.color: pop.v > 0.5 ? "black" : "white"; border.width: 2 }
                MouseArea {
                    anchors.fill: parent
                    function go(m) { pop.s = Math.max(0, Math.min(1, m.x / width)); pop.v = 1 - Math.max(0, Math.min(1, m.y / height)); pop.push() }
                    onPressed: m => { c.gestureStarted(); go(m) }
                    onPositionChanged: m => go(m)
                    onReleased: c.gestureEnded()
                }
            }
            component Strip: Item {
                id: strip
                property real at
                signal moved(real x)
                default property alias back: back.data
                Layout.fillWidth: true
                implicitHeight: 14
                Item { id: back; anchors.fill: parent }
                Rectangle { x: strip.at * (parent.width - 6); width: 6; height: parent.height; color: "transparent"; border.color: "white"; border.width: 2; radius: 2 }
                MouseArea {
                    anchors.fill: parent
                    function go(m) { strip.moved(Math.max(0, Math.min(1, m.x / width))) }
                    onPressed: m => { c.gestureStarted(); go(m) }
                    onPositionChanged: m => go(m)
                    onReleased: c.gestureEnded()
                }
            }
            Strip {
                at: pop.h
                onMoved: x => { pop.h = Math.min(x, 0.999); pop.push() }
                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "#f00" } GradientStop { position: 0.167; color: "#ff0" } GradientStop { position: 0.333; color: "#0f0" }
                        GradientStop { position: 0.5; color: "#0ff" } GradientStop { position: 0.667; color: "#00f" } GradientStop { position: 0.833; color: "#f0f" } GradientStop { position: 1; color: "#f00" }
                    }
                }
            }
            Strip {
                visible: c.alpha
                at: pop.a
                onMoved: x => { pop.a = x; pop.push() }
                Checker { anchors.fill: parent }
                Rectangle { anchors.fill: parent; gradient: Gradient { orientation: Gradient.Horizontal; GradientStop { position: 0; color: "transparent" } GradientStop { position: 1; color: Qt.hsva(pop.h, pop.s, pop.v, 1) } } }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    model: ["#ffffff", "#000000", "#8a8a8a", "#ff3b30", "#ff9500", "#ffd60a", "#34c759", "#00c7be", "#0a84ff", "#5e5ce6", "#bf5af2", "#ff2d8a"]
                    Rectangle {
                        required property string modelData
                        width: 13; height: 13; radius: 2; color: modelData; border.color: Theme.outline
                        TapHandler { onTapped: { const k = pop.a; c.edited("#" + ("0" + Math.round(k * 255).toString(16)).slice(-2) + modelData.slice(1)); pop.load() } }
                    }
                }
            }
            TextBox {
                Layout.fillWidth: true
                text: "#" + c.value.slice(-6).toUpperCase()
                validator: RegularExpressionValidator { regularExpression: /#?[0-9a-fA-F]{6}/ }
                onAccepted: { c.edited("#" + ("0" + Math.round(pop.a * 255).toString(16)).slice(-2) + text.replace("#", "").toLowerCase()); pop.load() }
            }
        }
    }
}
