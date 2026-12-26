// SPDX-License-Identifier: GPL-3.0-or-later
// SweetCandy design tokens. Every colour, font, size and shape the pages use comes
// from here, and every value here comes from the look in Studio (the theme
// store, src/app/theme_store.cpp): change a token in Customize and the
// window follows at once. `t` has one property per token, so a change only
// re-evaluates what uses it. The names (pink, hot, lavender, lilac …) are
// roles, not literal colours: in Licorice or a theme of your own they can
// be anything.
pragma Singleton
import QtQml
import QtQuick
import BunnyMix 1.0

QtObject {
    readonly property QtObject t: Studio.tokens

    // ---- slider feel (Mixer > Slider Customization, saved at once)
    property bool sliderBubble: true
    property real wheelStep: 0.01          // per wheel notch or arrow key
    property int fineFactor: 5             // Shift makes drags this much finer
    property bool doubleClickReset: true

    // ---- surfaces
    readonly property color bgTop: t.bgTop        // window gradient, top
    readonly property color bg: t.bg              // window gradient, bottom
    readonly property color panel: t.panel        // cards
    readonly property color panelHi: t.panelHi    // selected card, popups
    readonly property color raised: t.raised      // hover
    readonly property color pressed: t.pressed    // pressed, active
    readonly property color well: t.well          // insets: meter troughs, fields
    readonly property color trackBg: t.trackBg    // slider tracks
    readonly property color line: t.line          // borders
    readonly property color lineSoft: t.lineSoft  // hairlines
    readonly property color focus: t.focus        // keyboard focus rings
    readonly property color shadow: t.shadow      // used with low alpha only

    // ---- accents
    readonly property color pink: t.pink          // primary (fills)
    readonly property color baby: t.baby          // palest primary (tints, selection)
    readonly property color hot: t.hot            // accent: arcs, meters, dots
    readonly property color rose: t.rose          // mute, clipping, warnings
    readonly property color roseText: t.roseText  // accent-coloured text
    readonly property color lavender: t.lavender  // secondary (fills)
    readonly property color lilac: t.lilac        // secondary, strong (arcs, on-states)
    readonly property color lilacText: t.lilacText
    readonly property color plum: t.plum          // headings, wordmark

    // ---- text
    readonly property color text: t.text
    readonly property color textSoft: t.textSoft
    readonly property color textDim: t.textDim
    readonly property color textFaint: t.textFaint
    readonly property color onAccent: t.onAccent  // text on primary fills
    readonly property color onStrong: t.onStrong  // text on rose / lilac fills
    readonly property color iconColor: t.icon     // line icons
    // A line icon in the icon colour (see src/app/icon_provider.h).
    function icon(name) { return "image://icon/" + name + "/" + iconColor.toString().substring(1, 7) }

    // ---- controls and meters
    readonly property color buttonBg: t.buttonBg
    readonly property color buttonText: t.buttonText
    readonly property color thumb: t.thumb        // switch knobs, knob caps, EQ points
    readonly property color sliderFill: t.sliderFill
    readonly property color meterLow: t.meterLow
    readonly property color meterMid: t.meterMid
    readonly property color meterHigh: t.meterHigh
    readonly property color meterClip: t.meterClip
    readonly property string buttonStyle: t.buttonStyle      // soft | filled | outline
    readonly property bool sliderGradient: t.sliderStyle === "gradient"
    readonly property bool meterGradient: t.meterStyle === "gradient"
    readonly property real disabledOpacity: t.disabledOpacity / 100

    // ---- window
    readonly property real windowAlpha: t.windowOpacity / 100
    readonly property real panelAlpha: t.panelOpacity / 100
    readonly property bool decorations: t.decorations        // small candies and lollipops
    readonly property bool wash: t.wash                      // the soft colour glow at the top

    // ---- type (px). Four roles, each with its own family and weight:
    // body text, headings (card, section and page titles), buttons and
    // controls, labels and descriptions. A family that isn't installed
    // falls back to Rubik (Studio resolves it).
    readonly property string font: t.bodyFamily
    readonly property string display: t.headingFamily
    readonly property string buttonFont: t.buttonFamily
    readonly property string labelFont: t.labelFamily
    readonly property int wBody: t.bodyWeight
    readonly property int wMedium: Math.min(900, wBody + 100)    // row titles
    readonly property int wStrong: Math.min(900, wBody + 200)    // values, the selected item
    readonly property int wHeading: t.headingWeight
    readonly property int wButton: t.buttonWeight
    readonly property int wLabel: t.labelWeight
    readonly property real headingScale: t.headingScale / 100
    readonly property int fs: t.bodySize                              // body, row titles
    readonly property int fsCard: Math.round((fs + 1.5) * headingScale)   // card titles
    readonly property int fsTitle: Math.round((fs + 2) * headingScale)  // section titles
    readonly property int fsPage: Math.round((fs + 5) * headingScale)   // page titles
    readonly property int fsHero: Math.round((fs + 10) * headingScale)   // the greeting and the welcome screen
    readonly property int fsButton: t.buttonSize                      // buttons, pills, segmented controls
    readonly property int fsSmall: t.labelSize                        // descriptions
    readonly property int fsTiny: t.labelSize                         // captions, small controls
    readonly property int fsMicro: Math.max(9, t.labelSize - 1)       // the smallest labels

    // ---- shape & spacing
    // A corner that isn't a whole number of screen pixels makes the software renderer
    // draw the pieces of a box unevenly: a notch in its edge, or lines across a
    // see-through box. Those corners take the nearest size that is even. "most" is how
    // far off a pixel a corner may be: the cards keep more of the sizes of their slider.
    property real scale: 1             // screen pixels per pixel, set by the window
    function clean(n, most) {
        const even = (v) => v >= 0 && v * scale % 1 < (most || 0.2)
        const whole = Math.floor(n)
        if (even(whole)) return n
        for (let k = 1; k < 4; ++k) {
            if (even(whole + k)) return whole + k
            if (even(whole - k)) return whole - k
        }
        return n
    }
    readonly property int radius: clean(t.radius, 0.49)
    readonly property int radiusSmall: r(8)
    function r(n) { return clean(n * t.radius / 12) }      // a corner drawn as n px in the default look
    readonly property int border: t.border
    // text on a coloured fill: whichever of the two inks reads better on it
    function inkOn(c) { return Studio.contrast(String(onAccent), String(c)) >= Studio.contrast(String(text), String(c)) ? onAccent : text }
    readonly property color onSelected: Studio.mode === "dark" ? plum : roseText   // the open page in the sidebar
    // ---- frames (Customize > Frames): a card is framed when every card is, or when it is a main one
    function framed(main) { return t.frameOn === "all" || main }
    function ornate(main) { return framed(main) && t.frame !== "line" && t.frame !== "none" }   // drawn by Frame.qml
    function frameLine(main) { return framed(main) ? t.frameColor : lineSoft }                  // the card's own border
    function frameBorder(main) { return ornate(main) || t.frame === "none" ? 0 : border }
    // how far the ornament reaches into a card, so nothing inside touches it
    readonly property int frameReach: ({ double: 4, stitched: 6, pearls: 6, lace: 9, ribbon: 3, glow: 4 })[t.frame] + t.frameWidth - 1 || 0
    function framePad(main) { return ornate(main) ? frameReach : 0 }
    readonly property real shadowStrength: t.shadowStrength / 100
    readonly property real density: t.density === "compact" ? 0.8 : (t.density === "comfortable" ? 1.25 : 1)
    function sp(n) { return Math.round(n * density) }   // a space drawn as n px in the default look
    readonly property int gap: sp(10)        // between cards
    readonly property int pad: sp(12)        // inside cards
    readonly property real controlScale: t.controlSize === "small" ? 0.86 : (t.controlSize === "large" ? 1.15 : 1)
    function ctl(n) { return Math.round(n * controlScale) }   // a control height drawn as n px by default
    readonly property int sidebarWidth: t.sidebarWidth
    readonly property int contentMaxWidth: t.contentMaxWidth
    readonly property int cardMinWidth: t.cardMinWidth
    readonly property int micBarHeight: 68

    // ---- motion (one-shot transitions only; nothing loops forever)
    readonly property string motion: t.motion      // full | reduced | off
    // Scroll latching: while a page is being wheel-scrolled, a slider or knob
    // that slides under the still pointer must not catch the next notch and
    // change a volume by accident. SmoothWheel sets this; wheel-driven
    // controls pass the wheel on to the page until it has passed.
    property real wheelLatchUntil: 0
    function wheelLatched() { return Date.now() < wheelLatchUntil }
    readonly property real motionScale: (motion === "off" ? 0 : (motion === "reduced" ? 0.5 : 1)) * 100 / t.speed
    readonly property bool lively: motion === "full"
    readonly property int fast: Math.round(120 * motionScale)
    readonly property int normal: Math.round(220 * motionScale)
    readonly property int slow: Math.round(380 * motionScale)
    readonly property int sliderBar: t.sliderSize === "slim" ? 12 : (t.sliderSize === "bold" ? 20 : 16)

    // Test and debugging trace, silent unless QT_LOGGING_RULES="bunnymix.ui.info=true".
    readonly property LoggingCategory uiLog: LoggingCategory { name: "bunnymix.ui"; defaultLogLevel: LoggingCategory.Warning }
    // Navigation trace for tests: QT_LOGGING_RULES="bunnymix.nav.info=true".
    readonly property LoggingCategory navLog: LoggingCategory { name: "bunnymix.nav"; defaultLogLevel: LoggingCategory.Warning }

    function gain(v) { return v <= -60 ? "−∞ dB" : db(v) }
    function balance(v) { return Math.abs(v) < 0.01 ? "Center" : (v < 0 ? "L " : "R ") + Math.round(Math.abs(v) * 100) }
    function alpha(c, a) { return Qt.rgba(c.r, c.g, c.b, a) }
    function db(v) { return (v > 0 ? "+" : "") + v.toFixed(1) + " dB" }
    function hz(v) { return v >= 1000 ? (v / 1000).toFixed(v >= 10000 ? 0 : 1) + " kHz" : Math.round(v) + " Hz" }
}
