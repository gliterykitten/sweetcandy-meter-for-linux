// SPDX-License-Identifier: GPL-3.0-or-later
// Cheap soft drop shadow: two translucent rounded rectangles behind the
// parent (no shader effect, no offscreen layer). Put it first in a card.
import QtQuick
import ".."

Item {
    id: sh
    property real radius: Theme.radius
    property real strength: 1.0
    property real lift: 3
    z: -1
    anchors.fill: parent
    visible: Theme.shadowStrength > 0
    readonly property real k: strength * Theme.shadowStrength
    Rectangle {
        anchors.fill: parent; anchors.margins: -1; anchors.topMargin: sh.lift - 1; anchors.bottomMargin: -sh.lift - 2
        radius: Theme.clean(sh.radius + 2)
        color: Theme.alpha(Theme.shadow, 0.035 * sh.k)
    }
    Rectangle {
        anchors.fill: parent; anchors.topMargin: sh.lift * 0.5; anchors.bottomMargin: -sh.lift * 0.5
        radius: sh.radius
        color: Theme.alpha(Theme.shadow, 0.05 * sh.k)
    }
}
