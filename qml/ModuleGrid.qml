// SPDX-License-Identifier: GPL-3.0-or-later
// Cards for a set of voice-chain modules of the selected channel.
import QtQuick
import "."
import "controls"

Grid {
    id: g
    property var ids: []
    property int minWidth: 360
    property int cardHeight: 290
    readonly property int n: Math.max(1, Math.min(ids.length, Math.floor((width + Theme.gap) / (minWidth + 2 * Theme.framePad(false) + Theme.gap))))
    readonly property var order: { bm.revision; return bm.chainOrder(bm.selectedStrip) }
    columns: n
    spacing: Theme.gap
    Repeater {
        model: g.ids
        ModuleCard {
            required property string modelData
            strip: bm.selectedStrip
            moduleId: modelData
            position: g.order.indexOf(modelData)
            count: g.order.length
            width: (g.width - (g.n - 1) * Theme.gap) / g.n
            height: g.cardHeight + 2 * Theme.framePad(false)
        }
    }
}
