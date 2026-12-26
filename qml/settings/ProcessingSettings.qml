// SPDX-License-Identifier: GPL-3.0-or-later
// Settings > Audio Processing: the voice chain of a channel and the engine
// (buffer size, sample rate, latency).
import QtQuick
import "../controls"
import ".."

Page {
    id: page
    readonly property var catFor: ({ noise: "noise", eq: "equalizer", effects: "effects" })
    readonly property int rate: bm.sampleRate > 0 ? bm.sampleRate : 48000
    function ms(q) { return (q * 1000 / page.rate).toFixed(q * 1000 / page.rate < 10 ? 1 : 0) + " ms" }

    ChannelPicker {}

    VoiceChainCard {
        width: page.innerWidth
        onAdjust: (p) => page.navigate(page.catFor[p] || "processing")
    }

    Card {
        main: true
        width: page.innerWidth
        title: "Audio engine"; subtitle: "One PipeWire node does all the mixing in a single cycle"
        icon: Theme.icon("power")
        SettingRow {
            title: "Buffer size"
            description: "Smaller is quicker to hear, larger uses less CPU. Changing it restarts the engine (a short gap in the sound)."
                         + (bm.quantum > 0 && bm.quantum !== bm.requestedQuantum ? " PipeWire is running at " + bm.quantum + " samples for another app." : "")
            enabledRow: !bm.anotherInstance
            Segmented {
                model: [128, 256, 512, 1024].map((q) => ({ id: String(q), text: q + " · " + page.ms(q) }))
                current: String(bm.requestedQuantum)
                onPicked: (id) => { if (!bm.anotherInstance) bm.setQuantum(Number(id)) }
            }
        }
        component KV: Item {
            property string k
            property string v
            width: parent ? parent.width : 200; height: 30
            Text { text: parent.k; color: Theme.textDim; font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsSmall; anchors.verticalCenter: parent.verticalCenter }
            Text { anchors.right: parent.right; text: parent.v; color: Theme.text; font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall + 1
                   font.weight: Theme.wStrong; anchors.verticalCenter: parent.verticalCenter }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.lineSoft }
        }
        Grid {
            id: eg
            readonly property int n: Math.min(2, Math.max(1, Math.floor(width / 300)))
            width: parent.width; columns: n; columnSpacing: 36
            KV { width: (eg.width - (eg.n - 1) * 36) / eg.n; k: "State"; v: bm.engineState }
            KV { width: (eg.width - (eg.n - 1) * 36) / eg.n; k: "Sample rate"; v: bm.sampleRate ? (bm.sampleRate / 1000) + " kHz" : "—" }
            KV { width: (eg.width - (eg.n - 1) * 36) / eg.n; k: "Running buffer"
                 v: bm.quantum && bm.sampleRate ? bm.quantum + " samples · " + page.ms(bm.quantum) : "—" }
            KV { width: (eg.width - (eg.n - 1) * 36) / eg.n; k: "Graph + processing latency"; v: bm.latencyMs.toFixed(1) + " ms" }
            KV { width: (eg.width - (eg.n - 1) * 36) / eg.n; k: "DSP load"; v: (bm.dspLoad * 100).toFixed(1) + " %" }
            KV { width: (eg.width - (eg.n - 1) * 36) / eg.n; k: "Connections"; v: String(bm.linkCount) }
        }
        SettingRow {
            divider: false
            title: "Restart the engine"; description: "Recreates SweetCandy's virtual devices, e.g. after renaming them. Apps reconnect by themselves."
            IconButton { enabled: !bm.anotherInstance; opacity: enabled ? 1 : Theme.disabledOpacity
                         icon: Theme.icon("refresh"); text: "Restart engine"; onClicked: bm.restartEngine() }
        }
    }
}
