// SPDX-License-Identifier: GPL-3.0-or-later
// The ornament around a card (Customize > Frames). "Line" and "None" need
// nothing from here: the card's own border does them (see frameLine() and
// frameBorder() in Theme.qml).
import QtQuick
import BunnyMix 1.0
import ".."

FrameItem {
    property bool main: false            // keeps its frame when only main cards have one
    property bool shown: Theme.ornate(main)
    visible: shown
    anchors.fill: parent
    kind: Theme.t.frame
    color: Theme.t.frameColor
    fill: Theme.panel
    thickness: Theme.t.frameWidth
    radius: Theme.radius
}
