// SPDX-License-Identifier: GPL-3.0-or-later
// Settings > Welcome: what SweetCandy does and where to start.
import QtQuick
import "../controls"
import ".."

Page {
    id: page
    readonly property string chatMic: { bm.revision; return bm.bCount > 1 ? "SweetCandy " + bm.bus(bm.aCount + 1).label : "a SweetCandy mic" }
    readonly property string streamMic: { bm.revision; return bm.bCount > 0 ? "SweetCandy " + bm.bus(bm.aCount).label : "a SweetCandy mic" }

    Rectangle {   // banner
        width: page.innerWidth; height: 150
        radius: Theme.clean(Theme.radius + 4)
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: Theme.baby }
            GradientStop { position: 1; color: Theme.panel }
        }
        border.color: Theme.frameLine(true); border.width: Theme.frameBorder(true)
        SoftShadow { radius: parent.radius; strength: 1.1; lift: 3 }
        Frame { main: true; radius: parent.radius }
        Column {
            x: 28; anchors.verticalCenter: parent.verticalCenter
            width: parent.width - (branch.visible ? branch.width + 40 : 56)
            spacing: 8
            Text { text: "Hello, and welcome to SweetCandy"; color: Theme.plum; font.family: Theme.display; font.pixelSize: Theme.fsPage; font.weight: Theme.wHeading }
            Text { width: parent.width; wrapMode: Text.WordWrap; lineHeight: 1.15
                   text: "Your PipeWire studio: mix your apps, make your microphone sound clean and natural, and send it to Discord and OBS. Everything here changes the sound straight away."
                   color: Theme.textSoft; font.family: Theme.font; font.weight: Theme.wBody; font.pixelSize: Theme.fs }
        }
        Image {
            id: branch
            visible: Theme.decorations && page.innerWidth > 640
            source: visible ? "qrc:/assets/deco/treats.svg" : ""
            width: 210; height: 126; sourceSize: Qt.size(420, 252)
            anchors.right: parent.right; anchors.rightMargin: 14; anchors.top: parent.top; anchors.topMargin: 8
            asynchronous: true
        }
    }

    Card {
        width: page.innerWidth
        title: "Quick start"; subtitle: "Three steps to a nicer voice"
        icon: Theme.icon("candy-line")
        component Step: Rectangle {
            id: st
            property int n
            property string title
            property string body
            property string action
            property string target
            width: parent.width; height: Math.max(64, stc.implicitHeight + 22)
            radius: Theme.r(14)
            color: Theme.alpha(Theme.baby, 0.6); border.color: Theme.lineSoft
            Rectangle {
                id: num
                x: 14; anchors.verticalCenter: parent.verticalCenter
                width: 28; height: 28; radius: 14
                color: Theme.pink
                Text { anchors.centerIn: parent; text: st.n; color: Theme.roseText; font.family: Theme.display; font.pixelSize: Theme.fsCard; font.weight: Theme.wHeading }
            }
            Column {
                id: stc
                anchors.left: num.right; anchors.leftMargin: 14; anchors.right: go.left; anchors.rightMargin: 14
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2
                Text { text: st.title; color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.fs; font.weight: Theme.wStrong }
                Text { width: parent.width; text: st.body; wrapMode: Text.WordWrap; color: Theme.textDim
                       font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsSmall }
            }
            IconButton { id: go; anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter
                         readonly property string testId: "go-" + st.target
                         text: st.action; icon: Theme.icon("right"); iconSize: 12
                         onClicked: page.navigate(st.target) }
        }
        Step { n: 1; title: "Pick your microphone"; action: "Microphone"; target: "microphone"
               body: "Choose the input and check its level. The natural voice chain is already on." }
        Step { n: 2; title: "Send your apps where you want them"; action: "Audio Routing"; target: "routing"
               body: "Play music into “SweetCandy Music” and games into “SweetCandy Desktop”, or move running apps." }
        Step { n: 3; title: "Use a SweetCandy mic in Discord and OBS"; action: "Audio Devices"; target: "devices"
               body: "Pick “" + page.chatMic + "” as the microphone in Discord and “" + page.streamMic + "” in OBS." }
    }

    Card {
        width: page.innerWidth
        title: "Tips"; icon: Theme.icon("sparkle")
        SettingRow { title: "Move around with the keyboard"; description: "Ctrl+1 to Ctrl+4 pick a group, Ctrl+Page Up/Down its pages, Ctrl+F searches every page and Ctrl+, opens General." }
        SettingRow { title: "Precise volume changes"; description: "Hold Shift while dragging a bar for finer steps, or use the mouse wheel. Slider Customization changes how they feel." }
        SettingRow {
            divider: false
            title: "Where SweetCandy opens"; description: "SweetCandy starts on this page. General > Open on can start it on another page, or the one you used last."
            IconButton { readonly property string testId: "go-general"; text: "Open on…"; icon: Theme.icon("gear"); onClicked: page.navigate("general") }
        }
    }
}
