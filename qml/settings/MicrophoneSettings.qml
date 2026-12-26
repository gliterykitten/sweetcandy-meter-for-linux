// SPDX-License-Identifier: GPL-3.0-or-later
// Settings > Microphone: the input, its level, and the live microphone bar.
import QtQuick
import "../controls"
import ".."

Page {
    id: page
    readonly property int si: Math.min(bm.selectedStrip, Math.max(0, bm.hwCount - 1))
    readonly property var s: { bm.revision; return bm.strip(si) }
    readonly property QtObject inMeter: bm.meterPoint(false, page.si, 2)

    ChannelPicker { hardwareOnly: true; label: "Channel" }

    Card {
        main: true
        width: page.innerWidth
        title: "Input"; subtitle: "What “" + (page.s.label || "") + "” listens to"
        icon: Theme.icon("mic")
        SettingRow {
            title: "Device"; description: "Your microphone or headset. “System default” follows your desktop's choice."
            Select { width: Math.min(320, page.innerWidth * 0.45); height: 28
                     model: bm.inputDevices; value: page.s.target
                     placeholder: "Pick a microphone…"; emptyText: "No microphones found"
                     onPicked: (name) => bm.setStripTarget(page.si, name) }
        }
        Column {
            width: parent.width; spacing: 6
            Text { text: "Incoming level"; color: Theme.textDim; font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall; font.weight: Theme.wStrong }
            HMeter { width: parent.width; height: 8
                     value: page.inMeter ? page.inMeter.value : 0; peak: page.inMeter ? page.inMeter.peak : 0 }
            Text { width: parent.width; wrapMode: Text.WordWrap
                   text: "Speak at your normal volume: the level should sit in the pink part and never reach the end. If it does, lower the microphone's gain in your system settings."
                   color: Theme.textDim; font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsSmall }
        }
        Item {
            width: parent.width; height: 34
            Text { id: gl; text: "Volume"; width: Math.max(64, Math.round(Theme.fsSmall * 4.6) + 6); color: Theme.textDim; font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall
                   font.weight: Theme.wStrong; anchors.verticalCenter: parent.verticalCenter }
            HSlider { anchors.left: gl.right; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                      name: "Microphone page volume"
                      value: page.s.fader; dimmed: page.s.mute; valueText: Theme.gain(page.s.gainDb)
                      onMoved: (v) => bm.setStrip(page.si, "fader", v) }
        }
        SettingRow {
            divider: false
            title: "Mute and mono"; description: "Mono processes the microphone as one channel, which suits nearly every mic."
            Row {
                spacing: 6
                Pill { text: "Mute"; checked: page.s.mute; accent: Theme.rose; textOn: Theme.onStrong; onClicked: bm.setStrip(page.si, "mute", !page.s.mute) }
                Pill { text: "Mono"; checked: page.s.mono; accent: Theme.lavender; onClicked: bm.setStrip(page.si, "mono", !page.s.mono) }
            }
        }
    }

    Card {
        width: page.innerWidth
        title: "Live microphone bar"; subtitle: "Real samples from your microphone, nothing simulated"
        icon: Theme.icon("wave")
        SettingRow {
            title: "Show the bar"; description: "Along the bottom of the main window. Turned off, SweetCandy also stops analysing the samples for it."
            Switch { checked: bm.prefs.micBar; onToggled: (v) => bm.setPref("micBar", v) }
        }
        SettingRow {
            enabledRow: bm.prefs.micBar
            title: "View"; description: "A scrolling wave, or the spectrum of your voice."
            Segmented { model: [ { id: "wave", text: "Wave" }, { id: "spectrum", text: "Spectrum" } ]
                        current: bm.micView; onPicked: (id) => bm.micView = id }
        }
        SettingRow {
            enabledRow: bm.prefs.micBar
            divider: false
            title: "Signal"; description: "The raw microphone, or what is left after the voice chain."
            Segmented { model: [ { id: "raw", text: "Raw input" }, { id: "clean", text: "After voice chain" } ]
                        current: bm.micProcessed ? "clean" : "raw"; onPicked: (id) => bm.micProcessed = id === "clean" }
        }
        Text {
            width: parent.width; wrapMode: Text.WordWrap
            text: "The bar reads a copy of the samples the engine already has, so it adds no delay to your audio, and it stops redrawing when the room is quiet (below about −56 dBFS)."
            color: Theme.textDim; font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsSmall
        }
    }
}
