// SPDX-License-Identifier: GPL-3.0-or-later
// Customize > UI Appearance: corners, borders, shadows, spacing, the size
// and style of controls, sliders and meters.
import QtQuick
import BunnyMix 1.0
import "../controls"
import "../studio"
import ".."

Page {
    id: page
    readonly property bool wide: innerWidth >= 1000
    Row {
        width: page.innerWidth
        spacing: Theme.gap
        Column {
            id: mainCol
            width: page.wide ? page.innerWidth - pv.width - Theme.gap : page.innerWidth
            spacing: Theme.gap
            Card {
                main: true
                width: mainCol.width
                title: "Shape"; subtitle: "Corners, borders and shadows"; icon: Theme.icon("layout")
                TokenSlider { key: "radius"; title: "Corner radius"; unit: " px"; description: "0 gives square corners." }
                TokenSlider { key: "border"; title: "Border width"; unit: " px"; description: "Cards, buttons and fields." }
                TokenSlider { key: "shadowStrength"; title: "Shadows"; unit: " %"; divider: false; description: "0 turns them off." }
            }
            Card {
                width: mainCol.width
                title: "Spacing and size"; icon: Theme.icon("tune")
                TokenChoice { key: "density"; title: "Density"
                              labels: ({ compact: "Compact", regular: "Regular", comfortable: "Roomy" })
                              description: "Space between and inside cards." }
                TokenChoice { key: "controlSize"; title: "Control size"; divider: false
                              labels: ({ small: "Small", regular: "Regular", large: "Large" })
                              description: "Buttons, switches, pills and fields." }
            }
            Card {
                width: mainCol.width
                title: "Buttons"; icon: Theme.icon("sliders")
                TokenChoice { key: "buttonStyle"; title: "Style"; divider: false
                              labels: ({ soft: "Soft", filled: "Filled", outline: "Outline" })
                              description: ({ soft: "A light fill and a thin border.", filled: "Filled with the primary colour.",
                                              outline: "Only a border, filled when you point at it." })[Studio.look.buttonStyle] }
            }
            Card {
                width: mainCol.width
                title: "Sliders and meters"; icon: Theme.icon("wave")
                TokenChoice { key: "sliderSize"; title: "Slider thickness"
                              labels: ({ slim: "Slim", regular: "Regular", bold: "Bold" }) }
                TokenChoice { key: "sliderStyle"; title: "Slider fill"
                              labels: ({ solid: "Solid", gradient: "Gradient" })
                              description: "A gradient runs from the pale primary to the slider colour." }
                TokenChoice { key: "meterStyle"; title: "Level meters"; divider: false
                              labels: ({ gradient: "Gradient", solid: "Solid" })
                              description: "Colours are in Colors > Audio meters." }
            }
            Card {
                width: mainCol.width
                title: "States"; icon: Theme.icon("info")
                TokenSlider { key: "disabledOpacity"; title: "Unavailable things"; unit: " %"; divider: false
                              description: "How strongly settings that can't be used right now are faded." }
            }
        }
        Preview { id: pv; visible: page.wide; width: 380 }
    }
    Preview { visible: !page.wide; width: page.innerWidth }
}
