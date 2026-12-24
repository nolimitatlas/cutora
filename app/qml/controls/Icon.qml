import QtQuick
import Cutora
import "Icons.js" as Icons

Text {
    property string name
    property int size: 16
    text: Icons.map[name] || ""
    font.family: Theme.iconFont
    font.pixelSize: size
    color: Theme.text
    horizontalAlignment: Text.AlignHCenter
    verticalAlignment: Text.AlignVCenter
    renderType: Text.QtRendering
}
