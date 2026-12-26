// SPDX-License-Identifier: GPL-3.0-or-later
// Customize > Layout: the sidebar, how wide pages get, how wide cards are
// before they sit side by side, and the interface size.
import QtQuick
import BunnyMix 1.0
import "../controls"
import "../studio"
import ".."

Page {
    id: page
    readonly property bool restartNeeded: bm.prefs.uiSize !== bm.uiSizeAtStart

    Card {
        main: true
        width: page.innerWidth
        title: "Panels"; icon: Theme.icon("layout")
        TokenChoice { key: "sidebar"; title: "Sidebar"; labels: ({ full: "Names", icons: "Only icons" }) }
        TokenSlider { key: "sidebarWidth"; title: "Sidebar width"; unit: " px"; step: 2; enabledRow: Studio.look.sidebar === "full"; enabled: enabledRow }
        TokenSlider {
            key: "contentMaxWidth"; title: "Page width"; step: 20
            format: (v) => v === 0 ? "Full" : Math.round(v) + " px"
            description: "On wide screens the page stays this wide, in the middle. All the way left: as wide as the window."
        }
        TokenSlider {
            key: "cardMinWidth"; title: "Card width"; unit: " px"; step: 10; divider: false
            description: "Pages put cards side by side when each can be at least this wide."
        }
    }

    Card {
        width: page.innerWidth
        title: "Interface size"; icon: Theme.icon("app")
        subtitle: "Saved at once, used when SweetCandy starts"
        SettingRow {
            divider: false
            title: "Size of everything"
            description: "Makes text, buttons and spacing bigger or smaller together. 125 % is the default."
            Segmented { readonly property string testId: "uiSize"
                        model: [ { id: "normal", text: "100 %" }, { id: "large", text: "125 %" },
                                 { id: "larger", text: "150 %" }, { id: "largest", text: "175 %" } ]
                        current: bm.prefs.uiSize; onPicked: (id) => bm.setPref("uiSize", id) }
        }
        Rectangle {
            visible: page.restartNeeded
            width: parent.width; height: 50; radius: Theme.r(14)
            color: Theme.alpha(Theme.pink, 0.45); border.color: Theme.alpha(Theme.hot, 0.5)
            Text { x: 16; anchors.verticalCenter: parent.verticalCenter; width: parent.width - rb.width - 44; wrapMode: Text.WordWrap
                   text: "The new size is used after SweetCandy restarts."
                   color: Theme.text; font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall + 1; font.weight: Theme.wStrong }
            IconButton { id: rb; anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter
                         primary: true; icon: Theme.icon("refresh"); text: "Restart SweetCandy"; onClicked: bm.restartApp() }
        }
    }
}
