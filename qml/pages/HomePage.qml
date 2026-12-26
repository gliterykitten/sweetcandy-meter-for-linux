// SPDX-License-Identifier: GPL-3.0-or-later
// Home: a friendly overview with shortcuts. Everything shown is live state.
import QtQuick
import "../controls"
import ".."

Page {
    id: home
    readonly property int micStrip: bm.micStrip
    readonly property var mic: { bm.revision; return bm.strip(micStrip) }
    readonly property QtObject micMeter: bm.meterPoint(false, home.micStrip, 2)
    readonly property string greeting: {
        const h = new Date().getHours()
        return h < 5 ? "Good night" : h < 12 ? "Good morning" : h < 18 ? "Good afternoon" : "Good evening"
    }

    // ---- hero
    Rectangle {
        width: home.innerWidth; height: 150
        radius: Theme.clean(Theme.radius + 4)
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: Theme.baby }
            GradientStop { position: 0.55; color: Theme.panel }
            GradientStop { position: 1; color: Theme.alpha(Theme.lavender, 0.55) }
        }
        border.color: Theme.frameLine(true); border.width: Theme.frameBorder(true)
        SoftShadow { radius: Theme.clean(Theme.radius + 4); strength: 0.9; lift: 2 }
        Frame { main: true; radius: Theme.clean(Theme.radius + 4) }
        Column {
            x: 24; anchors.verticalCenter: parent.verticalCenter
            width: parent.width - (art.visible ? art.width : 0) - 60
            spacing: 6
            Text { text: home.greeting + "!"; color: Theme.plum; font.family: Theme.display; font.pixelSize: Theme.fsHero; font.weight: Theme.wHeading }
            Text {
                width: parent.width; wrapMode: Text.WordWrap
                text: bm.engineState === "running" ? "Your studio is ready. Talk and watch the bar below: it listens to your microphone live."
                      : bm.engineState === "busy" ? "The background SweetCandy service owns your devices right now."
                      : "Getting your studio ready…"
                color: Theme.textSoft; font.family: Theme.font; font.weight: Theme.wBody; font.pixelSize: Theme.fs
            }
            Row {
                spacing: 6
                topPadding: 2
                Tag { visible: bm.engineState === "running"; tint: Theme.pink; textColor: Theme.roseText
                      text: (bm.sampleRate / 1000).toFixed(bm.sampleRate % 1000 ? 1 : 0) + " kHz · buffer " + bm.quantum }
                Tag { visible: bm.engineState === "running"; text: "Latency " + bm.latencyMs.toFixed(1) + " ms" }
                Tag { visible: bm.engineState === "running"; tint: Theme.baby; textColor: Theme.textSoft
                      text: bm.playbackApps.length + (bm.playbackApps.length === 1 ? " app playing" : " apps playing") }
            }
            Row {
                spacing: 8
                topPadding: 4
                IconButton { primary: true; icon: Theme.icon("mic"); text: "Tune my microphone"; onClicked: home.navigate("mic") }
                IconButton { icon: Theme.icon("route"); text: "Route my apps"; onClicked: home.navigate("routing") }
            }
        }
        Image {   // sweets drawn in ink (Customize > Effects > Decorations)
            id: art
            visible: Theme.decorations && home.innerWidth > 900
            source: visible ? "qrc:/assets/deco/treats.svg" : ""
            width: 210; height: 126; sourceSize: Qt.size(420, 252)
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            anchors.right: parent.right; anchors.rightMargin: 18; anchors.top: parent.top; anchors.topMargin: 10
        }
    }

    // ---- three summary cards
    Grid {
        id: grid
        readonly property int n: Math.min(3, home.columns(320))
        columns: n
        spacing: Theme.gap
        width: home.innerWidth

        Card {
            width: home.colWidth(grid.n)
            title: "Your microphone"; subtitle: home.mic.label || ""
            icon: Theme.icon("mic")
            Text {
                width: parent.width; elide: Text.ElideRight
                text: { const t = home.mic.target || ""; const l = bm.inputDevices
                        for (let i = 0; i < l.length; ++i) if (l[i].name === t) return l[i].label
                        return t.length ? t + " (not connected)" : "No microphone chosen" }
                color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.fs; font.weight: Theme.wStrong
            }
            HMeter { width: parent.width; height: 8; value: home.micMeter ? home.micMeter.value : 0
                     peak: home.micMeter ? home.micMeter.peak : 0 }
            Text { text: (home.mic.activeModules || 0) + " voice effects on" + (home.mic.denoiseOn ? " · AI Denoise on" : "")
                   color: Theme.textDim; font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsSmall }
            Flow {
                width: parent.width; spacing: 6
                Repeater {
                    model: [ { id: "natural", t: "Natural" }, { id: "broadcast", t: "Broadcast" }, { id: "noisy", t: "Noisy room" } ]
                    Pill { required property var modelData; text: modelData.t; checkable: false
                           tip: "Apply the " + modelData.t + " voice preset"
                           onClicked: bm.applyVoicePreset(home.micStrip, modelData.id) }
                }
            }
        }

        Card {
            width: home.colWidth(grid.n)
            title: "Your virtual mics"; subtitle: "Pick these as the microphone in Discord or OBS"
            decor: Theme.decorations ? "qrc:/assets/deco/lollipop.svg" : ""
            icon: Theme.icon("route"); accent: Theme.lavender
            Repeater {
                model: bm.bCount
                Item {
                    required property int index
                    readonly property int bi: bm.aCount + index
                    readonly property var b: { bm.revision; return bm.bus(bi) }
                    width: parent.width; height: 36
                    Tag { id: nm; text: b.name; anchors.verticalCenter: parent.verticalCenter; width: 36 }
                    Text { anchors.left: nm.right; anchors.leftMargin: 10; anchors.verticalCenter: parent.verticalCenter
                           anchors.verticalCenterOffset: -7
                           text: "SweetCandy " + b.label; color: Theme.text
                           font.family: Theme.font; font.pixelSize: Theme.fs; font.weight: Theme.wStrong }
                    HMeter { anchors.left: nm.right; anchors.leftMargin: 10; anchors.right: parent.right
                             anchors.verticalCenter: parent.verticalCenter; anchors.verticalCenterOffset: 10; height: 4
                             readonly property QtObject mp: bm.meterPoint(true, bi, 0); value: mp ? mp.value : 0 }
                }
            }
        }

        Card {
            width: home.colWidth(grid.n)
            title: "Apps playing"; subtitle: "Send each one to its own channel"
            icon: Theme.icon("speaker")
            Repeater {
                model: bm.playbackApps.slice(0, 4)
                Item {
                    required property var modelData
                    width: parent.width; height: 34
                    Rectangle { id: ini; width: 28; height: 28; radius: Theme.r(9); color: Theme.baby; anchors.verticalCenter: parent.verticalCenter
                                Text { anchors.centerIn: parent; text: (modelData.name || "?").charAt(0).toUpperCase(); color: Theme.roseText
                                       font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall; font.weight: Theme.wHeading } }
                    Column {
                        anchors.left: ini.right; anchors.leftMargin: 10; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                        Text { width: parent.width; elide: Text.ElideRight; text: modelData.name; color: Theme.text
                               font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall + 1; font.weight: Theme.wStrong }
                        Text { width: parent.width; elide: Text.ElideRight; text: "→ " + (modelData.currentLabel || "not connected")
                               color: Theme.textDim; font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsTiny }
                    }
                }
            }
            Row {
                visible: bm.playbackApps.length === 0
                spacing: 12
                Image { visible: Theme.decorations; source: visible ? "qrc:/assets/deco/candies.svg" : ""
                        width: 34; height: 34; sourceSize: Qt.size(68, 68); rotation: -8; anchors.verticalCenter: parent.verticalCenter }
                Text { width: 220; wrapMode: Text.WordWrap; anchors.verticalCenter: parent.verticalCenter
                       text: "Nothing is playing yet. Start some music and it hops in here."
                       color: Theme.textDim; font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsSmall }
            }
            IconButton { text: "Open Audio Routing"; icon: Theme.icon("route"); onClicked: home.navigate("routing") }
        }
    }

    // ---- quick volumes
    Card {
        width: home.innerWidth
        title: "Quick volumes"; subtitle: "Every channel at a glance. The Audio Mixer has all the details."
        icon: Theme.icon("sliders")
        headerRight: IconButton { text: "Open mixer"; onClicked: home.navigate("mixer") }
        Grid {
            id: qv
            readonly property int n: Math.max(1, Math.floor(width / 380))
            width: parent.width
            columns: n
            columnSpacing: 28; rowSpacing: 12
            Repeater {
                model: bm.stripCount
                Item {
                    required property int index
                    readonly property var s: { bm.revision; return bm.strip(index) }
                    width: (qv.width - (qv.n - 1) * 28) / qv.n; height: 32
                    Text { id: lb; width: 92; elide: Text.ElideRight; text: s.label; anchors.verticalCenter: parent.verticalCenter
                           color: Theme.text; font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall + 1; font.weight: Theme.wStrong }
                    HSlider { anchors.left: lb.right; anchors.leftMargin: 8; anchors.right: mute.left; anchors.rightMargin: 10
                              anchors.verticalCenter: parent.verticalCenter
                              name: s.label + " volume (home)"
                              value: s.fader; dimmed: s.mute
                              valueText: Theme.gain(s.gainDb); readoutWidth: 58
                              onMoved: (v) => bm.setStrip(index, "fader", v) }
                    Pill { id: mute; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                           text: "Mute"; checked: s.mute; accent: Theme.rose; textOn: Theme.onStrong
                           onClicked: bm.setStrip(index, "mute", !s.mute) }
                }
            }
        }
    }
}
