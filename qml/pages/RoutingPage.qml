// SPDX-License-Identifier: GPL-3.0-or-later
// Audio Routing: which channel goes where (matrix), and which app goes where.
import QtQuick
import "../controls"
import ".."

Page {
    id: page

    Card {
        main: true
        id: matrix
        width: page.innerWidth
        title: "Who hears what"; icon: Theme.icon("route")
        subtitle: "Rows are your channels, columns are where they can go. Light pink columns are what you hear, berry columns are the virtual mics others hear."
        readonly property real labelW: 220
        readonly property real cellW: (width - 2 * pad - labelW) / Math.max(1, bm.busCount)
        // header
        Row {
            Item { width: matrix.labelW; height: 46 }
            Repeater {
                model: bm.busCount
                Column {
                    required property int index
                    readonly property var b: { bm.revision; return bm.bus(index) }
                    width: matrix.cellW; spacing: 3
                    Tag { anchors.horizontalCenter: parent.horizontalCenter; text: b.name
                          tint: b.isA ? Theme.pink : Theme.lavender; textColor: b.isA ? Theme.roseText : Theme.lilacText }
                    Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; text: b.label
                           color: Theme.textDim; font.family: Theme.labelFont; font.pixelSize: Theme.fsTiny; font.weight: Theme.wStrong }
                }
            }
        }
        Repeater {
            model: bm.stripCount
            Rectangle {
                id: rowRect
                required property int index
                readonly property var s: { bm.revision; return bm.strip(index) }
                width: matrix.labelW + matrix.cellW * bm.busCount; height: 48; radius: Theme.r(14)
                color: index % 2 ? Theme.alpha(Theme.baby, 0) : Theme.alpha(Theme.baby, 0.35)
                Row {
                    x: 12; width: matrix.labelW - 12; height: parent.height; spacing: 10
                    Rectangle { width: 30; height: 30; radius: Theme.r(10); anchors.verticalCenter: parent.verticalCenter
                                color: Theme.alpha(rowRect.s.kind === "hardware" ? Theme.pink : Theme.lavender, 0.6)
                                Image { anchors.centerIn: parent; width: 15; height: 15; sourceSize: Qt.size(30, 30)
                                        source: rowRect.s.kind === "hardware" ? Theme.icon("mic") : Theme.icon("app") } }
                    Text { anchors.verticalCenter: parent.verticalCenter; text: rowRect.s.label; width: matrix.labelW - 64; elide: Text.ElideRight
                           color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.fs; font.weight: Theme.wStrong }
                }
                Repeater {
                    model: bm.busCount
                    Item {
                        required property int index
                        readonly property bool isA: index < bm.aCount
                        readonly property bool on: rowRect.s.route[index] === true
                        x: matrix.labelW + index * matrix.cellW; width: matrix.cellW; height: rowRect.height
                        Rectangle {
                            anchors.centerIn: parent
                            width: 28; height: 28; radius: 14
                            color: parent.on ? (parent.isA ? Theme.hot : Theme.lilac) : (cma.containsMouse ? Theme.raised : Theme.panel)
                            border.color: parent.on ? Theme.alpha(Theme.hot, 0) : (parent.isA ? Theme.alpha(Theme.hot, 0.45) : Theme.alpha(Theme.lilac, 0.45))
                            border.width: 1.5
                            Behavior on color { ColorAnimation { duration: Theme.fast } }
                            Rectangle { anchors.centerIn: parent; visible: parent.parent.on; width: 8; height: 8; radius: 4; color: Theme.onStrong }
                        }
                        MouseArea { id: cma; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                    onClicked: bm.setRoute(rowRect.index, index, !parent.on) }
                    }
                }
            }
        }
    }

    Card {
        width: page.innerWidth
        title: "Apps"; icon: Theme.icon("speaker")
        subtitle: "Move each app to the channel or virtual mic it should use"
        AppRouting { width: parent.width }
    }
}
