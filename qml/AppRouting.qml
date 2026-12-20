// SPDX-License-Identifier: GPL-3.0-or-later
// Per-application routing: send Discord/Firefox/games to a SweetCandy input,
// and point OBS/Discord microphones at a SweetCandy virtual mic.
import QtQuick
import "."
import "controls"

Item {
    id: panel
    implicitHeight: col.implicitHeight

    component AppRow: Rectangle {
        id: row
        property var app
        property var targets
        width: parent ? parent.width : 300
        height: 56
        radius: Theme.r(13)
        color: rowHover.containsMouse ? Theme.panelHi : Theme.panel
        border.color: Theme.lineSoft
        MouseArea { id: rowHover; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton }
        Rectangle {
            id: ic
            width: 32; height: 32; radius: Theme.r(11)
            anchors.left: parent.left; anchors.leftMargin: 10; anchors.verticalCenter: parent.verticalCenter
            color: Theme.baby
            Text { anchors.centerIn: parent; text: (row.app.name || "?").charAt(0).toUpperCase()
                   color: Theme.roseText; font.family: Theme.font; font.pixelSize: Theme.fsCard; font.weight: Theme.wStrong }
        }
        Column {
            anchors.left: ic.right; anchors.leftMargin: 10
            anchors.right: pick.left; anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            Text { width: parent.width; text: row.app.name; elide: Text.ElideRight; color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.fs; font.weight: Theme.wStrong }
            Text { width: parent.width; text: row.app.media; elide: Text.ElideRight; color: Theme.textDim
                   font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsTiny }
        }
        Select {
            id: pick
            width: 210
            anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter
            model: row.targets
            value: row.app.current
            fallbackLabel: row.app.currentLabel || ""
            placeholder: "Not connected"
            onPicked: (name) => bm.moveApp(row.app.id, name)
        }
    }

    component Section: Column {
        id: sec
        property string title
        property string hint
        property var apps: []
        property var targets: []
        property string emptyText
        width: parent.width
        spacing: 8
        Text { text: sec.title; color: Theme.textSoft; font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall
               font.weight: Theme.wStrong }
        Text { width: parent.width; text: sec.hint; wrapMode: Text.WordWrap; color: Theme.textDim
               font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsTiny }
        Repeater {
            model: sec.apps
            AppRow { required property var modelData; app: modelData; targets: sec.targets }
        }
        Rectangle {   // empty state
            visible: sec.apps.length === 0
            width: parent.width; height: 72
            radius: Theme.r(14)
            color: Theme.alpha(Theme.baby, 0.55)
            Image {
                id: sleepy
                visible: Theme.decorations
                source: visible && sec.apps.length === 0 ? "qrc:/assets/deco/candies.svg" : ""
                width: visible ? 36 : 0; height: 36; sourceSize: Qt.size(72, 72)
                rotation: -8
                anchors.left: parent.left; anchors.leftMargin: 16; anchors.verticalCenter: parent.verticalCenter
            }
            Text { anchors.left: sleepy.right; anchors.leftMargin: 14; anchors.right: parent.right; anchors.rightMargin: 14
                   anchors.verticalCenter: parent.verticalCenter
                   text: sec.emptyText; wrapMode: Text.WordWrap; color: Theme.textDim
                   font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsSmall }
        }
    }


    Column {
        id: col
        width: parent.width
        spacing: 22
        Section {
            title: "Playing"
            hint: "Send each app to a SweetCandy app channel — e.g. Discord → Voice Chat, Spotify → Music, games → Desktop."
            apps: bm.playbackApps
            targets: bm.playbackTargets
            emptyText: "No apps are playing sound right now. Start some music and it hops in here."
        }
        Section {
            title: "Recording"
            hint: "Point apps that use a microphone at a SweetCandy virtual mic — e.g. OBS → Stream Mic. SweetCandy Microphone is the default input, so most apps use it on their own."
            apps: bm.recordingApps
            targets: bm.recordingTargets
            emptyText: "Nothing is listening to a microphone right now. Open Discord or OBS and pick a SweetCandy mic."
        }
        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            text: "Moving apps uses your session manager (WirePlumber), the same way pavucontrol does. You can also pick “SweetCandy …” devices directly in each app's own audio settings."
            color: Theme.textDim
            font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsTiny
        }
    }

}
