// SPDX-License-Identifier: GPL-3.0-or-later
// Apply, Reset, Undo, Redo and Restore Defaults for the look. Shown on the
// Customize pages, and on every page while there are changes that are not
// applied yet (they are only a preview until Apply).
import QtQuick
import BunnyMix 1.0
import "../controls"
import ".."

Rectangle {
    id: bar
    implicitHeight: Theme.ctl(46)
    radius: Theme.radius
    color: Theme.alpha(Theme.panel, Math.max(0.85, Theme.panelAlpha))
    border.color: Studio.dirty ? Theme.alpha(Theme.hot, 0.6) : Theme.lineSoft
    border.width: Math.max(1, Theme.border)
    SoftShadow { radius: bar.radius; lift: 2; strength: 1 }

    Rectangle {
        id: dot
        x: 14; anchors.verticalCenter: parent.verticalCenter
        width: 8; height: 8; radius: 4
        color: Studio.dirty ? Theme.hot : Theme.lilac
    }
    Column {
        anchors.left: dot.right; anchors.leftMargin: 9; anchors.verticalCenter: parent.verticalCenter
        anchors.right: buttons.left; anchors.rightMargin: 12
        Text { width: parent.width; elide: Text.ElideRight
               text: Studio.dirty ? "Previewing changes · not applied yet" : "Your look is applied"
               color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.fs; font.weight: Theme.wStrong }
        Text { width: parent.width; elide: Text.ElideRight
               text: (Studio.currentTheme.length ? Studio.currentName : "Unsaved theme") + (Studio.modified && Studio.currentTheme.length ? " · edited" : "")
               color: Theme.textDim; font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall; font.weight: Theme.wLabel }
    }
    Row {
        id: buttons
        anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter
        spacing: 6
        IconButton { readonly property string testId: "studio-undo"; icon: Theme.icon("undo"); tip: "Undo (Ctrl+Z)"
                     enabled: Studio.canUndo; opacity: enabled ? 1 : Theme.disabledOpacity; onClicked: Studio.undo() }
        IconButton { readonly property string testId: "studio-redo"; icon: Theme.icon("redo"); tip: "Redo (Ctrl+Shift+Z)"
                     enabled: Studio.canRedo; opacity: enabled ? 1 : Theme.disabledOpacity; onClicked: Studio.redo() }
        IconButton { readonly property string testId: "studio-defaults"; text: "Restore defaults"; tip: "Candy Pink, as SweetCandy comes"
                     onClicked: Studio.restoreDefaults() }
        IconButton { readonly property string testId: "studio-reset"; text: "Reset"; tip: "Back to the look that's applied"
                     enabled: Studio.dirty; opacity: enabled ? 1 : Theme.disabledOpacity; onClicked: Studio.reset() }
        IconButton { readonly property string testId: "studio-apply"; text: "Apply"; icon: Theme.icon("check"); primary: true
                     enabled: Studio.dirty; opacity: enabled ? 1 : Theme.disabledOpacity
                     onClicked: { if (!Studio.apply()) bm.say("SweetCandy couldn't save your look.") } }
    }
}
