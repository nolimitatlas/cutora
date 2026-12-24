import QtQuick
import QtQuick.Layouts
import Cutora

// A label followed by any control.
RowLayout {
    id: f
    property string label
    default property alias body: slot.data
    spacing: 6
    Layout.fillWidth: true
    Label { text: f.label; color: Theme.dim; Layout.preferredWidth: 88 }
    RowLayout { id: slot; spacing: 6; Layout.fillWidth: true }
}
