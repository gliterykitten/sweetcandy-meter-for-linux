// SPDX-License-Identifier: GPL-3.0-or-later
// Rotary knob: drag up/down (Shift = fine), mouse wheel, double-click resets.
// The arc is a small Canvas that repaints only when the value changes (the
// old Shape + 8x multisampled layer kept an offscreen buffer per knob).
import QtQuick
import ".."

Item {
    id: knob
    property real from: 0
    property real to: 1
    property real value: 0
    property real defaultValue: from
    property bool logScale: false            // for frequencies
    property string label: ""
    property var format: function(v) { return v.toFixed(1) }
    property color accent: Theme.hot
    property bool enabledLook: true
    property int size: 46
    signal moved(real value)

    implicitWidth: Math.max(size + 14, 64, Math.ceil(name.width) + 4)
    TextMetrics { id: name; text: knob.label; font.family: Theme.labelFont; font.pixelSize: Theme.fsTiny; font.weight: Theme.wStrong }
    implicitHeight: size + 34

    function toNorm(v) {
        if (logScale) return Math.log(v / from) / Math.log(to / from)
        return (v - from) / (to - from)
    }
    function fromNorm(n) {
        n = Math.max(0, Math.min(1, n))
        if (logScale) return from * Math.pow(to / from, n)
        return from + n * (to - from)
    }
    readonly property real norm: Math.max(0, Math.min(1, toNorm(value)))
    readonly property bool hot: mouse.containsMouse || mouse.pressed

    Item {
        id: dial
        width: knob.size; height: knob.size
        anchors.horizontalCenter: parent.horizontalCenter
        opacity: knob.enabledLook ? 1 : Theme.disabledOpacity

        Canvas {
            id: arc
            anchors.fill: parent
            antialiasing: true
            onPaint: {
                const ctx = getContext("2d")
                ctx.reset()
                const c = width / 2, r = width / 2 - 3
                const a0 = Math.PI * 0.75, sweep = Math.PI * 1.5
                ctx.lineCap = "round"
                ctx.lineWidth = 4
                ctx.strokeStyle = Theme.well
                ctx.beginPath(); ctx.arc(c, c, r, a0, a0 + sweep, false); ctx.stroke()
                ctx.strokeStyle = knob.accent
                ctx.beginPath(); ctx.arc(c, c, r, a0, a0 + Math.max(0.01, sweep * knob.norm), false); ctx.stroke()
            }
            Connections {
                target: knob
                function onNormChanged() { arc.requestPaint() }
                function onAccentChanged() { arc.requestPaint() }
            }
        }
        Rectangle {   // cap
            anchors.centerIn: parent
            width: knob.size - 16; height: width; radius: width / 2
            color: knob.hot ? Theme.panelHi : Theme.thumb
            border.color: knob.hot ? Theme.alpha(knob.accent, 0.8) : Theme.line
            SoftShadow { radius: parent.radius; lift: 2; strength: 1.2 }
            Rectangle {   // pointer
                width: 3; height: parent.height / 2 - 6; radius: 1.5
                color: Theme.onAccent
                x: parent.width / 2 - 1.5; y: 4
                transformOrigin: Item.Bottom
                rotation: -135 + 270 * knob.norm
                antialiasing: true
            }
        }
        MouseArea {
            id: mouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.SizeVerCursor
            property real startY: 0
            property real startNorm: 0
            onPressed: (m) => { startY = m.y; startNorm = knob.norm }
            onPositionChanged: (m) => {
                if (!pressed) return
                const speed = (m.modifiers & Qt.ShiftModifier) ? 600 : 160
                knob.moved(knob.fromNorm(startNorm + (startY - m.y) / speed))
            }
            onDoubleClicked: knob.moved(knob.defaultValue)
            onWheel: (w) => {
                if (Theme.wheelLatched()) { w.accepted = false; return }   // the page is scrolling
                knob.moved(knob.fromNorm(knob.norm + (w.angleDelta.y > 0 ? 1 : -1) * ((w.modifiers & Qt.ShiftModifier) ? 0.005 : 0.025)))
            }
        }
    }
    Text {
        id: readout
        anchors.top: dial.bottom; anchors.topMargin: 4
        anchors.horizontalCenter: parent.horizontalCenter
        text: knob.hot ? knob.format(knob.value) : knob.label
        color: knob.hot ? Theme.text : Theme.textSoft
        font.family: Theme.labelFont; font.pixelSize: Theme.fsTiny; font.weight: knob.hot ? Theme.wStrong : Theme.wMedium
    }
    Text {
        anchors.top: readout.bottom; anchors.topMargin: 1
        anchors.horizontalCenter: parent.horizontalCenter
        visible: !knob.hot
        text: knob.format(knob.value)
        color: Theme.textDim
        font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsMicro
    }
}
