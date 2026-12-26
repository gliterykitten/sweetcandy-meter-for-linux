// SPDX-License-Identifier: GPL-3.0-or-later
// Live microphone bar, always at the bottom. Everything shown comes from the
// engine's real samples of the watched input (Controller micStrip, see
// core/mic_scope.h): level, peak, activity and the waveform / spectrum.
// When nothing is heard it comes to rest and stops redrawing.
import QtQuick
import BunnyMix 1.0
import "."
import "controls"

Rectangle {
    id: bar
    readonly property int si: bm.micStrip
    readonly property var s: { bm.revision; return bm.strip(si) }
    readonly property string deviceLabel: {
        const t = s.target || ""
        if (!t.length) return ""
        const list = bm.inputDevices
        for (let i = 0; i < list.length; ++i) if (list[i].name === t) return list[i].label
        return ""
    }
    // one of: off (engine not running here), none, missing, muted, live, quiet
    readonly property string state: {
        if (!bm.micAvailable) return "off"
        if (!(s.target || "").length) return "none"
        if (!deviceLabel.length) return "missing"
        if (s.mute) return "muted"
        return bm.micActive ? "live" : "quiet"
    }
    readonly property string stateText: ({
        off: bm.anotherInstance ? "Shown in the SweetCandy that owns the devices" : "Engine starting…",
        none: "No microphone chosen",
        missing: "Microphone not connected",
        muted: "Muted · nobody hears you",
        live: "Sound detected",
        quiet: "Listening · quiet"
    })[state]
    readonly property color stateColor: state === "live" ? Theme.hot
                                       : (state === "muted" || state === "missing" ? Theme.rose
                                       : (state === "quiet" ? Theme.lilac : Theme.textFaint))

    readonly property int reach: Theme.framePad(false)
    height: Theme.micBarHeight + 2 * reach
    radius: Theme.clean(Theme.radius + 2)
    color: Theme.panel
    border.color: bar.state === "live" ? Theme.alpha(Theme.hot, 0.55) : Theme.lineSoft
    Behavior on border.color { ColorAnimation { duration: Theme.normal } }
    border.width: Theme.ornate(false) ? 0 : 1
    SoftShadow { radius: bar.radius; lift: 2; strength: 1.0 }
    Frame { radius: bar.radius }

    // ---- mic button (mute toggle) + status
    Rectangle {
        id: micBtn
        width: 40; height: 40; radius: 20
        anchors.left: parent.left; anchors.leftMargin: 14 + bar.reach; anchors.verticalCenter: parent.verticalCenter
        color: bar.s.mute ? Theme.alpha(Theme.rose, 0.14) : (bar.state === "live" ? Theme.pink : Theme.baby)
        border.color: bar.s.mute ? Theme.alpha(Theme.rose, 0.6) : Theme.alpha(Theme.hot, micMa.containsMouse ? 0.9 : 0.4)
        Behavior on color { ColorAnimation { duration: Theme.normal } }
        Image { anchors.centerIn: parent; source: Theme.icon("mic"); width: 18; height: 18; sourceSize: Qt.size(36, 36)
                opacity: bar.s.mute ? 0.55 : 1 }
        Rectangle {   // slash when muted
            visible: bar.s.mute
            anchors.centerIn: parent; width: 22; height: 2; radius: 1; rotation: -45
            color: Theme.rose
        }
        Rectangle {   // status dot
            width: 11; height: 11; radius: 5.5
            anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: -1
            color: bar.stateColor
            border.color: Theme.panel; border.width: 2
            Behavior on color { ColorAnimation { duration: Theme.fast } }
        }
        MouseArea { id: micMa; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                    enabled: bm.micAvailable
                    onClicked: bm.setStrip(bar.si, "mute", !bar.s.mute) }
        ToolTipLite { text: bar.s.mute ? "Unmute microphone" : "Mute microphone"; shown: micMa.containsMouse }
    }

    Column {
        id: info
        width: 190
        anchors.left: micBtn.right; anchors.leftMargin: 11; anchors.verticalCenter: parent.verticalCenter
        spacing: 0
        Text { text: "Live microphone · " + (bar.s.label || ""); color: Theme.textFaint
               font.family: Theme.labelFont; font.pixelSize: Theme.fsTiny; font.weight: Theme.wStrong
               width: parent.width; elide: Text.ElideRight }
        Text { text: bar.deviceLabel.length ? bar.deviceLabel : (bar.s.target ? bar.s.target : "—")
               color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.fs; font.weight: Theme.wStrong
               width: parent.width; elide: Text.ElideRight }
        Text { text: bar.stateText; color: bar.state === "live" ? Theme.roseText : Theme.textDim
               font.family: Theme.labelFont; font.pixelSize: Theme.fsTiny; font.weight: Theme.wStrong
               width: parent.width; elide: Text.ElideRight }
    }

    // ---- the live view
    Rectangle {
        id: well
        anchors.left: info.right; anchors.leftMargin: 12
        anchors.right: meterCol.left; anchors.rightMargin: 16
        anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.margins: 10 + bar.reach
        radius: Theme.r(9)
        color: Theme.alpha(Theme.baby, 0.45)
        MicVisualizer {
            anchors.fill: parent
            anchors.leftMargin: 10; anchors.rightMargin: 10; anchors.topMargin: 4; anchors.bottomMargin: 4
            source: bm
            mode: bm.micView
            colorOld: Theme.pink
            colorNew: Theme.hot
            restColor: Theme.line
            dimmed: bar.s.mute === true || bar.state === "off"
        }
    }

    // ---- level meter + options
    Column {
        id: meterCol
        width: Math.max(236, segRow.implicitWidth)
        anchors.right: parent.right; anchors.rightMargin: 14 + bar.reach; anchors.verticalCenter: parent.verticalCenter
        spacing: 5
        Item {
            width: parent.width; height: 13
            Text { text: "Input level"; color: Theme.textFaint; font.family: Theme.labelFont; font.pixelSize: Theme.fsTiny
                   font.weight: Theme.wStrong; anchors.verticalCenter: parent.verticalCenter }
            Text { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                   text: bm.micReadout <= -60 ? "quiet" : bm.micReadout + " dB"
                   color: bm.micReadout > -3 ? Theme.rose : Theme.textSoft
                   font.family: Theme.labelFont; font.pixelSize: Theme.fsTiny; font.weight: Theme.wStrong }
        }
        HMeter { width: parent.width; height: 6; value: bm.micLevel; peak: bm.micPeak; clipAt: 0.95 }
        Row {
            id: segRow
            spacing: 8
            Segmented {
                model: [ { id: "raw", text: "Raw" }, { id: "clean", text: "Clean" } ]
                current: bm.micProcessed ? "clean" : "raw"
                itemHeight: 19
                onPicked: (id) => bm.micProcessed = id === "clean"
            }
            Segmented {
                model: [ { id: "wave", text: "Wave" }, { id: "spectrum", text: "Spectrum" } ]
                current: bm.micView
                itemHeight: 19
                onPicked: (id) => bm.micView = id
            }
        }
    }
}
