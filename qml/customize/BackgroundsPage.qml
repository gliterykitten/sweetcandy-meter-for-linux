// SPDX-License-Identifier: GPL-3.0-or-later
// Customize > Backgrounds: the theme's own colours, one colour, a gradient,
// a pattern, or a picture of yours with its fit, position, opacity, blur and a
// readability layer.
import QtQuick
import BunnyMix 1.0
import "../controls"
import "../studio"
import ".."

StudioPage {
    id: page
    readonly property string mode: Studio.look.bgMode
    property var pictures: []
    function findPictures() { pictures = Studio.findPictures(24) }
    function usePicture(path) {
        const res = Studio.setBackgroundImage(path)
        if (!res.ok) bm.say(res.message)
    }
    onModeChanged: if (mode === "image" && !pictures.length) findPictures()
    Component.onCompleted: if (mode === "image") findPictures()

    // drop a picture from the file manager anywhere on this page
    DropArea {
        id: drop
        parent: page
        anchors.fill: parent
        keys: ["text/uri-list"]
        onEntered: (d) => d.accepted = d.hasUrls
        onDropped: (d) => {
            for (const u of d.urls) {
                const s = u.toString()
                if (s.startsWith("file://")) { page.usePicture(decodeURIComponent(s.substring(7))); return }
            }
            bm.say("Drop a picture from this computer.")
        }
        Rectangle {
            anchors.fill: parent; anchors.margins: 4
            visible: drop.containsDrag
            radius: Theme.r(16); color: Theme.alpha(Theme.pink, 0.55)
            border.color: Theme.hot; border.width: 2
            Text { anchors.centerIn: parent; text: "Drop the picture to use it as your background"
                   color: Theme.text; font.family: Theme.display; font.pixelSize: Theme.fsTitle; font.weight: Theme.wHeading }
        }
    }

    Card {
        main: true
        width: page.cardWidth
        title: "Background"; icon: Theme.icon("image")
        subtitle: "What's behind the sidebar and the cards"
        TokenChoice {
            key: "bgMode"; title: "Show"
            divider: page.mode !== "theme"
            description: page.mode === "theme" ? "The window gradient from the theme's colours."
                       : page.mode === "solid" ? "One flat colour."
                       : page.mode === "gradient" ? "Two colours of your choice."
                       : page.mode === "pattern" ? "A sweet pattern over two colours."
                       : "A picture from your computer."
            labels: ({ theme: "Theme colours", solid: "One colour", gradient: "Gradient", pattern: "Pattern", image: "Picture" })
        }
        Grid {
            visible: page.mode === "solid" || page.mode === "gradient" || page.mode === "pattern"
            width: parent.width; columns: width > 500 ? 2 : 1; spacing: 8
            ColorField { visible: page.mode !== "solid"; key: "bgColor2"; label: "From"
                         width: parent.columns === 2 ? (parent.width - 8) / 2 : parent.width }
            ColorField { key: "bgColor"; label: page.mode === "solid" ? "Colour" : "To"
                         width: parent.columns === 2 ? (parent.width - 8) / 2 : parent.width }
        }
        TokenChoice {
            visible: page.mode === "gradient" || page.mode === "pattern"; divider: page.mode === "pattern"
            key: "bgDirection"; title: "Direction"
            labels: ({ vertical: "Down", horizontal: "Across", diagonal: "Corner to corner" })
        }
        TokenChoice {
            visible: page.mode === "pattern"
            key: "pattern"; title: "Pattern"
            labels: ({ hearts: "Hearts", dots: "Dots", gingham: "Gingham", stripes: "Stripes", candies: "Candies" })
        }
        TokenSlider { visible: page.mode === "pattern"; key: "patternStrength"; title: "Strength"; unit: " %"; divider: false }
        SettingRow {
            visible: page.mode === "image"
            title: "Picture"
            description: Studio.look.bgImage.length === 0 ? "Pick one below, drop one here, or choose a file. PNG, JPEG, WebP, BMP or GIF."
                       : Studio.backgroundBusy ? "Preparing the picture…"
                       : Studio.backgroundSource.toString().length ? "SweetCandy keeps its own copy, so the file can move afterwards."
                       : "The picture can't be read. Choose another one."
            Row {
                spacing: 10
                Rectangle {   // the picture in use
                    visible: current.status === Image.Ready
                    width: 72; height: 44; radius: Theme.r(8); clip: true
                    color: Theme.well; border.color: Theme.line
                    anchors.verticalCenter: parent.verticalCenter
                    Image { id: current; anchors.fill: parent; anchors.margins: 1
                            source: page.mode === "image" ? Studio.backgroundSource : ""
                            sourceSize: Qt.size(144, 88); fillMode: Image.PreserveAspectCrop
                            asynchronous: true; cache: false }
                }
                FilePick {
                    purpose: "background"; testId: "bg-choose"
                    anchors.verticalCenter: parent.verticalCenter
                    text: Studio.look.bgImage.length ? "Choose another…" : "Choose picture…"; icon: Theme.icon("image")
                    onPicked: (path) => page.usePicture(path)
                }
            }
        }
        Item {   // pictures already on this computer: one click each
            visible: page.mode === "image"
            width: parent.width
            height: picHead.height + 8 + (page.pictures.length ? picFlow.height : noPics.height) + 6
            Item {
                id: picHead
                width: parent.width; height: 26
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    Text { text: "Your pictures"; color: Theme.text
                           font.family: Theme.font; font.pixelSize: Theme.fs; font.weight: Theme.wMedium }
                    Text { text: "From Pictures, Downloads and Desktop, newest first"; color: Theme.textDim
                           font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall; font.weight: Theme.wLabel }
                }
                IconButton { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                             icon: Theme.icon("refresh"); text: "Look again"; onClicked: page.findPictures() }
            }
            Text {
                id: noPics
                visible: !page.pictures.length
                y: picHead.height + 8; width: parent.width; wrapMode: Text.WordWrap
                text: "No pictures found there. Choose a file, or drop a picture on this page."
                color: Theme.textDim; font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall; font.weight: Theme.wLabel
            }
            Flow {
                id: picFlow
                y: picHead.height + 8; width: parent.width; spacing: 8
                Repeater {
                    model: page.pictures
                    Rectangle {
                        id: tile
                        required property string modelData
                        required property int index
                        readonly property string testId: "bg-pic-" + index
                        width: 128; height: 80; radius: Theme.r(10); clip: true
                        color: Theme.well
                        border.color: tma.containsMouse ? Theme.hot : Theme.line
                        border.width: tma.containsMouse ? 2 : 1
                        Image {
                            anchors.fill: parent; anchors.margins: 2
                            source: "file://" + encodeURI(tile.modelData).replace(/#/g, "%23").replace(/\?/g, "%3F")
                            sourceSize: Qt.size(256, 160); fillMode: Image.PreserveAspectCrop
                            asynchronous: true; cache: false
                        }
                        MouseArea { id: tma; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                    onClicked: page.usePicture(tile.modelData) }
                        ToolTipLite { text: tile.modelData.split("/").pop(); shown: tma.containsMouse }
                    }
                }
            }
        }
        TokenChoice {
            visible: page.mode === "image"
            key: "bgFill"; title: "Fit"
            labels: ({ cover: "Fill", fit: "Fit", stretch: "Stretch", tile: "Tile", center: "Centre" })
            description: ({ cover: "Covers the window; the edges may be cut off.", fit: "The whole picture, with space around it.",
                            stretch: "Covers the window exactly; the picture may look squashed.", tile: "Repeats the picture.",
                            center: "Actual size, in the middle." })[Studio.look.bgFill]
        }
        TokenChoice {
            visible: page.mode === "image" && Studio.look.bgFill !== "stretch"
            key: "bgAlign"; title: "Position"
            labels: ({ center: "Centre", top: "Top", bottom: "Bottom", left: "Left", right: "Right" })
        }
        TokenSlider {
            visible: page.mode === "image"
            key: "bgOpacity"; title: "Opacity"; unit: " %"
            description: "Lower lets the theme's colours show through."
        }
        TokenSlider {
            visible: page.mode === "image"
            key: "bgBlur"; title: "Blur"; unit: " px"
            description: "Softens the picture. It is blurred once, not on every frame."
        }
        TokenSlider {
            visible: page.mode === "image"; divider: false
            key: "bgScrim"; title: "Readability layer"; unit: " %"
            description: "A veil of the background colour over the picture, so text stays easy to read."
        }
    }

    Card {
        width: page.cardWidth
        visible: Studio.issues.length > 0
        title: "Readability"; icon: Theme.icon("info"); accent: Theme.rose
        subtitle: "Raise the readability layer or the card opacity (Effects) if text is hard to read"
        Repeater {
            model: Studio.issues
            Text { required property string modelData; width: parent.width; wrapMode: Text.WordWrap
                   text: "• " + modelData; color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.fs; font.weight: Theme.wBody }
        }
    }
}
