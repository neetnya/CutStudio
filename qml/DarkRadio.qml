import QtQuick
import QtQuick.Controls

RadioButton {
    id: control
    property int fontSize: 12
    spacing: 7
    implicitHeight: 22

    indicator: Rectangle {
        implicitWidth: 15
        implicitHeight: 15
        x: control.leftPadding
        y: parent.height / 2 - height / 2
        radius: 8
        color: "#12151E"
        border.color: control.checked ? "#3B82F6" : (control.hovered ? "#4E5B78" : "#343D52")
        border.width: 1.5

        Rectangle {
            width: 7; height: 7; radius: 4
            anchors.centerIn: parent
            color: "#3B82F6"
            visible: control.checked
        }
    }

    contentItem: Text {
        text: control.text
        font.family: "Microsoft YaHei UI"
        font.pixelSize: control.fontSize
        color: control.enabled ? "#E6ECF5" : "#5A647B"
        verticalAlignment: Text.AlignVCenter
        leftPadding: control.indicator.width + control.spacing
    }
}
