// SPDX-License-Identifier: GPL-3.0-or-later
// Customize > Colors: every colour of the look, grouped by what it paints,
// with a live preview and a readability check.
import QtQuick
import BunnyMix 1.0
import "../controls"
import "../studio"
import ".."

Page {
    id: page
    readonly property int n: Math.max(1, Math.min(3, Math.floor((innerWidth - 2 * Theme.pad + 8) / 238)))
    readonly property var groups: [
        { title: "Accents", sub: "The colours that make SweetCandy SweetCandy", icon: "drop", items: [
            { k: "pink", t: "Primary", h: "Filled buttons, selected items, slider tracks' glow" },
            { k: "hot", t: "Accent", h: "Meters, dots, arcs and focus" },
            { k: "baby", t: "Primary, pale", h: "Selection and soft tints" },
            { k: "lavender", t: "Secondary", h: "Virtual mics and app channels" },
            { k: "lilac", t: "Secondary, strong", h: "Arcs and on-states in the secondary colour" },
            { k: "rose", t: "Warning", h: "Mute, clipping and problems" } ] },
        { title: "Background and surfaces", sub: "The window, cards and insets", icon: "layout", items: [
            { k: "bgTop", t: "Window, top" }, { k: "bg", t: "Window, bottom" },
            { k: "panel", t: "Cards" }, { k: "panelHi", t: "Popups, selected cards" },
            { k: "well", t: "Insets and fields" }, { k: "trackBg", t: "Slider tracks" } ] },
        { title: "Text", sub: "Headings, body text and labels", icon: "type", items: [
            { k: "plum", t: "Headings" }, { k: "text", t: "Body text" },
            { k: "textSoft", t: "Soft text" }, { k: "textDim", t: "Descriptions" },
            { k: "textFaint", t: "Hints" }, { k: "roseText", t: "Accent text" },
            { k: "lilacText", t: "Secondary text" }, { k: "onAccent", t: "On primary fills" },
            { k: "onStrong", t: "On strong fills" }, { k: "icon", t: "Icons" } ] },
        { title: "Borders and states", sub: "Lines, hover, pressed and focus", icon: "tune", items: [
            { k: "line", t: "Borders" }, { k: "lineSoft", t: "Hairlines" },
            { k: "raised", t: "Hover" }, { k: "pressed", t: "Pressed" },
            { k: "focus", t: "Focus ring" }, { k: "shadow", t: "Shadow" } ] },
        { title: "Buttons and controls", sub: "Buttons, switches and knobs", icon: "sliders", items: [
            { k: "buttonBg", t: "Button" }, { k: "buttonText", t: "Button text" },
            { k: "thumb", t: "Switch and knob caps" }, { k: "sliderFill", t: "Slider fill" } ] },
        { title: "Audio meters", sub: "Level bars, from quiet to loud", icon: "wave", items: [
            { k: "meterLow", t: "Quiet" }, { k: "meterMid", t: "Middle" },
            { k: "meterHigh", t: "Loud" }, { k: "meterClip", t: "Clipping" } ] }
    ]

    Card {
        width: page.innerWidth
        visible: Studio.issues.length > 0
        title: "Readability"; subtitle: "Something may be hard to read with these colours"
        icon: Theme.icon("info"); accent: Theme.rose
        Repeater {
            model: Studio.issues
            Text { required property string modelData; width: parent.width; wrapMode: Text.WordWrap
                   text: "• " + modelData; color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.fs; font.weight: Theme.wBody }
        }
    }

    Row {
        width: page.innerWidth
        spacing: Theme.gap
        Column {
            id: mainCol
            width: page.innerWidth >= 1000 ? page.innerWidth - pv.width - Theme.gap : page.innerWidth
            spacing: Theme.gap
            Repeater {
                model: page.groups
                Card {
                    id: card
                    required property var modelData
                    width: mainCol.width
                    title: modelData.title; subtitle: modelData.sub; icon: Theme.icon(modelData.icon)
                    readonly property int cols: Math.max(1, Math.min(3, Math.floor((width - 2 * Theme.pad + 8) / 238)))
                    Grid {
                        width: parent.width; columns: card.cols; spacing: 8
                        Repeater {
                            model: card.modelData.items
                            ColorField {
                                required property var modelData
                                width: (card.width - 2 * Theme.pad - (card.cols - 1) * 8) / card.cols
                                key: modelData.k; label: modelData.t; hint: modelData.h || ""
                            }
                        }
                    }
                }
            }
        }
        Preview {
            id: pv
            visible: page.innerWidth >= 1000
            width: 380
        }
    }
    Preview { visible: page.innerWidth < 1000; width: page.innerWidth }
}
