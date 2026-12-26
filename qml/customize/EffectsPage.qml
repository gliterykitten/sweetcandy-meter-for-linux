// SPDX-License-Identifier: GPL-3.0-or-later
// Customize > Effects: see-through window and cards, decorations, the
// colour wash and animations.
import QtQuick
import BunnyMix 1.0
import "../controls"
import "../studio"
import ".."

StudioPage {
    id: page

    Card {
        main: true
        width: page.cardWidth
        title: "See-through"; icon: Theme.icon("drop")
        TokenSlider {
            key: "windowOpacity"; title: "Window opacity"; unit: " %"
            description: "Below 100 % a compositor that supports it (KDE Plasma, Hyprland) can blur your desktop behind SweetCandy."
        }
        TokenSlider {
            key: "panelOpacity"; title: "Card opacity"; unit: " %"; divider: false
            description: "Lets the background show through the cards. SweetCandy warns you if text gets hard to read."
        }
    }

    Card {
        width: page.cardWidth
        title: "Decorations"; icon: Theme.icon("candy-line")
        TokenSwitch { key: "decorations"; title: "SweetCandy decorations"
                      description: "Small hand-drawn candies, lollipops and sprinkles beside titles and on the home page." }
        TokenSwitch { key: "wash"; title: "Colour glow"; divider: false
                      description: "A soft glow of the primary colour in the top corner of the window." }
    }

    Card {
        width: page.cardWidth
        title: "Motion"; icon: Theme.icon("sparkle")
        TokenChoice {
            key: "motion"; title: "Animations"
            labels: ({ full: "Full", reduced: "Reduced", off: "Off" })
            description: Studio.look.motion === "off" ? "Everything changes instantly."
                       : Studio.look.motion === "reduced" ? "Transitions are quicker and shorter."
                       : "Gentle fades and slides when things change. Nothing moves while you are not doing anything."
        }
        TokenSlider { key: "speed"; title: "Speed"; unit: " %"; divider: false; enabledRow: Studio.look.motion !== "off"; enabled: enabledRow }
    }
}
