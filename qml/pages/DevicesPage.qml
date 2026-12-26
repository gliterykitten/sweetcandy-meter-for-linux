// SPDX-License-Identifier: GPL-3.0-or-later
// Devices: real hardware, SweetCandy's own virtual devices, and the engine.
import QtQuick
import "../controls"
import ".."

Page {
    id: page
    readonly property int n: Math.min(2, columns(460))

    component KV: Item {
        property string k
        property string v
        width: parent ? parent.width : 200; height: 26
        Text { text: parent.k; color: Theme.textDim; font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsSmall; anchors.verticalCenter: parent.verticalCenter }
        Text { anchors.right: parent.right; text: parent.v; color: Theme.text; font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall + 1
               font.weight: Theme.wStrong; anchors.verticalCenter: parent.verticalCenter }
    }

    Grid {
        columns: page.n; spacing: Theme.gap; width: page.innerWidth
        Card {
            main: true
            width: page.colWidth(page.n)
            title: "Microphones & inputs"; subtitle: "Real devices SweetCandy listens to"
            icon: Theme.icon("mic")
            Repeater {
                model: bm.hwCount
                Column {
                    required property int index
                    readonly property var s: { bm.revision; return bm.strip(index) }
                    width: parent.width; spacing: 6
                    Text { text: s.label; color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.fs; font.weight: Theme.wStrong }
                    Select { width: parent.width; height: 32; model: bm.inputDevices; value: s.target
                             placeholder: "Pick a microphone…"; emptyText: "No microphones found"
                             onPicked: (name) => bm.setStripTarget(index, name) }
                    HMeter { width: parent.width; height: 5; readonly property QtObject mp: bm.meterPoint(false, index, 2); value: mp ? mp.value : 0 }
                }
            }
        }
        Card {
            width: page.colWidth(page.n)
            title: "Outputs"; subtitle: "Speakers and headsets you listen on"
            icon: Theme.icon("headphones")
            Repeater {
                model: bm.aCount
                Column {
                    required property int index
                    readonly property var b: { bm.revision; return bm.bus(index) }
                    width: parent.width; spacing: 6
                    Text { text: b.name + " · " + b.label; color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.fs; font.weight: Theme.wStrong }
                    Select { width: parent.width; height: 32; model: bm.outputDevices; value: b.target
                             placeholder: "Pick an output…"; emptyText: "No outputs found"
                             onPicked: (name) => bm.setBusTarget(index, name) }
                    HMeter { width: parent.width; height: 5; readonly property QtObject mp: bm.meterPoint(true, index, 0); value: mp ? mp.value : 0 }
                }
            }
        }
    }

    Card {
        width: page.innerWidth
        title: "SweetCandy virtual devices"; icon: Theme.icon("devices"); accent: Theme.lavender
        subtitle: "These appear in every app's sound settings. Rename them here."
        headerRight: IconButton { visible: bm.needsRestart; primary: true; icon: Theme.icon("refresh"); text: "Apply new names"
                                  onClicked: bm.restartEngine() }
        SettingRow {
            width: parent.width
            title: "Use " + (bm.defaultMicName || "SweetCandy Microphone") + " as the default microphone"
            description: bm.defaultMicState === "default" ? "On: it is your system's default input, so Discord, OBS, browsers and games use your processed voice."
                       : bm.defaultMicState === "ready" ? "Another input is the default right now. SweetCandy makes it the default again the next time it starts."
                       : bm.defaultMicState === "starting" ? "Starting " + (bm.defaultMicName || "SweetCandy Microphone") + "…"
                       : "Off: apps use your system's own default input."
            Switch { readonly property string testId: "defaultMic"
                     checked: bm.prefs.defaultMic; onToggled: (v) => bm.setPref("defaultMic", v) }
        }
        Grid {
            id: vg
            readonly property int n: Math.min(2, Math.max(1, Math.floor(width / 380)))
            width: parent.width; columns: n; columnSpacing: 28; rowSpacing: 8
            Column {
                width: (vg.width - (vg.n - 1) * 28) / vg.n; spacing: 8
                Text { text: "Apps play into"; color: Theme.textFaint; font.family: Theme.labelFont; font.pixelSize: Theme.fsTiny
                       font.weight: Theme.wStrong }
                Repeater {
                    model: bm.virtualCount
                    Rectangle {
                        required property int index
                        readonly property var s: { bm.revision; return bm.strip(bm.hwCount + index) }
                        width: parent.width; height: 40; radius: Theme.r(12); color: Theme.alpha(Theme.lavender, 0.22); border.color: Theme.lineSoft
                        Text { id: pre; x: 12; anchors.verticalCenter: parent.verticalCenter; text: "SweetCandy"
                               color: Theme.textDim; font.family: Theme.font; font.weight: Theme.wBody; font.pixelSize: Theme.fs }
                        TextInput { anchors.left: pre.right; anchors.leftMargin: 5; anchors.right: parent.right; anchors.rightMargin: 12
                                    anchors.verticalCenter: parent.verticalCenter; text: s.label; maximumLength: 24; clip: true; selectByMouse: true
                                    color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.fs; font.weight: Theme.wStrong
                                    selectionColor: Theme.pink; selectedTextColor: Theme.text
                                    onEditingFinished: bm.setStripLabel(bm.hwCount + index, text) }
                    }
                }
            }
            Column {
                width: (vg.width - (vg.n - 1) * 28) / vg.n; spacing: 8
                Text { text: "Apps record from"; color: Theme.textFaint; font.family: Theme.labelFont; font.pixelSize: Theme.fsTiny
                       font.weight: Theme.wStrong }
                Repeater {
                    model: bm.bCount
                    Rectangle {
                        required property int index
                        readonly property var b: { bm.revision; return bm.bus(bm.aCount + index) }
                        width: parent.width; height: 40; radius: Theme.r(12); color: Theme.alpha(Theme.lavender, 0.22); border.color: Theme.lineSoft
                        Text { id: pre2; x: 12; anchors.verticalCenter: parent.verticalCenter; text: "SweetCandy"
                               color: Theme.textDim; font.family: Theme.font; font.weight: Theme.wBody; font.pixelSize: Theme.fs }
                        TextInput { anchors.left: pre2.right; anchors.leftMargin: 5; anchors.right: parent.right; anchors.rightMargin: 12
                                    anchors.verticalCenter: parent.verticalCenter; text: b.label; maximumLength: 24; clip: true; selectByMouse: true
                                    color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.fs; font.weight: Theme.wStrong
                                    selectionColor: Theme.pink; selectedTextColor: Theme.text
                                    onEditingFinished: bm.setBusLabel(bm.aCount + index, text) }
                    }
                }
            }
        }
    }

    Card {
        width: page.innerWidth
        title: "Audio engine"; icon: Theme.icon("power")
        subtitle: "One PipeWire node does all the mixing in a single cycle"
        headerRight: IconButton { visible: !bm.anotherInstance; icon: Theme.icon("refresh"); text: "Restart engine"; onClicked: bm.restartEngine() }
        Grid {
            id: eg
            readonly property int n: Math.min(3, Math.max(1, Math.floor(width / 300)))
            width: parent.width; columns: n; columnSpacing: 36
            KV { width: (eg.width - (eg.n - 1) * 36) / eg.n; k: "State"; v: bm.engineState }
            KV { width: (eg.width - (eg.n - 1) * 36) / eg.n; k: "Sample rate"; v: bm.sampleRate ? (bm.sampleRate / 1000) + " kHz" : "—" }
            KV { width: (eg.width - (eg.n - 1) * 36) / eg.n; k: "Buffer"
                 v: bm.quantum && bm.sampleRate ? bm.quantum + " samples · " + (bm.quantum * 1000 / bm.sampleRate).toFixed(1) + " ms" : "—" }
            KV { width: (eg.width - (eg.n - 1) * 36) / eg.n; k: "Graph + processing latency"; v: bm.latencyMs.toFixed(1) + " ms" }
            KV { width: (eg.width - (eg.n - 1) * 36) / eg.n; k: "DSP load"; v: (bm.dspLoad * 100).toFixed(1) + " %" }
            KV { width: (eg.width - (eg.n - 1) * 36) / eg.n; k: "Connections"; v: String(bm.linkCount) }
        }
    }
}
