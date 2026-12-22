import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Dialog {
    id: root
    modal: true
    anchors.centerIn: Overlay.overlay
    width: 700
    padding: 20
    header: null
    footer: null

    property string externalSubPath: ""
    property bool userPickedMuxVideo: false
    Connections {
        target: app
        function onCurrentVideoChanged() {
            if (!root.userPickedMuxVideo && app.currentVideoPath !== "")
                txtMuxVideo.text = app.currentVideoPath
        }
    }
    onOpened: {
        if (!userPickedMuxVideo && app.currentVideoPath !== "")
            txtMuxVideo.text = app.currentVideoPath
        if (txtSubFile.text === "" && externalSubPath !== "")
            txtSubFile.text = externalSubPath
    }

    Overlay.modal: Rectangle { color: "#99000000" }

    background: Rectangle {
        color: "#141824"
        border.color: "#2B3347"
        border.width: 1
        radius: 12
    }

    FolderDialog {
        id: demuxDirDialog; title: "选择音视频分离输出目录"
        onAccepted: { app.startDemux(app.urlToLocalPath(selectedFolder), chkDemuxV.checked, chkDemuxA.checked); root.close() }
    }
    FileDialog {
        id: pickMuxVid; title: "选择视频文件"
        nameFilters: ["视频文件 (*.mp4 *.mkv *.mov *.avi *.ts)", "所有文件 (*)"]
        onAccepted: { root.userPickedMuxVideo = true; txtMuxVideo.text = app.urlToLocalPath(selectedFile) }
    }
    FileDialog {
        id: pickMuxAud; title: "选择音频文件"
        nameFilters: ["音频文件 (*.m4a *.aac *.mp3 *.wav *.flac *.opus *.ogg)", "所有文件 (*)"]
        onAccepted: txtMuxAudio.text = app.urlToLocalPath(selectedFile)
    }
    FileDialog {
        id: saveMuxOut; title: "保存合并后的音视频"; fileMode: FileDialog.SaveFile
        nameFilters: ["MP4 视频 (*.mp4)", "MKV 视频 (*.mkv)"]
        onAccepted: { app.startMuxAv(txtMuxVideo.text, txtMuxAudio.text, app.urlToLocalPath(selectedFile), chkMuxShortest.checked, chkMuxAac.checked); root.close() }
    }
    FileDialog {
        id: saveSubExtract; title: "保存提取的字幕"; fileMode: FileDialog.SaveFile
        nameFilters: ["字幕文件 (*.srt *.ass *.vtt)", "所有文件 (*)"]
        onAccepted: {
            if (cmbSubStreams.currentIndex >= 0 && app.subtitleStreams.length > 0) {
                var sub = app.subtitleStreams[cmbSubStreams.currentIndex]
                app.startExtractSubtitle(sub.relativeIndex, app.urlToLocalPath(selectedFile))
                root.close()
            }
        }
    }
    FileDialog {
        id: pickSubFile; title: "选择外挂字幕"
        nameFilters: ["字幕文件 (*.srt *.ass *.ssa *.vtt)", "所有文件 (*)"]
        onAccepted: txtSubFile.text = app.urlToLocalPath(selectedFile)
    }
    FileDialog {
        id: saveSoftSub; title: "保存软封装字幕视频"; fileMode: FileDialog.SaveFile
        nameFilters: ["MKV 视频（保留ASS特效） (*.mkv)", "MP4 视频（自动转mov_text） (*.mp4)"]
        onAccepted: { app.startSoftMuxSubtitle(txtSubFile.text, app.urlToLocalPath(selectedFile), txtSubLang.text); root.close() }
    }
    FileDialog {
        id: saveHardSub; title: "保存硬字幕视频"; fileMode: FileDialog.SaveFile
        nameFilters: ["MP4 视频 (*.mp4)", "MKV 视频 (*.mkv)"]
        onAccepted: { app.startBurnSubtitle(txtSubFile.text, app.urlToLocalPath(selectedFile), chkHardCopyAudio.checked); root.close() }
    }

    contentItem: ColumnLayout {
        spacing: 14

        RowLayout {
            Layout.fillWidth: true
            Text { text: "音轨与字幕工具"; color: "#F1F5F9"; font.family: "Microsoft YaHei UI"; font.pixelSize: 16; font.bold: true }
            Item { Layout.fillWidth: true }
            DarkButton { text: "✕"; variant: "ghost"; implicitWidth: 28; implicitHeight: 28; hPad: 0; onClicked: root.close() }
        }

        Rectangle { Layout.fillWidth: true; height: 1; color: "#222938" }

        RowLayout {
            Layout.fillWidth: true
            spacing: 16

            // Left: A/V Demux & Mux
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                spacing: 12

                Text { text: "无损分离当前视频"; color: "#60A5FA"; font.family: "Microsoft YaHei UI"; font.pixelSize: 13; font.bold: true }
                DarkCheckBox { id: chkDemuxV; text: "提取纯视频 (-c:v copy)"; checked: true }
                DarkCheckBox { id: chkDemuxA; text: "提取纯音频 (自动匹配后缀)"; checked: true }
                DarkButton {
                    Layout.fillWidth: true; text: "选择目录并分离"
                    variant: "primary"
                    enabled: app.currentVideoPath !== "" && !app.busy
                    onClicked: { demuxDirDialog.currentFolder = app.defaultOutputDirUrl(); demuxDirDialog.open() }
                }

                Rectangle { Layout.fillWidth: true; height: 1; color: "#222938" }

                Text { text: "合并 / 替换音轨"; color: "#60A5FA"; font.family: "Microsoft YaHei UI"; font.pixelSize: 13; font.bold: true }
                RowLayout {
                    spacing: 6
                    DarkTextField { id: txtMuxVideo; Layout.fillWidth: true; placeholderText: "视频文件" }
                    DarkButton { text: "选视频"; onClicked: pickMuxVid.open() }
                }
                RowLayout {
                    spacing: 6
                    DarkTextField { id: txtMuxAudio; Layout.fillWidth: true; placeholderText: "音频文件" }
                    DarkButton { text: "选音频"; onClicked: pickMuxAud.open() }
                }
                DarkCheckBox { id: chkMuxShortest; text: "以较短流为准 (-shortest)"; checked: true }
                DarkCheckBox { id: chkMuxAac; text: "音频转 AAC (兼容 MP4)" }
                DarkButton {
                    Layout.fillWidth: true; text: "选择输出并合并音视频"
                    variant: "primary"
                    enabled: txtMuxVideo.text !== "" && txtMuxAudio.text !== "" && !app.busy
                    onClicked: { saveMuxOut.selectedFile = app.defaultOutputUrl("_muxed", ".mp4"); saveMuxOut.open() }
                }
            }

            Rectangle { width: 1; Layout.fillHeight: true; color: "#222938" }

            // Right: Subtitles
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                spacing: 12

                Text { text: "提取内封字幕"; color: "#34D399"; font.family: "Microsoft YaHei UI"; font.pixelSize: 13; font.bold: true }
                DarkComboBox {
                    id: cmbSubStreams
                    Layout.fillWidth: true
                    model: app.subtitleStreams
                    textRole: "label"
                }
                DarkButton {
                    Layout.fillWidth: true; text: "提取选中字幕轨"
                    variant: "success"
                    enabled: app.subtitleStreams.length > 0 && !app.busy
                    onClicked: {
                        var ext = ".srt"
                        if (cmbSubStreams.currentIndex >= 0 && app.subtitleStreams.length > 0)
                            ext = app.subtitleStreams[cmbSubStreams.currentIndex].ext
                        saveSubExtract.selectedFile = app.defaultOutputUrl("_sub", ext)
                        saveSubExtract.open()
                    }
                }

                Rectangle { Layout.fillWidth: true; height: 1; color: "#222938" }

                Text { text: "外挂字幕（软封装 / 硬烧录）"; color: "#34D399"; font.family: "Microsoft YaHei UI"; font.pixelSize: 13; font.bold: true }
                RowLayout {
                    spacing: 6
                    DarkTextField { id: txtSubFile; Layout.fillWidth: true; placeholderText: "选择 .srt / .ass 字幕" }
                    DarkButton { text: "浏览"; onClicked: pickSubFile.open() }
                }
                RowLayout {
                    spacing: 8
                    Text { text: "语言标签"; color: "#8B95A9"; font.pixelSize: 12 }
                    DarkTextField { id: txtSubLang; text: "chi"; implicitWidth: 64 }
                    Item { Layout.fillWidth: true }
                    DarkButton {
                        text: "实时预览字幕"
                        enabled: txtSubFile.text !== ""
                        onClicked: app.previewSubtitle(txtSubFile.text)
                    }
                }
                DarkCheckBox { id: chkHardCopyAudio; text: "硬烧录时音频无损直拷 (-c:a copy)"; checked: true }
                RowLayout {
                    Layout.fillWidth: true; spacing: 8
                    DarkButton {
                        Layout.fillWidth: true; text: "软封装 (.mkv/.mp4)"
                        variant: "primary"
                        enabled: app.currentVideoPath !== "" && txtSubFile.text !== "" && !app.busy
                        onClicked: { saveSoftSub.selectedFile = app.defaultOutputUrl("_softsub", ".mkv"); saveSoftSub.open() }
                    }
                    DarkButton {
                        Layout.fillWidth: true; text: "硬写入烧录"
                        variant: "success"
                        enabled: app.currentVideoPath !== "" && txtSubFile.text !== "" && !app.busy
                        onClicked: { saveHardSub.selectedFile = app.defaultOutputUrl("_hardsub", ".mp4"); saveHardSub.open() }
                    }
                }
            }
        }
    }
}
