// SPDX-License-Identifier: LicenseRef-MITNC-1.0
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Window {
    id: panel
    required property var theme

    width: 348
    height: 516
    minimumWidth: 348
    maximumWidth: 348
    minimumHeight: 516
    maximumHeight: 516
    visible: false
    title: "小米电脑管家 · 快捷控制"
    flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    color: "transparent"

    signal openMainRequested(int tabIndex)

    onActiveChanged: {
        if (!active && visible && !backend.busy && !dragArea.pressed)
            hideTimer.restart()
    }

    Timer {
        id: hideTimer
        interval: 120
        onTriggered: {
            if (!panel.active && panel.visible && !backend.busy && !dragArea.pressed) {
                windowController.saveQuickPanelPosition()
                panel.hide()
            }
        }
    }

    onVisibleChanged: {
        if (visible) {
            hideTimer.stop()
            card.forceActiveFocus()
            backend.refreshNow()
            backend.refreshDisplay()
        }
    }

    // Rounded frosted card shell (HyperOS Quick Panel — Screenshot 1)
    Rectangle {
        id: card
        anchors.fill: parent
        anchors.margins: 4
        radius: 22
        color: theme.panelBg
        border.color: theme.borderSubtle
        border.width: 1
        focus: true
        Keys.onEscapePressed: {
            windowController.saveQuickPanelPosition()
            panel.hide()
        }

        // Top drag zone — persists exact dragged position via LayerShellQt / QSettings
        MouseArea {
            id: dragArea
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 66
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor

            property real startX: 0
            property real startY: 0

            onPressed: function(mouse) {
                startX = mouse.x
                startY = mouse.y
            }

            onPositionChanged: function(mouse) {
                if (pressed) {
                    var dx = Math.round(mouse.x - startX)
                    var dy = Math.round(mouse.y - startY)
                    if (dx !== 0 || dy !== 0)
                        windowController.dragQuickPanel(dx, dy)
                }
            }

            onReleased: windowController.saveQuickPanelPosition()
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 14

            // Top User Header (Screenshot 1: avatar + name/subtitle + single gear icon)
            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                Rectangle {
                    width: 40
                    height: 40
                    radius: 20
                    clip: true
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: "#4C8CFF" }
                        GradientStop { position: 1.0; color: "#7C6BFF" }
                    }

                    Image {
                        anchors.fill: parent
                        visible: backend.userAvatarPath.length > 0
                        source: backend.userAvatarPath
                        fillMode: Image.PreserveAspectCrop
                        smooth: true
                    }

                    Label {
                        anchors.centerIn: parent
                        visible: backend.userAvatarPath.length === 0
                        text: backend.userName.length > 0 ? backend.userName.charAt(0).toUpperCase() : "M"
                        font.pixelSize: 16
                        font.bold: true
                        color: "#FFFFFF"
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Label {
                        text: backend.userName
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        color: theme.textPrimary
                    }
                    Label {
                        text: backend.productName + " · " + backend.batteryCapacity + "%"
                        font.pixelSize: 11
                        color: theme.textSecondary
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }

                // Single clean Settings Gear (matching Screenshot 1)
                Rectangle {
                    width: 34
                    height: 34
                    radius: 17
                    color: gearHover.containsMouse ? theme.circleIdleHover : "transparent"

                    HyperIcon {
                        anchors.centerIn: parent
                        name: "gear"
                        width: 20
                        height: 20
                        color: theme.textPrimary
                    }

                    MouseArea {
                        id: gearHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            panel.hide()
                            panel.openMainRequested(0)
                        }
                    }

                    ToolTip.visible: gearHover.containsMouse
                    ToolTip.text: "打开小米电脑管家"
                }
            }

            // Two borderless elevated Action Pills ("投屏" | "互传" — Screenshot 1)
            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Rectangle {
                    Layout.fillWidth: true
                    height: 46
                    radius: 14
                    color: castHover.pressed ? theme.surfacePressed : (castHover.containsMouse ? theme.bgCardHover : theme.bgCard)
                    scale: castHover.pressed ? 0.97 : 1.0
                    Behavior on color { ColorAnimation { duration: 110 } }
                    Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

                    RowLayout {
                        anchors.centerIn: parent
                        spacing: 8
                        HyperIcon { name: "cast"; width: 19; height: 19; color: theme.textPrimary }
                        Label {
                            text: "投屏"
                            font.pixelSize: 13
                            font.weight: Font.Medium
                            color: theme.textPrimary
                        }
                    }

                    MouseArea {
                        id: castHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            panel.hide()
                            backend.launchDisplayProjection()
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    height: 46
                    radius: 14
                    color: transHover.pressed ? theme.surfacePressed : (transHover.containsMouse ? theme.bgCardHover : theme.bgCard)
                    scale: transHover.pressed ? 0.97 : 1.0
                    Behavior on color { ColorAnimation { duration: 110 } }
                    Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

                    RowLayout {
                        anchors.centerIn: parent
                        spacing: 8
                        HyperIcon { name: "transfer"; width: 19; height: 19; color: theme.textPrimary }
                        Label {
                            text: "互传"
                            font.pixelSize: 13
                            font.weight: Font.Medium
                            color: theme.textPrimary
                        }
                    }

                    MouseArea {
                        id: transHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: backend.launchFileTransfer()
                    }
                }
            }

            // Borderless Hardware Telemetry Capsule (matching Screenshot 1 middle pill strip)
            Rectangle {
                Layout.fillWidth: true
                height: 50
                radius: 14
                color: theme.bgCard

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 4

                    Repeater {
                        model: [
                            {
                                text: backend.cpuTempC > 0 ? (backend.cpuTempC.toFixed(0) + "°C") : "--",
                                sub: "CPU",
                                tab: 1
                            },
                            {
                                text: theme.chargerShortLabel(backend.acOnline, backend.chargerWattage,
                                                              backend.chargerHighPower, backend.batteryPowerW),
                                sub: theme.chargerSubLabel(backend.acOnline),
                                tab: 2
                            },
                            {
                                text: backend.chargeLimitSupported ? (backend.chargeLimit + "%") : "--",
                                sub: "养护",
                                tab: 2
                            },
                            {
                                text: backend.currentRefreshRate > 0 ? (backend.currentRefreshRate + "Hz") : "--",
                                sub: "刷新率",
                                tab: 3
                            }
                        ]

                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredHeight: 38
                            radius: 10
                            color: statHover.containsMouse ? theme.surfaceSubtle : "transparent"

                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 0
                                Label {
                                    text: modelData.text
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                    color: theme.textPrimary
                                    Layout.alignment: Qt.AlignHCenter
                                }
                                Label {
                                    text: modelData.sub
                                    font.pixelSize: 10
                                    color: theme.textSecondary
                                    Layout.alignment: Qt.AlignHCenter
                                }
                            }

                            MouseArea {
                                id: statHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    panel.hide()
                                    panel.openMainRequested(modelData.tab)
                                }
                            }
                        }
                    }
                }
            }

            // 3 x 4 Borderless Circular HyperOS Quick Grid (exact rhythm of Screenshot 1)
            GridLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                columns: 4
                columnSpacing: 8
                rowSpacing: 14

                Repeater {
                    model: [
                        { id: "quiet",     icon: "leaf",    label: "静谧省电", active: backend.performanceProfile === "power-saver" },
                        { id: "balanced",  icon: "gauge",   label: "均衡模式", active: backend.performanceProfile === "balanced" },
                        { id: "perf",      icon: "flame",   label: "极速释放", active: backend.performanceProfile === "performance" },
                        { id: "optimize",  icon: "bolt",    label: "系统优化", active: false },

                        { id: "charge80",  icon: "shield",  label: "80%养护",  active: backend.chargeLimitSupported && backend.chargeLimit < 100 },
                        { id: "refresh",   icon: "refresh", label: backend.currentRefreshRate > 0 ? (backend.currentRefreshRate + "Hz") : "刷新率", active: backend.highRefreshActive },
                        { id: "mic",       icon: backend.micMuted ? "mic_off" : "mic", label: backend.micMuted ? "已静音" : "麦静音", active: backend.micMuted },
                        { id: "assistant", icon: "sparkle", label: "快捷助手", active: false },

                        { id: "calc",      icon: "calc",    label: "计算器",   active: false },
                        { id: "note",      icon: "note",    label: "记事本",   active: false },
                        { id: "shot",      icon: "scissors",label: "截屏",     active: false },
                        { id: "taskmgr",   icon: "monitor", label: "任务管理器", active: false }
                    ]

                    delegate: Item {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredHeight: 76

                        ColumnLayout {
                            anchors.centerIn: parent
                            spacing: 7

                            Rectangle {
                                Layout.alignment: Qt.AlignHCenter
                                width: 52
                                height: 52
                                radius: 26
                                color: modelData.active
                                       ? (tileHover.pressed ? theme.accentPressed : theme.accent)
                                       : (tileHover.pressed ? theme.surfacePressed : (tileHover.containsMouse ? theme.circleIdleHover : theme.circleIdle))
                                scale: tileHover.pressed ? 0.93 : 1.0

                                Behavior on color { ColorAnimation { duration: 120 } }
                                Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

                                HyperIcon {
                                    anchors.centerIn: parent
                                    name: modelData.icon
                                    width: 22
                                    height: 22
                                    color: modelData.active ? "#FFFFFF" : theme.textPrimary
                                }

                                MouseArea {
                                    id: tileHover
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        var act = modelData.id
                                        if (act === "quiet") {
                                            backend.setPerformanceProfile("power-saver")
                                        } else if (act === "balanced") {
                                            backend.setPerformanceProfile("balanced")
                                        } else if (act === "perf") {
                                            backend.setPerformanceProfile("performance")
                                        } else if (act === "optimize") {
                                            backend.refreshTopProcesses()
                                            panel.hide()
                                            panel.openMainRequested(1)
                                        } else if (act === "charge80") {
                                            backend.toggleChargeProtection()
                                        } else if (act === "refresh") {
                                            backend.toggleRefreshRate()
                                        } else if (act === "mic") {
                                            backend.setMicMuted(!backend.micMuted)
                                        } else if (act === "assistant") {
                                            panel.hide()
                                            backend.launchAssistant()
                                        } else if (act === "calc") {
                                            panel.hide()
                                            backend.launchCalculator()
                                        } else if (act === "note") {
                                            panel.hide()
                                            backend.launchNotepad()
                                        } else if (act === "shot") {
                                            panel.hide()
                                            backend.launchScreenshot(true)
                                        } else if (act === "taskmgr") {
                                            panel.hide()
                                            backend.launchTaskManager()
                                        }
                                    }
                                }
                            }

                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                text: modelData.label
                                font.pixelSize: 11
                                color: modelData.active ? theme.accent : theme.textSecondary
                            }
                        }
                    }
                }
            }
        }

        // On-demand floating status pill inside Quick Panel
        Rectangle {
            id: qpToast
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 12
            height: 28
            width: Math.min(parent.width - 32, qpToastLbl.implicitWidth + 24)
            radius: 14
            color: theme.isDark ? "#2C3548" : "#181C25"
            opacity: 0
            visible: opacity > 0.01

            Behavior on opacity { NumberAnimation { duration: 150 } }

            Label {
                id: qpToastLbl
                anchors.centerIn: parent
                text: backend.statusMessage
                font.pixelSize: 11
                color: "#FFFFFF"
            }

            Timer {
                id: qpToastTimer
                interval: 2000
                onTriggered: qpToast.opacity = 0
            }
        }
    }

    Connections {
        target: backend
        function onStatusMessageChanged() {
            if (panel.visible && backend.statusMessage.length > 0) {
                qpToast.opacity = 0.94
                qpToastTimer.restart()
            }
        }
    }
}
