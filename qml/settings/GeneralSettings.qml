// SPDX-License-Identifier: GPL-3.0-or-later
// Settings > General: startup, profiles, resetting.
import QtQuick
import "../controls"
import ".."

Page {
    id: page
    property bool confirmReset: false
    property bool confirmPrefs: false
    readonly property var startPages: [
        { name: "welcome", label: "Welcome", kind: "default" }, { name: "last", label: "The page used last", kind: "source" },
        { name: "overview", label: "Overview", kind: "source" }, { name: "mixer", label: "Audio Mixer", kind: "source" },
        { name: "microphone", label: "Microphone", kind: "source" }, { name: "noise", label: "Noise Reduction", kind: "source" },
        { name: "equalizer", label: "Equalizer", kind: "source" }, { name: "effects", label: "Voice Effects", kind: "source" },
        { name: "routing", label: "Audio Routing", kind: "source" }, { name: "devices", label: "Audio Devices", kind: "source" } ]

    Card {
        main: true
        width: page.innerWidth
        title: "Startup"; icon: Theme.icon("power")
        SettingRow {
            title: "Launch at login"
            description: "Starts SweetCandy in the tray when you log in, so SweetCandy Microphone and your other virtual devices are always there."
            Switch { checked: bm.autostart; onToggled: (v) => bm.autostart = v }
        }
        SettingRow {   // only for the AppImage: an installed SweetCandy is in the menu already
            visible: bm.appImage
            title: "App menu"
            description: bm.menuEntry ? "SweetCandy is in your app launcher. Keep the AppImage where it is, or open it once after moving it."
                                      : "Add SweetCandy to your app launcher, with its icon, so it opens without a terminal."
            IconButton { readonly property string testId: "menuEntry"
                         icon: bm.menuEntry ? Theme.icon("trash") : Theme.icon("plus")
                         text: bm.menuEntry ? "Remove" : "Add to app menu"
                         onClicked: bm.setMenuEntry(!bm.menuEntry) }
        }
        SettingRow {
            divider: false
            title: "Open on"; description: "The page SweetCandy shows when it starts."
            Select { width: 200; height: 28; model: page.startPages; value: bm.prefs.startPage
                     onPicked: (n) => bm.setPref("startPage", n) }
        }
    }

    Card {
        width: page.innerWidth
        title: "Profiles"; subtitle: "Save and switch complete mixer setups. App settings stay as they are."
        icon: Theme.icon("save")
        Repeater {
            model: bm.profiles
            Rectangle {
                required property string modelData
                width: parent.width; height: 32; radius: Theme.r(9)
                color: modelData === bm.currentProfile ? Theme.baby : (pma.containsMouse ? Theme.panelHi : Theme.alpha(Theme.panelHi, 0))
                border.color: Theme.lineSoft
                Text { x: 12; anchors.verticalCenter: parent.verticalCenter; text: modelData; color: Theme.text
                       font.family: Theme.font; font.pixelSize: Theme.fs; font.weight: modelData === bm.currentProfile ? Theme.wStrong : Theme.wBody }
                MouseArea { id: pma; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                            onClicked: bm.loadProfile(modelData) }
                Row {
                    anchors.right: parent.right; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter
                    spacing: 6
                    Tag { visible: modelData === bm.currentProfile; text: "In use"; tint: Theme.pink; textColor: Theme.roseText
                          anchors.verticalCenter: parent.verticalCenter }
                    IconButton { width: 28; height: 28; iconSize: 13; icon: Theme.icon("trash"); tip: "Delete"
                                 onClicked: bm.deleteProfile(modelData) }
                }
            }
        }
        Text { visible: bm.profiles.length === 0; text: "No profiles yet. Save your first one below."
               color: Theme.textDim; font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsSmall }
        Row {
            spacing: 8
            Rectangle {
                width: 240; height: 28; radius: Theme.r(9)
                color: Theme.panel; border.color: nameIn.activeFocus ? Theme.hot : Theme.line
                TextInput {
                    id: nameIn
                    anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 10
                    verticalAlignment: TextInput.AlignVCenter
                    color: Theme.text; font.family: Theme.font; font.weight: Theme.wBody; font.pixelSize: Theme.fs
                    clip: true; selectByMouse: true; maximumLength: 40
                    selectionColor: Theme.pink; selectedTextColor: Theme.text
                    text: bm.currentProfile
                    onAccepted: if (text.length) bm.saveProfile(text)
                    Text { visible: !nameIn.text.length; text: "Profile name"; color: Theme.textFaint
                           font: nameIn.font; anchors.verticalCenter: parent.verticalCenter }
                }
            }
            IconButton { text: "Save"; icon: Theme.icon("save"); primary: true; enabled: nameIn.text.length > 0
                         opacity: enabled ? 1 : 0.5; onClicked: bm.saveProfile(nameIn.text) }
        }
    }

    Card {
        width: page.innerWidth
        title: "Start over"; icon: Theme.icon("refresh")
        SettingRow {
            title: "Reset the mix"
            description: "Every channel, output, route and voice effect goes back to the default setup. Saved profiles are kept."
            IconButton {
                text: page.confirmReset ? "Click again to reset" : "Reset mix"
                active: page.confirmReset
                onClicked: { if (page.confirmReset) { bm.resetToDefaults(); page.confirmReset = false } else page.confirmReset = true }
                Timer { running: page.confirmReset; interval: 4000; onTriggered: page.confirmReset = false }
            }
        }
        SettingRow {
            divider: false
            title: "Restore app settings"
            description: "Sliders, notifications and performance go back to their defaults. Your mix and your look are not touched (Customize has its own Restore defaults)."
            IconButton {
                text: page.confirmPrefs ? "Click again to restore" : "Restore defaults"
                active: page.confirmPrefs
                onClicked: { if (page.confirmPrefs) { bm.resetPrefs(); page.confirmPrefs = false } else page.confirmPrefs = true }
                Timer { running: page.confirmPrefs; interval: 4000; onTriggered: page.confirmPrefs = false }
            }
        }
    }
}
