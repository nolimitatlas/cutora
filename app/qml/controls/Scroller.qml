import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Cutora

// A column of controls that scrolls when it does not fit.
Flickable {
    id: f
    default property alias body: col.data
    property int pad: 12
    contentWidth: width
    contentHeight: col.implicitHeight + pad * 2
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    interactive: contentHeight > height
    ScrollBar.vertical: Bar {}
    ColumnLayout { id: col; x: f.pad; y: f.pad; width: f.width - f.pad * 2; spacing: 4 }
}
