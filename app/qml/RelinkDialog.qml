import QtQuick.Dialogs
import Cutora

FileDialog {
    property string mediaId
    title: qsTr("Find the file")
    nameFilters: App.mediaFilters
    onAccepted: App.relink(mediaId, selectedFile)
}
