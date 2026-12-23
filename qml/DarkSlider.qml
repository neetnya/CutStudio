import QtQuick
import QtQuick.Controls

Slider {
    id: control
    property color accentColor: "#3B82F6"
    implicitHeight: 20
    focusPolicy: Qt.NoFocus

    background: Rectangle {
        x: control.leftPadding
        y: control.topPadding + control.availableHeight / 2 - height / 2
        width: control.availableWidth
        height: 4
        radius: 2
        color: "#252B3B"

        Rectangle {
            width: control.visualPosition * parent.width
            height: parent.height
            radius: 2
            color: control.enabled ? control.accentColor : "#475569"
        }
    }

    handle: Rectangle {
        x: control.leftPadding + control.visualPosition * (control.availableWidth - width)
        y: control.topPadding + control.availableHeight / 2 - height / 2
        width: control.pressed ? 14 : 12
        height: control.pressed ? 14 : 12
        radius: width / 2
        color: control.enabled ? "#F8FAFC" : "#64748B"
        border.color: control.enabled ? control.accentColor : "#475569"
        border.width: 2
        Behavior on width { NumberAnimation { duration: 80 } }
        Behavior on height { NumberAnimation { duration: 80 } }
    }
}
