// SPDX-License-Identifier: GPL-3.0-or-later
// A page of Customize: its cards, with the preview beside them when there is
// room and below them when there isn't.
import QtQuick
import "../controls"
import ".."

Page {
    id: s
    default property alias cards: main.data
    readonly property bool wide: innerWidth >= 1000
    readonly property real cardWidth: main.width
    Grid {
        width: s.innerWidth; columns: s.wide ? 2 : 1; spacing: Theme.gap
        Column { id: main; width: s.wide ? s.innerWidth - 380 - Theme.gap : s.innerWidth; spacing: Theme.gap }
        Preview { width: s.wide ? 380 : s.innerWidth }
    }
}
