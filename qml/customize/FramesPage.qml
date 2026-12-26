// SPDX-License-Identifier: GPL-3.0-or-later
// Customize > Frames: the frame around every card, its thickness, its colour
// and where it goes.
import QtQuick
import BunnyMix 1.0
import "../controls"
import "../studio"
import ".."

StudioPage {
    id: page
    readonly property bool plain: Theme.t.frame === "line" || Theme.t.frame === "none"
    Card {
        main: true
        width: page.cardWidth
        title: "Frame"; subtitle: "Around every card, on every page"; icon: Theme.icon("frame")
        Grid {
            id: g
            width: parent.width; columns: Math.max(2, Math.floor((width + 12) / 168)); spacing: 12
            Repeater {
                model: [ ["line", "Line"], ["double", "Double"], ["stitched", "Stitched"], ["pearls", "Pearls"],
                         ["lace", "Lace"], ["ribbon", "Ribbon"], ["glow", "Glow"], ["none", "None"] ]
                Item {
                    id: tile
                    required property var modelData
                    readonly property string kind: modelData[0]
                    readonly property bool on: Theme.t.frame === kind
                    readonly property string testId: "frame-" + kind
                    width: Math.floor((g.width - (g.columns - 1) * 12) / g.columns); height: 116
                    Rectangle {
                        anchors.fill: parent; radius: Theme.r(12)
                        color: tile.on ? Theme.baby : tma.containsMouse ? Theme.raised : Theme.alpha(Theme.well, 0.6)
                        border.color: tile.on ? Theme.hot : Theme.lineSoft; border.width: tile.on ? 2 : 1
                        Behavior on color { ColorAnimation { duration: Theme.fast } }
                    }
                    Rectangle {
                        x: 14; y: 14; width: parent.width - 28; height: 66; radius: Math.min(Theme.radius, 20)
                        color: Theme.panel
                        border.color: Theme.t.frameColor; border.width: tile.kind === "line" ? Theme.border : 0
                        Frame { shown: tile.kind !== "line" && tile.kind !== "none"; kind: tile.kind; radius: parent.radius }
                    }
                    Text { anchors.horizontalCenter: parent.horizontalCenter; y: 88; text: tile.modelData[1]
                           color: tile.on ? Theme.roseText : Theme.text
                           font.family: Theme.font; font.pixelSize: Theme.fsSmall; font.weight: Theme.wMedium }
                    MouseArea { id: tma; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                onClicked: Studio.setNow("frame", tile.kind) }
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: tile.modelData[1] + " frame"
                    Accessible.checked: tile.on
                }
            }
        }
    }
    Card {
        width: page.cardWidth
        title: "Details"; icon: Theme.icon("pencil")
        TokenSlider { key: "frameWidth"; title: "Thickness"; unit: " px"; enabledRow: !page.plain; enabled: enabledRow
                      description: page.plain ? "A plain line follows Border width in UI Appearance." : "" }
        TokenChoice { key: "frameOn"; title: "Where"; labels: ({ all: "Every card", main: "Main cards" }) }
        TokenSwitch { key: "windowFrame"; title: "Frame the whole window"; divider: false
                      description: "Draws the same frame around the edge of the window." }
        ColorField { width: Math.min(300, parent.width); key: "frameColor"; label: "Frame colour" }
    }
}
