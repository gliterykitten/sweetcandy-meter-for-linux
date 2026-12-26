// SPDX-License-Identifier: GPL-3.0-or-later
// One input channel in the Audio Mixer: a horizontal card, no vertical fader.
import QtQuick
import "."
import "controls"

Rectangle {
    id: card
    required property int si
    readonly property var s: { bm.revision; return bm.strip(si) }
    readonly property bool hw: s.kind === "hardware"
    readonly property bool selected: bm.selectedStrip === si
    readonly property color accent: hw ? Theme.pink : Theme.lavender
    readonly property QtObject m0: bm.meterPoint(false, card.si, 0)
    readonly property QtObject m1: bm.meterPoint(false, card.si, 1)

    readonly property int pad: 12 + Theme.framePad(true)
    implicitHeight: col.implicitHeight + 2 * pad
    radius: Theme.radius
    color: selected ? Theme.panelHi : Theme.panel
    border.width: Theme.ornate(true) ? 0 : selected ? 1.5 : Theme.t.frame === "none" ? 0 : 1
    border.color: selected ? Theme.alpha(Theme.hot, 0.8) : (hover.containsMouse ? Theme.alpha(Theme.hot, 0.45) : Theme.frameLine(true))
    Behavior on border.color { ColorAnimation { duration: Theme.normal } }
    SoftShadow { radius: card.radius; strength: card.selected ? 1.4 : 0.9; lift: 3 }
    Frame { main: true; color: card.selected ? Theme.hot : Theme.t.frameColor }
    MouseArea { id: hover; anchors.fill: parent; hoverEnabled: true; onClicked: bm.selectedStrip = card.si }

    Column {
        id: col
        x: card.pad; y: card.pad; width: parent.width - 2 * card.pad
        spacing: 8
        // ---- name + switches
        Item {
            width: parent.width; height: 28
            Rectangle {
                id: tile
                width: 28; height: 28; radius: Theme.r(8)
                color: Theme.alpha(card.accent, 0.6)
                Image { anchors.centerIn: parent; source: card.hw ? Theme.icon("mic") : Theme.icon("app")
                        width: 15; height: 15; sourceSize: Qt.size(30, 30) }
            }
            Column {
                anchors.left: tile.right; anchors.leftMargin: 9; anchors.right: pills.left; anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                TextInput {
                    width: parent.width
                    text: card.s.label
                    color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.fs + 1; font.weight: Theme.wStrong
                    clip: true; selectByMouse: true; maximumLength: 24
                    selectionColor: Theme.pink; selectedTextColor: Theme.text
                    onEditingFinished: bm.setStripLabel(card.si, text)
                }
                Text {
                    width: parent.width; elide: Text.ElideRight
                    text: card.hw ? "Hardware input " + (card.si + 1)
                                  : "Apps play into “SweetCandy " + card.s.label + "”"
                    color: card.hw ? Theme.roseText : Theme.lilacText
                    font.family: Theme.labelFont; font.pixelSize: Theme.fsTiny; font.weight: Theme.wStrong
                }
            }
            Row {
                id: pills
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                spacing: 5
                Pill { text: "Mute"; checked: card.s.mute; accent: Theme.rose; textOn: Theme.onStrong
                       onClicked: bm.setStrip(card.si, "mute", !card.s.mute) }
                Pill { text: "Solo"; checked: card.s.solo; accent: Theme.pink; onClicked: bm.setStrip(card.si, "solo", !card.s.solo) }
                Pill { text: "Mono"; checked: card.s.mono; accent: Theme.lavender; onClicked: bm.setStrip(card.si, "mono", !card.s.mono) }
            }
        }
        // ---- source device
        Select {
            visible: card.hw
            width: parent.width
            model: bm.inputDevices
            value: card.s.target
            placeholder: "Pick a microphone…"
            emptyText: "No microphones found"
            onPicked: (name) => bm.setStripTarget(card.si, name)
        }
        // ---- level + volume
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
                name: card.s.label + " volume"
                value: card.s.fader; dimmed: card.s.mute
                valueText: Theme.gain(card.s.gainDb)
                onMoved: (v) => bm.setStrip(card.si, "fader", v)
            }
        }
        Item {
            width: parent.width; height: 28
            Text { id: bl; text: "Balance"; width: Math.max(58, Math.round(Theme.fsSmall * 4.6)); color: Theme.textDim; font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall
                   font.weight: Theme.wStrong; anchors.verticalCenter: parent.verticalCenter }
            HSlider {
                anchors.left: bl.right; anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                name: card.s.label + " balance"
                from: -1; to: 1; defaultValue: 0; origin: 0; value: card.s.balance
                valueText: Theme.balance(card.s.balance)
                onMoved: (v) => bm.setStrip(card.si, "balance", Math.abs(v) < 0.03 ? 0 : v)
            }
        }
        // ---- routing
        Item {
            width: parent.width; height: 26
            Text { id: rl; text: "Send to"; width: Math.max(58, Math.round(Theme.fsSmall * 4.6)); color: Theme.textDim; font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall
                   font.weight: Theme.wStrong; anchors.verticalCenter: parent.verticalCenter }
            Row {
                anchors.left: rl.right; anchors.verticalCenter: parent.verticalCenter
                spacing: 5
                Repeater {
                    model: bm.busCount
                    Pill {
                        required property int index
                        readonly property bool isA: index < bm.aCount
                        text: bm.busName(index)
                        width: 38
                        checked: card.s.route[index] === true
                        accent: isA ? Theme.pink : Theme.lavender
                        tip: (isA ? "Output " : "Virtual mic ") + text + " · " + bm.bus(index).label
                        onClicked: bm.setRoute(card.si, index, !checked)
                    }
                }
            }
            Rectangle {
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                height: 26; width: fxRow.implicitWidth + 20; radius: 13
                color: fx.containsMouse ? Theme.raised : (card.s.activeModules > 0 ? Theme.baby : Theme.well)
                Row {
                    id: fxRow
                    anchors.centerIn: parent; spacing: 6
                    Image { source: Theme.icon("sparkle"); width: 12; height: 12; sourceSize: Qt.size(24, 24)
                            anchors.verticalCenter: parent.verticalCenter }
                    Text { text: card.s.activeModules > 0 ? card.s.activeModules + " effects" : "No effects"
                           color: card.s.activeModules > 0 ? Theme.roseText : Theme.textDim
                           font.family: Theme.labelFont; font.pixelSize: Theme.fsTiny; font.weight: Theme.wStrong
                           anchors.verticalCenter: parent.verticalCenter }
                }
                MouseArea { id: fx; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                            onClicked: bm.selectedStrip = card.si }
            }
        }
    }
}
