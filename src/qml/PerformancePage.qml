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

        // 3 Concise Performance Mode Cards (no verbose tutorials)
        RowLayout {
            Layout.fillWidth: true
            spacing: 14

            Repeater {
                model: [
                    { id: "power-saver", icon: "leaf",  title: "静谧模式", code: "EC 0x02 · Low Power" },
                    { id: "balanced",    icon: "gauge", title: "均衡模式", code: "EC 0x09 · Balanced" },
                    { id: "performance", icon: "flame", title: "极速模式", code: "EC 0x04 / 0x03 · Performance" }
                ]

                delegate: Rectangle {
                    required property var modelData
                    readonly property bool active: backend.performanceProfile === modelData.id

                    Layout.fillWidth: true
                    implicitHeight: 108
                    radius: 16
                    color: active ? theme.accentSoft : (modeHover.containsMouse ? theme.bgCardHover : theme.bgCard)
                    border.color: active ? theme.accent : "transparent"
                    border.width: active ? 1.5 : 0
                    scale: modeHover.pressed ? 0.99 : 1.0

                    Behavior on color { ColorAnimation { duration: 120 } }
                    Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 18
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            Rectangle {
                                Layout.preferredWidth: 34; Layout.preferredHeight: 34; radius: 17
                                color: active ? theme.accent : theme.surfaceSubtle
                                HyperIcon {
                                    anchors.centerIn: parent
                                    name: modelData.icon
                                    width: 18; height: 18
                                    color: active ? "#FFFFFF" : theme.textPrimary
                                }
                            }
                            Item { Layout.fillWidth: true }
                            Rectangle {
                                visible: active
                                Layout.preferredWidth: 44; Layout.preferredHeight: 20; radius: 10
                                color: theme.accent
                                Label {
                                    anchors.centerIn: parent
                                    text: "当前"
                                    font.pixelSize: 10
                                    font.weight: Font.DemiBold
                                    color: "#FFFFFF"
                                }
                            }
                        }

                        Label {
                            text: modelData.title
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            color: theme.textPrimary
                        }

                        Label {
                            text: modelData.code
                            font.pixelSize: 11
                            color: active ? theme.accent : theme.textSecondary
                        }
                    }

                    MouseArea {
                        id: modeHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: backend.setPerformanceProfile(modelData.id)
                    }
                }
            }
        }

        // Live Thermal, CPU & Memory Strip
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 92
            radius: 16
            color: theme.bgCard

            GridLayout {
                anchors.fill: parent
                anchors.margins: 18
                columns: 4
                columnSpacing: 16

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Label { text: "CPU 温度"; font.pixelSize: 11; color: theme.textSecondary }
                    Label {
                        text: backend.cpuTempC > 0 ? (backend.cpuTempC.toFixed(1) + " °C") : "--"
                        font.pixelSize: 20; font.weight: Font.DemiBold
                        color: backend.cpuTempC >= 80 ? theme.dangerRed : theme.textPrimary
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Label { text: "平均主频"; font.pixelSize: 11; color: theme.textSecondary }
                    Label {
                        text: backend.cpuFreqGhz > 0 ? (backend.cpuFreqGhz.toFixed(2) + " GHz") : "--"
                        font.pixelSize: 20; font.weight: Font.DemiBold; color: theme.textPrimary
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Label { text: "内存"; font.pixelSize: 11; color: theme.textSecondary }
                    Label {
                        text: backend.memUsagePct + "%  (" + backend.memUsedGb.toFixed(1) + "G)"
                        font.pixelSize: 18; font.weight: Font.DemiBold; color: theme.textPrimary
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Label { text: "EC / 供电"; font.pixelSize: 11; color: theme.textSecondary }
                    Label {
                        text: (backend.rawPerfMode.length > 0 ? backend.rawPerfMode : "--") +
                              (backend.acOnline ? " · AC" : " · DC")
                        font.pixelSize: 18; font.weight: Font.DemiBold; color: theme.accent
                    }
                }
            }
        }

        // Top 5 CPU Processes Card
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: procCol.implicitHeight + 36
            radius: 16
            color: theme.bgCard

            ColumnLayout {
                id: procCol
                anchors.fill: parent
                anchors.margins: 18
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Label {
                        text: "CPU 占用 Top 5"
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        color: theme.textPrimary
                        Layout.fillWidth: true
                    }

                    HyperButton {
                        theme: page.theme
                        text: "刷新"
                        iconName: "refresh"
                        implicitHeight: 30
                        onClicked: backend.refreshTopProcesses()
                    }

                    HyperButton {
                        theme: page.theme
                        text: "任务管理器"
                        iconName: "monitor"
                        implicitHeight: 30
                        onClicked: backend.launchTaskManager()
                    }
                }

                Repeater {
                    model: backend.topProcesses

                    delegate: Rectangle {
                        required property var modelData
                        Layout.fillWidth: true
                        height: 36
                        radius: 10
                        color: theme.surfaceSubtle

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            spacing: 10

                            Rectangle {
                                Layout.preferredWidth: 7; Layout.preferredHeight: 7; radius: 3.5
                                color: modelData.high ? theme.warnAmber : theme.okGreen
                            }

                            Label {
                                text: modelData.name
                                font.pixelSize: 12
                                font.weight: Font.Medium
                                color: theme.textPrimary
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }

                            Label {
                                text: "PID " + modelData.pid
                                font.pixelSize: 11
                                color: theme.textSecondary
                            }

                            Label {
                                text: "CPU " + Number(modelData.cpu).toFixed(1) + "%"
                                font.pixelSize: 12
                                font.weight: modelData.high ? Font.DemiBold : Font.Normal
                                color: modelData.high ? theme.warnAmber : theme.textPrimary
                                Layout.preferredWidth: 88
                                horizontalAlignment: Text.AlignRight
                            }

                            Label {
                                text: "MEM " + Number(modelData.mem).toFixed(1) + "%"
                                font.pixelSize: 11
                                color: theme.textSecondary
                                Layout.preferredWidth: 74
                                horizontalAlignment: Text.AlignRight
                            }
                        }
                    }
                }
            }
        }
    }
}
