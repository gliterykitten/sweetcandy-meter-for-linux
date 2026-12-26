// SPDX-License-Identifier: GPL-3.0-or-later
// Settings > Channels: name, source, mono and mute of every mixer channel.
import QtQuick
import "../controls"
import ".."

Page {
    id: page

    component RenameHint: Rectangle {
        visible: bm.needsRestart
        width: page.innerWidth; height: 52; radius: Theme.r(14)
        color: Theme.alpha(Theme.pink, 0.45); border.color: Theme.alpha(Theme.hot, 0.5)
        Text { x: 16; anchors.verticalCenter: parent.verticalCenter; width: parent.width - applyBtn.width - 44; wrapMode: Text.WordWrap
               text: "New device names appear in other apps after the engine restarts."
               color: Theme.text; font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall + 1; font.weight: Theme.wStrong }
        IconButton { id: applyBtn; anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter
                     primary: true; icon: Theme.icon("refresh"); text: "Apply names"; onClicked: bm.restartEngine() }
    }
    RenameHint {}

    component ChannelRow: Column {
        id: cr
        property int ix
        readonly property var s: { bm.revision; return bm.strip(ix) }
        readonly property bool hw: s.kind === "hardware"
        width: parent.width; spacing: 8
        Row {
            width: parent.width; spacing: 10
            Tag { text: cr.hw ? "MIC" : "APP"; width: 40; anchors.verticalCenter: parent.verticalCenter
                  tint: cr.hw ? Theme.pink : Theme.lavender; textColor: cr.hw ? Theme.roseText : Theme.lilacText }
            NameField { anchors.verticalCenter: parent.verticalCenter; width: 200
                        prefix: cr.hw ? "" : "SweetCandy"; value: cr.s.label || ""
                        onEdited: (t) => bm.setStripLabel(cr.ix, t) }
            Item { width: parent.width - 40 - 200 - pills.width - 30; height: 1 }
            Row {
                id: pills
                spacing: 6; anchors.verticalCenter: parent.verticalCenter
                Pill { text: "Mono"; checked: cr.s.mono; accent: Theme.lavender; onClicked: bm.setStrip(cr.ix, "mono", !cr.s.mono) }
                Pill { text: "Mute"; checked: cr.s.mute; accent: Theme.rose; textOn: Theme.onStrong; onClicked: bm.setStrip(cr.ix, "mute", !cr.s.mute) }
            }
        }
        Select {
            visible: cr.hw
            width: parent.width; height: 32
            model: bm.inputDevices; value: cr.s.target
            placeholder: "Pick a microphone…"; emptyText: "No microphones found"
            onPicked: (name) => bm.setStripTarget(cr.ix, name)
        }
        Text { visible: !cr.hw; width: parent.width; wrapMode: Text.WordWrap
               text: "Apps play into “SweetCandy " + cr.s.label + "”. Pick it as the output in an app, or move apps in Audio Routing."
               color: Theme.textDim; font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsSmall }
        HMeter { width: parent.width; height: 5; readonly property QtObject mp: bm.meterPoint(false, cr.ix, cr.hw ? 2 : 0); value: mp ? mp.value : 0 }
        Rectangle { width: parent.width; height: 1; color: Theme.lineSoft }
    }

    Card {
        main: true
        width: page.innerWidth
        title: "Microphones"; subtitle: "Hardware inputs. Names are for you; the device is what they listen to."
        icon: Theme.icon("mic")
        Repeater { model: bm.hwCount; ChannelRow { required property int index; ix: index } }
    }
    Card {
        width: page.innerWidth
        title: "App channels"; subtitle: "Virtual outputs apps can play into; their names show in every app's sound settings"
        icon: Theme.icon("sliders"); accent: Theme.lavender
        Repeater { model: bm.virtualCount; ChannelRow { required property int index; ix: bm.hwCount + index } }
    }
}
