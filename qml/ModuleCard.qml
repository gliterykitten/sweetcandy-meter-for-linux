// SPDX-License-Identifier: GPL-3.0-or-later
// One processor of a channel's voice chain (Noise Reduction, Equalizer and Voice Effects pages). Knob layouts come from `specs`.
import QtQuick
import "."
import "controls"

Rectangle {
    id: mc
    required property int strip
    required property string moduleId
    required property int position
    required property int count
    readonly property var m: { bm.revision; return bm.module(strip, moduleId) }
    readonly property bool on: m.on === true
    readonly property var tel: bm.selectedTelemetry   // the voice pages always show the selected strip

    readonly property var fmt: ({
        db: function(v) { return v.toFixed(1) + " dB" },
        db0: function(v) { return Math.round(v) + " dB" },
        ms: function(v) { return v < 10 ? v.toFixed(1) + " ms" : Math.round(v) + " ms" },
        ratio: function(v) { return v.toFixed(1) + ":1" },
        hz: Theme.hz,
        pct: function(v) { return Math.round(v * 100) + "%" }
    })
    readonly property var specs: ({
        highpass: [ { k: "freq", l: "Freq", from: 20, to: 400, log: true, f: "hz", d: 80 } ],
        denoise: [ { k: "reductionDb", l: "Amount", from: 6, to: 80, f: "db0", d: 30 },
                   { k: "vadThreshold", l: "Voice gate", from: 0, to: 0.95, f: "pct", d: 0 } ],
        gate: [ { k: "thresholdDb", l: "Threshold", from: -90, to: 0, f: "db", d: -50 },
                { k: "rangeDb", l: "Range", from: -90, to: 0, f: "db0", d: -80 },
                { k: "holdMs", l: "Hold", from: 0, to: 1000, f: "ms", d: 150 },
                { k: "releaseMs", l: "Release", from: 5, to: 2000, log: true, f: "ms", d: 250 } ],
        expander: [ { k: "thresholdDb", l: "Threshold", from: -90, to: 0, f: "db", d: -45 },
                    { k: "ratio", l: "Ratio", from: 1, to: 8, f: "ratio", d: 2 },
                    { k: "rangeDb", l: "Range", from: -60, to: 0, f: "db0", d: -30 },
                    { k: "releaseMs", l: "Release", from: 10, to: 1000, log: true, f: "ms", d: 120 } ],
        agc: [ { k: "targetDb", l: "Target", from: -40, to: -6, f: "db0", d: -20 },
               { k: "maxGainDb", l: "Max gain", from: 0, to: 30, f: "db0", d: 18 },
               { k: "freezeBelowDb", l: "Ignore below", from: -80, to: -30, f: "db0", d: -55 } ],
        deesser: [ { k: "freq", l: "Freq", from: 3000, to: 12000, log: true, f: "hz", d: 7000 },
                   { k: "thresholdDb", l: "Threshold", from: -60, to: 0, f: "db", d: -34 },
                   { k: "maxReductionDb", l: "Depth", from: 0, to: 24, f: "db0", d: 10 } ],
        compressor: [ { k: "thresholdDb", l: "Threshold", from: -60, to: 0, f: "db", d: -18 },
                      { k: "ratio", l: "Ratio", from: 1, to: 20, log: true, f: "ratio", d: 3 },
                      { k: "attackMs", l: "Attack", from: 0.1, to: 100, log: true, f: "ms", d: 8 },
                      { k: "releaseMs", l: "Release", from: 10, to: 1000, log: true, f: "ms", d: 120 },
                      { k: "makeupDb", l: "Makeup", from: 0, to: 24, f: "db", d: 0 } ],
        reverb: [ { k: "size", l: "Size", from: 0, to: 1, f: "pct", d: 0.5 },
                  { k: "damping", l: "Damping", from: 0, to: 1, f: "pct", d: 0.5 },
                  { k: "predelayMs", l: "Pre-delay", from: 0, to: 100, f: "ms", d: 12 },
                  { k: "mix", l: "Mix", from: 0, to: 1, f: "pct", d: 0.15 } ],
        limiter: [ { k: "ceilingDb", l: "Ceiling", from: -24, to: 0, f: "db", d: -1 },
                   { k: "releaseMs", l: "Release", from: 5, to: 500, log: true, f: "ms", d: 80 } ]
    })
    readonly property var knobs: specs[moduleId] || []
    readonly property bool isEq: moduleId === "eq"
    readonly property bool lav: ["denoise", "agc", "reverb"].indexOf(moduleId) >= 0
    readonly property color accent: lav ? Theme.lilac : Theme.hot
    readonly property color accentText: lav ? Theme.lilacText : Theme.roseText

    // live status line per module
    function status() {
        if (!on) return "bypassed"
        switch (moduleId) {
        case "gate": return tel.gate > -1 ? "open" : "closed " + Math.round(tel.gate) + " dB"
        case "expander": return "−" + (tel.expander || 0).toFixed(1) + " dB"
        case "compressor": return "−" + (tel.compressor || 0).toFixed(1) + " dB"
        case "limiter": return "−" + (tel.limiter || 0).toFixed(1) + " dB"
        case "deesser": return "−" + (tel.deesser || 0).toFixed(1) + " dB"
        case "agc": return (tel.agc >= 0 ? "+" : "") + (tel.agc || 0).toFixed(1) + " dB"
        case "denoise": return tel.denoiseAvailable === false ? "needs 48 kHz" : "voice " + Math.round((tel.vad || 0) * 100) + "%"
        default: return "active"
        }
    }
    function grValue() {
        return on ? (Number(grRaw()) || 0) : 0
    }
    function grRaw() {
        switch (moduleId) {
        case "gate": return -tel.gate
        case "expander": return tel.expander
        case "compressor": return tel.compressor
        case "limiter": return tel.limiter
        case "deesser": return tel.deesser
        case "denoise": return (tel.vad || 0) * 20
        default: return 0
        }
    }

    width: isEq ? 380 : Math.max(178, knobs.length * 70 + 20)
    height: parent ? parent.height : 220
    radius: Theme.radius
    color: on ? Theme.panel : Theme.alpha(Theme.panelHi, 0.6)
    border.color: on ? Theme.alpha(accent, 0.55) : Theme.lineSoft
    border.width: Theme.ornate(false) ? 0 : 1
    readonly property int pad: 10 + Theme.framePad(false)
    Frame { fill: mc.color }
    Behavior on color { ColorAnimation { duration: Theme.normal } }
    Behavior on border.color { ColorAnimation { duration: Theme.normal } }

    Column {
        anchors.fill: parent
        anchors.margins: mc.pad
        spacing: 8
        Item {
            width: parent.width; height: 20
            Switch {
                id: sw
                anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter
                checked: mc.on; accent: mc.accent
                onToggled: (v) => bm.setModuleParam(mc.strip, mc.moduleId, "on", v)
            }
            Text {
                anchors.left: sw.right; anchors.leftMargin: 8
                anchors.right: arrows.left
                anchors.verticalCenter: parent.verticalCenter
                text: bm.moduleName(mc.moduleId)
                elide: Text.ElideRight
                color: mc.on ? Theme.text : Theme.textDim
                font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall; font.weight: Theme.wStrong
            }
            Row {
                id: arrows
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                spacing: 2
                Repeater {
                    model: [ { icon: "left", d: -1 }, { icon: "right", d: 1 } ]
                    Rectangle {
                        required property var modelData
                        readonly property bool can: modelData.d < 0 ? mc.position > 0 : mc.position < mc.count - 1
                        width: 18; height: 18; radius: Theme.r(5)
                        color: am.containsMouse && can ? Theme.raised : Theme.alpha(Theme.raised, 0)
                        opacity: can ? 0.85 : 0.2
                        Image { anchors.centerIn: parent; source: Theme.icon(modelData.icon)
                                width: 12; height: 12; sourceSize: Qt.size(24, 24) }
                        MouseArea { id: am; anchors.fill: parent; hoverEnabled: true
                                    onClicked: if (parent.can) bm.moveModule(mc.strip, mc.position, mc.position + parent.modelData.d) }
                    }
                }
            }
        }
        Row {
            spacing: 8
            Text {
                text: mc.status()
                color: mc.on ? mc.accentText : Theme.textDim
                font.family: Theme.labelFont; font.pixelSize: Theme.fsTiny; font.weight: Theme.wMedium
                anchors.verticalCenter: parent.verticalCenter
            }
            GrBar {
                visible: mc.on && ["gate", "expander", "compressor", "limiter", "deesser", "denoise"].indexOf(mc.moduleId) >= 0
                width: 50; height: 4
                anchors.verticalCenter: parent.verticalCenter
                db: mc.grValue(); range: mc.moduleId === "gate" ? 80 : 20
                accent: mc.accent
            }
        }
        Flow {
            visible: !mc.isEq
            width: parent.width
            spacing: 2
            Repeater {
                model: mc.knobs
                Knob {
                    required property var modelData
                    from: modelData.from; to: modelData.to
                    logScale: modelData.log === true
                    defaultValue: modelData.d
                    value: mc.m[modelData.k] !== undefined ? mc.m[modelData.k] : modelData.d
                    label: modelData.l
                    format: mc.fmt[modelData.f]
                    accent: mc.accent
                    enabledLook: mc.on
                    size: 50
                    onMoved: (v) => bm.setModuleParam(mc.strip, mc.moduleId, modelData.k, v)
                }
            }
        }
        EqEditor {
            visible: mc.isEq
            width: parent.width
            height: parent.height - 64
            strip: mc.strip
            bands: mc.m.bands || []
            active: mc.on
        }
    }

    // ---- live view: history of what the module is doing (or its curve)
    readonly property string vizKind: moduleId === "highpass" ? "curve" : (moduleId === "reverb" ? "decay"
                                      : (moduleId === "eq" ? "" : "history"))
    readonly property string vizLabel: ({ denoise: "voice probability", agc: "auto gain", gate: "gate closed",
                                          highpass: "response", reverb: "decay" })[moduleId] || "gain reduction"
    property var hist: []
    property int flat: 0          // how many trailing history points equal the newest one
    Connections {
        target: bm
        enabled: mc.vizKind === "history"
        function onTicked() {
            if (bm.tick % Math.max(1, Math.round(bm.tickHz / 15))) return   // 15 points a second: 90 = 6 s
            let v = mc.on ? mc.grValue() : 0
            if (mc.moduleId === "agc") v = mc.on ? (mc.tel.agc || 0) + 12 : 0
            v = Math.round(Math.max(0, v) * 10) / 10
            const last = mc.hist.length ? mc.hist[mc.hist.length - 1] : -1
            mc.flat = v === last ? mc.flat + 1 : 0
            if (mc.flat >= 90) return     // the whole graph is one flat line: nothing would change
            const h = mc.hist.slice(-89)
            h.push(v)
            mc.hist = h
            viz.requestPaint()
        }
    }
    Rectangle {
        visible: mc.vizKind.length > 0
        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
        anchors.margins: mc.pad
        height: Math.max(40, parent.height - 150 - 2 * mc.pad)
        radius: Theme.r(10)
        color: Theme.alpha(Theme.well, 0.55)
        Canvas {
            id: viz
            anchors.fill: parent
            anchors.margins: 4
            opacity: mc.on ? 1 : 0.35
            onPaint: {
                const ctx = getContext("2d")
                ctx.reset()
                const w = width, h = height
                const grad = ctx.createLinearGradient(0, 0, 0, h)
                grad.addColorStop(0, Qt.rgba(mc.accent.r, mc.accent.g, mc.accent.b, 0.55))
                grad.addColorStop(1, Qt.rgba(mc.accent.r, mc.accent.g, mc.accent.b, 0.02))
                ctx.beginPath()
                if (mc.vizKind === "curve") {          // 12 dB/oct high-pass magnitude, 20 Hz..20 kHz
                    const fc = mc.m.freq || 80
                    for (let i = 0; i <= 60; ++i) {
                        const f = 20 * Math.pow(1000, i / 60)
                        const mag = 1 / Math.sqrt(1 + Math.pow(fc / f, 4))
                        const db = Math.max(-36, 20 * Math.log10(mag))
                        const x = w * i / 60, y = h * (-db / 40) + 4
                        if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y)
                    }
                } else if (mc.vizKind === "decay") {   // RT60-ish envelope from size/damping
                    const size = mc.m.size === undefined ? 0.5 : mc.m.size
                    const pre = (mc.m.predelayMs || 0) / 100
                    for (let i = 0; i <= 60; ++i) {
                        const t = i / 60
                        const env = t < pre * 0.3 ? 0 : Math.exp(-(t - pre * 0.3) * (7 - 5.5 * size))
                        const x = w * t, y = h - env * (h - 6) * (mc.m.mix === undefined ? 0.5 : 0.3 + mc.m.mix * 0.7)
                        if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y)
                    }
                } else {
                    const hs = mc.hist, n = 90
                    const range = mc.moduleId === "gate" ? 80 : (mc.moduleId === "agc" ? 30 : 20)
                    ctx.moveTo(0, h)
                    for (let i = 0; i < n; ++i) {
                        const v = i < n - hs.length ? 0 : hs[i - (n - hs.length)]
                        ctx.lineTo(w * i / (n - 1), h - Math.min(1, v / range) * (h - 4))
                    }
                }
                ctx.lineWidth = 2
                ctx.strokeStyle = mc.accent
                ctx.stroke()
                ctx.lineTo(w, h); ctx.lineTo(0, h); ctx.closePath()
                ctx.fillStyle = grad
                ctx.fill()
            }
            Connections { target: mc; function onMChanged() { viz.requestPaint() } function onOnChanged() { viz.requestPaint() } }
            Component.onCompleted: requestPaint()
        }
        Rectangle {   // label chip, so the graph never draws through the text
            anchors.left: parent.left; anchors.top: parent.top; anchors.margins: 5
            width: vizText.implicitWidth + 8; height: vizText.implicitHeight + 2
            radius: Theme.r(4); color: Theme.alpha(Theme.panel, 0.85)
            Text {
                id: vizText
                anchors.centerIn: parent
                text: mc.vizLabel
                color: Theme.textDim
                font.family: Theme.labelFont; font.pixelSize: Theme.fsTiny; font.weight: Theme.wMedium
            }
        }
    }
}
