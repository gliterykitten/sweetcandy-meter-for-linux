// SPDX-License-Identifier: GPL-3.0-or-later
// Customize > Presets: ready-made styles for shape, spacing, type and
// motion. They keep your colours and your background. Each one is a
// preview until Apply, and one step to undo.
import QtQuick
import BunnyMix 1.0
import "../controls"
import "../studio"
import ".."

Page {
    id: page
    readonly property var presets: [
        { id: "sweetcandy", name: "SweetCandy", d: "SweetCandy's own balance of space, shape and type.",
          v: { radius: 12, border: 1, shadowStrength: 100, density: "regular", controlSize: "regular", buttonStyle: "soft",
               sliderSize: "regular", bodySize: 13, labelSize: 12, buttonSize: 12, headingScale: 100, motion: "full",
               decorations: true, wash: true } },
        { id: "compact", name: "Compact", d: "Tighter spacing and smaller controls, so more fits on screen.",
          v: { density: "compact", controlSize: "small", bodySize: 12, labelSize: 11, buttonSize: 11, radius: 9, sliderSize: "slim" } },
        { id: "roomy", name: "Roomy", d: "More space, bigger controls and easy-to-hit sliders.",
          v: { density: "comfortable", controlSize: "large", bodySize: 14, labelSize: 13, buttonSize: 13, sliderSize: "bold" } },
        { id: "large-text", name: "Large text", d: "Bigger text everywhere, with the same layout.",
          v: { bodySize: 16, labelSize: 14, buttonSize: 14, headingScale: 110 } },
        { id: "sharp", name: "Sharp", d: "Square corners, crisp borders and no shadows.",
          v: { radius: 0, border: 1, shadowStrength: 0, buttonStyle: "outline" } },
        { id: "soft", name: "Soft and round", d: "Rounder corners and deeper, softer shadows.",
          v: { radius: 20, border: 1, shadowStrength: 160, buttonStyle: "soft" } },
        { id: "minimal", name: "Minimal", d: "No decorations, no glow, flat cards, quiet motion.",
          v: { decorations: false, wash: false, shadowStrength: 0, border: 1, motion: "reduced", buttonStyle: "outline" } },
        { id: "calm", name: "Still", d: "Turns animations off. Everything changes instantly.",
          v: { motion: "off" } }
    ]
    function matches(p) {
        for (const k in p.v) if (Studio.look[k] !== p.v[k]) return false
        return true
    }

    Card {
        width: page.innerWidth
        title: "Style presets"; icon: Theme.icon("heart")
        subtitle: "Shape, spacing, type and motion. Your colours and background stay."
        Grid {
            id: g
            readonly property int n: Math.max(1, Math.min(3, Math.floor((width + 10) / 260)))
            width: parent.width; columns: n; spacing: 10
            Repeater {
                model: page.presets
                Rectangle {
                    id: tile
                    required property var modelData
                    readonly property bool on: { Studio.look; return page.matches(modelData) }
                    readonly property string testId: "preset-" + modelData.id
                    width: (g.width - (g.n - 1) * 10) / g.n
                    height: Math.max(76, col.implicitHeight + 24)
                    radius: Theme.r(14)
                    color: tma.containsMouse ? Theme.raised : Theme.alpha(Theme.panelHi, 0.6)
                    border.color: on ? Theme.hot : Theme.lineSoft
                    border.width: on ? 2 : Math.max(1, Theme.border)
                    Column {
                        id: col
                        x: 12; y: 12; width: parent.width - 24; spacing: 2
                        Row {
                            spacing: 6
                            Text { text: tile.modelData.name; color: tile.on ? Theme.roseText : Theme.text
                                   font.family: Theme.font; font.pixelSize: Theme.fs; font.weight: Theme.wStrong }
                            Image { visible: tile.on; source: Theme.icon("check"); width: 14; height: 14; sourceSize: Qt.size(28, 28)
                                    anchors.verticalCenter: parent.verticalCenter }
                        }
                        Text { width: parent.width; wrapMode: Text.WordWrap; text: tile.modelData.d; color: Theme.textDim
                               font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall; font.weight: Theme.wLabel }
                    }
                    MouseArea { id: tma; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                onClicked: Studio.setMany(tile.modelData.v) }
                    Accessible.role: Accessible.Button
                    Accessible.name: tile.modelData.name
                }
            }
        }
    }

    Card {
        width: page.innerWidth
        title: "Start over"; icon: Theme.icon("refresh")
        SettingRow {
            divider: false
            title: "SweetCandy's original look"
            description: "Candy Pink with every setting as SweetCandy comes, colours and fonts included. A preview until you apply it."
            IconButton { readonly property string testId: "preset-original"; text: "Restore defaults"; icon: Theme.icon("candy-line")
                         onClicked: Studio.restoreDefaults() }
        }
    }
    Preview { width: page.innerWidth }
}
