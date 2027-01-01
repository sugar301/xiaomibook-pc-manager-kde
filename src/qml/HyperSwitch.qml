// SPDX-License-Identifier: LicenseRef-MITNC-1.0
import QtQuick

Rectangle {
    id: sw
    required property var theme
    property bool checked: false

    signal toggled(bool checked)

    implicitWidth: 46
    implicitHeight: 26
    width: implicitWidth
    height: implicitHeight
    radius: height / 2
    opacity: enabled ? 1.0 : 0.45
    color: checked ? theme.accent : theme.switchTrackOff

    Behavior on color { ColorAnimation { duration: 150 } }

    Rectangle {
        id: thumb
        width: 20
        height: 20
        radius: 10
        y: 3
        x: sw.checked ? (sw.width - width - 3) : 3
        color: "#FFFFFF"

        Behavior on x { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
    }

    MouseArea {
        anchors.fill: parent
        enabled: sw.enabled
        cursorShape: sw.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: sw.toggled(!sw.checked)
    }
}
