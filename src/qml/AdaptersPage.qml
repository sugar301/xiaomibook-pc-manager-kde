// SPDX-License-Identifier: LicenseRef-MITNC-1.0
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

ScrollView {
    id: page
    required property var theme
    contentWidth: availableWidth
    clip: true

    function stateLabel(s) {
        if (s === "locked") return "已锁定"
        if (s === "ready") return "可开启"
        if (s === "incompatible") return "不兼容"
        if (s === "no-kernel") return "无需内核控制"
        if (s === "needs-module") return "需导入驱动包"
        if (s === "needs-fix") return "模块需要修复"
        if (s === "needs-helper") return "需安装提权助手"
        if (s === "unavailable") return "不可用"
        return "未启用内核控制"
    }

    function stateColor(s) {
        if (s === "locked") return theme.okGreen
        if (s === "ready") return theme.accent
        if (s === "incompatible") return theme.dangerRed
        if (s === "no-kernel") return theme.textSecondary
        if (s === "needs-module" || s === "needs-fix" ||
            s === "needs-helper" || s === "unavailable")
            return theme.warnAmber
        return theme.textSecondary
    }

    function lockLabel(s) {
        if (s === "locked") return "解除锁定"
        if (s === "ready") return "开启锁定"
        if (s === "incompatible") return "不兼容当前机型"
        if (s === "needs-module") return "需先导入含驱动的适配器包"
        if (s === "needs-fix") return "模块需要修复"
        if (s === "needs-helper") return "需先安装提权助手"
        if (s === "unavailable") return "无法开启"
        return "无需内核控制"
    }

    function adapterName(id) {
        for (var i = 0; i < backend.adapters.length; ++i) {
            if (backend.adapters[i].id === id)
                return backend.adapters[i].name
        }
        return id
    }

    function capColor(cap) {
        if (cap.state === "ready") return theme.okGreen
        if (cap.state === "lock") return theme.warnAmber
        return theme.textSecondary
    }

    function capStateText(cap) {
        if (cap.state === "ready") return "可用"
        if (cap.state === "lock") return "需锁定"
        return "不可用"
    }

    readonly property string selectedPageUrl: {
        for (var i = 0; i < backend.adapters.length; ++i) {
            const adapter = backend.adapters[i]
            if (adapter.selected)
                return adapter.pageUrl || ""
        }
        return ""
    }

    ColumnLayout {
        width: page.availableWidth
        spacing: 14

        // Device & kernel-control summary
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: summaryCol.implicitHeight + 36
            radius: 16
            color: theme.bgCard

            ColumnLayout {
                id: summaryCol
                anchors.fill: parent
                anchors.margins: 18
                spacing: 14

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    HyperIcon { name: "gear"; width: 19; height: 19; color: theme.accent }
                    Label {
                        text: "适配器与内核控制"
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        color: theme.textPrimary
                        Layout.fillWidth: true
                    }

                    Rectangle {
                        Layout.preferredHeight: 24
                        Layout.preferredWidth: stateLbl.implicitWidth + 20
                        radius: 12
                        color: theme.surfaceSubtle
                        Label {
                            id: stateLbl
                            anchors.centerIn: parent
                            text: page.stateLabel(backend.kernelControlState)
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            color: page.stateColor(backend.kernelControlState)
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: "应用启动时不会注入任何内核模块。可以在下面查看每台适配器的兼容性并选择；只有点击“开启锁定”并通过管理员授权后，才会加载所选适配器的内核模块。失败会自动回滚到原厂驱动。"
                    font.pixelSize: 12
                    color: theme.textSecondary
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: theme.borderSubtle
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: 3
                    rowSpacing: 10
                    columnSpacing: 22

                    Label { text: "机型"; font.pixelSize: 11; color: theme.textSecondary }
                    Label {
                        Layout.fillWidth: true
                        text: backend.productName
                        elide: Text.ElideRight
                        font.pixelSize: 12
                        color: theme.textPrimary
                    }
                    Label {
                        text: backend.sysVendor
                        font.pixelSize: 12
                        color: theme.textSecondary
                    }

                    Label { text: "主板"; font.pixelSize: 11; color: theme.textSecondary }
                    Label {
                        Layout.fillWidth: true
                        text: backend.boardName.length > 0 ? backend.boardName : "--"
                        font.pixelSize: 12
                        color: theme.textPrimary
                    }
                    Label { text: "BIOS " + backend.biosVersion; font.pixelSize: 11; color: theme.textSecondary }

                    Label { text: "内核"; font.pixelSize: 11; color: theme.textSecondary }
                    Label {
                        Layout.fillWidth: true
                        text: backend.kernelVersion
                        font.pixelSize: 12
                        color: theme.textPrimary
                    }
                    Label { text: "Secure Boot: " + (backend.secureBootEnabled ? "已开启" : "关闭"); font.pixelSize: 11; color: theme.textSecondary }

                    Label { text: "当前驱动"; font.pixelSize: 11; color: theme.textSecondary }
                    Label {
                        Layout.fillWidth: true
                        Layout.columnSpan: 2
                        text: backend.wmiDriverName
                        font.pixelSize: 12
                        color: theme.textPrimary
                    }

                    Label { text: "提权助手"; font.pixelSize: 11; color: theme.textSecondary }
                    Label {
                        Layout.fillWidth: true
                        Layout.columnSpan: 2
                        text: backend.helperAvailable
                              ? "已安装"
                              : "未安装（请安装 RPM 或运行 packaging/install-local.sh）"
                        font.pixelSize: 12
                        color: backend.helperAvailable ? theme.textPrimary : theme.warnAmber
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: theme.borderSubtle
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    HyperButton {
                        theme: page.theme
                        iconName: backend.kernelControlState === "locked" ? "shield" : "gear"
                        text: page.lockLabel(backend.kernelControlState)
                        primary: backend.kernelControlState === "locked" ||
                                 backend.kernelControlState === "ready"
                        enabled: !backend.busy &&
                                 (backend.kernelControlState === "locked" ||
                                  backend.kernelControlState === "ready")
                        onClicked: {
                            if (backend.kernelControlState === "locked")
                                backend.disableAdapter()
                            else
                                backend.enableAdapter()
                        }
                    }

                    HyperButton {
                        theme: page.theme
                        iconName: "refresh"
                        text: "重新检测"
                        enabled: !backend.busy
                        onClicked: {
                            backend.refreshNow()
                            backend.refreshAdapters()
                        }
                    }

                    HyperButton {
                        theme: page.theme
                        iconName: "transfer"
                        text: "导入适配器包"
                        enabled: !backend.busy
                        onClicked: importDialog.open()
                    }

                    Item { Layout.fillWidth: true }
                }

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: backend.kernelControlState === "locked"
                          ? "当前锁定：" + page.adapterName(backend.activeAdapterId) +
                            "。锁定期间已注册 systemd 开机服务；重启电脑不会解除锁定，也不会恢复原厂驱动，开机时由该服务加载适配器驱动，不需要启动本应用。只有点击“解除锁定”才会恢复原厂驱动，并移除开机服务。解除锁定前会先恢复充电上限（若当前为 max-power 会切回 balanced）。"
                          : "开启锁定需要管理员授权（pkexec）。开启锁定成功后才会注册 systemd 开机服务；重启电脑不会解除锁定，也不会恢复原厂驱动，不需要启动本应用。只有点击“解除锁定”才会恢复原厂驱动并移除开机服务。开启锁定本身不会自动修改充电上限。"
                    font.pixelSize: 11
                    color: theme.textSecondary
                }
            }
        }

        // Adapter list
        Repeater {
            model: backend.adapters

            delegate: Rectangle {
                required property var modelData
                required property int index
                readonly property bool selected: modelData.selected

                Layout.fillWidth: true
                implicitHeight: cardCol.implicitHeight + 32
                radius: 16
                color: cardHover.containsMouse ? theme.bgCardHover : theme.bgCard
                border.width: selected ? 1.5 : 1
                border.color: selected ? theme.accent : theme.borderSubtle
                opacity: modelData.matched ? 1.0 : 0.72

                ColumnLayout {
                    id: cardCol
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Label {
                            text: modelData.name
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            color: theme.textPrimary
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            wrapMode: Text.Wrap
                        }

                        Rectangle {
                            visible: modelData.recommended
                            Layout.preferredHeight: 22
                            Layout.preferredWidth: recLbl.implicitWidth + 16
                            radius: 11
                            color: theme.accentSoft
                            Label {
                                id: recLbl
                                anchors.centerIn: parent
                                text: "推荐"
                                font.pixelSize: 10
                                font.weight: Font.DemiBold
                                color: theme.accent
                            }
                        }

                        Rectangle {
                            visible: modelData.selected
                            Layout.preferredHeight: 22
                            Layout.preferredWidth: selLbl.implicitWidth + 16
                            radius: 11
                            color: theme.surfaceSubtle
                            Label {
                                id: selLbl
                                anchors.centerIn: parent
                                text: "当前选择"
                                font.pixelSize: 10
                                color: theme.textSecondary
                            }
                        }

                        Rectangle {
                            Layout.preferredHeight: 22
                            Layout.preferredWidth: adapterStateLbl.implicitWidth + 16
                            radius: 11
                            color: theme.surfaceSubtle
                            Label {
                                id: adapterStateLbl
                                anchors.centerIn: parent
                                text: modelData.stateLabel
                                font.pixelSize: 10
                                font.weight: Font.DemiBold
                                color: modelData.stateKey === "active" ? theme.okGreen
                                     : modelData.stateKey === "ready" ? theme.accent
                                     : modelData.stateKey === "incompatible" ? theme.dangerRed
                                     : modelData.stateKey === "needs-module" ||
                                       modelData.stateKey === "needs-fix" ? theme.warnAmber
                                     : theme.textSecondary
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        text: modelData.summary
                        font.pixelSize: 12
                        color: theme.textSecondary
                    }

                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        text: modelData.moduleDetail
                        font.pixelSize: 11
                        color: modelData.moduleValid || modelData.generic ||
                               !modelData.needsKernel ? theme.textSecondary
                                                      : theme.warnAmber
                    }

                    Label {
                        visible: modelData.moduleFile.length > 0
                        Layout.fillWidth: true
                        text: modelData.moduleFile
                        font.pixelSize: 10
                        font.family: "monospace"
                        color: theme.textSecondary
                        elide: Text.ElideMiddle
                    }

                    Flow {
                        Layout.fillWidth: true
                        Layout.preferredHeight: childrenRect.height
                        spacing: 6

                        Repeater {
                            model: modelData.capabilities

                            delegate: Rectangle {
                                required property var modelData
                                height: 24
                                radius: 12
                                color: theme.surfaceSubtle
                                width: capLbl.implicitWidth + 32

                                Rectangle {
                                    width: 6
                                    height: 6
                                    radius: 3
                                    anchors.left: parent.left
                                    anchors.leftMargin: 10
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: page.capColor(modelData)
                                }

                                Label {
                                    id: capLbl
                                    anchors.left: parent.left
                                    anchors.leftMargin: 21
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: modelData.name + " · " + page.capStateText(modelData)
                                    font.pixelSize: 10
                                    color: modelData.state === "unavailable" ? theme.textSecondary
                                                                             : theme.textPrimary
                                }
                            }
                        }
                    }
                }

                MouseArea {
                    id: cardHover
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: backend.selectAdapter(modelData.id)
                }
            }
        }

        // Page supplied by the selected adapter package (page.qml).
        Loader {
            id: adapterPageLoader
            Layout.fillWidth: true
            visible: page.selectedPageUrl.length > 0
            active: visible
            source: page.selectedPageUrl
            Layout.preferredHeight: item ? item.implicitHeight : 0
            onLoaded: {
                if (item) {
                    // Package pages declare a `theme` property and receive the
                    // host palette here. They must not rely on a context
                    // property that may not exist while the application loads.
                    item.theme = page.theme
                    item.width = Qt.binding(function() { return adapterPageLoader.width })
                    item.height = Qt.binding(function() {
                        return adapterPageLoader.item ? adapterPageLoader.item.implicitHeight : 0
                    })
                }
            }
        }

        Label {
            Layout.fillWidth: true
            visible: page.selectedPageUrl.length > 0 &&
                     adapterPageLoader.status === Loader.Error
            wrapMode: Text.Wrap
            text: "适配器页面加载失败：" + page.selectedPageUrl
            font.pixelSize: 11
            color: theme.dangerRed
        }

        // Legend
        RowLayout {
            Layout.fillWidth: true
            spacing: 14
            Label {
                text: "● 可用"
                font.pixelSize: 10
                color: theme.okGreen
            }
            Label {
                text: "● 需开启锁定"
                font.pixelSize: 10
                color: theme.warnAmber
            }
            Label {
                text: "● 不可用 / 不兼容"
                font.pixelSize: 10
                color: theme.textSecondary
            }
            Item { Layout.fillWidth: true }
            Label {
                text: "选择适配器不会加载内核模块"
                font.pixelSize: 10
                color: theme.textSecondary
            }
        }
    }

    FileDialog {
        id: importDialog
        title: "选择适配器压缩包"
        fileMode: FileDialog.OpenFile
        nameFilters: ["适配器包 (*.tar.gz *.tgz)", "所有文件 (*)"]
        onAccepted: backend.importAdapterPackage(selectedFile)
    }
}
