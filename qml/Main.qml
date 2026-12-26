// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy's one window. The sidebar on the left is a tree of four groups
// (General, Audio, Mixer, Application); each group is an expandable list of
// its pages, and the selected page is shown on the right. SweetCandy opens on
// General > Welcome (General > Open on can change that). Only the page on
// screen exists (Loader): hidden pages cost no memory or updates. The live
// microphone bar runs along the bottom on the pages about sound.
import QtQml
import QtQuick
import QtQuick.Window
import BunnyMix 1.0
import "."
import "controls"
import "studio"

Window {
    id: win
    title: "SweetCandy"
    // Logical pixels: with Interface size above 100 % the window is bigger on
    // screen, so it is capped to the screen's free area.
    readonly property int freeW: Screen.desktopAvailableWidth > 400 ? Screen.desktopAvailableWidth - 40 : 1280
    readonly property int freeH: Screen.desktopAvailableHeight > 300 ? Screen.desktopAvailableHeight - 40 : 820
    width: startSize.width > 0 ? startSize.width : Math.min(1280, freeW)
    height: startSize.height > 0 ? startSize.height : Math.min(820, freeH)
    minimumWidth: Math.min(900, freeW); minimumHeight: Math.min(600, freeH)
    visible: !startHidden            // "Start with System" starts in the tray
    color: "transparent"          // a compositor (e.g. Hyprland) can blur behind us

    // ---- app settings (stored with the session, see prefSpecs() in controller.cpp)
    // (the look itself, colours, fonts and all, comes from Studio: see Theme.qml)
    Binding { target: Theme; property: "sliderBubble"; value: bm.prefs.sliderBubble }
    Binding { target: Theme; property: "wheelStep"; value: bm.prefs.wheelStep === "fine" ? 0.005 : (bm.prefs.wheelStep === "coarse" ? 0.02 : 0.01) }
    Binding { target: Theme; property: "fineFactor"; value: bm.prefs.fineFactor }
    Binding { target: Theme; property: "doubleClickReset"; value: bm.prefs.doubleClickReset }

    readonly property bool ready: bm.engineState === "running"
    // The start screen shows only when the engine takes a while (or fails), so a
    // normal start goes straight to the page without a splash in between.
    property bool slowStart: false
    Timer { interval: 400; running: !win.ready; onTriggered: win.slowStart = true }

    // ---- the window's size, position and maximised state, kept between launches
    // ("x,y,w,h,maximised"; a Wayland compositor places windows itself, so there
    // only the size and the maximised state come back)
    function restoreGeometry() {
        const g = (bm.prefs.window || "").split(",").map(Number)
        if (g.length !== 5 || g[2] < minimumWidth || g[3] < minimumHeight) return
        width = g[2]; height = g[3]
        if (Qt.platform.pluginName !== "wayland") { x = g[0]; y = g[1] }
        if (g[4] === 1) visibility = Window.Maximized
    }
    property bool restored: false
    function saveGeometry() {
        if (!restored || keepGeometry) return
        const max = visibility === Window.Maximized
        if (visibility === Window.Minimized || visibility === Window.Hidden || visibility === Window.FullScreen) return
        const prev = (bm.prefs.window || "").split(",").map(Number)
        // maximised: keep the size it had before, so un-maximising next time looks right
        const w = max && prev.length === 5 ? prev[2] : width, h = max && prev.length === 5 ? prev[3] : height
        const px = max && prev.length === 5 ? prev[0] : x, py = max && prev.length === 5 ? prev[1] : y
        bm.setPref("window", [Math.round(px), Math.round(py), Math.round(w), Math.round(h), max ? 1 : 0].join(","))
    }
    Timer { id: geometrySave; interval: 600; onTriggered: win.saveGeometry() }
    onWidthChanged: geometrySave.restart()
    onHeightChanged: geometrySave.restart()
    onXChanged: geometrySave.restart()
    onYChanged: geometrySave.restart()
    onVisibilityChanged: geometrySave.restart()
    onClosing: (close) => {
        saveGeometry()
        if (hideOnClose) {             // hide to the tray; the audio keeps running
            close.accepted = false
            win.hide()
        }
    }
    Component.onCompleted: {
        if (!keepGeometry) restoreGeometry()
        restored = true
        open(startPage)
    }

    // Where the current page's sliders are (tests).
    function reportSliders() {
        const walk = (o) => {
            for (let i = 0; i < o.children.length; ++i) {
                const c = o.children[i]
                if (!c.visible) continue
                if (c.trackGeometry !== undefined && c.name !== undefined) {
                    const g = c.trackGeometry()
                    console.info(Theme.navLog, "slider|" + c.name + "|" + Math.round(g.x0) + "|" + Math.round(g.x1) + "|" + Math.round(g.y))
                }
                walk(c)
            }
        }
        if (loader.item) walk(loader.item)
    }
    Timer { id: sliderReport; interval: 800; onTriggered: win.reportSliders() }

    // ---- groups and their pages (id, label, icon, the QML that shows it, search words)
    readonly property var sections: [
        { id: "general", hint: "Welcome, overview, startup", title: "General", name: "General", icon: "gear",
          sub: "Getting started, your studio at a glance, startup", items: [
            { id: "welcome", text: "Welcome", icon: "candy-line", file: "settings/WelcomeSettings",
              sub: "A quick start for your studio", keys: "intro start help tour" },
            { id: "overview", text: "Overview", icon: "home", file: "pages/HomePage",
              sub: "Your studio at a glance", keys: "home dashboard quick volumes virtual mics apps playing" },
            { id: "general", text: "General", icon: "gear", file: "settings/GeneralSettings",
              sub: "Startup, profiles and resetting things", keys: "login autostart start page profile save load reset" } ] },
        { id: "customize", hint: "Fonts, colours, themes", title: "Customize", name: "Customize", icon: "palette",
          sub: "Make SweetCandy look the way you like", items: [
            { id: "typography", text: "Typography", icon: "type", file: "customize/TypographyPage",
              sub: "Fonts, sizes and weights", keys: "font text size weight heading label button import" },
            { id: "colors", text: "Colors", icon: "drop", file: "customize/ColorsPage",
              sub: "Every colour of the look", keys: "colour color accent primary text border hover meter slider button" },
            { id: "themes", text: "Themes", icon: "brush", file: "customize/ThemesPage",
              sub: "Light, dark and your own themes", keys: "theme dark light mode save rename duplicate delete import export vanilla bubblegum licorice strawberry cotton sakura ballet midnight cola" },
            { id: "backgrounds", text: "Backgrounds", icon: "image", file: "customize/BackgroundsPage",
              sub: "Colours, patterns or a picture of yours", keys: "background wallpaper picture image gradient blur opacity pattern hearts dots gingham stripes candies" },
            { id: "frames", text: "Frames", icon: "frame", file: "customize/FramesPage",
              sub: "The frame around every card", keys: "frame border pearls lace ribbon stitched glow double line" },
            { id: "appearance", text: "UI Appearance", icon: "tune", file: "customize/AppearancePage",
              sub: "Corners, borders, shadows and controls", keys: "radius corner border shadow density spacing button slider meter size" },
            { id: "layout", text: "Layout", icon: "layout", file: "customize/LayoutPage",
              sub: "Sidebar, page width and interface size", keys: "sidebar width panel page card interface size scale" },
            { id: "visual-effects", text: "Effects", icon: "sparkle", file: "customize/EffectsPage",
              sub: "See-through, decorations and motion", keys: "translucent transparency opacity blur animation motion decoration glow" },
            { id: "presets", text: "Presets", icon: "heart", file: "customize/PresetsPage",
              sub: "Ready-made styles", keys: "preset style compact roomy large sharp minimal" } ] },
        { id: "audio", hint: "Devices, mic and voice", title: "Audio", name: "Audio", icon: "mic",
          sub: "Devices, your microphone and the voice chain", items: [
            { id: "devices", text: "Audio Devices", icon: "devices", file: "pages/DevicesPage",
              sub: "Hardware, SweetCandy's virtual devices and the engine", keys: "hardware speakers headset virtual rename" },
            { id: "microphone", text: "Microphone", icon: "mic", file: "settings/MicrophoneSettings",
              sub: "Your input, its level and the live microphone bar", keys: "input gain volume mute mono bar wave spectrum" },
            { id: "processing", text: "Audio Processing", icon: "chain", file: "settings/ProcessingSettings",
              sub: "The voice chain and the audio engine", keys: "chain preset buffer quantum latency sample rate engine" },
            { id: "noise", text: "Noise Reduction", icon: "shield", file: "pages/NoisePage",
              sub: "Keep the background out of your voice", keys: "denoise gate expander rnnoise" },
            { id: "equalizer", text: "Equalizer", icon: "eq", file: "pages/EqPage",
              sub: "Shape the tone of your voice", keys: "eq tone bass treble deesser highpass" },
            { id: "effects", text: "Voice Effects", icon: "sparkle", file: "pages/EffectsPage",
              sub: "Level, punch, room and safety", keys: "compressor agc reverb limiter" } ] },
        { id: "mixer", hint: "Channels, outputs, routing", title: "Mixer", name: "Mixer", icon: "sliders",
          sub: "Channels, outputs, routing and the volume bars", items: [
            { id: "mixer", text: "Audio Mixer", icon: "sliders", file: "pages/MixerPage",
              sub: "Every channel, output and virtual mic", keys: "faders volume balance mute solo mono send bus meters" },
            { id: "channels", text: "Channels", icon: "tune", file: "settings/ChannelsSettings",
              sub: "Names and sources of every channel", keys: "strip input rename source mute mono" },
            { id: "outputs", text: "Outputs", icon: "speaker", file: "settings/OutputsSettings",
              sub: "Where each output plays, and its safety limiter", keys: "bus output virtual mic limiter rename" },
            { id: "routing", text: "Audio Routing", icon: "route", file: "pages/RoutingPage",
              sub: "Decide who hears what", keys: "apps route send matrix" },
            { id: "sliders", text: "Slider Customization", icon: "tune", file: "settings/SliderSettings",
              sub: "How the volume bars look and feel", keys: "slider bar wheel step fine shift double click bubble" } ] },
        { id: "application", hint: "Speed, alerts and about", title: "Application", name: "Application", icon: "gauge",
          sub: "Performance, notifications and about SweetCandy", items: [
            { id: "performance", text: "Performance", icon: "gauge", file: "settings/PerformanceSettings",
              sub: "Renderer, meter rate and what SweetCandy uses", keys: "cpu memory gpu renderer software meters" },
            { id: "notifications", text: "Notifications", icon: "bell", file: "settings/NotificationSettings",
              sub: "Which messages pop up, and for how long", keys: "toast message popup" },
            { id: "about", text: "About", icon: "info", file: "settings/AboutSettings",
              sub: "Version, credits and licenses", keys: "version license credits" } ] }
    ]
    readonly property var byId: {          // page id -> page
        const m = {}
        for (const s of sections) for (const it of s.items) m[it.id] = it
        return m
    }
    readonly property var groupOf: {       // page id -> group
        const m = {}
        for (const s of sections) for (const it of s.items) m[it.id] = s
        return m
    }
    readonly property var groupById: {
        const m = {}
        for (const s of sections) m[s.id] = s
        return m
    }

    property string current: "welcome"        // the selected page
    property string shown: ""                 // the page on screen
    readonly property var group: groupOf[current] || sections[0]   // the selected group
    property var lastPage: ({})               // group id -> the page last open in it
    // Every group is an open list until you fold it; the selected page's
    // group always stays open.
    property var folded: ({})                  // group id -> true when folded
    function isOpen(gid) { return !folded[gid] }
    function setFolded(gid, f) { const m = Object.assign({}, folded); if (f) m[gid] = true; else delete m[gid]; folded = m }
    // A click on a group: open it on its last page; on the selected group: fold or unfold it.
    function clickGroup(gid) {
        if (group.id === gid) setFolded(gid, isOpen(gid))
        else selectGroup(gid)
        reportTimer.interval = 300; reportTimer.restart()
    }

    // Select a page, or a group (it opens on the page last used in it).
    // Page names from before the single window (--page, saved settings, page buttons)
    readonly property var aliases: ({ home: "overview", mic: "microphone", eq: "equalizer", apps: "routing", settings: "general", theme: "themes" })
    function pageFor(cat) { return byId[cat] ? cat : (aliases[cat] || cat) }
    function open(cat) {
        cat = pageFor(cat)
        if (cat && byId[cat]) current = cat
        else if (cat && groupById[cat]) selectGroup(cat)
        if (!shown.length) shown = current
        setFolded(groupOf[current].id, false)
    }
    function selectGroup(gid) {
        const g = groupById[gid]
        if (!g) return
        const last = lastPage[gid]
        current = (last && byId[last]) ? last : g.items[0].id
    }
    property double switchedAt: 0             // for the tests: how long a switch takes
    onCurrentChanged: {
        if (!byId[current]) { current = "welcome"; return }
        const m = lastPage; m[groupOf[current].id] = current; lastPage = m
        setFolded(groupOf[current].id, false)
        bm.setPref("settingsPage", current)
        if (!shown.length || shown === current) return
        switchedAt = Date.now()
        shown = current                       // switch at once, on the frame of the click
        pageIn.restart()
    }

    Shortcut { sequence: "Escape"; enabled: win.searchOpen; onActivated: win.endSearch() }   // ends a search
    Shortcut { sequences: [StandardKey.Quit]; onActivated: Qt.exit(0) }   // exit, not quit: quit asks the window to close, which only hides it
    Shortcut { sequences: [StandardKey.Preferences, "Ctrl+,"]; onActivated: win.current = "general" }
    Shortcut { sequence: "Ctrl+F"; onActivated: win.startSearch() }
    Shortcut { sequences: ["Ctrl+PgDown", "Ctrl+Tab"]; onActivated: win.stepPage(1) }      // next page
    Shortcut { sequences: ["Ctrl+PgUp", "Ctrl+Shift+Tab", "Ctrl+Backtab"]; onActivated: win.stepPage(-1) }
    Shortcut { sequence: "Alt+Down"; onActivated: win.stepGroup(1) }                        // next group
    Shortcut { sequence: "Alt+Up"; onActivated: win.stepGroup(-1) }
    Shortcut { sequence: "Ctrl+1"; onActivated: win.selectGroup("general") }
    Shortcut { sequence: "Ctrl+2"; onActivated: win.selectGroup("audio") }
    Shortcut { sequence: "Ctrl+3"; onActivated: win.selectGroup("mixer") }
    Shortcut { sequence: "Ctrl+4"; onActivated: win.selectGroup("application") }
    Shortcut { sequence: "Ctrl+5"; onActivated: win.selectGroup("customize") }
    // the look's history, on the Customize pages (not while typing in a box)
    Shortcut { sequences: [StandardKey.Undo]; enabled: win.group.id === "customize" && !(win.activeFocusItem instanceof TextInput)
               onActivated: Studio.undo() }
    Shortcut { sequences: [StandardKey.Redo, "Ctrl+Shift+Z"]; enabled: win.group.id === "customize" && !(win.activeFocusItem instanceof TextInput)
               onActivated: Studio.redo() }
    function stepPage(d) {     // through the pages of the selected group, wrapping
        const ids = group.items.map(it => it.id)
        const i = ids.indexOf(current)
        current = ids[(i + d + ids.length) % ids.length]
    }
    function stepGroup(d) {
        const i = sections.indexOf(group)
        selectGroup(sections[Math.max(0, Math.min(sections.length - 1, i + d))].id)
    }
    function stepResult(d) {   // Up/Down in the search field
        const ids = visibleIds()
        const i = ids.indexOf(current)
        if (ids.length) current = ids[Math.max(0, Math.min(ids.length - 1, i + d))]
    }
    function visibleIds() {
        const out = []
        for (const s of sections) for (const it of s.items) if (matches(it)) out.push(it.id)
        return out
    }
    property string filter: ""
    readonly property bool slim: Theme.t.sidebar === "icons" && !searchOpen    // only icons; searching needs the names
    property bool searchOpen: false
    function startSearch() { searchOpen = true; searchIn.forceActiveFocus() }
    function endSearch() { searchIn.text = ""; searchOpen = false; searchIn.focus = false }
    onFilterChanged: { reportTimer.interval = 250; reportTimer.restart() }
    readonly property bool searching: filter.trim().length > 0
    function matches(it) {
        const f = filter.trim().toLowerCase()
        return !f.length || (it.text + " " + it.keys + " " + it.sub + " " + groupOf[it.id].name).toLowerCase().indexOf(f) >= 0
    }

    // ---- tests: where things are (QT_LOGGING_RULES="bunnymix.nav.info=true")
    function report() {
        console.info(Theme.navLog, "settings-window", win.x, win.y, win.width, win.height)
        const top = navFlick.mapToItem(null, 0, 0).y
        console.info(Theme.navLog, "settings-list", Math.round(top), Math.round(top + navFlick.height))
        if (loader.item) {
            const vt = loader.item.mapToItem(null, 0, 0).y
            console.info(Theme.navLog, "settings-view", Math.round(vt), Math.round(vt + loader.item.height))
        }
        console.info(Theme.navLog, "settings-group", win.group.id, win.shown)
        const at = (c) => { const p = c.mapToItem(null, c.width / 2, c.height / 2); return Math.round(p.x) + " " + Math.round(p.y) }
        const walk = (o, f) => {
            for (let i = 0; i < o.children.length; ++i) {
                const c = o.children[i]
                if (!c.visible) continue
                f(c)
                walk(c, f)
            }
        }
        walk(navCol, (c) => {
            if (c.groupId !== undefined) console.info(Theme.navLog, "sgroup", c.groupId, at(c))
            if (c.categoryId !== undefined) console.info(Theme.navLog, "sitem", c.categoryId, at(c))
        })
        console.info(Theme.navLog, "slink", aboutRow.linkId, at(aboutRow))
        console.info(Theme.navLog, "settings-expanded", win.sections.filter(g => win.isOpen(g.id)).map(g => g.id).join(",") || "-")
        // controls tagged with a testId on the shown page
        const tagged = (c) => {
            if (c.testId !== undefined && c.testId.length) console.info(Theme.navLog, "scontrol", c.testId, at(c))
        }
        if (loader.item) walk(loader.item, tagged)
        if (studioBar.visible) walk(studioBar, tagged)
        console.info(Theme.navLog, "settings-end")
    }
    Timer { id: reportTimer; interval: 900; running: true; onTriggered: win.report() }
    Connections {   // a scrolled page reports where its controls went
        target: loader.item
        ignoreUnknownSignals: true
        function onContentYChanged() { reportTimer.interval = 250; reportTimer.restart() }
    }

    Item {
        id: root
        anchors.fill: parent
        Binding { target: Theme; property: "scale"; value: root.Screen.devicePixelRatio }
        Background { objectName: "probe"; readonly property int ms: Theme.normal; anchors.fill: parent }

        // ============================== sidebar: a tree of the four groups
        Rectangle {
            id: side
            width: win.slim ? 58 : Theme.sidebarWidth
            Behavior on width { enabled: win.restored; NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
            anchors.top: parent.top; anchors.bottom: parent.bottom
            color: Theme.alpha(Theme.panel, Math.max(0.6, 0.82 * Theme.panelAlpha))
            Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.lineSoft }

            // title row: the app icon, "Settings", and the search button
            Item {
                id: brand
                x: 12; y: 12
                width: side.width - 24; height: Math.max(26, brandText.implicitHeight)
                Image { id: logo; source: "qrc:/assets/icons/sweetcandy.svg"; width: 24; height: 24; sourceSize: Qt.size(48, 48)
                        x: win.slim ? (brand.width - width) / 2 : 0
                        anchors.verticalCenter: parent.verticalCenter }
                Column {
                    id: brandText
                    visible: !win.slim
                    anchors.left: logo.right; anchors.leftMargin: 7; anchors.verticalCenter: parent.verticalCenter
                    spacing: -1
                    Text { text: "SweetCandy"; color: Theme.plum; font.family: Theme.display; font.pixelSize: Theme.fsTitle
                           font.weight: Theme.wHeading }
                    Text { text: "Voice studio"; color: Theme.roseText; font.family: Theme.labelFont; font.pixelSize: Theme.fsTiny
                           font.weight: Theme.wMedium }
                }
                Rectangle {
                    id: searchBtn
                    visible: !win.slim
                    anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                    width: 24; height: 24; radius: Theme.r(8)
                    color: win.searchOpen ? Theme.alpha(Theme.pink, 0.62) : (sbma.containsMouse ? Theme.raised : Theme.alpha(Theme.well, 0.8))
                    Behavior on color { ColorAnimation { duration: Theme.fast } }
                    Image { anchors.centerIn: parent; source: Theme.icon("search"); width: 12; height: 12; sourceSize: Qt.size(24, 24) }
                    MouseArea { id: sbma; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                onClicked: win.searchOpen ? win.endSearch() : win.startSearch() }
                    Accessible.role: Accessible.Button
                    Accessible.name: "Search pages"
                }
            }

            // search field, shown by the search button or Ctrl+F
            Item {
                id: searchBox
                anchors.top: brand.bottom; anchors.topMargin: win.searchOpen ? 8 : 0
                x: 10; width: side.width - 20
                height: win.searchOpen ? Math.max(26, Theme.fsSmall + 12) : 0
                visible: win.searchOpen || height > 0
                clip: true
                Behavior on height { NumberAnimation { duration: Theme.fast; easing.type: Easing.OutCubic } }
                Behavior on anchors.topMargin { NumberAnimation { duration: Theme.fast; easing.type: Easing.OutCubic } }
                Rectangle {
                    width: parent.width; height: Math.max(26, Theme.fsSmall + 12); radius: Theme.r(8)
                    color: searchIn.activeFocus ? Theme.panel : Theme.alpha(Theme.well, 0.8)
                    border.color: searchIn.activeFocus ? Theme.hot : Theme.alpha(Theme.hot, 0)
                    TextInput {
                        id: searchIn
                        anchors.left: parent.left; anchors.leftMargin: 10; anchors.right: clear.left; anchors.rightMargin: 4
                        anchors.verticalCenter: parent.verticalCenter
                        color: Theme.text; font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsSmall
                        selectByMouse: true; clip: true; maximumLength: 40
                        selectionColor: Theme.pink; selectedTextColor: Theme.text
                        onTextChanged: { win.filter = text; const ids = win.visibleIds(); if (ids.length && ids.indexOf(win.current) < 0) win.current = ids[0] }
                        Keys.onReturnPressed: win.endSearch()          // keep the page, back to the tree
                        Keys.onEnterPressed: win.endSearch()
                        Keys.onDownPressed: win.stepResult(1)
                        Keys.onUpPressed: win.stepResult(-1)
                        Text { visible: !searchIn.text.length; text: "Search"; color: Theme.textFaint
                               font: searchIn.font; anchors.verticalCenter: parent.verticalCenter }
                    }
                    Rectangle {
                        id: clear
                        visible: searchIn.text.length > 0
                        width: visible ? 20 : 0; height: 20; radius: 10
                        anchors.right: parent.right; anchors.rightMargin: 4; anchors.verticalCenter: parent.verticalCenter
                        color: cma.containsMouse ? Theme.raised : Theme.alpha(Theme.raised, 0)
                        Image { anchors.centerIn: parent; source: Theme.icon("close"); width: 9; height: 9; sourceSize: Qt.size(18, 18) }
                        MouseArea { id: cma; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                    onClicked: searchIn.text = "" }
                    }
                }
            }

            Flickable {
                id: navFlick
                anchors.top: searchBox.bottom; anchors.topMargin: 8   // level with the page
                anchors.bottom: foot.top; anchors.bottomMargin: 4
                width: side.width
                contentHeight: navCol.implicitHeight + 6
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                onContentYChanged: if (win.visible) { reportTimer.interval = 250; reportTimer.restart() }
                SmoothWheel { flick: navFlick }
                Rectangle {   // scroll position
                    visible: navFlick.contentHeight > navFlick.height + 1
                    parent: navFlick
                    anchors.right: parent.right; anchors.rightMargin: 2
                    y: navFlick.visibleArea.yPosition * navFlick.height
                    height: navFlick.visibleArea.heightRatio * navFlick.height
                    width: 3; radius: 1.5
                    color: Theme.alpha(Theme.hot, 0.35)
                }
                Column {
                    id: navCol
                    x: 8; width: side.width - 16
                    spacing: 1

                    // ---- the tree (no search): a group, and its pages when it is open
                    Repeater {
                        model: win.searching ? [] : win.sections
                        Column {
                            id: branch
                            required property var modelData
                            required property int index
                            readonly property bool selected: win.group.id === modelData.id
                            readonly property bool open: { win.folded; return win.slim || win.isOpen(modelData.id) }
                            width: navCol.width
                            spacing: 2

                            Rectangle {   // a hairline between groups
                                visible: branch.index > 0
                                x: 8; width: parent.width - 16; height: 1
                                color: Theme.lineSoft
                            }
                            Rectangle {
                                id: grp
                                visible: !win.slim
                                readonly property string groupId: branch.modelData.id
                                width: parent.width; height: Math.max(28, Theme.fsCard + 10)
                                radius: Theme.r(8)
                                // folded with the selected page inside: the group itself is marked
                                color: (branch.selected && !branch.open) ? Theme.alpha(Theme.pink, 0.62)
                                     : (gma.containsMouse ? Theme.alpha(Theme.raised, 0.8) : Theme.alpha(Theme.raised, 0))
                                Behavior on color { ColorAnimation { duration: Theme.fast } }
                                Image {
                                    id: gic
                                    x: 8; anchors.verticalCenter: parent.verticalCenter
                                    source: Theme.icon(branch.modelData.icon)
                                    width: 13; height: 13; sourceSize: Qt.size(26, 26)
                                    opacity: branch.selected ? 1 : 0.75
                                }
                                Text {
                                    anchors.left: gic.right; anchors.leftMargin: 8; anchors.right: chev.left; anchors.rightMargin: 6
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: branch.modelData.title; elide: Text.ElideRight
                                    color: branch.selected ? Theme.roseText : Theme.textSoft
                                    font.family: Theme.display; font.pixelSize: Theme.fsCard
                                    font.weight: Theme.wHeading
                                }
                                Image {   // folds and unfolds
                                    id: chev
                                    anchors.right: parent.right; anchors.rightMargin: 9; anchors.verticalCenter: parent.verticalCenter
                                    source: Theme.icon("chevron")
                                    width: 10; height: 10; sourceSize: Qt.size(20, 20)
                                    rotation: branch.open ? 180 : 0
                                    opacity: gma.containsMouse ? 1 : 0.85
                                    Behavior on rotation { NumberAnimation { duration: Theme.fast; easing.type: Easing.OutCubic } }
                                }
                                MouseArea { id: gma; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                            onClicked: win.clickGroup(branch.modelData.id) }
                                Accessible.role: Accessible.PageTab
                                Accessible.name: branch.modelData.name + " settings"
                                Accessible.selected: branch.selected
                            }
                            Item {   // its pages
                                width: parent.width
                                height: branch.open ? pages.implicitHeight + 2 : 0
                                visible: height > 0
                                clip: true
                                Behavior on height { NumberAnimation { duration: Theme.fast; easing.type: Easing.OutCubic } }
                                Column {
                                    id: pages
                                    x: win.slim ? 0 : 8; width: parent.width - x
                                    spacing: 0
                                    Repeater {
                                        model: branch.modelData.items
                                        Rectangle {
                                            id: leaf
                                            required property var modelData
                                            readonly property string categoryId: modelData.id
                                            readonly property bool on: win.current === modelData.id
                                            width: pages.width; height: Math.max(24, Theme.fsSmall + 10)
                                            radius: Theme.r(7)
                                            color: on ? Theme.alpha(Theme.pink, 0.62) : (lma.containsMouse ? Theme.alpha(Theme.raised, 0.8) : Theme.alpha(Theme.raised, 0))
                                            Behavior on color { ColorAnimation { duration: Theme.fast } }
                                            Rectangle {   // the accent of the selected page
                                                visible: leaf.on
                                                x: 0; width: 3; height: 12; radius: 1.5
                                                anchors.verticalCenter: parent.verticalCenter
                                                color: Theme.hot
                                            }
                                            Image {
                                                id: lic
                                                x: win.slim ? (parent.width - width) / 2 : 9; anchors.verticalCenter: parent.verticalCenter
                                                source: Theme.icon(leaf.modelData.icon)
                                                width: win.slim ? 15 : 12; height: width; sourceSize: Qt.size(2 * width, 2 * width)
                                                opacity: leaf.on ? 1 : 0.7
                                            }
                                            Text {
                                                visible: !win.slim
                                                anchors.left: lic.right; anchors.leftMargin: 7; anchors.right: parent.right; anchors.rightMargin: 6
                                                anchors.verticalCenter: parent.verticalCenter
                                                text: leaf.modelData.text; elide: Text.ElideRight
                                                color: leaf.on ? Theme.onSelected : Theme.textSoft
                                                font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall
                                                font.weight: leaf.on ? Theme.wStrong : Theme.wLabel
                                            }
                                            MouseArea { id: lma; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                                        onClicked: win.current = leaf.modelData.id }
                                            Accessible.role: Accessible.PageTab
                                            Accessible.name: leaf.modelData.text
                                            Accessible.selected: leaf.on
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // ---- search results: matching pages from every group
                    Repeater {
                        model: win.searching ? win.sections : []
                        Column {
                            id: sec
                            required property var modelData
                            readonly property int shownCount: { win.filter; let n = 0; for (const it of modelData.items) if (win.matches(it)) ++n; return n }
                            visible: shownCount > 0
                            width: navCol.width
                            spacing: 1
                            Text {
                                leftPadding: 9; topPadding: 4; bottomPadding: 3
                                text: sec.modelData.title
                                color: Theme.textFaint
                                font.family: Theme.labelFont; font.pixelSize: Theme.fsTiny; font.weight: Theme.wStrong
                            }
                            Repeater {
                                model: sec.modelData.items
                                Rectangle {
                                    id: res
                                    required property var modelData
                                    readonly property string categoryId: modelData.id
                                    readonly property bool on: win.current === modelData.id
                                    visible: { win.filter; return win.matches(modelData) }
                                    width: sec.width; height: Math.max(24, Theme.fsSmall + 10)
                                    radius: Theme.r(7)
                                    color: on ? Theme.alpha(Theme.pink, 0.62) : (rma.containsMouse ? Theme.alpha(Theme.raised, 0.8) : Theme.alpha(Theme.raised, 0))
                                    Behavior on color { ColorAnimation { duration: Theme.fast } }
                                    Image {
                                        id: ric
                                        x: 10; anchors.verticalCenter: parent.verticalCenter
                                        source: Theme.icon(res.modelData.icon)
                                        width: 12; height: 12; sourceSize: Qt.size(24, 24)
                                    }
                                    Text {
                                        anchors.left: ric.right; anchors.leftMargin: 9; anchors.right: parent.right; anchors.rightMargin: 6
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: res.modelData.text; elide: Text.ElideRight
                                        color: res.on ? Theme.onSelected : Theme.textSoft
                                        font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall; font.weight: res.on ? Theme.wStrong : Theme.wLabel
                                    }
                                    MouseArea { id: rma; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                                onClicked: win.current = res.modelData.id }
                                    Accessible.role: Accessible.Button
                                    Accessible.name: res.modelData.text
                                }
                            }
                        }
                    }
                    Text {
                        visible: win.searching && win.visibleIds().length === 0
                        width: navCol.width; leftPadding: 9; topPadding: 4; wrapMode: Text.WordWrap
                        text: "Nothing matches “" + win.filter + "”."
                        color: Theme.textDim; font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsSmall
                    }
                }
            }

            // footer: About, one click away even with Application folded, and the version
            Item {
                id: foot
                anchors.bottom: parent.bottom; width: side.width; height: 36
                Rectangle { x: 16; width: side.width - 32; height: 1; color: Theme.lineSoft }
                Rectangle {
                    id: aboutRow
                    readonly property string linkId: "about"
                    readonly property bool on: win.current === "about"
                    x: 8; y: 6; width: side.width - 16; height: 24; radius: Theme.r(7)
                    color: on ? Theme.alpha(Theme.pink, 0.62) : (ama.containsMouse ? Theme.alpha(Theme.raised, 0.8) : Theme.alpha(Theme.raised, 0))
                    Behavior on color { ColorAnimation { duration: Theme.fast } }
                    Image { id: aic; x: win.slim ? (parent.width - width) / 2 : 8; anchors.verticalCenter: parent.verticalCenter
                            source: Theme.icon("info"); width: 13; height: 13; sourceSize: Qt.size(26, 26) }
                    Text {
                        anchors.left: aic.right; anchors.leftMargin: 8; anchors.verticalCenter: parent.verticalCenter
                        id: aboutText
                        visible: !win.slim
                        anchors.right: ver.visible ? ver.left : parent.right; anchors.rightMargin: 6; elide: Text.ElideRight
                        text: "About SweetCandy"
                        color: aboutRow.on ? Theme.onSelected : Theme.textSoft
                        font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall; font.weight: aboutRow.on ? Theme.wStrong : Theme.wLabel
                    }
                    Text {
                        id: ver
                        // the version, when the sidebar is wide enough for it (About shows it too)
                        visible: !win.slim && aic.width + aboutText.implicitWidth + implicitWidth + 36 <= aboutRow.width
                        anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter
                        text: "v" + bm.version; color: Theme.textFaint
                        font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsTiny
                    }
                    MouseArea { id: ama; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                onClicked: win.current = "about" }
                    Accessible.role: Accessible.Button
                    Accessible.name: "About SweetCandy"
                }
            }
        }

        // ============================== content: the selected page
        Item {
            id: content
            // Customize > Layout > Page width: wide windows centre the page
            readonly property real extra: Theme.contentMaxWidth > 0 ? Math.max(0, (root.width - side.width - 24 - Theme.contentMaxWidth) / 2) : 0
            anchors.left: side.right; anchors.right: parent.right
            anchors.top: parent.top; anchors.bottom: parent.bottom
            anchors.leftMargin: 14 + extra; anchors.rightMargin: 10 + extra; anchors.topMargin: 12; anchors.bottomMargin: 8

            Item {
                id: pageView
                width: parent.width; height: parent.height
                property real slide: 0
                y: slide

                // one compact line: group, page, what it is about (level with the sidebar's title row)
                Item {
                    id: header
                    width: parent.width; height: Math.max(26, pageTitle.implicitHeight)
                    Text {
                        id: crumb
                        anchors.verticalCenter: parent.verticalCenter
                        text: win.group.name
                        color: Theme.textDim; font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall + 1; font.weight: Theme.wStrong
                    }
                    Text {
                        id: sep
                        anchors.left: crumb.right; anchors.leftMargin: 6; anchors.baseline: crumb.baseline
                        text: "›"; color: Theme.textFaint; font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsSmall + 1
                    }
                    Text {
                        id: pageTitle
                        anchors.left: sep.right; anchors.leftMargin: 6; anchors.baseline: crumb.baseline
                        text: (win.byId[win.shown] || {}).text || ""
                        width: Math.min(implicitWidth, Math.max(40, tools.x - x - 32))
                        elide: Text.ElideRight
                        color: Theme.plum; font.family: Theme.display; font.pixelSize: Theme.fsTitle; font.weight: Theme.wHeading
                    }
                    Image {   // a small candy beside the title
                        id: candy
                        visible: Theme.decorations
                        source: visible ? "qrc:/assets/deco/candies.svg" : ""
                        width: 14; height: 14; sourceSize: Qt.size(28, 28)
                        anchors.left: pageTitle.right; anchors.leftMargin: 5
                        anchors.bottom: pageTitle.baseline; anchors.bottomMargin: -2
                        rotation: 10
                    }
                    Text {
                        anchors.left: Theme.decorations ? candy.right : pageTitle.right; anchors.leftMargin: 12
                        anchors.right: tools.left; anchors.rightMargin: 12; anchors.baseline: crumb.baseline
                        text: (win.byId[win.shown] || {}).sub || ""
                        elide: Text.ElideRight
                        color: Theme.textDim; font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsSmall
                    }
                    Row {   // engine status and the profile, small, on the right
                        id: tools
                        anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                        spacing: 6
                        IconButton { visible: bm.needsRestart; icon: Theme.icon("refresh"); text: "Apply names"; height: 24
                                     tip: "Restart the engine so renamed devices appear"; onClicked: bm.restartEngine()
                                     anchors.verticalCenter: parent.verticalCenter }
                        Rectangle {
                            id: status
                            height: 24; width: st.implicitWidth + 28; radius: 12
                            anchors.verticalCenter: parent.verticalCenter
                            color: Theme.alpha(Theme.panel, 0.9); border.color: Theme.lineSoft
                            Rectangle {
                                id: dot
                                width: 7; height: 7; radius: 3.5
                                anchors.left: parent.left; anchors.leftMargin: 10; anchors.verticalCenter: parent.verticalCenter
                                color: bm.engineState === "running" ? Theme.hot : (bm.engineState === "error" || bm.engineState === "busy" ? Theme.rose : Theme.lilac)
                            }
                            Text {
                                id: st
                                anchors.left: dot.right; anchors.leftMargin: 7; anchors.verticalCenter: parent.verticalCenter
                                text: bm.engineState !== "running" ? bm.engineState
                                      : (bm.sampleRate / 1000).toFixed(bm.sampleRate % 1000 ? 1 : 0) + " kHz · " + bm.latencyMs.toFixed(1)
                                        + " ms · DSP " + (bm.dspLoad * 100).toFixed(1) + "%"
                                color: Theme.textSoft; font.family: Theme.labelFont; font.pixelSize: Theme.fsTiny; font.weight: Theme.wMedium
                            }
                        }
                        ProfileMenu { compact: true; anchors.verticalCenter: parent.verticalCenter }
                    }
                }

                // the selected page
                Item {
                    id: pane
                    anchors.left: parent.left; anchors.right: parent.right
                    anchors.top: header.bottom; anchors.topMargin: 8
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: (micBar.visible ? micBar.height + 10 : 0) + (studioBar.visible ? studioBar.height + 10 : 0)
                    Loader {
                        id: loader
                        anchors.fill: parent
                        source: win.shown.length ? "qrc:/qml/" + win.byId[win.shown].file + ".qml" : ""
                        opacity: win.ready ? 1 : 0.35
                        Behavior on opacity { NumberAnimation { duration: Theme.slow } }
                        onLoaded: {
                            bm.pageShown()
                            console.info(Theme.navLog, "shown", win.shown, item ? item.toString().split("_")[0].split("(")[0] : "")
                            sliderReport.restart()
                            // page, its QML type, its group, ms from the click to the page being built
                            console.info(Theme.navLog, "settings-shown", win.shown, item ? item.toString().split("_")[0].split("(")[0] : "",
                                         win.groupOf[win.shown].id, (win.switchedAt ? Date.now() - win.switchedAt : 0) + "ms")
                            frameWatch.enabled = win.switchedAt > 0
                            reportTimer.interval = 400; reportTimer.restart()
                        }
                    }
                }
                Connections {   // tests: ms from the click to the first frame on screen showing the page
                    id: frameWatch
                    target: win
                    enabled: false
                    function onFrameSwapped() {
                        frameWatch.enabled = false
                        console.info(Theme.navLog, "settings-frame", win.shown, (Date.now() - win.switchedAt) + "ms")
                    }
                }
                Connections {
                    target: loader.item
                    ignoreUnknownSignals: true
                    function onNavigate(p) { win.open(p) }
                }
            }

            // ---- live microphone bar, on the pages about sound (Microphone > Live microphone bar turns it off)
            // ---- Apply / Reset / Undo / Redo for the look: on the Customize pages,
            // and anywhere while there are changes that are only a preview
            StudioBar {
                id: studioBar
                visible: win.group.id === "customize" || Studio.dirty
                anchors.left: parent.left; anchors.right: parent.right
                anchors.bottom: micBar.visible ? micBar.top : parent.bottom
                anchors.bottomMargin: micBar.visible ? 10 : 0
            }
            MicBar {
                id: micBar
                visible: bm.prefs.micBar && (win.group.id === "audio" || win.group.id === "mixer" || win.shown === "overview")
                anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
            }

            // Switching is immediate; this only eases the new page in.
            ParallelAnimation {
                id: pageIn
                NumberAnimation { target: pageView; property: "opacity"; from: 0.3; to: 1; duration: Theme.normal; easing.type: Easing.OutCubic }
                NumberAnimation { target: pageView; property: "slide"; from: Theme.lively ? 8 : 0; to: 0; duration: Theme.normal; easing.type: Easing.OutCubic }
            }
        }

        // ============================== welcome / starting / problem screen
        Loader {
            id: welcome
            anchors.fill: parent
            readonly property bool wanted: !win.ready && (win.slowStart || bm.engineState === "error"
                                                          || bm.engineState === "busy")
            property bool shown: wanted
            active: shown
            sourceComponent: Welcome {
                starting: true
                enabled: welcome.wanted     // fading out: clicks already reach the page
                opacity: welcome.wanted ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: Theme.slow } }
            }
            onWantedChanged: if (wanted) shown = true
            Timer {   // unload after the fade-out so the artwork leaves memory
                running: !welcome.wanted && welcome.shown
                interval: Theme.slow + 60
                onTriggered: welcome.shown = false
            }
        }

        Item {   // the same frame around the whole window
            anchors.fill: parent; anchors.margins: 2
            visible: Theme.t.windowFrame && Theme.t.frame !== "none"
            Frame { shown: parent.visible; thickness: (Theme.t.frame === "line" ? Theme.border : Theme.t.frameWidth) + 0.5 }
        }

        Toast { anchors.horizontalCenter: content.horizontalCenter
                restMargin: (micBar.visible ? micBar.height + 30 : 24) + (studioBar.visible ? studioBar.height + 8 : 0) }
    }
}
