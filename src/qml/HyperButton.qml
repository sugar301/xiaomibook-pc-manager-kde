// SPDX-License-Identifier: LicenseRef-MITNC-1.0
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: btn
    required property var theme
    property string text: ""
    property string iconName: ""
    property bool primary: false
    property real cornerRadius: height / 2

    signal clicked()

    implicitHeight: 34
    implicitWidth: contentRow.implicitWidth + 28
    radius: cornerRadius
    opacity: enabled ? 1.0 : 0.45

    color: primary
           ? (mouseArea.pressed ? theme.accentPressed : (mouseArea.containsMouse ? theme.accentHover : theme.accent))
           : (mouseArea.pressed ? theme.surfacePressed : (mouseArea.containsMouse ? theme.surfaceHover : theme.surfaceSubtle))

    scale: mouseArea.pressed && enabled ? 0.97 : 1.0

    Behavior on color { ColorAnimation { duration: 120 } }
    Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

    RowLayout {
        id: contentRow
        anchors.centerIn: parent
        spacing: 6

        HyperIcon {
            visible: btn.iconName.length > 0
            name: btn.iconName
            width: 15
            height: 15
            color: btn.primary ? "#FFFFFF" : btn.theme.textPrimary
        }

        Label {
            visible: btn.text.length > 0
            text: btn.text
            font.pixelSize: 12
            font.weight: btn.primary ? Font.DemiBold : Font.Medium
            color: btn.primary ? "#FFFFFF" : btn.theme.textPrimary
        }
    }

    MouseArea {
        id: mouseArea
        anchors.fill: parent
        enabled: btn.enabled
        hoverEnabled: true
        cursorShape: btn.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: btn.clicked()
    }
}
