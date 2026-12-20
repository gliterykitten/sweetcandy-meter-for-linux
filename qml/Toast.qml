// SPDX-License-Identifier: GPL-3.0-or-later
// A short message from SweetCandy ("Saved profile …"), sliding up from the
// bottom edge. Both windows show the same message. Which kinds appear and for
// how long is set in Settings > Notifications.
import QtQuick
import "."
import "controls"

Rectangle {
    id: t
    property real restMargin: 40          // distance from the bottom while shown
    anchors.bottom: parent.bottom
    anchors.bottomMargin: bm.toast.length ? restMargin : -60
    Behavior on anchors.bottomMargin { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutBack } }
    visible: anchors.bottomMargin > -50
    TextMetrics { id: tm; font: toastText.font; text: bm.toast }
    width: Math.min(Math.ceil(tm.advanceWidth) + 62, (parent ? parent.width : 600) - 40); height: 40; radius: 20
    color: Theme.panel; border.color: Theme.alpha(Theme.hot, 0.6)
    SoftShadow { radius: Theme.r(20); lift: 4; strength: 2 }
    Image { id: ic; source: Theme.icon("heart"); width: 18; height: 18; sourceSize: Qt.size(36, 36)
            anchors.left: parent.left; anchors.leftMargin: 14; anchors.verticalCenter: parent.verticalCenter }
    Text { id: toastText; anchors.left: ic.right; anchors.leftMargin: 10; anchors.right: parent.right; anchors.rightMargin: 18
           anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight
           text: bm.toast; color: Theme.text; font.family: Theme.labelFont; font.pixelSize: Theme.fsSmall; font.weight: Theme.wStrong }
}
