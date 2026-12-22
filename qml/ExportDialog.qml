import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Dialog {
    id: root
    modal: true
    anchors.centerIn: Overlay.overlay
    width: 490
    padding: 20
    header: null
    footer: null

    property string defaultBurnSubPath: ""
    readonly property bool mustReencode: chkApplyGpu.checked || (chkBurnSub.checked && txtBurnSub.text.trim() !== "")
    onMustReencodeChanged: {
        if (mustReencode) rbPrecise.checked = true
    }
    onOpened: {
        if (txtBurnSub.text === "" && defaultBurnSubPath !== "")
            txtBurnSub.text = defaultBurnSubPath
        chkApplyGpu.checked = app.gpuEnabled
        if (mustReencode) rbPrecise.checked = true
    }

    Overlay.modal: Rectangle { color: "#99000000" }

    background: Rectangle {
        color: "#141824"
        border.color: "#2B3347"
        border.width: 1
        radius: 12
    }

    FileDialog {
        id: pickSubDialog
        title: "选择要烧录的字幕文件"
        nameFilters: ["字幕文件 (*.srt *.ass *.ssa *.vtt)", "所有文件 (*)"]
        onAccepted: txtBurnSub.text = app.urlToLocalPath(selectedFile)
    }

    FileDialog {
        id: saveSingleDialog
        title: "保存裁剪后的视频"
        fileMode: FileDialog.SaveFile
        nameFilters: ["MP4 视频 (*.mp4)", "MKV 视频 (*.mkv)"]
        onAccepted: {
            app.exportSegments(
                app.urlToLocalPath(selectedFile),
                true, rbLossless.checked, cmbEnc.currentText, spinQ.value,
                txtBitrate.text, chkApplyGpu.checked, chkBurnSub.checked ? txtBurnSub.text : ""
            )
            root.close()
        }
    }

    FolderDialog {
        id: saveMultiDirDialog
        title: "选择分段导出目录"
        onAccepted: {
            app.exportSegments(
                app.urlToLocalPath(selectedFolder),
                false, rbLossless.checked, cmbEnc.currentText, spinQ.value,
                txtBitrate.text, chkApplyGpu.checked, chkBurnSub.checked ? txtBurnSub.text : ""
            )
            root.close()
        }
    }

    ButtonGroup { id: cutModeGroup; buttons: [rbLossless, rbPrecise] }
    ButtonGroup { id: outModeGroup; buttons: [rbMergeSingle, rbSeparate] }

    contentItem: ColumnLayout {
        spacing: 14

        RowLayout {
            Layout.fillWidth: true
            Text { text: "导出选项"; color: "#F1F5F9"; font.family: "Microsoft YaHei UI"; font.pixelSize: 16; font.bold: true }
            Item { Layout.fillWidth: true }
            DarkButton { text: "✕"; variant: "ghost"; implicitWidth: 28; implicitHeight: 28; hPad: 0; onClicked: root.close() }
        }

        Rectangle { Layout.fillWidth: true; height: 1; color: "#222938" }

        // Mode section
        ColumnLayout {
            Layout.fillWidth: true; spacing: 8
            Text { text: "裁剪与输出方式"; color: "#60A5FA"; font.family: "Microsoft YaHei UI"; font.pixelSize: 12; font.bold: true }
            RowLayout {
                spacing: 20
                DarkRadio { id: rbLossless; text: "极速无损 (关键帧)"; enabled: !root.mustReencode; checked: !root.mustReencode }
                DarkRadio { id: rbPrecise; text: "精准重编码"; checked: root.mustReencode }
            }
            RowLayout {
                spacing: 20
                DarkRadio { id: rbMergeSingle; text: "合并导出单文件"; checked: true }
                DarkRadio { id: rbSeparate; text: "分别导出多文件" }
            }
        }

        Rectangle { Layout.fillWidth: true; height: 1; color: "#222938" }

        // Encoder & Filter section
        ColumnLayout {
            Layout.fillWidth: true; spacing: 10
            Text { text: "编码与滤镜"; color: "#34D399"; font.family: "Microsoft YaHei UI"; font.pixelSize: 12; font.bold: true }

            RowLayout {
                Layout.fillWidth: true; spacing: 10
                Text { text: "编码器"; color: "#94A3B8"; font.pixelSize: 12 }
                DarkComboBox {
                    id: cmbEnc
                    model: ["auto", "h264_nvenc", "h264_mf", "libx264"]
                    currentIndex: Math.max(0, model.indexOf(app.selectedEncoder))
                    implicitWidth: 135
                }
                Item { Layout.fillWidth: true }
                Text { text: "画质 CQ"; color: "#94A3B8"; font.pixelSize: 12 }
                DarkSpinBox { id: spinQ; from: 10; to: 35; value: app.quality }
            }

            RowLayout {
                Layout.fillWidth: true; spacing: 10
                Text { text: "固定码率"; color: "#94A3B8"; font.pixelSize: 12 }
                DarkTextField {
                    id: txtBitrate
                    Layout.fillWidth: true
                    placeholderText: "留空使用 CQ 模式，例如 5120k"
                }
            }

            DarkCheckBox {
                id: chkApplyGpu
                text: "应用当前 GPUPixel 实时美颜 / 调色滤镜"
                labelColor: "#34D399"
                checked: app.gpuEnabled
            }
            DarkCheckBox {
                id: chkBurnSub
                text: "同时硬写入烧录外挂字幕"
            }
            RowLayout {
                visible: chkBurnSub.checked
                Layout.fillWidth: true; spacing: 6
                DarkTextField { id: txtBurnSub; Layout.fillWidth: true; placeholderText: "选择 .srt / .ass 字幕文件" }
                DarkButton { text: "浏览"; onClicked: pickSubDialog.open() }
            }
        }

        Rectangle { Layout.fillWidth: true; height: 1; color: "#222938" }

        RowLayout {
            Layout.fillWidth: true; spacing: 8
            Item { Layout.fillWidth: true }
            DarkButton { text: "取消"; hPad: 16; implicitHeight: 34; onClicked: root.close() }
            DarkButton {
                text: "选择路径并导出"
                variant: "success"
                hPad: 20; implicitHeight: 34; fontSize: 13
                onClicked: {
                    if (rbMergeSingle.checked) {
                        saveSingleDialog.selectedFile = app.defaultOutputUrl("_cut", ".mp4")
                        saveSingleDialog.open()
                    } else {
                        saveMultiDirDialog.currentFolder = app.defaultOutputDirUrl()
                        saveMultiDirDialog.open()
                    }
                }
            }
        }
    }
}
