// SPDX-License-Identifier: GPL-3.0-or-later
// Settings > Outputs: where each output plays, its name, mono, mute and the
// safety limiter.
import QtQuick
import "../controls"
import ".."

Page {
    id: page

    Rectangle {
        visible: bm.needsRestart
        width: page.innerWidth; height: 52; radius: Theme.r(14)
        color: Theme.alpha(Theme.pink, 0.45); border.color: Theme.alpha(Theme.hot, 0.5)
        Text { x: 16; anchors.verticalCenter: parent.verticalCenter; width: parent.width - applyBtn.width - 44; wrapMode: Text.WordWrap
               text: "New device names appear in other apps after the engine restarts."
               color: Theme.text; font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall + 1; font.weight: Theme.wStrong }
        IconButton { id: applyBtn; anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter
                     primary: true; icon: Theme.icon("refresh"); text: "Apply names"; onClicked: bm.restartEngine() }
    }

    component OutputRow: Column {
        id: orow
        property int ix
        readonly property var b: { bm.revision; return bm.bus(ix) }
        width: parent.width; spacing: 8
        Row {
            width: parent.width; spacing: 10
            Tag { text: orow.b.name || ""; width: 40; anchors.verticalCenter: parent.verticalCenter
                  tint: orow.b.isA ? Theme.pink : Theme.lavender; textColor: orow.b.isA ? Theme.roseText : Theme.lilacText }
            NameField { anchors.verticalCenter: parent.verticalCenter; width: 200
                        prefix: orow.b.isA ? "" : "SweetCandy"; value: orow.b.label || ""
                        onEdited: (t) => bm.setBusLabel(orow.ix, t) }
            Item { width: parent.width - 40 - 200 - opills.width - 30; height: 1 }
            Row {
                id: opills
                spacing: 6; anchors.verticalCenter: parent.verticalCenter
                Pill { text: "Mono"; checked: orow.b.mono; accent: Theme.lavender; onClicked: bm.setBus(orow.ix, "mono", !orow.b.mono) }
                Pill { text: "Mute"; checked: orow.b.mute; accent: Theme.rose; textOn: Theme.onStrong; onClicked: bm.setBus(orow.ix, "mute", !orow.b.mute) }
            }
        }
        Select {
            visible: orow.b.isA
            width: parent.width; height: 32
            model: bm.outputDevices; value: orow.b.target
            placeholder: "Pick an output…"; emptyText: "No outputs found"
            onPicked: (name) => bm.setBusTarget(orow.ix, name)
        }
        Text { visible: !orow.b.isA; width: parent.width; wrapMode: Text.WordWrap
               text: "A virtual microphone: pick “SweetCandy " + orow.b.label + "” as the microphone in Discord, OBS or any recording app."
               color: Theme.textDim; font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsSmall }
        SettingRow {
            divider: false
            title: "Safety limiter"; description: "Never lets this output go above " + (orow.b.ceilingDb || 0).toFixed(1) + " dB, so nobody gets blasted."
            Switch { checked: orow.b.limiterOn === true; onToggled: (v) => bm.setBus(orow.ix, "limiterOn", v) }
        }
        HMeter { width: parent.width; height: 5; readonly property QtObject mp: bm.meterPoint(true, orow.ix, 0); value: mp ? mp.value : 0 }
        Rectangle { width: parent.width; height: 1; color: Theme.lineSoft }
    }

    Card {
        main: true
        width: page.innerWidth
        title: "Speakers and headsets"; subtitle: "What you listen on"
        icon: Theme.icon("headphones")
        Repeater { model: bm.aCount; OutputRow { required property int index; ix: index } }
    }
    Card {
        width: page.innerWidth
        title: "Virtual microphones"; subtitle: "What other apps record from"
        icon: Theme.icon("mic"); accent: Theme.lavender
        Repeater { model: bm.bCount; OutputRow { required property int index; ix: bm.aCount + index } }
    }
}
