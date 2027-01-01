// SPDX-License-Identifier: LicenseRef-MITNC-1.0
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: root
    objectName: "mainWindow"
    width: 920
    height: 540
    minimumWidth: 820
    minimumHeight: 500
    visible: true
    title: "小米电脑管家"
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"

    SystemPalette { id: sysPal; colorGroup: SystemPalette.Active }

    property string themeMode: "auto"
    readonly property bool isDark: themeMode === "dark"
                                   ? true
                                   : (themeMode === "light" ? false : sysPal.window.hslLightness < 0.5)
    readonly property bool isMaximized: root.visibility === Window.Maximized
    readonly property bool isFullScreen: root.visibility === Window.FullScreen
    readonly property bool isEdgeToEdge: isMaximized || isFullScreen
    readonly property bool expandedSidebar: root.width >= 1120
    readonly property int windowRadius: isEdgeToEdge ? 0 : 14

    // Refined Xiaomi HyperOS PC Manager palette
    readonly property color bgBase: isDark ? "#13161D" : "#F3F5F9"
    readonly property color bgSidebar: isDark ? "#181C25" : "#F8F9FC"
    readonly property color panelBg: isDark ? "#1A1F2A" : "#EEF2F8"
    readonly property color bgCard: isDark ? "#1E232F" : "#FFFFFF"
    readonly property color bgCardHover: isDark ? "#242B3A" : "#F7FAFF"
    readonly property color surfaceSubtle: isDark ? "#262C3B" : "#EFF2F7"
    readonly property color surfaceHover: isDark ? "#2F374A" : "#E5ECF7"
    readonly property color surfacePressed: isDark ? "#384259" : "#D9E4F5"
    readonly property color circleIdle: isDark ? "#252B39" : "#FFFFFF"
    readonly property color circleIdleHover: isDark ? "#2F374A" : "#F0F5FF"
    readonly property color borderSubtle: isDark ? "#272E3D" : "#E5EAF2"
    readonly property color switchTrackOff: isDark ? "#343D52" : "#D1D8E5"
    readonly property color textPrimary: isDark ? "#F1F5F9" : "#161B26"
    readonly property color textSecondary: isDark ? "#8D99AE" : "#6B768A"
    readonly property color accent: isDark ? "#3B82F6" : "#2B73FF"
    readonly property color accentHover: isDark ? "#4F8FF7" : "#1F66F0"
    readonly property color accentPressed: isDark ? "#2563EB" : "#1856D6"
    readonly property color accentSoft: isDark ? "#243B82F6" : "#EBF2FF"
    readonly property color okGreen: "#22C55E"
    readonly property color warnAmber: "#F59E0B"
    readonly property color dangerRed: "#EF4444"

    property int currentTab: 0
    readonly property var tabTitles: ["总览", "性能与进程", "电池", "硬件与工具", "适配"]

    function profileLabel(p) {
        if (p === "power-saver") return "静谧"
        if (p === "performance") return "极速"
        return "均衡"
    }

    function batteryStatusLabel(s) {
        if (s === "Charging") return "充电中"
        if (s === "Discharging") return "电池供电"
        if (s === "Full") return "已充满"
        if (s === "Not charging") return "养护暂停"
        return s
    }

    function kbdBacklightLabel(m) {
        if (m === "off") return "关闭"
        if (m === "low") return "低亮"
        if (m === "high") return "高亮"
        if (m === "auto") return "自适应"
        if (m === "unknown") return "按 Fn+F10 同步"
        return "--"
    }

    function kbdBacklightShortLabel(m) {
        if (m === "off") return "背光关"
        if (m === "low") return "背光低亮"
        if (m === "high") return "背光高亮"
        if (m === "auto") return "背光自适应"
        return "键盘背光"
    }

    function chargerLabel(acOnline, wattage, highPower, batteryPowerW) {
        if (!acOnline)
            return batteryPowerW.toFixed(1) + " W"
        if (wattage > 0)
            return wattage + " W PD"
        if (highPower > 0)
            return "≥100W"
        if (highPower === 0)
            return "<100W"
        return "已连接"
    }

    function chargerShortLabel(acOnline, wattage, highPower, batteryPowerW) {
        if (!acOnline)
            return batteryPowerW.toFixed(1) + "W"
        if (wattage > 0)
            return wattage + "W"
        if (highPower > 0)
            return "≥100W"
        if (highPower === 0)
            return "<100W"
        return "已连接"
    }

    function chargerSubLabel(acOnline) {
        return acOnline ? "适配器" : "电池功耗"
    }

    function openTab(idx) {
        currentTab = idx
        if (idx === 1)
            backend.refreshTopProcesses()
        root.show()
        root.raise()
        root.requestActivate()
    }

    function toggleQuickPanel() {
        if (typeof windowController !== "undefined" && windowController) {
            windowController.toggleQuickPanel()
        } else if (quickPanel.visible) {
            quickPanel.hide()
        } else {
            quickPanel.show()
            quickPanel.raise()
            quickPanel.requestActivate()
        }
    }

    Shortcut {
        sequences: [StandardKey.FullScreen, "F11"]
        onActivated: root.isFullScreen ? root.showNormal() : root.showFullScreen()
    }

    Shortcut {
        sequence: "Escape"
        enabled: root.isFullScreen
        onActivated: root.showNormal()
    }

    // Companion HyperOS Quick Control Panel
    QuickPanel {
        id: quickPanel
        objectName: "quickPanel"
        theme: root
        onOpenMainRequested: function(tabIndex) {
            root.openTab(tabIndex)
        }
    }

    // Frameless rounded window frame (flush corners when maximized/fullscreen)
    Rectangle {
        id: windowShell
        anchors.fill: parent
        radius: root.windowRadius
        color: root.bgBase
        border.color: root.borderSubtle
        border.width: root.isEdgeToEdge ? 0 : 1
        clip: true

        RowLayout {
            anchors.fill: parent
            spacing: 0

            // Responsive HyperOS sidebar (72px rail when compact, 188px full sidebar when wide)
            Rectangle {
                id: sidebar
                Layout.fillHeight: true
                Layout.preferredWidth: root.expandedSidebar ? 188 : 72
                color: root.bgSidebar
                radius: root.windowRadius

                Behavior on Layout.preferredWidth {
                    NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
                }

                // Rectangle has one radius for all corners. Fill the two right
                // corners so only the window's outer-left corners stay rounded;
                // without these, the sidebar paints square corners over the
                // rounded frameless window shell.
                Rectangle {
                    visible: root.windowRadius > 0
                    z: -1
                    anchors.top: parent.top
                    anchors.right: parent.right
                    width: root.windowRadius
                    height: root.windowRadius
                    color: root.bgSidebar
                }
                Rectangle {
                    visible: root.windowRadius > 0
                    z: -1
                    anchors.bottom: parent.bottom
                    anchors.right: parent.right
                    width: root.windowRadius
                    height: root.windowRadius
                    color: root.bgSidebar
                }

                Rectangle {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: 1
                    color: root.borderSubtle
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.topMargin: 16
                    anchors.bottomMargin: 14
                    anchors.leftMargin: root.expandedSidebar ? 12 : 6
                    anchors.rightMargin: root.expandedSidebar ? 12 : 6
                    spacing: 4

                    // Brand Header (orb only in compact rail, orb + app title in wide sidebar)
                    Item {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 34
                        Layout.bottomMargin: 14

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: root.expandedSidebar ? 6 : 0
                            spacing: 10

                            Item {
                                Layout.alignment: root.expandedSidebar ? Qt.AlignVCenter : Qt.AlignCenter
                                Layout.fillWidth: !root.expandedSidebar
                                Layout.preferredWidth: 28
                                Layout.preferredHeight: 28

                                HyperOrbLogo {
                                    anchors.centerIn: parent
                                    size: root.expandedSidebar ? 26 : 28
                                }
                            }

                            Label {
                                visible: root.expandedSidebar
                                text: "小米电脑管家"
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                                color: root.textPrimary
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            onPressed: root.startSystemMove()
                            onDoubleClicked: root.isEdgeToEdge ? root.showNormal() : root.showMaximized()
                        }
                    }

                    Repeater {
                        model: [
                            { shortTitle: "总览", fullTitle: "设备总览", icon: "laptop" },
                            { shortTitle: "优化", fullTitle: "性能与进程", icon: "bolt" },
                            { shortTitle: "电池", fullTitle: "电池养护", icon: "shield" },
                            { shortTitle: "硬件", fullTitle: "硬件与工具", icon: "tune" },
                            { shortTitle: "适配", fullTitle: "适配器与内核控制", icon: "gear" }
                        ]

                        delegate: Rectangle {
                            required property int index
                            required property var modelData
                            readonly property bool selected: root.currentTab === index

                            Layout.fillWidth: true
                            Layout.preferredHeight: root.expandedSidebar ? 42 : 54
                            radius: 12
                            color: selected && root.expandedSidebar
                                   ? root.accentSoft
                                   : (navHover.containsMouse ? root.surfaceSubtle : "transparent")

                            Behavior on color { ColorAnimation { duration: 110 } }

                            Rectangle {
                                visible: selected
                                width: 3
                                height: 18
                                radius: 1.5
                                anchors.left: parent.left
                                anchors.verticalCenter: parent.verticalCenter
                                color: root.accent
                            }

                            // Compact rail layout (icon over label)
                            ColumnLayout {
                                visible: !root.expandedSidebar
                                anchors.centerIn: parent
                                spacing: 4

                                HyperIcon {
                                    Layout.alignment: Qt.AlignHCenter
                                    name: modelData.icon
                                    width: 20
                                    height: 20
                                    color: selected ? root.accent : root.textSecondary
                                }

                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: modelData.shortTitle
                                    font.pixelSize: 11
                                    font.weight: selected ? Font.DemiBold : Font.Normal
                                    color: selected ? root.accent : root.textSecondary
                                }
                            }

                            // Expanded sidebar layout (icon + full label)
                            RowLayout {
                                visible: root.expandedSidebar
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: 12
                                spacing: 11

                                HyperIcon {
                                    name: modelData.icon
                                    width: 19
                                    height: 19
                                    color: selected ? root.accent : root.textSecondary
                                }

                                Label {
                                    text: modelData.fullTitle
                                    font.pixelSize: 13
                                    font.weight: selected ? Font.DemiBold : Font.Normal
                                    color: selected ? root.accent : root.textPrimary
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }
                            }

                            MouseArea {
                                id: navHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    root.currentTab = index
                                    if (index === 1)
                                        backend.refreshTopProcesses()
                                }
                            }
                        }
                    }

                    Item { Layout.fillHeight: true }

                    // Quick Panel shortcut
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: root.expandedSidebar ? 40 : 46
                        radius: 12
                        color: qpHover.containsMouse ? root.surfaceSubtle : "transparent"

                        ColumnLayout {
                            visible: !root.expandedSidebar
                            anchors.centerIn: parent
                            spacing: 3
                            HyperIcon {
                                Layout.alignment: Qt.AlignHCenter
                                name: "panel"
                                width: 18
                                height: 18
                                color: quickPanel.visible ? root.accent : root.textSecondary
                            }
                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                text: "浮窗"
                                font.pixelSize: 10
                                color: quickPanel.visible ? root.accent : root.textSecondary
                            }
                        }

                        RowLayout {
                            visible: root.expandedSidebar
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 12
                            spacing: 11
                            HyperIcon {
                                name: "panel"
                                width: 18
                                height: 18
                                color: quickPanel.visible ? root.accent : root.textSecondary
                            }
                            Label {
                                text: "快捷浮窗"
                                font.pixelSize: 13
                                color: quickPanel.visible ? root.accent : root.textSecondary
                                Layout.fillWidth: true
                            }
                        }

                        MouseArea {
                            id: qpHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.toggleQuickPanel()
                        }
                    }

                    // Bottom User Profile (compact vertical vs expanded horizontal)
                    Item {
                        Layout.fillWidth: true
                        Layout.preferredHeight: root.expandedSidebar ? 44 : 50
                        Layout.topMargin: 6

                        ColumnLayout {
                            visible: !root.expandedSidebar
                            anchors.centerIn: parent
                            spacing: 4

                            Rectangle {
                                Layout.alignment: Qt.AlignHCenter
                                width: 30; height: 30; radius: 15; clip: true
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
                                    font.pixelSize: 12; font.bold: true; color: "#FFFFFF"
                                }
                                Rectangle {
                                    width: 8; height: 8; radius: 4
                                    anchors.right: parent.right; anchors.bottom: parent.bottom
                                    color: backend.activeAdapterId.length > 0 ? root.okGreen : root.warnAmber
                                    border.color: root.bgSidebar; border.width: 1.5
                                }
                            }

                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                Layout.maximumWidth: 60
                                text: backend.userName
                                font.pixelSize: 10
                                color: root.textSecondary
                                elide: Text.ElideRight
                            }
                        }

                        RowLayout {
                            visible: root.expandedSidebar
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 8
                            spacing: 10

                            Rectangle {
                                Layout.preferredWidth: 32; Layout.preferredHeight: 32; radius: 16; clip: true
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
                                    font.pixelSize: 13; font.bold: true; color: "#FFFFFF"
                                }
                                Rectangle {
                                    width: 8; height: 8; radius: 4
                                    anchors.right: parent.right; anchors.bottom: parent.bottom
                                    color: backend.activeAdapterId.length > 0 ? root.okGreen : root.warnAmber
                                    border.color: root.bgSidebar; border.width: 1.5
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                Label {
                                    text: backend.userName
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                    color: root.textPrimary
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }
                                Label {
                                    text: backend.hostName
                                    font.pixelSize: 10
                                    color: root.textSecondary
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }
            }

            // Right content column
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                // Single integrated draggable titlebar
                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 46

                    MouseArea {
                        anchors.fill: parent
                        onPressed: root.startSystemMove()
                        onDoubleClicked: {
                            if (root.isEdgeToEdge) root.showNormal()
                            else root.showMaximized()
                        }
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: root.expandedSidebar ? 28 : 24
                        anchors.rightMargin: 14
                        spacing: 8

                        Label {
                            text: root.tabTitles[root.currentTab]
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            color: root.textPrimary
                        }

                        Rectangle {
                            Layout.preferredHeight: 20
                            Layout.preferredWidth: drvRow.implicitWidth + 14
                            radius: 10
                            color: root.surfaceSubtle

                            RowLayout {
                                id: drvRow
                                anchors.centerIn: parent
                                spacing: 5
                                Rectangle {
                                    Layout.preferredWidth: 6
                                    Layout.preferredHeight: 6
                                    radius: 3
                                    color: backend.kernelControlState === "locked" ? root.okGreen
                                         : backend.kernelControlState === "incompatible" ? root.dangerRed
                                         : root.warnAmber
                                }
                                Label {
                                    text: backend.kernelControlState === "locked" ? "内核已锁定"
                                        : (backend.wmiDriverName === "未加载" ? "驱动未加载" : "原厂驱动")
                                    font.pixelSize: 10
                                    color: root.textSecondary
                                }
                            }
                        }

                        Item { Layout.fillWidth: true }

                        // Theme toggle
                        Rectangle {
                            Layout.preferredWidth: 28; Layout.preferredHeight: 28; radius: 14
                            color: themeHover.containsMouse ? root.surfaceSubtle : "transparent"

                            HyperIcon {
                                anchors.centerIn: parent
                                name: root.isDark ? "sun" : "moon"
                                width: 16; height: 16
                                color: root.textSecondary
                            }

                            MouseArea {
                                id: themeHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.themeMode = root.isDark ? "light" : "dark"
                            }

                            ToolTip.visible: themeHover.containsMouse
                            ToolTip.text: root.isDark ? "浅色" : "深色"
                        }

                        // Window Minimize / Maximize / Close
                        Rectangle {
                            Layout.preferredWidth: 28; Layout.preferredHeight: 28; radius: 14
                            color: minHover.containsMouse ? root.surfaceSubtle : "transparent"
                            HyperIcon { anchors.centerIn: parent; name: "min"; width: 16; height: 16; color: root.textSecondary }
                            MouseArea {
                                id: minHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.showMinimized()
                            }
                        }

                        Rectangle {
                            Layout.preferredWidth: 28; Layout.preferredHeight: 28; radius: 14
                            color: maxHover.containsMouse ? root.surfaceSubtle : "transparent"
                            HyperIcon {
                                anchors.centerIn: parent
                                name: root.isEdgeToEdge ? "restore" : "max"
                                width: 15; height: 15
                                color: root.textSecondary
                            }
                            MouseArea {
                                id: maxHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.isEdgeToEdge ? root.showNormal() : root.showMaximized()
                            }
                        }

                        Rectangle {
                            Layout.preferredWidth: 28; Layout.preferredHeight: 28; radius: 14
                            color: closeHover.containsMouse ? root.dangerRed : "transparent"
                            HyperIcon {
                                anchors.centerIn: parent
                                name: "close"
                                width: 16; height: 16
                                color: closeHover.containsMouse ? "#FFFFFF" : root.textSecondary
                            }
                            MouseArea {
                                id: closeHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.close()
                            }
                        }
                    }
                }

                // Active page container — centered max-width canvas on wide/maximized/fullscreen displays
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    StackLayout {
                        readonly property real sidePad: root.expandedSidebar ? 32 : 24
                        width: Math.min(parent.width - sidePad * 2, 1160)
                        height: parent.height - 22
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: 2
                        currentIndex: root.currentTab

                        OverviewPage {
                            theme: root
                            onNavigateTab: function(idx) { root.openTab(idx) }
                        }
                        PerformancePage { theme: root }
                        BatteryPage { theme: root }
                        HardwarePage { theme: root }
                        AdaptersPage { theme: root }
                    }

                    // Floating Toast
                    Rectangle {
                        id: toast
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 16
                        height: 34
                        width: Math.min(parent.width - 48, toastLabel.implicitWidth + 32)
                        radius: 17
                        color: root.isDark ? "#2B3345" : "#181C25"
                        opacity: 0
                        visible: opacity > 0.01

                        Behavior on opacity { NumberAnimation { duration: 160 } }

                        Label {
                            id: toastLabel
                            anchors.centerIn: parent
                            color: "#FFFFFF"
                            font.pixelSize: 12
                            text: backend.statusMessage
                        }

                        Timer {
                            id: toastTimer
                            interval: 2400
                            onTriggered: toast.opacity = 0
                        }
                    }
                }
            }
        }

        // Subtle Wayland/X11 frameless window resize handles
        MouseArea {
            visible: !root.isEdgeToEdge
            anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom
            width: 5; cursorShape: Qt.SizeHorCursor
            onPressed: root.startSystemResize(Qt.LeftEdge)
        }
        MouseArea {
            visible: !root.isEdgeToEdge
            anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom
            width: 5; cursorShape: Qt.SizeHorCursor
            onPressed: root.startSystemResize(Qt.RightEdge)
        }
        MouseArea {
            visible: !root.isEdgeToEdge
            anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
            height: 5; cursorShape: Qt.SizeVerCursor
            onPressed: root.startSystemResize(Qt.BottomEdge)
        }
        MouseArea {
            visible: !root.isEdgeToEdge
            anchors.right: parent.right; anchors.bottom: parent.bottom
            width: 12; height: 12; cursorShape: Qt.SizeFDiagCursor
            onPressed: root.startSystemResize(Qt.RightEdge | Qt.BottomEdge)
        }
    }

    Connections {
        target: backend
        function onStatusMessageChanged() {
            if (backend.statusMessage.length > 0) {
                toast.opacity = 0.96
                toastTimer.restart()
            }
        }
    }
}
