import QtQuick
import QtQuick.Controls

SpinBox {
    id: control
    implicitWidth: 96
    implicitHeight: 30
    editable: true

    background: Rectangle {
        radius: 6
        color: "#10131B"
        border.color: control.activeFocus ? "#3B82F6" : "#2A3142"
        border.width: 1
    }

    contentItem: TextInput {
        text: control.textFromValue(control.value, control.locale)
        font.family: "Consolas"
        font.pixelSize: 12
        color: "#EDF2F8"
        selectionColor: "#2563EB"
        horizontalAlignment: Qt.AlignHCenter
        verticalAlignment: Qt.AlignVCenter
        readOnly: !control.editable
        validator: control.validator
    }

    up.indicator: Rectangle {
        x: parent.width - width
        height: parent.height
        width: 24
        radius: 5
        color: control.up.hovered ? "#252C3D" : "transparent"
        Text {
            anchors.centerIn: parent
            text: "+"
            color: "#CBD5E1"
            font.pixelSize: 13
        }
    }

    down.indicator: Rectangle {
        x: 0
        height: parent.height
        width: 24
        radius: 5
        color: control.down.hovered ? "#252C3D" : "transparent"
        Text {
            anchors.centerIn: parent
            text: "−"
            color: "#CBD5E1"
            font.pixelSize: 13
        }
    }
}
