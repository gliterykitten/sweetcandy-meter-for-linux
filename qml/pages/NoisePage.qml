// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import "../controls"
import ".."

Page {
    id: page
    ChannelPicker {}
    Card {
        main: true
        width: page.innerWidth
        title: "Quiet backgrounds"; icon: Theme.icon("shield")
        subtitle: "AI Denoise removes steady and clattery noise (it adds 30 ms of delay). The gate and expander handle the pauses between words."
        Row {
            spacing: Theme.gap
            Image { visible: Theme.decorations; source: visible ? "qrc:/assets/deco/candies.svg" : ""; width: 28; height: 28
                    sourceSize: Qt.size(56, 56); anchors.verticalCenter: parent.verticalCenter; rotation: 10 }
            Text { width: page.innerWidth - 100; wrapMode: Text.WordWrap; anchors.verticalCenter: parent.verticalCenter
                   text: "Tip: switch the live bar at the bottom to “Clean” to see exactly what the noise removal leaves of your microphone."
                   color: Theme.textSoft; font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsSmall + 1 }
        }
    }
    ModuleGrid { width: page.innerWidth; ids: ["denoise", "gate", "expander"]; cardHeight: 300 }
}
