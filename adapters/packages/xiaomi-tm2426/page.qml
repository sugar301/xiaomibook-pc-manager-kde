// SPDX-License-Identifier: LicenseRef-MITNC-1.0
//
// Page supplied by the Xiaomi XMCC/MIFS (TM2426) adapter package.
// It runs inside the host application's QML engine as the normal user and
// uses only the host's generic `backend` API. Kernel modules are still
// validated and loaded by the privileged helper.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: page

    // The host replaces this object with its live palette in Loader.onLoaded.
    // A complete dark fallback keeps the page valid during QML construction.
    property var theme: ({
        bgCard: "#1E232F",
        surfaceSubtle: "#262C3B",
        surfaceHover: "#2F374A",
        borderSubtle: "#272E3D",
        textPrimary: "#F1F5F9",
        textSecondary: "#8D99AE",
        accent: "#3B82F6",
        accentSoft: "#243B82F6",
        warnAmber: "#F59E0B"
    })

    readonly property string adapterId: "xiaomi-tm2426"
    readonly property bool active: backend.activeAdapterId === adapterId
    readonly property bool chargeReady: backend.chargeLimitMode === "threshold" && !backend.busy
    readonly property bool micReady: backend.micControlAvailable && !backend.busy

    color: theme.bgCard
    radius: 16
    implicitHeight: content.implicitHeight + 32

    function chargerText() {
        if (!backend.acOnline)
            return "电池供电 " + backend.batteryPowerW.toFixed(1) + " W"
        if (backend.chargerWattage > 0)
            return backend.chargerWattage + " W PD"
        if (backend.chargerHighPower === 1)
            return "≥100 W 适配器"
        if (backend.chargerHighPower === 0)
            return "<100 W 适配器"
        return "已连接"
    }

    function kbdText(mode) {
        if (mode === "off") return "关闭"
        if (mode === "low") return "低亮"
        if (mode === "high") return "高亮"
        if (mode === "auto") return "自适应"
        if (mode === "unknown") return "等待 Fn+F10 同步"
        return "--"
    }

    function rawPerfText() {
        return backend.rawPerfMode.length > 0 ? ("EC " + backend.rawPerfMode) : "--"
    }

    ColumnLayout {
        id: content
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 16
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Rectangle {
                Layout.preferredWidth: 42
                Layout.preferredHeight: 42
                radius: 12
                color: theme.accentSoft
                Label {
                    anchors.centerIn: parent
                    text: "TM"
                    font.pixelSize: 15
                    font.weight: Font.Bold
                    color: theme.accent
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1
                Label {
                    Layout.fillWidth: true
                    text: "TM2426 适配器功能"
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    color: theme.textPrimary
                }
                Label {
                    Layout.fillWidth: true
                    text: "REDMI Book Pro 14 2026 · XMCC/MIFS WMI"
                    font.pixelSize: 11
                    color: theme.textSecondary
                    elide: Text.ElideRight
                }
            }

            Rectangle {
                Layout.preferredHeight: 26
                Layout.preferredWidth: badgeLabel.implicitWidth + 22
                radius: 13
                color: page.active ? theme.accentSoft : theme.surfaceSubtle

                Label {
                    id: badgeLabel
                    anchors.centerIn: parent
                    text: page.active ? "已锁定" : "未锁定"
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    color: page.active ? theme.accent : theme.textSecondary
                }
            }
        }

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: "本页面、显示项和开关来自适配器包内的 page.qml，由应用读取；新增或更新这个包不需要替换主程序。充电控制需要先使用上方的“开启锁定”加载驱动；性能模式和麦克风使用系统接口，未锁定时也可以切换。"
            font.pixelSize: 11
            color: theme.textSecondary
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 8
            rowSpacing: 8

            Repeater {
                model: [
                    { key: "电池健康度", value: backend.batterySoh > 0 ? (backend.batterySoh + "%") : "--" },
                    { key: "供电状态", value: page.chargerText() },
                    { key: "原始性能码", value: page.rawPerfText() },
                    { key: "键盘背光", value: page.kbdText(backend.kbdBacklightMode) }
                ]

                delegate: Rectangle {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredHeight: 60
                    radius: 12
                    color: theme.surfaceSubtle

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        spacing: 1

                        Label {
                            Layout.fillWidth: true
                            text: modelData.key
                            font.pixelSize: 10
                            color: theme.textSecondary
                        }
                        Label {
                            Layout.fillWidth: true
                            text: modelData.value
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            color: theme.textPrimary
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: chargeColumn.implicitHeight + 28
            radius: 14
            color: theme.surfaceSubtle

            ColumnLayout {
                id: chargeColumn
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: 14
                spacing: 9

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Label {
                        Layout.fillWidth: true
                        text: "充电上限"
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        color: theme.textPrimary
                    }
                    Label {
                        text: backend.chargeLimitSupported
                              ? ("当前 " + backend.chargeLimit + "%")
                              : "驱动接口未就绪"
                        font.pixelSize: 11
                        color: backend.chargeLimitSupported ? theme.accent : theme.textSecondary
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Repeater {
                        model: [40, 50, 60, 70, 80, 90, 100]

                        delegate: Rectangle {
                            required property int modelData
                            readonly property bool selected: backend.chargeLimit === modelData

                            Layout.fillWidth: true
                            Layout.preferredHeight: 40
                            radius: 10
                            opacity: page.chargeReady ? 1.0 : 0.45
                            color: selected
                                   ? theme.accent
                                   : (chargeHover.containsMouse ? theme.surfaceHover : theme.bgCard)

                            Label {
                                anchors.centerIn: parent
                                text: modelData + "%"
                                font.pixelSize: 12
                                font.weight: selected ? Font.DemiBold : Font.Normal
                                color: selected ? "#FFFFFF" : theme.textPrimary
                            }

                            MouseArea {
                                id: chargeHover
                                anchors.fill: parent
                                enabled: page.chargeReady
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
                    text: "支持 40–100% 全部七档；80% 同时对应 Long Life 保养模式，100% 对应 Standard。"
                    font.pixelSize: 10
                    color: theme.textSecondary
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: profileColumn.implicitHeight + 28
            radius: 14
            color: theme.surfaceSubtle

            ColumnLayout {
                id: profileColumn
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: 14
                spacing: 9

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Label {
                        Layout.fillWidth: true
                        text: "性能模式"
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        color: theme.textPrimary
                    }
                    Label {
                        text: "PowerProfiles 标准档位"
                        font.pixelSize: 11
                        color: theme.textSecondary
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Repeater {
                        model: [
                            { key: "power-saver", label: "静谧" },
                            { key: "balanced", label: "均衡" },
                            { key: "performance", label: "极速" }
                        ]

                        delegate: Rectangle {
                            required property var modelData
                            readonly property bool selected: backend.performanceProfile === modelData.key

                            Layout.fillWidth: true
                            Layout.preferredHeight: 40
                            radius: 10
                            color: selected
                                   ? theme.accent
                                   : (profileHover.containsMouse ? theme.surfaceHover : theme.bgCard)

                            Label {
                                anchors.centerIn: parent
                                text: modelData.label
                                font.pixelSize: 13
                                font.weight: selected ? Font.DemiBold : Font.Normal
                                color: selected ? "#FFFFFF" : theme.textPrimary
                            }

                            MouseArea {
                                id: profileHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.setPerformanceProfile(modelData.key)
                            }
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: "支持 low-power / balanced / performance；Fn+K 切换时驱动会同步 platform_profile。"
                    font.pixelSize: 10
                    color: theme.textSecondary
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: micColumn.implicitHeight + 28
            radius: 14
            color: theme.surfaceSubtle

            ColumnLayout {
                id: micColumn
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: 14
                spacing: 9

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Label {
                            text: "麦克风静音"
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            color: theme.textPrimary
                        }
                        Label {
                            Layout.fillWidth: true
                            text: (backend.micMuted ? "已静音" : "正在拾音")
                                  + (backend.micLedAutoSync
                                     ? (" · 硬件灯 " + backend.micMuteLed)
                                     : "")
                            font.pixelSize: 10
                            color: theme.textSecondary
                            elide: Text.ElideRight
                        }
                    }

                    Rectangle {
                        Layout.preferredHeight: 36
                        Layout.preferredWidth: micButtonLabel.implicitWidth + 28
                        radius: 18
                        opacity: page.micReady ? 1.0 : 0.45
                        color: backend.micMuted ? theme.accent : theme.bgCard

                        Label {
                            id: micButtonLabel
                            anchors.centerIn: parent
                            text: backend.micMuted ? "取消静音" : "静音"
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            color: backend.micMuted ? "#FFFFFF" : theme.textPrimary
                        }

                        MouseArea {
                            anchors.fill: parent
                            enabled: page.micReady
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.setMicMuted(!backend.micMuted)
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: "静音由 PipeWire（wpctl）完成；驱动注册的 xiaomi::micmute LED "
                          + "会在静音时自动点亮。"
                    font.pixelSize: 10
                    color: theme.textSecondary
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: "驱动 " + backend.wmiDriverName
                      + " · 内核 " + backend.kernelVersion
                      + (page.active ? " · 已锁定" : " · 未锁定（仅充电控制不可用）")
                font.pixelSize: 10
                color: page.active ? theme.textSecondary : theme.warnAmber
            }

            Rectangle {
                Layout.preferredHeight: 30
                Layout.preferredWidth: refreshLabel.implicitWidth + 24
                radius: 15
                color: refreshHover.containsMouse ? theme.surfaceHover : theme.bgCard
                border.width: 1
                border.color: theme.borderSubtle

                Label {
                    id: refreshLabel
                    anchors.centerIn: parent
                    text: "刷新数据"
                    font.pixelSize: 11
                    color: theme.textPrimary
                }

                MouseArea {
                    id: refreshHover
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: backend.refreshNow()
                }
            }
        }
    }
}
