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
        spacing: 12

        // Display Refresh Rate & Projection
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: dispCol.implicitHeight + 32
            radius: 16
            color: theme.bgCard

            ColumnLayout {
                id: dispCol
                anchors.fill: parent
                anchors.margins: 16
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Label {
                            text: "屏幕刷新率"
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            color: theme.textPrimary
                            Layout.fillWidth: true
                        }
                        Label {
                            text: backend.displayName.length > 0
                                  ? (backend.displayName + " · " + backend.displayResolution + " @ " + backend.currentRefreshRate + " Hz")
                                  : "未检测到显示输出"
                            font.pixelSize: 12
                            color: theme.textSecondary
                            Layout.fillWidth: true
                        }
                    }

                    Item { Layout.fillWidth: true }

                    HyperButton {
                        theme: page.theme
                        text: "投屏"
                        iconName: "cast"
                        implicitHeight: 30
                        onClicked: backend.launchDisplayProjection()
                    }

                    HyperButton {
                        theme: page.theme
                        text: "刷新"
                        iconName: "refresh"
                        implicitHeight: 30
                        onClicked: backend.refreshDisplay()
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    visible: backend.refreshModes.length > 0

                    Repeater {
                        model: backend.refreshModes

                        delegate: Rectangle {
                            required property var modelData
                            readonly property bool active: modelData.active

                            Layout.fillWidth: true
                            height: 42
                            radius: 12
                            opacity: !backend.busy ? 1.0 : 0.5
                            color: active
                                   ? theme.accent
                                   : (hzHover.containsMouse ? theme.surfaceHover : theme.surfaceSubtle)
                            scale: hzHover.pressed ? 0.97 : 1.0

                            Behavior on color { ColorAnimation { duration: 110 } }
                            Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

                            Label {
                                anchors.centerIn: parent
                                text: modelData.label
                                font.pixelSize: 13
                                font.weight: active ? Font.DemiBold : Font.Normal
                                color: active ? "#FFFFFF" : theme.textPrimary
                            }

                            MouseArea {
                                id: hzHover
                                anchors.fill: parent
                                enabled: !backend.busy && !active
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.setRefreshRate(modelData.modeId)
                            }
                        }
                    }
                }
            }
        }

        // Microphone Mute & Keyboard Backlight side-by-side
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.preferredHeight: 68
                radius: 16
                color: theme.bgCard

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    spacing: 12

                    Rectangle {
                        Layout.preferredWidth: 38
                        Layout.preferredHeight: 38
                        radius: 19
                        color: backend.micMuted ? theme.accent : theme.surfaceSubtle
                        HyperIcon {
                            anchors.centerIn: parent
                            name: backend.micMuted ? "mic_off" : "mic"
                            width: 19; height: 19
                            color: backend.micMuted ? "#FFFFFF" : theme.textPrimary
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Label {
                            text: "麦克风静音"
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            color: theme.textPrimary
                            Layout.fillWidth: true
                        }
                        Label {
                            text: (backend.micMuted ? "已静音" : "开启") +
                                  (backend.micLedAutoSync ? (" · LED=" + backend.micMuteLed) : "")
                            font.pixelSize: 11
                            color: theme.textSecondary
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }
                    }

                    HyperSwitch {
                        theme: page.theme
                        enabled: backend.micControlAvailable && !backend.busy
                        checked: backend.micMuted
                        onToggled: function(val) { backend.setMicMuted(val) }
                    }
                }
            }

            Rectangle {
                id: kbdCard
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.preferredHeight: 68
                radius: 16
                color: theme.bgCard

                readonly property bool kbdLit: backend.kbdBacklightMode === "low" ||
                                               backend.kbdBacklightMode === "high" ||
                                               backend.kbdBacklightMode === "auto"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    spacing: 12

                    Rectangle {
                        Layout.preferredWidth: 38
                        Layout.preferredHeight: 38
                        radius: 19
                        color: kbdCard.kbdLit ? theme.accent : theme.surfaceSubtle
                        HyperIcon {
                            anchors.centerIn: parent
                            name: "keyboard"
                            width: 19; height: 19
                            color: kbdCard.kbdLit ? "#FFFFFF" : theme.textPrimary
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Label {
                            text: "键盘背光"
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            color: theme.textPrimary
                            Layout.fillWidth: true
                        }
                        Label {
                            text: backend.kbdBacklightSupported
                                  ? theme.kbdBacklightLabel(backend.kbdBacklightMode)
                                  : "驱动未上报"
                            font.pixelSize: 11
                            color: kbdCard.kbdLit ? theme.accent : theme.textSecondary
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }
                    }

                    Rectangle {
                        Layout.preferredHeight: 24
                        Layout.preferredWidth: kbdKeyLbl.implicitWidth + 16
                        radius: 12
                        color: theme.surfaceSubtle
                        Label {
                            id: kbdKeyLbl
                            anchors.centerIn: parent
                            text: "Fn+F10"
                            font.pixelSize: 10
                            font.weight: Font.Medium
                            color: theme.textSecondary
                        }
                    }
                }
            }
        }

        // Tools Grid
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: toolsCol.implicitHeight + 32
            radius: 16
            color: theme.bgCard

            ColumnLayout {
                id: toolsCol
                anchors.fill: parent
                anchors.margins: 16
                spacing: 10

                Label {
                    text: "工具"
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    color: theme.textPrimary
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Repeater {
                        model: [
                            { id: "calc",      icon: "calc",     label: "计算器" },
                            { id: "note",      icon: "note",     label: "记事本" },
                            { id: "shot",      icon: "scissors", label: "截屏" },
                            { id: "task",      icon: "monitor",  label: "任务管理器" },
                            { id: "transfer",  icon: "transfer", label: "互传" },
                            { id: "assistant", icon: "sparkle",  label: "快捷助手" }
                        ]

                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredHeight: 60
                            radius: 14
                            color: toolHover.pressed
                                   ? theme.surfacePressed
                                   : (toolHover.containsMouse ? theme.accentSoft : theme.surfaceSubtle)
                            scale: toolHover.pressed ? 0.96 : 1.0

                            Behavior on color { ColorAnimation { duration: 110 } }
                            Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 5
                                HyperIcon {
                                    Layout.alignment: Qt.AlignHCenter
                                    name: modelData.icon
                                    width: 20; height: 20
                                    color: toolHover.containsMouse ? theme.accent : theme.textPrimary
                                }
                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: modelData.label
                                    font.pixelSize: 11
                                    color: toolHover.containsMouse ? theme.accent : theme.textPrimary
                                }
                            }

                            MouseArea {
                                id: toolHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (modelData.id === "calc") backend.launchCalculator()
                                    else if (modelData.id === "note") backend.launchNotepad()
                                    else if (modelData.id === "shot") backend.launchScreenshot(false)
                                    else if (modelData.id === "task") backend.launchTaskManager()
                                    else if (modelData.id === "transfer") backend.launchFileTransfer()
                                    else if (modelData.id === "assistant") backend.launchAssistant()
                                }
                            }
                        }
                    }
                }
            }
        }

        // System Info
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: diagCol.implicitHeight + 30
            radius: 16
            color: theme.bgCard

            ColumnLayout {
                id: diagCol
                anchors.fill: parent
                anchors.margins: 15
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        text: "设备信息"
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        color: theme.textPrimary
                        Layout.fillWidth: true
                    }

                    HyperButton {
                        theme: page.theme
                        text: "复制诊断"
                        iconName: "copy"
                        implicitHeight: 30
                        onClicked: backend.copyDiagnosticReport()
                    }
                }

                Label {
                    text: backend.productName + " · " + backend.cpuModel + "\n" +
                          "Linux " + backend.kernelVersion + " · BIOS " + backend.biosVersion + " · " + backend.wmiDriverName
                    font.pixelSize: 12
                    color: theme.textSecondary
                    wrapMode: Text.WordWrap
                    lineHeight: 1.35
                    Layout.fillWidth: true
                }
            }
        }
    }
}
