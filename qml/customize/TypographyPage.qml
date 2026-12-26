// SPDX-License-Identifier: GPL-3.0-or-later
// Customize > Typography: a font, size and weight for each kind of text
// (body, headings, buttons, labels), fonts of your own, and a live sample.
import QtQuick
import BunnyMix 1.0
import "../controls"
import "../studio"
import ".."

Page {
    id: page
    readonly property var weights: ({ "300": "Light", "400": "Regular", "500": "Medium", "600": "Semibold", "700": "Bold", "800": "Heavy" })
    readonly property bool wide: innerWidth >= 1000

    Row {
        width: page.innerWidth
        spacing: Theme.gap
        Column {
            id: mainCol
            width: page.wide ? page.innerWidth - pv.width - Theme.gap : page.innerWidth
            spacing: Theme.gap

            Card {
                main: true
                width: mainCol.width
                title: "Body text"; subtitle: "Most of what you read in SweetCandy"; icon: Theme.icon("type")
                SettingRow { title: "Font"; FontField { key: "bodyFamily" } }
                TokenSlider { key: "bodySize"; title: "Size"; unit: " px"; description: "Headings grow with it." }
                TokenChoice { key: "bodyWeight"; title: "Weight"; labels: page.weights; divider: false
                              description: "Row titles and values are drawn a step heavier." }
            }
            Card {
                width: mainCol.width
                title: "Headings"; subtitle: "Page, section and card titles"; icon: Theme.icon("type")
                SettingRow { title: "Font"; FontField { key: "headingFamily" } }
                TokenChoice { key: "headingWeight"; title: "Weight"; labels: page.weights }
                TokenSlider { key: "headingScale"; title: "Size"; unit: " %"; divider: false
                              description: "How much bigger than body text." }
            }
            Card {
                width: mainCol.width
                title: "Buttons and controls"; subtitle: "Buttons, pills and choices like this one"; icon: Theme.icon("sliders")
                SettingRow { title: "Font"; FontField { key: "buttonFamily" } }
                TokenSlider { key: "buttonSize"; title: "Size"; unit: " px" }
                TokenChoice { key: "buttonWeight"; title: "Weight"; labels: page.weights; divider: false }
            }
            Card {
                width: mainCol.width
                title: "Labels and descriptions"; subtitle: "Secondary text, captions and small labels"; icon: Theme.icon("info")
                SettingRow { title: "Font"; FontField { key: "labelFamily" } }
                TokenSlider { key: "labelSize"; title: "Size"; unit: " px" }
                TokenChoice { key: "labelWeight"; title: "Weight"; labels: page.weights; divider: false }
            }
            Card {
                width: mainCol.width
                title: "Your fonts"; icon: Theme.icon("plus")
                subtitle: "Fonts installed on your computer are already in the lists. Add a .ttf or .otf file to use it only in SweetCandy."
                SettingRow {
                    divider: Studio.importedFonts.length > 0
                    title: "Add a font"
                    description: "SweetCandy keeps its own copy, so the file can move afterwards."
                    FilePick {
                        purpose: "font"; testId: "font-add"
                        text: "Add font…"; icon: Theme.icon("plus")
                        onPicked: (path) => bm.say(Studio.importFont(path).message)
                    }
                }
                Repeater {
                    model: Studio.importedFonts
                    SettingRow {
                        required property var modelData
                        required property int index
                        divider: index < Studio.importedFonts.length - 1
                        title: modelData.families.join(", ")
                        description: modelData.file
                        IconButton { text: "Remove"; icon: Theme.icon("trash")
                                     onClicked: Studio.removeFont(modelData.file) }
                    }
                }
            }
        }
        Column {
            visible: page.wide
            width: pv.width
            spacing: Theme.gap
            Preview { id: pv; width: 380 }
            Card {
                width: pv.width
                title: "Sample"; icon: Theme.icon("type")
                Repeater {
                    model: [ { f: Theme.display, s: Theme.fsHero, w: Theme.wHeading, c: Theme.plum, t: "Heading" },
                             { f: Theme.font, s: Theme.fs, w: Theme.wBody, c: Theme.text, t: "The quick brown fox jumps over the lazy dog." },
                             { f: Theme.buttonFont, s: Theme.fsButton, w: Theme.wButton, c: Theme.text, t: "BUTTON · Button · 0123456789" },
                             { f: Theme.labelFont, s: Theme.fsSmall, w: Theme.wLabel, c: Theme.textDim, t: "A label or description, smaller and quieter." } ]
                    Text { required property var modelData; width: parent.width; wrapMode: Text.WordWrap
                           text: modelData.t; color: modelData.c
                           font.family: modelData.f; font.pixelSize: modelData.s; font.weight: modelData.w }
                }
            }
        }
    }
    Preview { visible: !page.wide; width: page.innerWidth }
}
