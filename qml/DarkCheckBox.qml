import QtQuick
import QtQuick.Controls

CheckBox {
    id: control
    property color labelColor: "#D8E0EE"
    property int fontSize: 12
    spacing: 7
    implicitHeight: 22
    focusPolicy: Qt.NoFocus

    indicator: Rectangle {
        implicitWidth: 15
        implicitHeight: 15
        x: control.leftPadding
        y: parent.height / 2 - height / 2
        radius: 4
        color: control.checked ? "#2563EB" : "#12151E"
        border.color: control.checked ? "#3B82F6" : (control.hovered ? "#4E5B78" : "#343D52")
        border.width: 1

        Text {
            anchors.centerIn: parent
            text: "✓"
            color: "#FFFFFF"
            font.pixelSize: 11
            font.bold: true
            visible: control.checked
        }
    }

    contentItem: Text {
        text: control.text
        font.family: "Microsoft YaHei UI"
        font.pixelSize: control.fontSize
        color: control.enabled ? control.labelColor : "#5A647B"
        verticalAlignment: Text.AlignVCenter
        leftPadding: control.indicator.width + control.spacing
    }
}
