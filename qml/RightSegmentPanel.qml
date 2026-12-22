import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    property var videoItem

    color: "#11141D"

    // Left hairline divider
    Rectangle {
        anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom
        width: 1; color: "#1E2330"
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            Text {
                text: "裁剪分段"
                color: "#F1F5F9"; font.family: "Microsoft YaHei UI"; font.pixelSize: 13; font.bold: true
            }
            Item { Layout.fillWidth: true }
            DarkButton {
                text: "+ 新增"
                implicitHeight: 24
                fontSize: 11
                hPad: 8
                onClicked: app.addSegmentAtPlayhead()
            }
        }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            spacing: 6
            model: app.segments

            delegate: Rectangle {
                width: ListView.view.width
                height: 58
                radius: 6
                property bool isSelected: index === app.segments.selectedIndex
                color: isSelected ? "#192438" : "#161A24"
                border.color: isSelected ? model.color : "#23293A"
                border.width: 1

                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        app.segments.selectedIndex = index
                        if (root.videoItem) root.videoItem.seekAbsolute(model.startSeconds)
                    }
                }

                // Left color bar
                Rectangle {
                    width: 3
                    anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom
                    anchors.margins: 5
                    radius: 2
                    color: model.color
                    opacity: model.enabled ? 1.0 : 0.25
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 13; anchors.rightMargin: 8; anchors.topMargin: 6; anchors.bottomMargin: 6
                    spacing: 3

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        DarkCheckBox {
                            checked: model.enabled
                            onToggled: app.segments.toggleSegmentEnabled(index)
                        }
                        Text {
                            text: model.name
                            color: model.enabled ? "#F1F5F9" : "#64748B"
                            font.family: "Microsoft YaHei UI"
                            font.pixelSize: 12; font.bold: true
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }
                        Text {
                            text: model.durationSeconds.toFixed(2) + "s"
                            color: "#93C5FD"; font.family: "Consolas"; font.pixelSize: 11
                        }
                        DarkButton {
                            text: "✕"
                            variant: "ghost"
                            implicitWidth: 22; implicitHeight: 22; hPad: 0; fontSize: 11
                            onClicked: app.segments.removeSegment(index)
                        }
                    }

                    Text {
                        text: app.formatTime(model.startSeconds) + "  →  " + app.formatTime(model.endSeconds)
                        color: "#7C879C"
                        font.family: "Consolas"
                        font.pixelSize: 11
                    }
                }
            }
        }
    }
}
