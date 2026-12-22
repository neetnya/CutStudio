import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Rectangle {
    id: root
    property int activeTab: 0 // 0=GPUPixel, 1=Merge
    property var videoItem
    property bool showAdvanced: false
    property string activePreset: "原画"

    color: "#11141D"

    Rectangle {
        anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom
        width: 1; color: "#1E2330"
    }

    function applyPreset(name) {
        activePreset = name
        if (name === "原画") {
            app.resetGpuParams()
            app.gpuEnabled = false
            return
        }
        app.resetGpuParams()
        app.gpuEnabled = true
        if (name === "自然美颜") {
            app.gpuSmoothing = 0.50
            app.gpuWhitening = 0.28
            app.gpuSharpen = 0.25
            app.gpuContrast = 1.03
            app.gpuSaturation = 1.05
            app.gpuTemperature = 5150
        } else if (name === "清透通透") {
            app.gpuSmoothing = 0.30
            app.gpuWhitening = 0.35
            app.gpuSharpen = 0.45
            app.gpuContrast = 1.08
            app.gpuSaturation = 1.12
            app.gpuTemperature = 4850
        } else if (name === "暖阳人像") {
            app.gpuSmoothing = 0.45
            app.gpuWhitening = 0.22
            app.gpuSharpen = 0.20
            app.gpuContrast = 1.05
            app.gpuSaturation = 1.14
            app.gpuTemperature = 5800
            app.gpuTint = 8
        }
    }

    component ParamSlider: ColumnLayout {
        property string label
        property real from: 0
        property real to: 1
        property real val: 0
        property color accent: "#3B82F6"
        property string displayText: val.toFixed(2)
        signal edited(real v)
        Layout.fillWidth: true
        spacing: 2
        RowLayout {
            Layout.fillWidth: true
            Text { text: label; color: "#CBD5E1"; font.family: "Microsoft YaHei UI"; font.pixelSize: 12 }
            Item { Layout.fillWidth: true }
            Text { text: displayText; color: "#93C5FD"; font.family: "Consolas"; font.pixelSize: 11 }
        }
        DarkSlider {
            Layout.fillWidth: true
            accentColor: parent.accent
            from: parent.from; to: parent.to; value: parent.val
            onMoved: parent.edited(value)
        }
    }

    FileDialog {
        id: mergeAddDialog
        title: "选择要合并的视频（可多选）"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["视频文件 (*.mp4 *.mkv *.mov *.avi *.flv *.ts *.webm)", "所有文件 (*)"]
        onAccepted: app.addMergeFiles(selectedFiles)
    }
    FileDialog {
        id: mergeSaveDialog
        title: "保存合并后的视频"
        fileMode: FileDialog.SaveFile
        nameFilters: ["MP4 视频 (*.mp4)", "MKV 视频 (*.mkv)"]
        onAccepted: app.startMerge(app.urlToLocalPath(selectedFile), cmbMergeStrat.currentIndex)
    }

    StackLayout {
        anchors.fill: parent
        anchors.margins: 12
        currentIndex: root.activeTab

        // =====================================================================
        // Tab 0: Simplified GPUPixel Beauty & Presets
        // =====================================================================
        ScrollView {
            id: beautyScroll
            clip: true
            contentWidth: availableWidth
            Component.onCompleted: if (contentItem) contentItem.boundsBehavior = Flickable.StopAtBounds
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
                implicitWidth: 5
                background: Item {}
                contentItem: Rectangle {
                    radius: 2.5
                    color: parent.pressed ? "#475569" : (parent.hovered ? "#334155" : "#242C3D")
                    opacity: parent.active || parent.hovered ? 0.9 : 0.0
                    Behavior on opacity { NumberAnimation { duration: 150 } }
                }
            }

            ColumnLayout {
                width: beautyScroll.availableWidth - 8
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    Text { text: "画面增强 / 美颜"; color: "#F1F5F9"; font.family: "Microsoft YaHei UI"; font.pixelSize: 13; font.bold: true }
                    Item { Layout.fillWidth: true }
                    DarkSwitch {
                        checked: app.gpuEnabled
                        onToggled: app.gpuEnabled = checked
                    }
                }

                // 1-Click Presets Grid (2x2 clean)
                Text { text: "一键预设"; color: "#94A3B8"; font.family: "Microsoft YaHei UI"; font.pixelSize: 11 }
                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: 6
                    rowSpacing: 6
                    Repeater {
                        model: ["原画", "自然美颜", "清透通透", "暖阳人像"]
                        delegate: DarkButton {
                            Layout.fillWidth: true
                            text: modelData
                            implicitHeight: 30
                            fontSize: 12
                            hPad: 6
                            variant: root.activePreset === modelData ? "active" : "default"
                            onClicked: root.applyPreset(modelData)
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    DarkCheckBox {
                        text: "画面分屏对比"
                        checked: videoItem ? videoItem.compareSplitEnabled : false
                        enabled: app.gpuEnabled
                        onToggled: if (videoItem) videoItem.compareSplitEnabled = checked
                    }
                    Item { Layout.fillWidth: true }
                    DarkButton {
                        text: "重置"
                        implicitHeight: 24; fontSize: 11; hPad: 9
                        onClicked: { root.activePreset = "原画"; app.resetGpuParams() }
                    }
                }

                Rectangle { Layout.fillWidth: true; height: 1; color: "#1E2330" }

                // Core Intuitive Sliders (unified accent color)
                ParamSlider {
                    label: "磨皮美颜"
                    accent: "#60A5FA"
                    from: 0; to: 1.0; val: app.gpuSmoothing
                    displayText: Math.round(val * 100) + "%"
                    onEdited: (v) => { app.gpuEnabled = true; app.gpuSmoothing = v; root.activePreset = "" }
                }
                ParamSlider {
                    label: "美白"
                    accent: "#60A5FA"
                    from: 0; to: 1.0; val: app.gpuWhitening
                    displayText: Math.round(val * 100) + "%"
                    onEdited: (v) => { app.gpuEnabled = true; app.gpuWhitening = v; root.activePreset = "" }
                }
                ParamSlider {
                    label: "清晰锐化"
                    accent: "#60A5FA"
                    from: 0; to: 1.0; val: app.gpuSharpen
                    displayText: Math.round(val * 100) + "%"
                    onEdited: (v) => { app.gpuEnabled = true; app.gpuSharpen = v; root.activePreset = "" }
                }
                ParamSlider {
                    label: "冷暖色调"
                    accent: "#60A5FA"
                    from: 3500; to: 7000; val: app.gpuTemperature
                    displayText: val < 4800 ? "偏冷" : (val > 5300 ? "偏暖" : "标准")
                    onEdited: (v) => { app.gpuEnabled = true; app.gpuTemperature = v; root.activePreset = "" }
                }

                // Collapsible Advanced Color Controls
                DarkButton {
                    Layout.fillWidth: true
                    text: root.showAdvanced ? "收起高级微调 ▲" : "展开高级微调 ▼"
                    variant: "ghost"
                    implicitHeight: 26
                    fontSize: 11
                    onClicked: root.showAdvanced = !root.showAdvanced
                }

                ColumnLayout {
                    visible: root.showAdvanced
                    Layout.fillWidth: true
                    spacing: 8
                    ParamSlider { label: "对比度"; accent: "#60A5FA"; from: 0.6; to: 1.6; val: app.gpuContrast; onEdited: (v) => { app.gpuEnabled = true; app.gpuContrast = v; root.activePreset = "" } }
                    ParamSlider { label: "饱和度"; accent: "#60A5FA"; from: 0.0; to: 1.8; val: app.gpuSaturation; onEdited: (v) => { app.gpuEnabled = true; app.gpuSaturation = v; root.activePreset = "" } }
                    ParamSlider { label: "亮度"; accent: "#60A5FA"; from: -0.35; to: 0.35; val: app.gpuBrightness; onEdited: (v) => { app.gpuEnabled = true; app.gpuBrightness = v; root.activePreset = "" } }
                    ParamSlider { label: "曝光"; accent: "#60A5FA"; from: -1.5; to: 1.5; val: app.gpuExposure; onEdited: (v) => { app.gpuEnabled = true; app.gpuExposure = v; root.activePreset = "" } }
                    ParamSlider { label: "绿/品红偏色"; accent: "#60A5FA"; from: -60; to: 60; val: app.gpuTint; displayText: Math.round(val).toString(); onEdited: (v) => { app.gpuEnabled = true; app.gpuTint = v; root.activePreset = "" } }
                }
            }
        }

        // =====================================================================
        // Tab 1: Smart Multi-Video Merge
        // =====================================================================
        ColumnLayout {
            spacing: 10
            RowLayout {
                Layout.fillWidth: true
                Text { text: "多视频智能合并"; color: "#F1F5F9"; font.family: "Microsoft YaHei UI"; font.pixelSize: 13; font.bold: true }
                Item { Layout.fillWidth: true }
                DarkButton { text: "+ 添加"; implicitHeight: 26; fontSize: 11; hPad: 8; onClicked: mergeAddDialog.open() }
                DarkButton { text: "清空"; variant: "ghost"; implicitHeight: 26; fontSize: 11; hPad: 8; onClicked: app.clearMergeFiles() }
            }

            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                spacing: 5
                model: app.mergeFiles

                delegate: Rectangle {
                    width: ListView.view.width
                    height: 36
                    radius: 6
                    color: "#161A24"
                    border.color: "#23293A"
                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 6; spacing: 3
                        Text {
                            text: (index + 1) + ". " + app.fileBaseName(modelData)
                            color: "#E6ECF5"; font.family: "Microsoft YaHei UI"; font.pixelSize: 12
                            Layout.fillWidth: true; elide: Text.ElideMiddle
                        }
                        DarkButton { text: "↑"; variant: "ghost"; implicitWidth: 22; implicitHeight: 22; hPad: 0; fontSize: 11; onClicked: app.moveMergeFile(index, index - 1) }
                        DarkButton { text: "↓"; variant: "ghost"; implicitWidth: 22; implicitHeight: 22; hPad: 0; fontSize: 11; onClicked: app.moveMergeFile(index, index + 1) }
                        DarkButton { text: "✕"; variant: "ghost"; implicitWidth: 22; implicitHeight: 22; hPad: 0; fontSize: 11; onClicked: app.removeMergeFile(index) }
                    }
                }
            }

            DarkComboBox {
                id: cmbMergeStrat
                Layout.fillWidth: true
                model: [
                    "智能自动（直连 / TS中转 / 重编）",
                    "强制无损直连 (concat demuxer)",
                    "强制 TS 中转无损（含 genpts）",
                    "强制统一规格重编码"
                ]
            }

            DarkButton {
                Layout.fillWidth: true
                text: "开始合并视频"
                variant: "primary"
                implicitHeight: 34
                enabled: app.mergeFiles.length >= 2 && !app.busy
                onClicked: {
                    mergeSaveDialog.selectedFile = app.defaultMergeOutputUrl()
                    mergeSaveDialog.open()
                }
            }
        }
    }
}
