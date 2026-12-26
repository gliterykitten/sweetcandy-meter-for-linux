// SPDX-License-Identifier: GPL-3.0-or-later
// Customize > Themes: light or dark, every theme (SweetCandy's and yours) as a
// little window in its own colours, and everything you can do with themes:
// save, rename, duplicate, delete, import and export.
import QtQuick
import BunnyMix 1.0
import "../controls"
import "../studio"
import ".."

Page {
    id: page
    readonly property var current: {
        for (const t of Studio.themes) if (t.id === Studio.currentTheme) return t
        return null
    }
    readonly property bool mine: current !== null && !current.builtin
    property bool confirmDelete: false
    onCurrentChanged: { confirmDelete = false; nameField.text = current ? current.name : "" }
    Component.onCompleted: nameField.text = current ? current.name : ""

    Card {
        width: page.innerWidth
        title: "Light or dark"; icon: Theme.icon("drop")
        subtitle: "Switches to the last light or dark theme you applied"
        SettingRow {
            divider: false
            title: "Mode"
            description: Studio.mode === "dark" ? "Dark backgrounds with light text." : "Light backgrounds with dark text."
            Segmented {
                readonly property string testId: "studio-mode"
                model: [ { id: "light", text: "Light" }, { id: "dark", text: "Dark" } ]
                current: Studio.mode; onPicked: (id) => Studio.setMode(id)
            }
        }
    }

    Card {
        width: page.innerWidth
        main: true
        title: "Themes"; icon: Theme.icon("brush")
        subtitle: "Click one to preview it. Apply keeps it."
        Grid {
            id: g
            readonly property int n: Math.max(1, Math.min(5, Math.floor((width + 10) / 210)))
            width: parent.width; columns: n; spacing: 10
            Repeater {
                model: Studio.themes
                Rectangle {
                    id: tile
                    required property var modelData
                    readonly property var p: { Studio.themes; return Studio.themeColors(modelData.id) }
                    readonly property bool on: Studio.currentTheme === modelData.id
                    readonly property string testId: "theme-" + modelData.id
                    width: (g.width - (g.n - 1) * 10) / g.n; height: 146
                    radius: Theme.r(16)
                    color: Theme.panel
                    border.color: on ? Theme.hot : (tma.containsMouse ? Theme.line : Theme.lineSoft)
                    border.width: on ? 2 : 1
                    Behavior on border.color { ColorAnimation { duration: Theme.fast } }
                    Rectangle {   // a little window in this theme
                        id: mini
                        x: 10; y: 10; width: parent.width - 20; height: 80; radius: 9
                        clip: true
                        gradient: Gradient {
                            orientation: tile.p.bgAcross ? Gradient.Horizontal : Gradient.Vertical
                            GradientStop { position: 0; color: tile.p.bgA } GradientStop { position: 1; color: tile.p.bgB } }
                        border.color: tile.p.line
                        Image {   // the theme's picture, small
                            anchors.fill: parent; anchors.margins: 1
                            visible: status === Image.Ready
                            source: tile.p.picture || ""
                            sourceSize: Qt.size(320, 160); fillMode: Image.PreserveAspectCrop
                            asynchronous: true; cache: false
                        }
                        Rectangle {   // sidebar
                            x: 1; y: 1; width: 42; height: parent.height - 2; radius: 9
                            color: Theme.alpha(tile.p.panel, 0.7)
                            Column {
                                x: 7; y: 11; spacing: 6
                                Rectangle { width: 28; height: 7; radius: 3.5; color: tile.p.pink }
                                Rectangle { width: 24; height: 5; radius: 2.5; color: tile.p.lineSoft }
                                Rectangle { width: 26; height: 5; radius: 2.5; color: tile.p.lineSoft }
                                Rectangle { width: 20; height: 5; radius: 2.5; color: tile.p.lineSoft }
                            }
                        }
                        Rectangle {   // a card with a bar
                            x: 52; y: 9; width: parent.width - 61; height: parent.height - 18; radius: 9
                            color: tile.p.panel; border.color: tile.p.lineSoft; border.width: tile.p.frame === "line" ? 1 : 0
                            Frame { shown: tile.p.frame !== "line" && tile.p.frame !== "none"; kind: tile.p.frame; color: tile.p.frameColor; fill: tile.p.panel; thickness: 1; radius: 9 }
                            Rectangle { x: 13; y: 13; width: 50; height: 6; radius: 3; color: tile.p.text; opacity: 0.85 }
                            Rectangle { x: 13; y: 24; width: parent.width - 44; height: 4; radius: 2; color: tile.p.textDim; opacity: 0.5 }
                            Rectangle {
                                x: 13; y: parent.height - 21; width: parent.width - 26; height: 8; radius: 4; color: tile.p.trackBg
                                Rectangle { width: parent.width * 0.62; height: parent.height; radius: 4
                                            gradient: Gradient { orientation: Gradient.Horizontal
                                                GradientStop { position: 0; color: tile.p.pink } GradientStop { position: 1; color: tile.p.hot } } }
                            }
                        }
                    }
                    Column {
                        x: 12; y: mini.y + mini.height + 8; width: parent.width - 24
                        spacing: 1
                        Row {
                            spacing: 6
                            Text { text: tile.modelData.name; color: tile.on ? Theme.roseText : Theme.text
                                   width: Math.min(implicitWidth, tile.width - 50); elide: Text.ElideRight
                                   font.family: Theme.font; font.pixelSize: Theme.fs; font.weight: Theme.wStrong }
                            Image { visible: tile.on; source: Theme.icon("check"); width: 14; height: 14; sourceSize: Qt.size(28, 28)
                                    anchors.verticalCenter: parent.verticalCenter }
                        }
                        Text { text: (tile.modelData.builtin ? "SweetCandy's" : "Yours") + " · " + (tile.modelData.base === "dark" ? "dark" : "light")
                                     + (tile.on && Studio.modified ? " · edited" : "")
                               color: Theme.textDim; font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall; font.weight: Theme.wLabel }
                    }
                    MouseArea { id: tma; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                onClicked: Studio.loadTheme(tile.modelData.id) }
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: tile.modelData.name
                    Accessible.checked: tile.on
                }
            }
        }
    }

    Card {
        width: page.innerWidth
        title: page.current ? page.current.name : "Unsaved theme"
        subtitle: !page.current ? "This look isn't saved as a theme yet"
                : page.current.builtin ? (Studio.modified ? "SweetCandy's theme, with your changes. Save them as a theme of your own."
                                                          : "One of SweetCandy's themes. Copy it to make it your own.")
                : (Studio.modified ? "Your theme, with changes that aren't saved in it yet" : "Your theme")
        icon: Theme.icon("save")
        SettingRow {
            title: "Name"
            description: page.mine ? "Press Enter to rename it." : "The name for a new theme."
            TextField {
                id: nameField
                readonly property string testId: "theme-name"
                width: 240; maximumLength: 60; placeholder: "My theme"
                onAccepted: (t) => { if (page.mine && t.trim().length) Studio.renameTheme(page.current.id, t) }
            }
        }
        Flow {
            width: parent.width; spacing: 8
            IconButton {
                readonly property string testId: "theme-save-new"
                text: "Save as new theme"; icon: Theme.icon("plus"); primary: !page.mine
                onClicked: {
                    const n = nameField.text.trim().length && (!page.current || nameField.text.trim() !== page.current.name)
                              ? nameField.text : (page.current ? page.current.name : "My theme")
                    const id = Studio.saveTheme(n)
                    bm.say(id.length ? "Saved “" + Studio.currentName + "”." : "SweetCandy couldn't save the theme.")
                }
            }
            IconButton {
                readonly property string testId: "theme-save"
                visible: page.mine && Studio.modified
                text: "Save changes"; icon: Theme.icon("save"); primary: true
                onClicked: bm.say(Studio.saveToCurrent() ? "Saved." : "SweetCandy couldn't save the theme.")
            }
            IconButton {
                readonly property string testId: "theme-rename"
                visible: page.mine
                text: "Rename"; icon: Theme.icon("pencil")
                onClicked: { if (nameField.text.trim().length && nameField.text !== page.current.name) Studio.renameTheme(page.current.id, nameField.text)
                             else nameField.focusInput() }
            }
            IconButton {
                readonly property string testId: "theme-duplicate"
                visible: page.current !== null
                text: "Duplicate"; icon: Theme.icon("copy")
                onClicked: { const id = Studio.duplicateTheme(page.current.id); if (id.length) Studio.loadTheme(id) }
            }
            IconButton {
                readonly property string testId: "theme-delete"
                visible: page.mine
                text: page.confirmDelete ? "Delete “" + page.current.name + "”?" : "Delete"; icon: Theme.icon("trash")
                active: page.confirmDelete
                onClicked: {
                    if (!page.confirmDelete) { page.confirmDelete = true; return }
                    const name = page.current.name
                    if (Studio.deleteTheme(page.current.id)) bm.say("Deleted “" + name + "”. The look stays until you pick another theme.")
                    page.confirmDelete = false
                }
            }
            IconButton {
                readonly property string testId: "theme-restore-original"
                text: "Original SweetCandy theme"; icon: Theme.icon("candy-line")
                tip: "Preview Candy Pink; Apply keeps it"
                onClicked: Studio.loadTheme("candy-pink")
            }
        }
    }

    Card {
        width: page.innerWidth
        title: "Share themes"; icon: Theme.icon("download")
        subtitle: "A theme is one small file. A background picture goes inside it."
        SettingRow {
            title: "Export"
            description: "Saves the look on screen as a theme file."
            FilePick {
                purpose: "export"; save: true; testId: "theme-export"
                text: "Export…"; icon: Theme.icon("upload")
                suggestedName: (page.current ? page.current.name : "My theme") + ".json"
                onPicked: (path) => bm.say(Studio.exportTheme("", path).message)
            }
        }
        SettingRow {
            divider: false
            title: "Import"
            description: "Adds a theme file to your themes and previews it."
            FilePick {
                purpose: "import"; testId: "theme-import"
                text: "Import…"; icon: Theme.icon("download")
                onPicked: (path) => {
                    const r = Studio.importTheme(path)
                    if (r.ok) Studio.loadTheme(r.id)
                    bm.say(r.message)
                }
            }
        }
    }
}
