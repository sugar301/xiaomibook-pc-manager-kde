// SPDX-License-Identifier: LicenseRef-MITNC-1.0
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: page
    required property var theme
    contentWidth: availableWidth
    clip: true

    ColumnLayout {
        width: page.availableWidth
        spacing: 14

        // Battery Telemetry Card
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 140
            radius: 16
            color: theme.bgCard

            RowLayout {
                anchors.fill: parent
                anchors.margins: 22
                spacing: 24

                ColumnLayout {
                    spacing: 4
                    Label {
                        text: backend.batteryCapacity + "%"
                        font.pixelSize: 36
                        font.weight: Font.DemiBold
                        color: theme.accent
                    }
                    Label {
                        text: theme.batteryStatusLabel(backend.batteryStatus)
                        font.pixelSize: 12
                        color: theme.textSecondary
                    }
                }

                Rectangle {
                    Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    color: theme.borderSubtle
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    rowSpacing: 12
                    columnSpacing: 24

                    ColumnLayout {
                        spacing: 2
                        Label { text: "健康度 (SOH)"; font.pixelSize: 11; color: theme.textSecondary }
                        Label {
                            text: backend.batterySoh > 0 ? (backend.batterySoh + "%") : "--"
                            font.pixelSize: 16; font.weight: Font.DemiBold; color: theme.okGreen
                        }
                    }
                    ColumnLayout {
                        spacing: 2
                        Label { text: "循环次数"; font.pixelSize: 11; color: theme.textSecondary }
                        Label {
                            text: backend.batteryCycleCount >= 0
                                  ? (backend.batteryCycleCount + " 次")
                                  : "固件未上报"
                            font.pixelSize: 16; font.weight: Font.DemiBold; color: theme.textPrimary
                        }
                    }
                    ColumnLayout {
                        spacing: 2
                        Label { text: "满充 / 设计容量"; font.pixelSize: 11; color: theme.textSecondary }
                        Label {
                            text: backend.batteryFullWh.toFixed(1) + " / " + backend.batteryDesignWh.toFixed(1) + " Wh"
                            font.pixelSize: 15; font.weight: Font.DemiBold; color: theme.textPrimary
                        }
                    }
                    ColumnLayout {
                        spacing: 2
                        Label { text: "适配器 / 功率"; font.pixelSize: 11; color: theme.textSecondary }
                        Label {
                            text: theme.chargerLabel(backend.acOnline, backend.chargerWattage,
                                                     backend.chargerHighPower, backend.batteryPowerW)
                            font.pixelSize: 15; font.weight: Font.DemiBold; color: theme.textPrimary
                        }
                    }
                }
            }
        }

        // 7-Step EC Hardware Charge Threshold Card
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: chargeCol.implicitHeight + 36
            radius: 16
            color: theme.bgCard

            ColumnLayout {
                id: chargeCol
                anchors.fill: parent
                anchors.margins: 18
                spacing: 14

                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        text: "充电上限"
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        color: theme.textPrimary
                        Layout.fillWidth: true
                    }

                    Rectangle {
                        Layout.preferredHeight: 24
                        Layout.preferredWidth: curLimLbl.implicitWidth + 18
                        radius: 12
                        color: backend.chargeLimitSupported ? theme.accentSoft : theme.surfaceSubtle
                        Label {
                            id: curLimLbl
                            anchors.centerIn: parent
                            text: backend.chargeLimitSupported ? (backend.chargeLimit + "%") : "不可用"
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            color: backend.chargeLimitSupported ? theme.accent : theme.textSecondary
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Repeater {
                        model: backend.chargeLimitMode === "charge-types"
                               ? [80, 100]
                               : [40, 50, 60, 70, 80, 90, 100]

                        delegate: Rectangle {
                            required property int modelData
                            readonly property bool selected: backend.chargeLimit === modelData

                            Layout.fillWidth: true
                            height: 48
                            radius: 12
                            opacity: backend.chargeLimitSupported && !backend.busy ? 1.0 : 0.45
                            color: selected
                                   ? theme.accent
                                   : (limHover.containsMouse ? theme.surfaceHover : theme.surfaceSubtle)
                            scale: limHover.pressed ? 0.96 : 1.0

                            Behavior on color { ColorAnimation { duration: 110 } }
                            Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

                            Label {
                                anchors.centerIn: parent
                                text: modelData + "%"
                                font.pixelSize: 14
                                font.weight: selected ? Font.DemiBold : Font.Normal
                                color: selected ? "#FFFFFF" : theme.textPrimary
                            }

                            MouseArea {
                                id: limHover
                                anchors.fill: parent
                                enabled: backend.chargeLimitSupported && !backend.busy
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.setChargeLimit(modelData)
                            }
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    visible: backend.chargeLimitMode !== "threshold"
                    font.pixelSize: 11
                    color: theme.textSecondary
                    text: backend.chargeLimitMode === "charge-types"
                          ? "此机型支持 80%（Long Life 保养）与 100%（Standard 满充）两档，不提供 40–90% 中间档。"
                          : "当前未检测到充电上限接口；请先在「适配」页导入并开启对应适配器。"
                }
            }
        }
    }
}
