// SPDX-License-Identifier: GPL-3.0-or-later
// One output (A, a real device) or virtual microphone (B) in the Audio Mixer.
import QtQuick
import "."
import "controls"

Rectangle {
    id: card
    required property int bi
    readonly property var b: { bm.revision; return bm.bus(bi) }
    readonly property bool isA: b.isA === true
    readonly property color accent: isA ? Theme.pink : Theme.lavender
    readonly property QtObject m0: bm.meterPoint(true, card.bi, 0)
    readonly property QtObject m1: bm.meterPoint(true, card.bi, 1)

    readonly property int pad: 12 + Theme.framePad(false)
    implicitHeight: col.implicitHeight + 2 * pad
    radius: Theme.radius
    color: Theme.panel
    border.color: Theme.frameLine(false); border.width: Theme.frameBorder(false)
    SoftShadow { radius: card.radius; strength: 0.9; lift: 3 }
    Frame {}

    Column {
        id: col
        x: card.pad; y: card.pad; width: parent.width - 2 * card.pad
        spacing: 8
        Item {
            width: parent.width; height: 28
            Rectangle {
                id: tile
                width: 28; height: 28; radius: Theme.r(8)
                color: Theme.alpha(card.accent, 0.6)
                Text { anchors.centerIn: parent; text: card.b.name; color: card.isA ? Theme.roseText : Theme.lilacText
                       font.family: Theme.display; font.pixelSize: Theme.fs; font.weight: Theme.wHeading }
            }
            Column {
                anchors.left: tile.right; anchors.leftMargin: 9; anchors.right: pills.left; anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                TextInput {
                    width: parent.width
                    text: card.b.label
                    color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.fs + 1; font.weight: Theme.wStrong
                    clip: true; selectByMouse: true; maximumLength: 24
                    selectionColor: Theme.pink; selectedTextColor: Theme.text
                    onEditingFinished: bm.setBusLabel(card.bi, text)
                }
                Text {
                    width: parent.width; elide: Text.ElideRight
                    text: card.isA ? "Output to a speaker or headset" : "Apps record from “SweetCandy " + card.b.label + "”"
                    color: card.isA ? Theme.roseText : Theme.lilacText
                    font.family: Theme.labelFont; font.pixelSize: Theme.fsTiny; font.weight: Theme.wStrong
                }
            }
            Row {
                id: pills
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                spacing: 5
                Pill { text: "Mute"; checked: card.b.mute; accent: Theme.rose; textOn: Theme.onStrong
                       onClicked: bm.setBus(card.bi, "mute", !card.b.mute) }
                Pill { text: "Mono"; checked: card.b.mono; accent: Theme.lavender; onClicked: bm.setBus(card.bi, "mono", !card.b.mono) }
                Pill { text: "Limit"; checked: card.b.limiterOn; accent: Theme.lilac; textOn: Theme.onStrong
                       tip: "Safety limiter at " + Theme.db(card.b.ceilingDb || -1)
                       onClicked: bm.setBus(card.bi, "limiterOn", !card.b.limiterOn) }
            }
        }
        Select {
            visible: card.isA
            width: parent.width
            model: bm.outputDevices
            value: card.b.target
            placeholder: "Pick an output…"
            emptyText: "No outputs found"
            onPicked: (name) => bm.setBusTarget(card.bi, name)
        }
        Column {
            width: parent.width; spacing: 4
            HMeter { width: parent.width; height: 6
                     value: card.m0 ? card.m0.value : 0; peak: card.m0 ? card.m0.peak : 0 }
            HMeter { width: parent.width; height: 6
                     value: card.m1 ? card.m1.value : 0; peak: card.m1 ? card.m1.peak : 0 }
        }
        Item {
            width: parent.width; height: 28
            Text { id: vl; text: "Volume"; width: Math.max(58, Math.round(Theme.fsSmall * 4.6)); color: Theme.textDim; font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall
                   font.weight: Theme.wStrong; anchors.verticalCenter: parent.verticalCenter }
            HSlider {
                anchors.left: vl.right; anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                name: card.b.label + " volume"
                value: card.b.fader; dimmed: card.b.mute
                valueText: Theme.gain(card.b.gainDb)
                onMoved: (v) => bm.setBus(card.bi, "fader", v)
            }
        }
    }
}
