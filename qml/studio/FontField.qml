// SPDX-License-Identifier: GPL-3.0-or-later
// Picks the font family for one role: every installed font plus the ones
// you added, each shown in its own letters, with a search box. Roles other
// than body text can follow the body font.
import QtQuick
import QtQuick.Templates as T
import BunnyMix 1.0
import "../controls"
import ".."

Rectangle {
    id: ff
    property string key
    readonly property var spec: Studio.spec(key)
    readonly property string raw: Studio.look[key] || ""
    readonly property bool linked: spec.link.length > 0
    readonly property bool follows: linked && raw === ""
    readonly property bool missing: raw.length > 0 && !Studio.hasFamily(raw)
    readonly property string effective: { Studio.look; Studio.fontFamilies; return Studio.value(key) }
    readonly property string testId: "font-" + key
    implicitWidth: 240; implicitHeight: Theme.ctl(30)
    radius: Theme.r(9)
    color: ma.containsMouse || pop.visible ? Theme.panelHi : Theme.buttonBg
    border.color: pop.visible ? Theme.focus : (ma.containsMouse ? Theme.alpha(Theme.hot, 0.5) : Theme.line)
    border.width: Math.max(1, Theme.border)

    Text {
        anchors.left: parent.left; anchors.leftMargin: 10; anchors.right: chev.left; anchors.rightMargin: 6
        anchors.verticalCenter: parent.verticalCenter
        elide: Text.ElideRight
        text: ff.follows ? "Same as body text · " + ff.effective : (ff.missing ? ff.raw + " (not installed)" : ff.raw)
        color: ff.missing ? Theme.rose : Theme.text
        font.family: Studio.isSymbolFont(ff.effective) ? Theme.font : ff.effective
        font.pixelSize: Theme.fs; font.weight: Theme.wBody
    }
    Image { id: chev; source: Theme.icon("chevron"); width: 12; height: 12; sourceSize: Qt.size(24, 24)
            anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter
            rotation: pop.visible ? 180 : 0 }
    MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                onClicked: pop.visible ? pop.close() : pop.open() }
    Accessible.role: Accessible.ComboBox
    Accessible.name: "Font: " + effective

    T.Popup {
        id: pop
        y: ff.height + 4
        width: Math.max(ff.width, 300); height: 360; padding: 8
        modal: false; focus: true
        margins: 8   // stays inside the window
        closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutside
        onAboutToShow: { search.text = ""; search.focusInput() }
        background: Rectangle {
            radius: Theme.r(14); color: Theme.panel; border.color: Theme.line
            SoftShadow { radius: parent.radius; lift: 6; strength: 2.2 }
        }
        // the first rows: "same as body" (for other roles) and SweetCandy's own font
        readonly property var model: {
            const q = search.text.trim().toLowerCase()
            const out = []
            if (ff.linked && !q.length) out.push({ name: "", label: "Same as body text" })
            if (!q.length) out.push({ name: "Rubik", label: "Rubik · SweetCandy's font" })
            for (const f of Studio.fontFamilies)
                if (!q.length || f.toLowerCase().indexOf(q) >= 0) out.push({ name: f, label: f })
            return out
        }
        contentItem: Column {
            spacing: 6
            TextField { id: search; width: parent.width; placeholder: "Search fonts"
                        onAccepted: if (list.count) { Studio.setNow(ff.key, pop.model[0].name); pop.close() } }
            ListView {
                id: list
                width: parent.width; height: parent.height - search.height - 6
                clip: true; boundsBehavior: Flickable.StopAtBounds
                model: pop.model
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool on: modelData.name === ff.raw
                    width: ListView.view.width; height: 30; radius: Theme.r(8)
                    color: hov.containsMouse ? Theme.raised : (on ? Theme.baby : Theme.alpha(Theme.baby, 0))
                    Text {
                        x: 10; width: parent.width - 20; anchors.verticalCenter: parent.verticalCenter
                        text: modelData.label; elide: Text.ElideRight; color: Theme.text
                        font.family: modelData.name.length && !Studio.isSymbolFont(modelData.name) ? modelData.name : Theme.font
                        font.pixelSize: Theme.fs; font.weight: on ? Theme.wStrong : Theme.wBody
                    }
                    MouseArea { id: hov; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                onClicked: { Studio.setNow(ff.key, modelData.name); pop.close() } }
                }
                Text {
                    visible: list.count === 0; anchors.centerIn: parent
                    text: "No font matches"; color: Theme.textDim
                    font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall; font.weight: Theme.wLabel
                }
            }
        }
    }
}
