import QtQuick
import QtQuick.Controls.Basic
import Cutora

// A dialog in the middle of the window. It keeps the size it asks for while that fits; on a smaller
// screen it shrinks to the window and its contents scroll.
Popup {
    id: p
    property string title
    property bool canClose: true
    default property alias body: holder.data
    // The size the dialog was written for; taller on a touch screen, whose controls are taller.
    property real wantWidth
    property real wantHeight
    readonly property real stretch: Theme.touch ? 1.35 : 1
    Component.onCompleted: {
        wantWidth = width
        wantHeight = height
        width = Qt.binding(() => Math.min(wantWidth, parent ? parent.width - 16 : wantWidth))
        height = Qt.binding(() => Math.min(wantHeight * stretch, parent ? parent.height - 16 : wantHeight))
    }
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
        readonly property int head: Theme.touch ? 52 : 46
        Label { x: 18; height: parent.head; verticalAlignment: Text.AlignVCenter; text: p.title; font.pixelSize: Theme.large; font.weight: Font.DemiBold }
        IconButton { anchors { right: parent.right; top: parent.top; margins: (parent.head - height) / 2 } glyph: "x"; tip: qsTr("Close"); visible: p.canClose; onClicked: p.close() }
        Flickable {
            id: flick
            objectName: "sheetBody"
            anchors { fill: parent; topMargin: parent.head; leftMargin: 18; rightMargin: 18; bottomMargin: 16 }
            clip: contentHeight > height
            contentWidth: width
            contentHeight: Math.max(height, p.wantHeight * p.stretch - parent.head - 16)
            interactive: contentHeight > height + 1
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: Bar {}
            Item { id: holder; width: flick.width; height: flick.contentHeight }
        }
    }
}
