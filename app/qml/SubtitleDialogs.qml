import QtQuick
import QtQuick.Dialogs
import Cutora

Item {
    function openImport() { load.open() }
    function openExport() { store.open() }
    FileDialog { id: load; nameFilters: [qsTr("Subtitles (*.srt)")]; onAccepted: App.importSubtitles(selectedFile) }
    FileDialog { id: store; fileMode: FileDialog.SaveFile; defaultSuffix: "srt"; nameFilters: [qsTr("Subtitles (*.srt)")]; onAccepted: App.exportSubtitles(selectedFile) }
}
