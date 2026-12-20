// SPDX-License-Identifier: GPL-3.0-or-later
// Compact dropdown for devices. model: [{name, label, kind}], value: name.
import QtQuick
import QtQuick.Templates as T
import ".."

Rectangle {
    id: sel
    property var model: []
    property string value: ""
    property string placeholder: "Choose…"
    property string icon: ""
    property string emptyText: "Nothing here yet"
    property string fallbackLabel: ""   // shown when `value` is not in the model (no warning)
    signal picked(string name)

    implicitHeight: Theme.ctl(28)
    radius: Theme.r(9)
    border.width: Math.max(1, Theme.border)
    color: ma.containsMouse || pop.visible ? Theme.panelHi : Theme.panel
    border.color: pop.visible ? Theme.hot : (ma.containsMouse ? Theme.alpha(Theme.hot, 0.5) : Theme.line)
    Behavior on color { ColorAnimation { duration: Theme.fast } }

    function labelFor(v) {
        for (let i = 0; i < model.length; ++i) if (model[i].name === v) return model[i].label
        if (v.length && fallbackLabel.length) return fallbackLabel
        return v.length ? v + " (missing)" : placeholder
    }
    readonly property bool missing: {
        if (!value.length || fallbackLabel.length) return false
        for (let i = 0; i < model.length; ++i) if (model[i].name === value) return false
        return true
    }

    Row {
        anchors.left: parent.left; anchors.right: chev.left
        anchors.leftMargin: 9; anchors.rightMargin: 4
        anchors.verticalCenter: parent.verticalCenter
        spacing: 5
        Image {
            visible: sel.icon.length > 0
            source: sel.icon; width: 12; height: 12; sourceSize: Qt.size(24, 24)
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            width: parent.width - (sel.icon.length ? 17 : 0)
            text: sel.labelFor(sel.value)
            elide: Text.ElideRight
            color: sel.missing ? Theme.rose : (sel.value.length ? Theme.text : Theme.textDim)
            font.family: Theme.buttonFont; font.pixelSize: Theme.fsTiny; font.weight: Theme.wMedium
            anchors.verticalCenter: parent.verticalCenter
        }
    }
    Image {
        id: chev
        source: Theme.icon("chevron")
        width: 12; height: 12; sourceSize: Qt.size(24, 24)
        anchors.right: parent.right; anchors.rightMargin: 7
        anchors.verticalCenter: parent.verticalCenter
        rotation: pop.visible ? 180 : 0
        Behavior on rotation { NumberAnimation { duration: Theme.normal } }
        opacity: 0.75
    }
    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: pop.visible ? pop.close() : pop.open()
    }

    T.Popup {
        id: pop
        y: sel.height + 4
        width: Math.max(sel.width, 250)
        height: sel.model.length === 0 ? 132 : Math.min(list.contentHeight + 12, 300)
        padding: 6
        modal: false
        focus: true
        closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutside
        enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.fast } }
        exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Theme.fast } }
        background: Rectangle {
            radius: Theme.r(14)
            color: Theme.panel
            border.color: Theme.line
            SoftShadow { radius: Theme.r(14); lift: 6; strength: 2.2 }
        }
        contentItem: ListView {
            id: list
            clip: true
            model: sel.model
            boundsBehavior: Flickable.StopAtBounds
            delegate: Rectangle {
                required property var modelData
                width: ListView.view.width
                height: 32
                radius: Theme.r(9)
                color: hov.containsMouse ? Theme.raised : (modelData.name === sel.value ? Theme.baby : Theme.alpha(Theme.baby, 0))
                Row {
                    anchors.fill: parent; anchors.leftMargin: 10; spacing: 9
                    Rectangle {
                        width: 7; height: 7; radius: 3.5
                        anchors.verticalCenter: parent.verticalCenter
                        color: modelData.kind === "virtual" ? Theme.lilac : (modelData.kind === "default" ? Theme.roseText
                               : (modelData.kind === "none" ? Theme.textFaint : Theme.hot))
                    }
                    Text {
                        width: parent.width - 30
                        text: modelData.label
                        elide: Text.ElideRight
                        color: Theme.text
                        font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall
                        font.weight: modelData.name === sel.value ? Theme.wStrong : Theme.wLabel
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
                MouseArea {
                    id: hov
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: { sel.picked(modelData.name); pop.close() }
                }
            }
            Column {   // empty state: a little candy instead of an empty box
                visible: sel.model.length === 0
                anchors.centerIn: parent
                spacing: 6
                Image {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: Theme.decorations
                    source: visible && pop.visible && sel.model.length === 0 ? "qrc:/assets/deco/candies.svg" : ""
                    width: 44; height: 44; sourceSize: Qt.size(88, 88)
                    rotation: -8
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: sel.emptyText
                    color: Theme.textDim
                    font.family: Theme.labelFont; font.weight: Theme.wLabel; font.pixelSize: Theme.fsSmall
                }
            }
        }
    }
}
