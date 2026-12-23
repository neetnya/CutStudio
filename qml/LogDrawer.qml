import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    property bool expanded: false

    color: "#0D1017"
    implicitHeight: expanded ? 170 : 32

    Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 1; color: "#1E2330" }

    Connections {
        target: app
        function onTaskCompleted(success, message) {
            if (!success) root.expanded = true
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 12; anchors.rightMargin: 12
        anchors.topMargin: 4; anchors.bottomMargin: 4
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Rectangle {
                width: 7; height: 7; radius: 4
                color: app.statusColor
            }
            Text {
                text: app.statusText
                color: "#CBD5E1"; font.family: "Microsoft YaHei UI"; font.pixelSize: 12
            }
            Rectangle {
                visible: app.busy
                width: 140; height: 5; radius: 2.5
                color: "#1E2433"
                clip: true

                // Determinate real progress bar when FFmpeg reports duration/frames
                Rectangle {
                    visible: app.progress >= 0
                    width: parent.width * Math.max(0, Math.min(1, app.progress))
                    height: parent.height; radius: 2.5; color: "#3B82F6"
                    Behavior on width { NumberAnimation { duration: 120 } }
                }

                // Indeterminate animation when duration is unknown
                Rectangle {
                    visible: app.progress < 0
                    width: 44; height: parent.height; radius: 2.5; color: "#3B82F6"
                    SequentialAnimation on x {
                        running: app.busy && app.progress < 0
                        loops: Animation.Infinite
                        NumberAnimation { from: -44; to: 140; duration: 900; easing.type: Easing.InOutQuad }
                    }
                }
            }
            Text {
                visible: app.busy && app.progress >= 0
                text: (app.progress * 100 < 10 ? (app.progress * 100).toFixed(1) : Math.round(app.progress * 100)) + "%"
                color: "#93C5FD"; font.family: "Consolas"; font.pixelSize: 11
            }

            Item { Layout.fillWidth: true }

            DarkButton {
                text: "清空日志"
                variant: "ghost"
                implicitHeight: 22; fontSize: 11; hPad: 8
                onClicked: app.clearLog()
            }
            DarkButton {
                text: root.expanded ? "收起日志 ▼" : "日志 ▲"
                variant: "ghost"
                implicitHeight: 22; fontSize: 11; hPad: 8
                onClicked: root.expanded = !root.expanded
            }
            DarkButton {
                text: "停止任务"
                variant: "danger"
                enabled: app.busy
                implicitHeight: 22; fontSize: 11; hPad: 10
                onClicked: app.cancelTask()
            }
        }

        ScrollView {
            visible: root.expanded
            Layout.fillWidth: true
            Layout.fillHeight: true
            Component.onCompleted: if (contentItem) contentItem.boundsBehavior = Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
                implicitWidth: 5
                background: Item {}
                contentItem: Rectangle {
                    radius: 2.5
                    color: parent.pressed ? "#475569" : "#2A3346"
                    opacity: parent.active || parent.hovered ? 0.9 : 0.0
                    Behavior on opacity { NumberAnimation { duration: 150 } }
                }
            }
            TextArea {
                id: logArea
                text: app.logText
                readOnly: true
                wrapMode: TextArea.NoWrap
                color: "#94A3B8"
                font.family: "Consolas"
                font.pixelSize: 11
                background: Rectangle { color: "#080A0F"; radius: 4 }
                onTextChanged: cursorPosition = length
            }
        }
    }
}
