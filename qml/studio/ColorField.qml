// SPDX-License-Identifier: GPL-3.0-or-later
// One colour token: a swatch, its name and value. Clicking opens a picker
// (saturation/brightness square, hue strip, hex box). The preview follows
// while you drag; letting go makes it one undo step. Colours that can follow
// another one ("Automatic") offer that too.
import QtQuick
import QtQuick.Templates as T
import BunnyMix 1.0
import "../controls"
import ".."

Rectangle {
    id: cf
    property string key
    property string label
    property string hint: ""
    readonly property var spec: Studio.spec(key)
    readonly property string raw: Studio.look[key] || ""
    readonly property bool automatic: raw === "" && spec.link.length > 0
    readonly property color shown: { Studio.look; return Studio.value(key) }
    readonly property string testId: "color-" + key
    implicitWidth: 230; implicitHeight: Theme.ctl(44)
    radius: Theme.r(10)
    color: ma.containsMouse || pop.visible ? Theme.raised : Theme.alpha(Theme.panelHi, 0.6)
    border.color: pop.visible ? Theme.focus : Theme.lineSoft
    border.width: Math.max(1, Theme.border)
    Behavior on color { ColorAnimation { duration: Theme.fast } }

    Rectangle {
        id: sw
        x: 8; anchors.verticalCenter: parent.verticalCenter
        width: parent.height - 16; height: width; radius: Theme.r(7)
        color: cf.shown
        border.color: Theme.alpha(Theme.text, 0.18)
    }
    Column {
        anchors.left: sw.right; anchors.leftMargin: 9; anchors.right: parent.right; anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        spacing: 0
        Text { width: parent.width; text: cf.label; elide: Text.ElideRight; color: Theme.text
               font.family: Theme.font; font.pixelSize: Theme.fsSmall + 1; font.weight: Theme.wMedium }
        Text { width: parent.width; elide: Text.ElideRight; color: Theme.textDim
               text: cf.automatic ? "Automatic · " + cf.shown.toString() : cf.shown.toString()
               font.family: Theme.labelFont; font.pixelSize: Theme.fsMicro; font.weight: Theme.wLabel }
    }
    MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                onClicked: pop.visible ? pop.close() : pop.open() }
    ToolTipLite { text: cf.hint; shown: ma.containsMouse && cf.hint.length > 0 && !pop.visible }
    Accessible.role: Accessible.Button
    Accessible.name: label + ", " + shown.toString()

    T.Popup {
        id: pop
        y: cf.height + 4
        x: Math.min(0, (cf.parent ? cf.parent.width : 600) - cf.x - width)
        width: 252; padding: 12
        modal: false; focus: true
        implicitHeight: implicitContentHeight + topPadding + bottomPadding   // the template does not size itself
        margins: 8   // stays inside the window
        closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutside
        property real h: 0
        property real s: 0
        property real v: 1
        function load() {
            const c = cf.shown
            if (c.hsvHue >= 0) h = c.hsvHue
            s = c.hsvSaturation; v = c.hsvValue
            hex.text = c.toString()
        }
        function send(commit) {
            const c = Qt.hsva(h, s, v, 1)
            hex.text = c.toString()
            Studio.set(cf.key, c.toString())
            if (commit) Studio.commit()
        }
        onAboutToShow: load()
        onClosed: Studio.commit()
        enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.fast } }
        exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Theme.fast } }
        background: Rectangle {
            radius: Theme.r(14); color: Theme.panel; border.color: Theme.line
            SoftShadow { radius: parent.radius; lift: 6; strength: 2.2 }
        }
        contentItem: Column {
            spacing: 10
            Text { text: cf.label; color: Theme.text; font.family: Theme.display; font.pixelSize: Theme.fsCard; font.weight: Theme.wHeading }
            Item {   // saturation (across) and brightness (down)
                id: sv
                width: parent.width; height: 140
                Rectangle { anchors.fill: parent; radius: 8; color: Qt.hsva(pop.h, 1, 1, 1) }
                Rectangle {
                    anchors.fill: parent; radius: 8
                    gradient: Gradient { orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "white" } GradientStop { position: 1; color: Qt.rgba(1, 1, 1, 0) } }
                }
                Rectangle {
                    anchors.fill: parent; radius: 8
                    gradient: Gradient { GradientStop { position: 0; color: Qt.rgba(0, 0, 0, 0) } GradientStop { position: 1; color: "black" } }
                }
                Rectangle {
                    width: 14; height: 14; radius: 7
                    x: pop.s * sv.width - 7; y: (1 - pop.v) * sv.height - 7
                    color: Qt.hsva(pop.h, pop.s, pop.v, 1); border.color: "white"; border.width: 2
                    Rectangle { anchors.fill: parent; anchors.margins: -1; radius: 8; color: "transparent"; border.color: Qt.rgba(0, 0, 0, 0.35) }
                }
                MouseArea {
                    anchors.fill: parent; preventStealing: true
                    function pick(m) {
                        pop.s = Math.max(0, Math.min(1, m.x / width))
                        pop.v = Math.max(0, Math.min(1, 1 - m.y / height))
                        pop.send(false)
                    }
                    onPressed: (m) => pick(m)
                    onPositionChanged: (m) => { if (pressed) pick(m) }
                    onReleased: Studio.commit()
                }
            }
            Item {   // hue
                id: hue
                width: parent.width; height: 14
                Rectangle {
                    anchors.fill: parent; radius: 7
                    gradient: Gradient { orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: "#ff0000" } GradientStop { position: 0.167; color: "#ffff00" }
                        GradientStop { position: 0.333; color: "#00ff00" } GradientStop { position: 0.5; color: "#00ffff" }
                        GradientStop { position: 0.667; color: "#0000ff" } GradientStop { position: 0.833; color: "#ff00ff" }
                        GradientStop { position: 1.0; color: "#ff0000" } }
                }
                Rectangle {
                    width: 8; height: 18; radius: 4; y: -2
                    x: pop.h * hue.width - 4
                    color: "white"; border.color: Qt.rgba(0, 0, 0, 0.35)
                }
                MouseArea {
                    anchors.fill: parent; anchors.margins: -4; preventStealing: true
                    function pick(m) { pop.h = Math.max(0, Math.min(0.999, (m.x - 4) / hue.width)); pop.send(false) }
                    onPressed: (m) => pick(m)
                    onPositionChanged: (m) => { if (pressed) pick(m) }
                    onReleased: Studio.commit()
                }
            }
            Row {
                spacing: 8
                Rectangle { width: 28; height: 28; radius: 7; color: cf.shown; border.color: Theme.alpha(Theme.text, 0.18) }
                TextField {
                    id: hex
                    width: 120; mono: true; maximumLength: 9
                    onAccepted: (t) => {
                        const v = t.trim().startsWith("#") ? t.trim() : "#" + t.trim()
                        if (Studio.setNow(cf.key, v)) pop.load()
                        else hex.text = cf.shown.toString()
                    }
                }
            }
            Row {
                spacing: 6
                IconButton {
                    visible: cf.spec.link.length > 0
                    text: "Automatic"; active: cf.automatic
                    tip: "Follow the colour it is based on"
                    onClicked: { Studio.setNow(cf.key, ""); pop.load() }
                }
                IconButton {
                    visible: cf.spec.link.length === 0
                    text: "Default"
                    tip: "Candy Pink's colour"
                    onClicked: { Studio.setNow(cf.key, cf.spec.def); pop.load() }
                }
                IconButton { text: "Done"; primary: true; onClicked: pop.close() }
            }
        }
    }
}
