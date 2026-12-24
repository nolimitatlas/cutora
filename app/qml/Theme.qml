pragma Singleton
import QtQuick
import Cutora

QtObject {
    property bool dark: { App.settingsTick; return App.setting("dark", true) }

    // Surfaces, from back to front
    readonly property color window: dark ? "#121214" : "#dcdce0"
    readonly property color panel: dark ? "#1b1b1e" : "#f4f4f6"
    readonly property color raised: dark ? "#27272b" : "#ffffff"
    readonly property color hover: dark ? "#313136" : "#e6e6ea"
    readonly property color field: dark ? "#111113" : "#ffffff"
    readonly property color line: dark ? "#2d2d32" : "#d2d2d8"
    readonly property color outline: dark ? "#3b3b41" : "#c2c2ca"

    readonly property color text: dark ? "#ededf0" : "#1b1b1f"
    readonly property color dim: dark ? "#a0a0aa" : "#5b5b65"
    readonly property color faint: dark ? "#6b6b75" : "#8f8f99"

    readonly property color accent: dark ? "#ff6b3d" : "#e4521f"
    readonly property color accentInk: "#ffffff"
    readonly property color danger: dark ? "#ff5d5d" : "#cc2f2f"
    readonly property color good: dark ? "#54c08a" : "#1f8a57"
    readonly property color playhead: dark ? "#ffffff" : "#1b1b1f"

    readonly property color video: dark ? "#35516b" : "#7fa3c4"
    readonly property color audio: dark ? "#1d5a58" : "#8fcac4"
    readonly property color wave: dark ? "#5fc9bf" : "#1c7a73"
    readonly property color textClip: dark ? "#5a4691" : "#b7a6e6"
    readonly property color effectClip: dark ? "#80611c" : "#e3c274"

    // Fingers need bigger targets than a mouse: about 40 px on a touch screen, as Android advises 48 dp.
    readonly property bool touch: App.touch
    readonly property int radius: 4
    readonly property int small: touch ? 12 : 11
    readonly property int normal: touch ? 14 : 12
    readonly property int large: touch ? 16 : 14
    readonly property int control: touch ? 40 : 28 // icon buttons, rows
    readonly property int button: touch ? 40 : 30  // push buttons
    readonly property int fast: 110 // ms

    property FontLoader icons: FontLoader { source: "qrc:/cutora/assets/icons.ttf" }
    readonly property string iconFont: icons.name

    function kind(k) {
        return k === "audio" ? audio : k === "text" ? textClip : k === "effect" ? effectClip : video
    }
    function clock(s) {
        s = Math.max(0, Math.round(s))
        const h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60, r = s % 60
        const pad = n => (n < 10 ? "0" : "") + n
        return h > 0 ? h + ":" + pad(m) + ":" + pad(r) : pad(m) + ":" + pad(r)
    }
}
