// SPDX-License-Identifier: GPL-3.0-or-later
// Settings > Notifications: which messages pop up at the bottom of the
// windows, and for how long. Problems ("Could not …") always show.
import QtQuick
import "../controls"
import ".."

Page {
    id: page
    component Kind: SettingRow {
        id: kind
        property string key
        Switch { readonly property string testId: kind.key
                 checked: bm.prefs[kind.key] === true; onToggled: (v) => bm.setPref(kind.key, v) }
    }

    Card {
        main: true
        width: page.innerWidth
        title: "Show a message when…"; icon: Theme.icon("bell")
        Kind { key: "notifyProfiles"; title: "Profiles change"; description: "Saved, loaded or deleted a profile, or reset the mix." }
        Kind { key: "notifyPresets"; title: "A voice preset is applied"; description: "Natural, Broadcast, Noisy room or Bypass." }
        Kind { key: "notifyApps"; title: "An app is moved"; description: "After moving an app in Audio Routing." }
        Kind { key: "notifyDevices"; title: "A device is connected or removed"; description: "A headset, microphone or speaker appears or goes away." }
        Kind { key: "notifyEngine"; title: "The engine restarts"; description: "Restarts, buffer size changes, and settings copied from an older version."; divider: false }
    }

    Card {
        width: page.innerWidth
        title: "Messages"; icon: Theme.icon("sparkle")
        SettingRow {
            title: "Show for"; description: "How long a message stays before it slides away."
            Segmented { model: [ { id: "short", text: "Short · 1.6 s" }, { id: "normal", text: "Normal · 2.6 s" }, { id: "long", text: "Long · 5 s" } ]
                        current: bm.prefs.toastDuration; onPicked: (id) => bm.setPref("toastDuration", id) }
        }
        SettingRow {
            divider: false
            title: "Try it"; description: "Shows a sample message with these settings."
            IconButton { text: "Show a sample"; icon: Theme.icon("bell"); onClicked: bm.testNotification() }
        }
    }
}
