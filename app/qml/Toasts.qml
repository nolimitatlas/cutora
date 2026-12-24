import QtQuick
import Cutora

Item {
    id: t
    z: 1000
    function show(message, error) {
        text.text = message
        box.error = error
        hide.interval = Math.max(error ? 6000 : 2200, message.length * 60)
        box.shown = true
        hide.restart()
    }
    Timer { id: hide; onTriggered: box.shown = false }
    Rectangle {
        id: box
        property bool shown: false
        property bool error: false
        anchors.horizontalCenter: parent.horizontalCenter
        y: shown ? 52 : 40
        opacity: shown ? 1 : 0
        visible: opacity > 0
        width: Math.min(text.implicitWidth, 560) + 44
        height: text.height + 18
        radius: Theme.radius
        color: Theme.raised
        border.color: error ? Theme.danger : Theme.outline
        Behavior on opacity { NumberAnimation { duration: 140 } }
        Behavior on y { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
        Icon { x: 12; anchors.verticalCenter: parent.verticalCenter; name: box.error ? "triangleAlert" : "info"; size: 14; color: box.error ? Theme.danger : Theme.dim }
        Label { id: text; x: 34; anchors.verticalCenter: parent.verticalCenter; width: Math.min(implicitWidth, 560); wrapMode: Text.WordWrap; elide: Text.ElideNone }
        TapHandler { onTapped: box.shown = false }
    }
}
