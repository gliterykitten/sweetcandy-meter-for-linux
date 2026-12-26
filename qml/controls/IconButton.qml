// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import ".."

Rectangle {
    id: b
    property string icon: ""
    property string text: ""
    property string tip: ""
    property bool active: false
    property bool primary: false          // filled pink call-to-action
    property int iconSize: 14
    signal clicked()
    implicitWidth: text.length ? row.implicitWidth + 20 : Theme.ctl(28)
    implicitHeight: Theme.ctl(28)
    radius: Theme.r(8)
    // Customize > UI Appearance > Buttons: soft (a light fill), filled (the
    // primary colour) or outline (no fill until hovered).
    readonly property string look: Theme.buttonStyle
    readonly property bool filled: primary || (look === "filled" && !active)
    color: ma.pressed ? (filled ? Qt.darker(Theme.hot, 1.08) : Theme.pressed)
         : primary ? (ma.containsMouse ? Theme.hot : Theme.pink)
         : active ? Theme.baby
         : look === "filled" ? (ma.containsMouse ? Theme.hot : Theme.pink)
         : look === "outline" ? (ma.containsMouse ? Theme.raised : Theme.alpha(Theme.buttonBg, 0))
         : (ma.containsMouse ? Theme.raised : Theme.buttonBg)
    border.color: filled ? Theme.alpha(Theme.hot, 0.8) : (active ? Theme.alpha(Theme.hot, 0.55)
                  : look === "outline" ? Theme.alpha(Theme.hot, 0.6) : Theme.line)
    border.width: Math.max(1, Theme.border)
    scale: ma.pressed && Theme.lively ? 0.97 : 1
    Behavior on color { ColorAnimation { duration: Theme.fast } }
    Behavior on scale { NumberAnimation { duration: Theme.fast } }
    SoftShadow { visible: b.look !== "outline" && Theme.shadowStrength > 0; radius: b.radius; lift: 2; strength: ma.containsMouse ? 1.2 : 0.7 }
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 7
        Image {
            visible: b.icon.length > 0
            source: b.icon
            width: b.iconSize; height: b.iconSize
            sourceSize: Qt.size(b.iconSize * 2, b.iconSize * 2)
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            visible: b.text.length > 0
            text: b.text
            color: b.filled ? Theme.onAccent : Theme.buttonText
            font.family: Theme.buttonFont; font.pixelSize: Theme.fsButton; font.weight: Theme.wButton
            anchors.verticalCenter: parent.verticalCenter
        }
    }
    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: b.clicked()
    }
    ToolTipLite { text: b.tip; shown: ma.containsMouse && b.tip.length > 0 }
}
