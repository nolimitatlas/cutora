import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Cutora

Sheet {
    id: s
    property string tab: "general"
    title: qsTr("Settings")
    width: 600
    height: 520
    Tabs {
        id: tabs
        width: parent.width
        current: s.tab
        tabs: [{ id: "general", label: qsTr("General") }, { id: "keys", label: qsTr("Shortcuts") }, { id: "storage", label: qsTr("Storage") }, { id: "about", label: qsTr("About") }]
        onPicked: id => s.tab = id
    }
    Loader {
        anchors { fill: parent; topMargin: tabs.height + 10 }
        sourceComponent: s.tab === "general" ? general : s.tab === "keys" ? keys : s.tab === "storage" ? storage : about
    }
    Component {
        id: general
        ColumnLayout {
            Field {
                label: qsTr("Theme")
                Segments { Layout.preferredWidth: 180; options: [{ id: true, label: qsTr("Dark") }, { id: false, label: qsTr("Light") }]; current: Theme.dark; onPicked: v => App.setSetting("dark", v) }
            }
            Field {
                label: qsTr("Video decoding")
                Toggle { text: qsTr("Use the graphics chip for large videos"); checked: { App.settingsTick; return App.setting("hardwareDecoding", true) } onToggled: App.setSetting("hardwareDecoding", checked) }
            }
            Field {
                label: qsTr("Smooth preview")
                Toggle { text: qsTr("Make small preview copies of large videos"); checked: { App.settingsTick; return App.setting("proxies", true) } onToggled: App.setSetting("proxies", checked) }
            }
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.dim; font.pixelSize: Theme.small; text: qsTr("The copies are only shown during playback. A paused picture and every export use the original.") }
            Field {
                visible: App.updates.possible
                label: qsTr("Updates")
                Toggle { objectName: "updatesAutomatic"; Layout.fillWidth: true; text: qsTr("Tell me about new versions"); checked: App.updates.automatic; onToggled: App.updates.automatic = checked }
                PushButton { text: App.updates.checking ? qsTr("Checking…") : qsTr("Check now"); implicitHeight: 26; enabled: !App.updates.checking; onClicked: App.updates.check() }
            }
            Label { visible: App.updates.possible; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.dim; font.pixelSize: Theme.small; text: qsTr("Looks once a day. Nothing about you or your projects is sent, and Cutora works without internet.") }
            Item { Layout.fillHeight: true }
        }
    }
    Component {
        id: keys
        ColumnLayout {
            ListView {
                id: list
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: App.shortcuts
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: Bar {}
                delegate: Item {
                    id: row
                    required property var modelData
                    required property int index
                    readonly property bool first: index === 0 || App.shortcuts[index - 1].group !== modelData.group
                    width: list.width - 10
                    height: first ? 58 : 30
                    Label { visible: row.first; y: 8; text: row.modelData.group; font.weight: Font.DemiBold }
                    Item {
                        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                        height: 30
                        Label { anchors.verticalCenter: parent.verticalCenter; text: row.modelData.label; color: Theme.dim }
                        Rectangle {
                            id: cap
                            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                            width: 140; height: 24; radius: 3
                            color: Theme.field
                            border.color: cap.activeFocus ? Theme.accent : Theme.outline
                            Label { anchors.centerIn: parent; text: cap.activeFocus ? qsTr("Press keys…") : row.modelData.shown || "–"; color: cap.activeFocus ? Theme.accent : row.modelData.custom ? Theme.text : Theme.dim }
                            TapHandler { onTapped: cap.forceActiveFocus() }
                            Keys.onShortcutOverride: e => e.accepted = true
                            Keys.onPressed: e => {
                                e.accepted = true
                                if ([Qt.Key_Control, Qt.Key_Shift, Qt.Key_Alt, Qt.Key_Meta].includes(e.key)) return
                                App.setShortcut(row.modelData.id, e.key === Qt.Key_Backspace ? "" : App.keyName(e.key, e.modifiers))
                                cap.focus = false
                            }
                        }
                    }
                }
            }
            RowLayout {
                Label { Layout.fillWidth: true; text: qsTr("Click a shortcut and press the new keys. Backspace removes it."); color: Theme.dim; font.pixelSize: Theme.small }
                PushButton { text: qsTr("Restore defaults"); onClicked: App.resetShortcuts() }
            }
        }
    }
    Component {
        id: storage
        ColumnLayout {
            id: box
            property int tick: 0
            Connections { target: App.proxies; function onChanged() { if (App.proxies.waiting === 0) ++box.tick } }
            Repeater {
                model: [{ id: "thumbs", label: qsTr("Timeline pictures") }, { id: "waves", label: qsTr("Waveforms") }, { id: "proxies", label: qsTr("Preview copies of large videos") }]
                RowLayout {
                    required property var modelData
                    Label { Layout.fillWidth: true; text: modelData.label }
                    Label { text: { box.tick; return App.fileSize(App.cacheSize(modelData.id)) } color: Theme.dim }
                    PushButton { text: qsTr("Delete"); onClicked: { App.clearCache(modelData.id); ++box.tick } }
                }
            }
            Field {
                label: qsTr("Limit")
                Combo { options: [0.5, 1, 2, 5, 10].map(g => ({ id: g, label: g + " GB" })); current: { App.settingsTick; return Number(App.setting("cacheLimit", 2)) } onPicked: g => App.setSetting("cacheLimit", g) }
                Label { Layout.fillWidth: true; text: qsTr("Oldest files are removed when Cutora starts"); color: Theme.dim }
            }
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.dim; text: qsTr("These files only speed things up and are made again when needed. Your projects and media are never touched.") }
            Item { Layout.fillHeight: true }
        }
    }
    Component {
        id: about
        ColumnLayout {
            RowLayout { spacing: 10; Mark {} Label { text: "Cutora " + App.version; font.pixelSize: 16; font.weight: Font.DemiBold } }
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.dim; text: qsTr("A free video editor. No account, no watermark, no internet needed.") }
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: Theme.dim; font.pixelSize: Theme.small
                text: qsTr("Built with Qt (LGPL), FFmpeg (LGPL), miniaudio (public domain), Lucide icons (ISC) and fonts under the SIL Open Font and Apache licences. The licence texts are in the “licenses” folder next to the program.")
            }
            Item { Layout.fillHeight: true }
        }
    }
}
