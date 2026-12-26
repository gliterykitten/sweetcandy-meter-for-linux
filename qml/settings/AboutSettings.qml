// SPDX-License-Identifier: GPL-3.0-or-later
// Settings > About: version, engine, credits and licenses.
import QtQuick
import "../controls"
import ".."

Page {
    id: page

    Card {
        main: true
        width: page.innerWidth
        Row {
            spacing: 18
            Image { source: "qrc:/assets/icons/sweetcandy.svg"; width: 64; height: 64; sourceSize: Qt.size(128, 128)
                    anchors.verticalCenter: parent.verticalCenter }
            Column {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4
                Text { text: "SweetCandy"; color: Theme.plum; font.family: Theme.display; font.pixelSize: Theme.fsHero; font.weight: Theme.wHeading }
                Text { text: "Version " + bm.version + "  ·  PipeWire mixer and voice studio for Linux"
                       color: Theme.roseText; font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall + 1; font.weight: Theme.wStrong }
                Text { text: "Made by gliterykitten"
                       color: Theme.textSoft; font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall + 1; font.weight: Theme.wLabel }
            }
        }
        Text {
            width: parent.width; wrapMode: Text.WordWrap; lineHeight: 1.15
            text: "Virtual devices, routing and a natural-sounding voice chain, running inside PipeWire as a single node."
            color: Theme.textSoft; font.family: Theme.font; font.weight: Theme.wBody; font.pixelSize: Theme.fs
        }
    }

    Card {
        width: page.innerWidth
        title: "This computer"; icon: Theme.icon("info")
        SettingRow { title: "Audio engine"
                     description: bm.engineState === "running"
                                  ? (bm.sampleRate / 1000).toFixed(bm.sampleRate % 1000 ? 1 : 0) + " kHz, buffer " + bm.quantum + " samples, "
                                    + bm.latencyMs.toFixed(1) + " ms graph + chain latency"
                                  : bm.engineState }
        SettingRow { title: "Renderer"; description: bm.renderer === "gpu" ? "GPU (OpenGL / Vulkan through Qt)" : (bm.renderer === "software" ? "Qt software renderer" : "Chosen by QT_QUICK_BACKEND") }
        SettingRow { divider: false; title: "Your settings"; description: "Kept in ~/.config/bunnymix (state.json and profiles/)." }
    }

    Card {
        width: page.innerWidth
        title: "Credits and licenses"; icon: Theme.icon("heart")
        SettingRow { title: "SweetCandy"; description: "Made by gliterykitten. Free software under the GNU GPL v3 or later." }
        SettingRow { title: "RNNoise"; description: "AI noise suppression, Xiph.Org Foundation (BSD-3-Clause)." }
        SettingRow { title: "Rubik"; description: "Typeface by Hubert and Fischer, the Rubik Project Authors (SIL Open Font License 1.1)." }
        SettingRow { title: "Qt and PipeWire"; description: "The Qt Company (LGPL v3) and the PipeWire project (MIT)." }
        SettingRow { divider: false; title: "Artwork"; description: "The app icon, line icons and candy decorations are original SweetCandy artwork." }
    }

    Row {
        spacing: 10
        IconButton { readonly property string testId: "go-welcome"; icon: Theme.icon("candy-line"); text: "Back to Welcome"; onClicked: page.navigate("welcome") }
    }
}
