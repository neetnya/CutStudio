import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    implicitHeight: 36

    property var videoItem
    property double timelineZoom: 1.0
    signal zoomChangedBySlider(double z)
    signal exportClicked()
    signal fullscreenClicked()

    // Left: Cut In / Cut Out / Add Segment
    Row {
        id: leftRow
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        spacing: 6

        DarkButton {
            text: "设起点 I"
            variant: "primary"
            implicitHeight: 32
            hPad: 10
            ToolTip.visible: hovered; ToolTip.text: "将当前位置设为选中分段起点 (I)"
            onClicked: app.setCurrentSegmentIn()
        }
        DarkButton {
            text: "设终点 O"
            variant: "success"
            implicitHeight: 32
            hPad: 10
            ToolTip.visible: hovered; ToolTip.text: "将当前位置设为选中分段终点 (O)"
            onClicked: app.setCurrentSegmentOut()
        }
        DarkButton {
            text: "+ 分段 N"
            implicitHeight: 32
            hPad: 10
            ToolTip.visible: hovered; ToolTip.text: "在当前位置新增分段 (N)"
            onClicked: app.addSegmentAtPlayhead()
        }
    }

    // True Geometric Center when space permits, clamped so it NEVER overlaps Left or Right controls
    Rectangle {
        id: centerCapsule
        anchors.verticalCenter: parent.verticalCenter
        x: Math.max(leftRow.width + 8, Math.min((root.width - width) / 2, rightRow.x - width - 8))
        radius: 7
        color: "#161B26"
        border.color: "#283044"
        border.width: 1
        implicitHeight: 34
        implicitWidth: transportRow.implicitWidth + 6

        Row {
            id: transportRow
            anchors.centerIn: parent
            spacing: 0

            component SegBtn: Button {
                property string tipText: ""
                implicitHeight: 30
                implicitWidth: 36
                hoverEnabled: true
                focusPolicy: Qt.NoFocus
                ToolTip.visible: hovered && tipText !== ""
                ToolTip.text: tipText
                background: Rectangle {
                    radius: 5
                    color: parent.down ? "#1F293D" : (parent.hovered ? "#252D40" : "transparent")
                }
                contentItem: Text {
                    text: parent.text
                    color: parent.hovered ? "#FFFFFF" : "#D4DCEB"
                    font.family: "Segoe UI"
                    font.pixelSize: 14
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }

            SegBtn {
                text: "«"
                tipText: "上一关键帧 ([)"
                onClicked: app.jumpKeyframe(-1)
            }
            Rectangle { width: 1; height: 16; anchors.verticalCenter: parent.verticalCenter; color: "#262D40" }
            SegBtn {
                text: "‹"
                tipText: "上一帧 (,)，← 后退 5s"
                onClicked: if (videoItem) videoItem.frameBackStep()
            }
            Rectangle { width: 1; height: 16; anchors.verticalCenter: parent.verticalCenter; color: "#262D40" }
            SegBtn {
                implicitWidth: 46
                text: videoItem && !videoItem.paused ? "❚❚" : "▶"
                tipText: "播放 / 暂停 (Space)"
                onClicked: if (videoItem) videoItem.togglePause()
            }
            Rectangle { width: 1; height: 16; anchors.verticalCenter: parent.verticalCenter; color: "#262D40" }
            SegBtn {
                text: "›"
                tipText: "下一帧 (.)，→ 前进 5s"
                onClicked: if (videoItem) videoItem.frameStep()
            }
            Rectangle { width: 1; height: 16; anchors.verticalCenter: parent.verticalCenter; color: "#262D40" }
            SegBtn {
                text: "»"
                tipText: "下一关键帧 (])"
                onClicked: app.jumpKeyframe(1)
            }
        }
    }

    // Right: Volume + Zoom + Timecode Pill + Emerald Export CTA
    Row {
        id: rightRow
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        spacing: 6

        // Preview Volume & Mute Control
        DarkButton {
            anchors.verticalCenter: parent.verticalCenter
            variant: "ghost"
            implicitHeight: 26
            hPad: 6
            fontSize: 11
            text: (videoItem && (videoItem.muted || videoItem.volume <= 0))
                  ? "静音"
                  : ("音量 " + Math.round(videoItem ? videoItem.volume : 100) + "%")
            ToolTip.visible: hovered; ToolTip.text: "点击静音 / 取消静音 (M)"
            onClicked: if (videoItem) videoItem.toggleMute()
        }
        DarkSlider {
            anchors.verticalCenter: parent.verticalCenter
            from: 0; to: 100
            value: (videoItem && !videoItem.muted) ? videoItem.volume : 0
            width: 58
            onMoved: if (videoItem) videoItem.setVolume(value)
        }

        Rectangle { width: 1; height: 16; anchors.verticalCenter: parent.verticalCenter; color: "#23293A" }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: timelineZoom.toFixed(1) + "x"
            color: "#6B768B"
            font.family: "Consolas"
            font.pixelSize: 11
            width: 28
            horizontalAlignment: Text.AlignRight
        }
        DarkSlider {
            anchors.verticalCenter: parent.verticalCenter
            from: 1.0; to: 30.0; value: timelineZoom
            width: 62
            onMoved: root.zoomChangedBySlider(value)
        }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            radius: 6
            color: "#0C0F16"
            border.color: "#222938"
            height: 32
            width: tcText.implicitWidth + 16
            Text {
                id: tcText
                anchors.centerIn: parent
                text: app.formatTime(videoItem ? videoItem.currentTime : 0) + " / " + app.formatTime(app.duration)
                color: "#93C5FD"
                font.family: "Consolas"
                font.pixelSize: 12
                font.bold: true
            }
        }

        DarkButton {
            anchors.verticalCenter: parent.verticalCenter
            text: "全屏"
            implicitHeight: 32
            hPad: 10
            ToolTip.visible: hovered
            ToolTip.text: "全屏预览 (Enter / 双击画面)"
            onClicked: root.fullscreenClicked()
        }

        DarkButton {
            anchors.verticalCenter: parent.verticalCenter
            text: "导出"
            variant: "success"
            implicitHeight: 34
            hPad: 18
            fontSize: 13
            enabled: app.currentVideoPath !== "" && !app.busy
            onClicked: root.exportClicked()
        }
    }
}
