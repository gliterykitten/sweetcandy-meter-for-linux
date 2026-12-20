// SPDX-License-Identifier: GPL-3.0-or-later
// Full-window start screen, over the window while the engine connects:
//   * starting   - the engine is connecting to PipeWire (shown on every start, briefly)
//   * problem    - PipeWire unreachable / another SweetCandy owns the devices
// The introduction itself is the General > Welcome page. The treats banner is loaded only while this screen is up (cache: false), so
// it does not stay in memory once the mixer is showing.
import QtQuick
import "."
import "controls"

Rectangle {
    id: w
    property bool starting: true
    readonly property bool problem: bm.engineState === "error" || bm.engineState === "busy"

    gradient: Gradient {
        GradientStop { position: 0; color: Theme.bgTop }
        GradientStop { position: 1; color: Theme.bg }
    }
    MouseArea { anchors.fill: parent; hoverEnabled: true }   // swallow input below

    Column {
        anchors.centerIn: parent
        spacing: 14
        Image {   // sweets in ink (Customize > Effects > Decorations)
            visible: Theme.decorations
            anchors.horizontalCenter: parent.horizontalCenter
            source: w.visible && visible ? "qrc:/assets/deco/treats.svg" : ""
            width: 260; height: 156
            sourceSize: Qt.size(width * 2, height * 2)
            fillMode: Image.PreserveAspectFit
            cache: false
            asynchronous: true
        }
        Row {   // the app icon beside the name
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 12
            Image { source: "qrc:/assets/icons/sweetcandy.svg"; width: 48; height: 48; sourceSize: Qt.size(96, 96)
                    anchors.verticalCenter: parent.verticalCenter }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: "SweetCandy"; color: Theme.plum
                font.family: Theme.display; font.pixelSize: Theme.fsHero; font.weight: Theme.wHeading; font.letterSpacing: 0.2
            }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: bm.engineState === "error" ? "SweetCandy couldn't reach PipeWire"
                  : bm.engineState === "busy" ? "SweetCandy is already running" : "Warming up the engine…"
            color: Theme.plum
            font.family: Theme.display; font.pixelSize: Theme.fsPage; font.weight: Theme.wHeading
            font.letterSpacing: 0.3
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 560; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
            text: bm.engineState === "error" ? (bm.engineError.length ? bm.engineError : "Is the PipeWire service running? Try: systemctl --user status pipewire")
                  : bm.engineState === "busy" ? "Another SweetCandy (maybe the bunnymix-engine background service) owns the virtual devices. Stop it with “systemctl --user stop bunnymix-engine” and reopen."
                  : "Creating virtual devices and connecting your mic"
            color: Theme.textSoft
            font.family: Theme.font; font.weight: Theme.wBody; font.pixelSize: Theme.fs + 1
        }
        Row {   // three dots while starting (stops as soon as the engine runs)
            visible: !w.problem
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 8
            Repeater {
                model: 3
                Rectangle {
                    required property int index
                    width: 8; height: 8; radius: 4
                    color: index === 1 ? Theme.lilac : Theme.hot
                    SequentialAnimation on opacity {
                        running: w.visible && !w.problem
                        loops: Animation.Infinite
                        PauseAnimation { duration: index * 160 }
                        NumberAnimation { to: 0.25; duration: 380 }
                        NumberAnimation { to: 1; duration: 380 }
                        PauseAnimation { duration: (2 - index) * 160 }
                    }
                }
            }
        }
        IconButton {
            visible: bm.engineState === "error"
            anchors.horizontalCenter: parent.horizontalCenter
            icon: Theme.icon("refresh"); text: "Try again"
            onClicked: bm.restartEngine()
        }
    }
    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom; anchors.bottomMargin: 18
        text: "SweetCandy " + bm.version
        color: Theme.textFaint
        font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsTiny
    }
}
