import QtQuick
import QtQuick.Controls

Switch {
    id: control
    implicitWidth: 38
    implicitHeight: 20
    focusPolicy: Qt.NoFocus

    indicator: Rectangle {
        implicitWidth: 38
        implicitHeight: 20
        radius: 10
        color: control.checked ? "#10B981" : "#252B3B"
        border.color: control.checked ? "#10B981" : "#374056"
        border.width: 1
        Behavior on color { ColorAnimation { duration: 120 } }

        Rectangle {
            x: control.checked ? parent.width - width - 3 : 3
            anchors.verticalCenter: parent.verticalCenter
            width: 14; height: 14; radius: 7
            color: "#FFFFFF"
            Behavior on x { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
        }
    }

    contentItem: Item {}
}
