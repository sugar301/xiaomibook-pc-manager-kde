// SPDX-License-Identifier: LicenseRef-MITNC-1.0
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: page
    required property var theme
    signal navigateTab(int idx)

    readonly property bool isTall: page.height >= 600

    contentWidth: availableWidth
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
    clip: true

    onIsTallChanged: {
        if (isTall)
            backend.refreshTopProcesses()
    }

    ColumnLayout {
        width: page.availableWidth
        spacing: 14

        // Row 1: 4 Real-time Telemetry Tiles
        RowLayout {
            Layout.fillWidth: true
            spacing: 14

            Repeater {
                model: [
                    {
                        label: "CPU",
                        value: backend.cpuTempC > 0 ? (backend.cpuTempC.toFixed(0) + " °C") : "--",
                        sub: backend.cpuFreqGhz > 0 ? (backend.cpuFreqGhz.toFixed(2) + " GHz") : "--",
                        accentVal: backend.cpuTempC >= 80,
                        tab: 1
                    },
                    {
                        label: "内存",
                        value: backend.memUsagePct + "%",
                        sub: backend.memUsedGb.toFixed(1) + " / " + backend.memTotalGb.toFixed(1) + " GiB",
                        accentVal: false,
                        tab: 1
                    },
                    {
                        label: "电池",
                        value: backend.batteryCapacity + "%",
                        sub: "SOH " + (backend.batterySoh > 0 ? (backend.batterySoh + "%") : "--") +
                             " · " + theme.batteryStatusLabel(backend.batteryStatus),
                        accentVal: false,
                        tab: 2
                    },
                    {
                        label: theme.chargerSubLabel(backend.acOnline),
                        value: theme.chargerLabel(backend.acOnline, backend.chargerWattage,
                                                  backend.chargerHighPower, backend.batteryPowerW),
                        sub: backend.acOnline
                             ? (backend.batteryPowerW > 0.1 ? ("充电 " + backend.batteryPowerW.toFixed(1) + " W") : "交流供电")
                             : (backend.batteryFullWh > 0 ? (backend.batteryFullWh.toFixed(1) + " Wh 满充") : "放电中"),
                        accentVal: !backend.acOnline && backend.batteryPowerW >= 18.0,
                        tab: 2
                    }
                ]

                delegate: Rectangle {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredHeight: page.isTall ? 104 : 96
                    radius: 16
                    color: mHover.containsMouse ? theme.bgCardHover : theme.bgCard
                    scale: mHover.pressed ? 0.99 : 1.0

                    Behavior on color { ColorAnimation { duration: 110 } }
                    Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 18
                        anchors.rightMargin: 18
                        anchors.topMargin: 14
                        anchors.bottomMargin: 14
                        spacing: 2

                        Label {
                            text: modelData.label
                            font.pixelSize: 11
                            color: theme.textSecondary
                        }
                        Label {
                            text: modelData.value
                            font.pixelSize: page.isTall ? 26 : 24
                            font.weight: Font.DemiBold
                            color: modelData.accentVal ? theme.warnAmber : theme.textPrimary
                        }
                        Label {
                            text: modelData.sub
                            font.pixelSize: 11
                            color: theme.textSecondary
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }

                    MouseArea {
                        id: mHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: page.navigateTab(modelData.tab)
                    }
                }
            }
        }

        // Row 2: 2 x 2 Direct Hardware Control Cards (fixed natural height — never stretches into empty voids)
        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 14
            rowSpacing: 14

            // Card 1: Performance Mode
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: page.isTall ? 128 : 124
                radius: 16
                color: theme.bgCard

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 14

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        HyperIcon { name: "gauge"; width: 19; height: 19; color: theme.accent }
                        Label {
                            text: "性能模式"
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            color: theme.textPrimary
                            Layout.fillWidth: true
                        }
                        Label {
                            text: backend.rawPerfMode.length > 0 ? ("EC " + backend.rawPerfMode) : ""
                            font.pixelSize: 11
                            color: theme.textSecondary
                        }
                    }

                    Item { Layout.fillHeight: true }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Repeater {
                            model: [
                                { id: "power-saver", name: "静谧", icon: "leaf" },
                                { id: "balanced",    name: "均衡", icon: "gauge" },
                                { id: "performance", name: "极速", icon: "flame" }
                            ]

                            delegate: Rectangle {
                                required property var modelData
                                readonly property bool active: backend.performanceProfile === modelData.id
                                Layout.fillWidth: true
                                height: 42
                                radius: 12
                                color: active
                                       ? theme.accent
                                       : (pHover.containsMouse ? theme.surfaceHover : theme.surfaceSubtle)
                                scale: pHover.pressed ? 0.97 : 1.0

                                Behavior on color { ColorAnimation { duration: 110 } }
                                Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

                                RowLayout {
                                    anchors.centerIn: parent
                                    spacing: 6
                                    HyperIcon {
                                        name: modelData.icon
                                        width: 16; height: 16
                                        color: active ? "#FFFFFF" : theme.textPrimary
                                    }
                                    Label {
                                        text: modelData.name
                                        font.pixelSize: 13
                                        font.weight: active ? Font.DemiBold : Font.Normal
                                        color: active ? "#FFFFFF" : theme.textPrimary
                                    }
                                }

                                MouseArea {
                                    id: pHover
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.setPerformanceProfile(modelData.id)
                                }
                            }
                        }
                    }
                }
            }

            // Card 2: Battery Charge Limit
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: page.isTall ? 128 : 124
                radius: 16
                color: theme.bgCard

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 14

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        HyperIcon { name: "shield"; width: 19; height: 19; color: theme.accent }
                        Label {
                            text: "充电上限"
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            color: theme.textPrimary
                            Layout.fillWidth: true
                        }
                        Label {
                            text: backend.chargeLimitSupported ? (backend.chargeLimit + "%") : "--"
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            color: theme.accent
                        }
                    }

                    Item { Layout.fillHeight: true }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Repeater {
                            model: backend.chargeLimitMode === "charge-types"
                                   ? [80, 100]
                                   : [60, 80, 90, 100]

                            delegate: Rectangle {
                                required property int modelData
                                readonly property bool active: backend.chargeLimit === modelData
                                Layout.fillWidth: true
                                height: 42
                                radius: 12
                                opacity: backend.chargeLimitSupported && !backend.busy ? 1.0 : 0.45
                                color: active
                                       ? theme.accent
                                       : (bHover.containsMouse ? theme.surfaceHover : theme.surfaceSubtle)
                                scale: bHover.pressed ? 0.97 : 1.0

                                Behavior on color { ColorAnimation { duration: 110 } }
                                Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

                                Label {
                                    anchors.centerIn: parent
                                    text: modelData + "%"
                                    font.pixelSize: 13
                                    font.weight: active ? Font.DemiBold : Font.Normal
                                    color: active ? "#FFFFFF" : theme.textPrimary
                                }

                                MouseArea {
                                    id: bHover
                                    anchors.fill: parent
                                    enabled: backend.chargeLimitSupported && !backend.busy
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.setChargeLimit(modelData)
                                }
                            }
                        }
                    }
                }
            }

            // Card 3: Display Refresh Rate & Projection
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: page.isTall ? 128 : 124
                radius: 16
                color: theme.bgCard

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 14

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        HyperIcon { name: "cast"; width: 19; height: 19; color: theme.accent }
                        Label {
                            text: "屏幕刷新率"
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            color: theme.textPrimary
                            Layout.fillWidth: true
                        }
                        Label {
                            text: backend.displayResolution.length > 0 ? backend.displayResolution : ""
                            font.pixelSize: 11
                            color: theme.textSecondary
                        }
                    }

                    Item { Layout.fillHeight: true }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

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
                                       : (rHover.containsMouse ? theme.surfaceHover : theme.surfaceSubtle)
                                scale: rHover.pressed ? 0.97 : 1.0

                                Behavior on color { ColorAnimation { duration: 110 } }
                                Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

                                Label {
                                    anchors.centerIn: parent
                                    text: modelData.hz + " Hz"
                                    font.pixelSize: 13
                                    font.weight: active ? Font.DemiBold : Font.Normal
                                    color: active ? "#FFFFFF" : theme.textPrimary
                                }

                                MouseArea {
                                    id: rHover
                                    anchors.fill: parent
                                    enabled: !backend.busy && !active
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.setRefreshRate(modelData.modeId)
                                }
                            }
                        }

                        Rectangle {
                            Layout.preferredWidth: 74
                            height: 42
                            radius: 12
                            color: castBtn.containsMouse ? theme.surfaceHover : theme.surfaceSubtle
                            scale: castBtn.pressed ? 0.97 : 1.0

                            Label {
                                anchors.centerIn: parent
                                text: "投屏"
                                font.pixelSize: 13
                                color: theme.textPrimary
                            }

                            MouseArea {
                                id: castBtn
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.launchDisplayProjection()
                            }
                        }
                    }
                }
            }

            // Card 4: One-Click Presets
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: page.isTall ? 128 : 124
                radius: 16
                color: theme.bgCard

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 14

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        HyperIcon {
                            name: "bolt"
                            width: 19; height: 19
                            color: theme.accent
                        }
                        Label {
                            text: "一键方案"
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            color: theme.textPrimary
                            Layout.fillWidth: true
                        }
                        Label {
                            text: theme.profileLabel(backend.performanceProfile) +
                                  (backend.currentRefreshRate > 0 ? (" · " + backend.currentRefreshRate + " Hz") : "")
                            font.pixelSize: 11
                            color: theme.textSecondary
                        }
                    }

                    Item { Layout.fillHeight: true }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        HyperButton {
                            Layout.fillWidth: true
                            implicitHeight: 42
                            cornerRadius: 12
                            theme: page.theme
                            text: "长续航方案"
                            iconName: "leaf"
                            onClicked: backend.applyPowerSavePreset()
                        }

                        HyperButton {
                            Layout.fillWidth: true
                            implicitHeight: 42
                            cornerRadius: 12
                            theme: page.theme
                            text: "高性能方案"
                            iconName: "flame"
                            onClicked: backend.applyPerformancePreset()
                        }
                    }
                }
            }
        }

        // Row 2.5: Expanded Live Monitor & Hardware Summary (auto-revealed when maximized / fullscreen)
        RowLayout {
            visible: page.isTall
            Layout.fillWidth: true
            spacing: 14

            // Left: Top 5 CPU Processes
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.preferredHeight: 264
                radius: 16
                color: theme.bgCard

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 8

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
                            implicitHeight: 28
                            onClicked: backend.refreshTopProcesses()
                        }

                        HyperButton {
                            theme: page.theme
                            text: "任务管理器"
                            iconName: "monitor"
                            implicitHeight: 28
                            onClicked: backend.launchTaskManager()
                        }
                    }

                    Repeater {
                        model: backend.topProcesses

                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredHeight: 31
                            radius: 9
                            color: theme.surfaceSubtle

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                spacing: 8

                                Rectangle {
                                    Layout.preferredWidth: 6; Layout.preferredHeight: 6; radius: 3
                                    color: modelData.high ? theme.warnAmber : theme.okGreen
                                }

                                Label {
                                    text: modelData.name
                                    font.pixelSize: 12
                                    color: theme.textPrimary
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }

                                Label {
                                    text: Number(modelData.cpu).toFixed(1) + "%"
                                    font.pixelSize: 12
                                    font.weight: modelData.high ? Font.DemiBold : Font.Normal
                                    color: modelData.high ? theme.warnAmber : theme.textPrimary
                                    Layout.preferredWidth: 52
                                    horizontalAlignment: Text.AlignRight
                                }

                                Label {
                                    text: Number(modelData.mem).toFixed(1) + "% MEM"
                                    font.pixelSize: 11
                                    color: theme.textSecondary
                                    Layout.preferredWidth: 66
                                    horizontalAlignment: Text.AlignRight
                                }
                            }
                        }
                    }

                    Item { Layout.fillHeight: true }
                }
            }

            // Right: Live Battery & System Telemetry Grid
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.preferredHeight: 264
                radius: 16
                color: theme.bgCard

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: "设备与电池参数"
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            color: theme.textPrimary
                            Layout.fillWidth: true
                        }
                        HyperButton {
                            theme: page.theme
                            text: "复制诊断"
                            iconName: "copy"
                            implicitHeight: 28
                            onClicked: backend.copyDiagnosticReport()
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        columns: 2
                        columnSpacing: 12
                        rowSpacing: 10

                        Repeater {
                            model: [
                                { k: "满充 / 设计容量", v: backend.batteryFullWh.toFixed(1) + " / " + backend.batteryDesignWh.toFixed(1) + " Wh" },
                                { k: "键盘背光 (Fn+F10)", v: backend.kbdBacklightSupported ? theme.kbdBacklightLabel(backend.kbdBacklightMode) : "--" },
                                { k: "供电状态", v: backend.acOnline ? theme.chargerLabel(backend.acOnline, backend.chargerWattage, backend.chargerHighPower, backend.batteryPowerW) : theme.batteryStatusLabel(backend.batteryStatus) },
                                { k: "麦克风状态", v: (backend.micMuted ? "已静音" : "开启") + (backend.micLedAutoSync ? (" · LED=" + backend.micMuteLed) : "") },
                                { k: "BIOS 版本", v: backend.biosVersion },
                                { k: "内核 / 驱动", v: backend.kernelVersion + " · " + backend.wmiDriverName }
                            ]

                            delegate: Rectangle {
                                required property var modelData
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                radius: 10
                                color: theme.surfaceSubtle

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    anchors.topMargin: 8
                                    anchors.bottomMargin: 8
                                    spacing: 2

                                    Label {
                                        text: modelData.k
                                        font.pixelSize: 10
                                        color: theme.textSecondary
                                        Layout.fillWidth: true
                                    }
                                    Label {
                                        text: modelData.v
                                        font.pixelSize: 12
                                        font.weight: Font.Medium
                                        color: theme.textPrimary
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // Row 3: Compact Hardware Strip + Mic Toggle + Direct Tools
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 52
            radius: 14
            color: theme.bgCard

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 18
                anchors.rightMargin: 14
                spacing: 8

                Label {
                    text: backend.productName + "  ·  " + backend.cpuModel + "  ·  Linux " + backend.kernelVersion
                    font.pixelSize: 11
                    color: theme.textSecondary
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                // Keyboard backlight status pill (read-only EC Fn+F10 sync)
                Rectangle {
                    id: kbdPill
                    visible: backend.kbdBacklightSupported && backend.kbdBacklightMode !== "unknown"
                    Layout.preferredWidth: kbdPillRow.implicitWidth + 18
                    Layout.preferredHeight: 32
                    radius: 16
                    readonly property bool lit: backend.kbdBacklightMode === "low" ||
                                                backend.kbdBacklightMode === "high" ||
                                                backend.kbdBacklightMode === "auto"
                    color: lit ? theme.accentSoft : theme.surfaceSubtle

                    RowLayout {
                        id: kbdPillRow
                        anchors.centerIn: parent
                        spacing: 5
                        HyperIcon {
                            name: "keyboard"
                            width: 15; height: 15
                            color: kbdPill.lit ? theme.accent : theme.textSecondary
                        }
                        Label {
                            text: theme.kbdBacklightShortLabel(backend.kbdBacklightMode)
                            font.pixelSize: 11
                            font.weight: kbdPill.lit ? Font.Medium : Font.Normal
                            color: kbdPill.lit ? theme.accent : theme.textSecondary
                        }
                    }
                }

                // Mic mute quick toggle pill
                Rectangle {
                    Layout.preferredWidth: micPillRow.implicitWidth + 20
                    Layout.preferredHeight: 32
                    radius: 16
                    opacity: backend.micControlAvailable && !backend.busy ? 1.0 : 0.45
                    color: backend.micMuted
                           ? theme.accent
                           : (micPillHover.containsMouse ? theme.surfaceHover : theme.surfaceSubtle)

                    Behavior on color { ColorAnimation { duration: 110 } }

                    RowLayout {
                        id: micPillRow
                        anchors.centerIn: parent
                        spacing: 5
                        HyperIcon {
                            name: backend.micMuted ? "mic_off" : "mic"
                            width: 15; height: 15
                            color: backend.micMuted ? "#FFFFFF" : theme.textPrimary
                        }
                        Label {
                            text: backend.micMuted ? "已静音" : "麦克风"
                            font.pixelSize: 11
                            font.weight: backend.micMuted ? Font.DemiBold : Font.Normal
                            color: backend.micMuted ? "#FFFFFF" : theme.textPrimary
                        }
                    }

                    MouseArea {
                        id: micPillHover
                        anchors.fill: parent
                        enabled: backend.micControlAvailable && !backend.busy
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: backend.setMicMuted(!backend.micMuted)
                    }
                }

                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 18
                    color: theme.borderSubtle
                }

                Repeater {
                    model: [
                        { id: "calc",     icon: "calc",     tip: "计算器" },
                        { id: "note",     icon: "note",     tip: "记事本" },
                        { id: "shot",     icon: "scissors", tip: "截屏" },
                        { id: "task",     icon: "monitor",  tip: "任务管理器" },
                        { id: "transfer", icon: "transfer", tip: "互传" },
                        { id: "copy",     icon: "copy",     tip: "复制硬件信息" }
                    ]

                    delegate: Rectangle {
                        required property var modelData
                        Layout.preferredWidth: 32
                        Layout.preferredHeight: 32
                        radius: 16
                        color: footHover.pressed
                               ? theme.surfacePressed
                               : (footHover.containsMouse ? theme.accentSoft : theme.surfaceSubtle)

                        HyperIcon {
                            anchors.centerIn: parent
                            name: modelData.icon
                            width: 16
                            height: 16
                            color: footHover.containsMouse ? theme.accent : theme.textPrimary
                        }

                        MouseArea {
                            id: footHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (modelData.id === "calc") backend.launchCalculator()
                                else if (modelData.id === "note") backend.launchNotepad()
                                else if (modelData.id === "shot") backend.launchScreenshot(false)
                                else if (modelData.id === "task") backend.launchTaskManager()
                                else if (modelData.id === "transfer") backend.launchFileTransfer()
                                else if (modelData.id === "copy") backend.copyDiagnosticReport()
                            }
                        }

                        ToolTip.visible: footHover.containsMouse
                        ToolTip.text: modelData.tip
                    }
                }
            }
        }
    }
}
