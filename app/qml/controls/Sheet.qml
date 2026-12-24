import QtQuick
import QtQuick.Controls.Basic
import Cutora

// A dialog in the middle of the window.
Popup {
    id: p
    property string title
    property bool canClose: true
    default property alias body: holder.data
    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    focus: true
    padding: 0
    closePolicy: canClose ? Popup.CloseOnEscape : Popup.NoAutoClose
    Overlay.modal: Rectangle { color: Theme.dark ? "#a0000000" : "#60000000" }
    background: Rectangle { color: Theme.panel; border.color: Theme.outline; radius: 6 }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.fast } }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Theme.fast } }
    contentItem: Item {
        implicitWidth: holder.childrenRect.width
        Label { x: 18; height: 46; text: p.title; font.pixelSize: Theme.large; font.weight: Font.DemiBold }
        IconButton { anchors { right: parent.right; top: parent.top; margins: 9 } glyph: "x"; tip: qsTr("Close"); visible: p.canClose; onClicked: p.close() }
        Item { id: holder; anchors { fill: parent; topMargin: 46; leftMargin: 18; rightMargin: 18; bottomMargin: 16 } }
    }
}
