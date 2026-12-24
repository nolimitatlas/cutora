import QtQuick
import QtQuick.Controls.Basic
import Cutora

// `options`: [{id, label}] ; `current` is an id.
ComboBox {
    id: c
    property var options: []
    property var current
    property bool showFonts: false
    signal picked(var id)
    model: options
    textRole: "label"
    valueRole: "id"
    implicitHeight: Theme.control
    implicitWidth: 140
    focusPolicy: Qt.TabFocus
    font.pixelSize: Theme.normal
    currentIndex: { for (let i = 0; i < options.length; ++i) if (options[i].id === current) return i; return -1 }
    onActivated: i => { picked(options[i].id); currentIndex = Qt.binding(() => { for (let k = 0; k < options.length; ++k) if (options[k].id === current) return k; return -1 }) }
    contentItem: Label { leftPadding: 8; text: c.displayText; font.family: c.showFonts ? c.displayText : Qt.application.font.family }
    indicator: Icon { x: c.width - width - 7; anchors.verticalCenter: parent.verticalCenter; name: "chevronDown"; size: 13; color: Theme.dim }
    background: Rectangle { radius: Theme.radius; color: c.hovered ? Theme.hover : Theme.raised; border.color: c.visualFocus ? Theme.accent : Theme.outline }
    delegate: ItemDelegate {
        id: d
        required property var modelData
        required property int index
        width: ListView.view ? ListView.view.width : c.width
        height: 28
        highlighted: c.highlightedIndex === index
        contentItem: Label { text: d.modelData.label; font.family: c.showFonts ? d.modelData.label : Qt.application.font.family; color: c.currentIndex === d.index ? Theme.accent : Theme.text }
        background: Rectangle { color: d.highlighted ? Theme.hover : "transparent"; radius: 3 }
    }
    popup: Popup {
        y: c.height + 2
        width: Math.max(c.width, 150)
        height: Math.min(list.contentHeight + 8, 320)
        padding: 4
        background: Rectangle { color: Theme.raised; border.color: Theme.outline; radius: Theme.radius + 1 }
        contentItem: ListView {
            id: list
            clip: true
            model: c.popup.visible ? c.delegateModel : null
            currentIndex: c.highlightedIndex
            ScrollBar.vertical: Bar {}
        }
    }
}
