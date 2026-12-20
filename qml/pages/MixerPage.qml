// SPDX-License-Identifier: GPL-3.0-or-later
// Audio Mixer: every channel as a horizontal card, grouped by what it is.
import QtQuick
import "../controls"
import ".."

Page {
    id: mixer
    readonly property int n: columns(400)

    component Section: Text {
        color: Theme.textDim; font.family: Theme.labelFont; font.pixelSize: Theme.fsTiny
        font.weight: Theme.wStrong
        topPadding: 4
    }

    Section { text: "Microphones and hardware inputs" }
    Grid {
        columns: mixer.n; spacing: Theme.gap; width: mixer.innerWidth
        Repeater { model: bm.hwCount; ChannelCard { required property int index; si: index; width: mixer.colWidth(mixer.n) } }
    }
    Section { text: "App channels · apps play into these SweetCandy devices" }
    Grid {
        columns: mixer.n; spacing: Theme.gap; width: mixer.innerWidth
        Repeater { model: bm.virtualCount; ChannelCard { required property int index; si: bm.hwCount + index; width: mixer.colWidth(mixer.n) } }
    }
    Section { text: "What you hear · outputs" }
    Grid {
        columns: mixer.n; spacing: Theme.gap; width: mixer.innerWidth
        Repeater { model: bm.aCount; OutputCard { required property int index; bi: index; width: mixer.colWidth(mixer.n) } }
    }
    Section { text: "What others hear · virtual microphones" }
    Grid {
        columns: mixer.n; spacing: Theme.gap; width: mixer.innerWidth
        Repeater { model: bm.bCount; OutputCard { required property int index; bi: bm.aCount + index; width: mixer.colWidth(mixer.n) } }
    }
}
