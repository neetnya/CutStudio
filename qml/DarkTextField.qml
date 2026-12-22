import QtQuick
import QtQuick.Controls

TextField {
    id: control
    implicitHeight: 30
    color: "#EDF2F8"
    placeholderTextColor: "#58637A"
    selectionColor: "#2563EB"
    selectedTextColor: "#FFFFFF"
    font.family: "Microsoft YaHei UI"
    font.pixelSize: 12
    leftPadding: 9
    rightPadding: 9
    verticalAlignment: Text.AlignVCenter

    background: Rectangle {
        radius: 6
        color: "#10131B"
        border.color: control.activeFocus ? "#3B82F6" : "#2A3142"
        border.width: 1
    }
}
