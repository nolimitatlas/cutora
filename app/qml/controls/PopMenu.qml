import QtQuick
import QtQuick.Controls.Basic
import Cutora

Menu {
    id: m
    padding: 4
    implicitWidth: {
        let w = 160
        for (let i = 0; i < count; ++i) { const it = itemAt(i); if (it) w = Math.max(w, it.implicitWidth) }
        return w + 8
    }
    background: Rectangle { color: Theme.raised; border.color: Theme.outline; radius: Theme.radius + 1 }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 80 } }
    delegate: PopItem {}
}
