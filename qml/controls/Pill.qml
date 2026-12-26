// SPDX-License-Identifier: GPL-3.0-or-later
// Toggle "pill" button used for routing (A1/B1), mute, solo, mono, presets.
import QtQuick
import ".."

Rectangle {
    id: p
    property string text: ""
    property bool checked: false
    property bool checkable: true
    property color accent: Theme.pink        // fill when checked
    property color textOn: Theme.inkOn(accent)
    property int fontSize: Theme.fsButton
    property string tip: ""
    signal clicked()

    implicitWidth: Math.max(Theme.ctl(28), label.implicitWidth + 18)
    implicitHeight: Theme.ctl(24)
    radius: height / 2
    color: checked ? accent : (ma.pressed ? Theme.pressed : (ma.containsMouse ? Theme.raised : Theme.buttonBg))
    border.color: checked ? Qt.darker(accent, 1.12) : (ma.containsMouse ? Theme.alpha(Theme.hot, 0.45) : Theme.line)
    scale: ma.pressed && Theme.lively ? 0.97 : 1
    Behavior on color { ColorAnimation { duration: Theme.fast } }
    Behavior on scale { NumberAnimation { duration: Theme.fast } }

    Text {
        id: label
        anchors.centerIn: parent
        text: p.text
        color: p.checked ? p.textOn : Theme.textSoft
        font.family: Theme.buttonFont; font.pixelSize: p.fontSize; font.weight: Theme.wButton
        font.letterSpacing: 0.4
    }
    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: p.clicked()
    }
    ToolTipLite { text: p.tip; shown: ma.containsMouse && p.tip.length > 0 }
}
