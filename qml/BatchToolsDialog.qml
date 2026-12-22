import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Dialog {
    id: root
    modal: true
    anchors.centerIn: Overlay.overlay
    width: 740
    height: 460
    padding: 20
    header: null
    footer: null

    property int modeIndex: 0 // 0=视频压缩, 1=音频转换, 2=无损去音, 3=字幕批处理

    Overlay.modal: Rectangle { color: "#99000000" }

    background: Rectangle {
        color: "#141824"
        border.color: "#2B3347"
        border.width: 1
        radius: 12
    }

    FileDialog {
        id: addFilesDialog
        title: "添加批量处理文件"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["媒体文件 (*.mp4 *.mkv *.mov *.avi *.flv *.ts *.aac *.m4a *.wav *.flac *.mp3 *.opus)", "所有文件 (*)"]
        onAccepted: app.addBatchFiles(selectedFiles)
    }
    FolderDialog {
        id: addFolderDialog
        title: "导入文件夹中的媒体文件"
        onAccepted: app.addBatchFolder(selectedFolder, ["mp4", "mkv", "mov", "avi", "flv", "ts", "aac", "m4a", "wav", "flac", "mp3"])
    }
    FolderDialog {
        id: outDirDialog
        property string pendingAction: ""
        title: "选择输出目录"
        onAccepted: {
            var dir = app.urlToLocalPath(selectedFolder)
            if (pendingAction === "compress") {
                app.startBatchCompress(dir, txtBitrate.text, chkKeepRes.checked,
                                       parseInt(txtW.text) || 1920, parseInt(txtH.text) || 1080, chkNvdec.checked)
            } else if (pendingAction === "audio") {
                app.startBatchConvertAudio(dir, cmbAudioFmt.currentText, txtAudioBr.text)
            } else if (pendingAction === "strip") {
                app.startBatchStripAudio(dir)
            } else if (pendingAction === "exsub") {
                app.startBatchExtractSubtitles(dir, cmbSubExt.currentText)
            } else if (pendingAction === "muxsub") {
                app.startBatchAutoSoftMux(dir, txtSubLang.text)
            } else if (pendingAction === "vtt") {
                app.startBatchCleanVtt(dir)
            }
            root.close()
        }
    }

    contentItem: ColumnLayout {
        spacing: 14

        // Header
        RowLayout {
            Layout.fillWidth: true
            Text { text: "批量工具箱"; color: "#F1F5F9"; font.family: "Microsoft YaHei UI"; font.pixelSize: 16; font.bold: true }
            Text { text: "（整合自 ffmpeg Tools 常用批处理脚本）"; color: "#64748B"; font.pixelSize: 12 }
            Item { Layout.fillWidth: true }
            DarkButton { text: "✕"; variant: "ghost"; implicitWidth: 28; implicitHeight: 28; hPad: 0; onClicked: root.close() }
        }

        Rectangle { Layout.fillWidth: true; height: 1; color: "#222938" }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 16

            // Left: Clean File Queue
            ColumnLayout {
                Layout.preferredWidth: 270
                Layout.fillHeight: true
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    Text { text: "待处理队列 (" + app.batchFiles.length + ")"; color: "#CBD5E1"; font.pixelSize: 12; font.bold: true }
                    Item { Layout.fillWidth: true }
                    DarkButton { text: "+ 文件"; implicitHeight: 25; fontSize: 11; hPad: 8; onClicked: addFilesDialog.open() }
                    DarkButton { text: "+ 目录"; implicitHeight: 25; fontSize: 11; hPad: 8; onClicked: addFolderDialog.open() }
                    DarkButton { text: "清空"; variant: "ghost"; implicitHeight: 25; fontSize: 11; hPad: 6; onClicked: app.clearBatchFiles() }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 8
                    color: "#0D1017"
                    border.color: "#23293A"

                    ListView {
                        anchors.fill: parent
                        anchors.margins: 6
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        spacing: 4
                        model: app.batchFiles

                        delegate: Rectangle {
                            width: ListView.view.width
                            height: 30
                            radius: 5
                            color: "#161B26"
                            RowLayout {
                                anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 4
                                Text {
                                    text: (index + 1) + ". " + app.fileBaseName(modelData)
                                    color: "#E2E8F0"; font.pixelSize: 11
                                    Layout.fillWidth: true; elide: Text.ElideMiddle
                                }
                                DarkButton { text: "✕"; variant: "ghost"; implicitWidth: 20; implicitHeight: 20; hPad: 0; fontSize: 10; onClicked: app.removeBatchFile(index) }
                            }
                        }
                    }

                    Text {
                        visible: app.batchFiles.length === 0
                        anchors.centerIn: parent
                        text: "点击上方添加文件或整个文件夹"
                        color: "#475569"; font.pixelSize: 12
                    }
                }
            }

            Rectangle { width: 1; Layout.fillHeight: true; color: "#222938" }

            // Right: Tabbed Single-Task Workspace (Zero Visual Clutter!)
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 14

                // Clean Mode Pills
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Repeater {
                        model: ["视频压缩", "音频转换", "无损去音", "字幕批处理"]
                        delegate: DarkButton {
                            Layout.fillWidth: true
                            text: modelData
                            implicitHeight: 32
                            variant: root.modeIndex === index ? "active" : "default"
                            onClicked: root.modeIndex = index
                        }
                    }
                }

                StackLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    currentIndex: root.modeIndex

                    // 0. Batch Video Compress
                    ColumnLayout {
                        spacing: 12
                        Text { text: "批量压制视频为 MP4（自动调用当前可用硬件编码器）"; color: "#94A3B8"; font.pixelSize: 12 }
                        RowLayout {
                            spacing: 10
                            Text { text: "目标码率"; color: "#CBD5E1"; font.pixelSize: 12 }
                            DarkTextField { id: txtBitrate; text: "5120k"; placeholderText: "留空使用默认 CQ"; implicitWidth: 120 }
                            DarkCheckBox { id: chkNvdec; text: "启用 NVDEC 硬解"; checked: app.nvencAvailable }
                        }
                        DarkCheckBox { id: chkKeepRes; text: "保持原视频分辨率（取消勾选可统一缩放）"; checked: true }
                        RowLayout {
                            visible: !chkKeepRes.checked
                            spacing: 8
                            Text { text: "目标分辨率"; color: "#CBD5E1"; font.pixelSize: 12 }
                            DarkTextField { id: txtW; text: "1920"; implicitWidth: 80 }
                            Text { text: "×"; color: "#8B95A9" }
                            DarkTextField { id: txtH; text: "1080"; implicitWidth: 80 }
                        }
                        Item { Layout.fillHeight: true }
                        DarkButton {
                            Layout.fillWidth: true; implicitHeight: 36; fontSize: 13
                            text: "选择输出目录并开始批量压缩"
                            variant: "primary"
                            enabled: app.batchFiles.length > 0 && !app.busy
                            onClicked: { outDirDialog.pendingAction = "compress"; outDirDialog.open() }
                        }
                    }

                    // 1. Batch Audio Convert
                    ColumnLayout {
                        spacing: 12
                        Text { text: "批量将 AAC / M4A / FLAC / WAV 等音频或视频音轨转为目标格式"; color: "#94A3B8"; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                        RowLayout {
                            spacing: 12
                            Text { text: "目标格式"; color: "#CBD5E1"; font.pixelSize: 12 }
                            DarkComboBox { id: cmbAudioFmt; model: ["mp3", "aac", "flac", "wav"]; implicitWidth: 110 }
                            Text { text: "码率"; color: "#CBD5E1"; font.pixelSize: 12 }
                            DarkTextField { id: txtAudioBr; text: "192k"; implicitWidth: 90 }
                        }
                        Item { Layout.fillHeight: true }
                        DarkButton {
                            Layout.fillWidth: true; implicitHeight: 36; fontSize: 13
                            text: "选择输出目录并批量转换音频"
                            variant: "primary"
                            enabled: app.batchFiles.length > 0 && !app.busy
                            onClicked: { outDirDialog.pendingAction = "audio"; outDirDialog.open() }
                        }
                    }

                    // 2. Batch Strip Audio
                    ColumnLayout {
                        spacing: 12
                        Text { text: "无损移除队列中所有视频的音频轨（-c:v copy -an），不重编码、秒级完成。"; color: "#94A3B8"; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                        Item { Layout.fillHeight: true }
                        DarkButton {
                            Layout.fillWidth: true; implicitHeight: 36; fontSize: 13
                            text: "选择输出目录并批量去除音频"
                            variant: "primary"
                            enabled: app.batchFiles.length > 0 && !app.busy
                            onClicked: { outDirDialog.pendingAction = "strip"; outDirDialog.open() }
                        }
                    }

                    // 3. Batch Subtitles
                    ColumnLayout {
                        spacing: 12
                        Text { text: "批量提取内封字幕、同名自动软封装 MKV，或清理 Whisper 生成的 *.wav.vtt 后缀。"; color: "#94A3B8"; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }

                        RowLayout {
                            Layout.fillWidth: true; spacing: 8
                            DarkComboBox { id: cmbSubExt; model: [".ass", ".srt", ".vtt"]; implicitWidth: 90 }
                            DarkButton {
                                Layout.fillWidth: true; text: "批量提取首条内封字幕"
                                variant: "primary"
                                enabled: app.batchFiles.length > 0 && !app.busy
                                onClicked: { outDirDialog.pendingAction = "exsub"; outDirDialog.open() }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true; spacing: 8
                            Text { text: "语言"; color: "#CBD5E1"; font.pixelSize: 12 }
                            DarkTextField { id: txtSubLang; text: "chi"; implicitWidth: 64 }
                            DarkButton {
                                Layout.fillWidth: true; text: "批量匹配同名外挂字幕封装为 MKV"
                                variant: "success"
                                enabled: app.batchFiles.length > 0 && !app.busy
                                onClicked: { outDirDialog.pendingAction = "muxsub"; outDirDialog.open() }
                            }
                        }

                        Rectangle { Layout.fillWidth: true; height: 1; color: "#222938" }

                        DarkButton {
                            Layout.fillWidth: true; implicitHeight: 34
                            text: "选择目录：递归重命名 *.wav.vtt → *.vtt"
                            enabled: !app.busy
                            onClicked: { outDirDialog.pendingAction = "vtt"; outDirDialog.open() }
                        }

                        Item { Layout.fillHeight: true }
                    }
                }
            }
        }
    }
}
