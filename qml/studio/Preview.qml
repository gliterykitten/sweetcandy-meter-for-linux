// SPDX-License-Identifier: GPL-3.0-or-later
// A live sample of the look, made of SweetCandy's real controls, so it shows
// exactly what every page will look like. Nothing here moves on its own.
import QtQuick
import BunnyMix 1.0
import "../controls"
import ".."

Card {
    id: pv
    title: "Preview"; subtitle: Studio.dirty ? "This is how SweetCandy looks with your changes" : "This is how SweetCandy looks now"
    icon: Theme.icon("sparkle")
    property real demo: 0.62
    property bool on: true
    property string seg: "b"
    Text { width: parent.width; text: "Hello, this is your studio"; elide: Text.ElideRight
           color: Theme.plum; font.family: Theme.display; font.pixelSize: Theme.fsPage; font.weight: Theme.wHeading }
    Text { width: parent.width; wrapMode: Text.WordWrap
           text: "Body text reads like this. Your voice goes through the chain, and every app hears it clean."
           color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.fs; font.weight: Theme.wBody }
    Text { width: parent.width; wrapMode: Text.WordWrap
           text: "Labels and descriptions look like this."
           color: Theme.textDim; font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall; font.weight: Theme.wLabel }
    Flow {
        width: parent.width; spacing: 8
        IconButton { text: "Apply"; primary: true; icon: Theme.icon("check") }
        IconButton { text: "Button"; icon: Theme.icon("sparkle") }
        IconButton { text: "Selected"; active: true }
        Pill { text: "A1"; checked: true }
        Pill { text: "B2" }
        Tag { text: "Tag" }
        Switch { checked: pv.on; onToggled: (v) => pv.on = v }
        Segmented { model: [ { id: "a", text: "One" }, { id: "b", text: "Two" }, { id: "c", text: "Three" } ]
                    current: pv.seg; onPicked: (id) => pv.seg = id }
    }
    HSlider { width: parent.width; value: pv.demo; valueText: Math.round(pv.demo * 100) + " %"; name: "Preview slider"
              onMoved: (v) => pv.demo = v }
    Row {
        width: parent.width; spacing: 10
        Text { id: ml; text: "Level"; anchors.verticalCenter: parent.verticalCenter; color: Theme.textSoft
               font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall; font.weight: Theme.wLabel }
        HMeter { width: parent.width - ml.width - 10; height: 8; anchors.verticalCenter: parent.verticalCenter; value: 0.72; peak: 0.86 }
    }
    SettingRow {
        divider: false; enabledRow: false
        title: "A setting that's turned off"
        description: "Unavailable things are drawn faded."
        Switch { checked: false }
    }
}
