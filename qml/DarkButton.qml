import QtQuick
import QtQuick.Controls

Button {
    id: control
    property string variant: "default" // "default" | "ghost" | "primary" | "success" | "danger" | "active"
    property int hPad: 11
    property int fontSize: 12
    property bool boldText: variant === "primary" || variant === "success"

    implicitHeight: 30
    hoverEnabled: true
    focusPolicy: Qt.NoFocus

    readonly property color bgNormal: {
        if (!enabled) return "#161922"
        if (checked || variant === "active") return "#1D3354"
        if (variant === "primary") return "#2563EB"
        if (variant === "success") return "#059669"
        if (variant === "danger") return "#DC2626"
        if (variant === "ghost") return "transparent"
        return "#1E222E"
    }
    readonly property color bgHover: {
        if (!enabled) return "#161922"
        if (checked || variant === "active") return "#243F68"
        if (variant === "primary") return "#3B82F6"
        if (variant === "success") return "#10B981"
        if (variant === "danger") return "#EF4444"
        if (variant === "ghost") return "#202534"
        return "#282E3F"
    }
    readonly property color bdColor: {
        if (!enabled) return "#1F2430"
        if (checked || variant === "active") return "#3B82F6"
        if (variant === "primary" || variant === "success" || variant === "danger" || variant === "ghost") return "transparent"
        return "#2C3346"
    }

    background: Rectangle {
        radius: 6
        color: control.down ? Qt.darker(control.bgHover, 1.15) : (control.hovered ? control.bgHover : control.bgNormal)
        border.color: control.bdColor
        border.width: 1
        Behavior on color { ColorAnimation { duration: 100 } }
    }

    contentItem: Text {
        text: control.text
        font.family: "Microsoft YaHei UI"
        font.pixelSize: control.fontSize
        font.bold: control.boldText
        color: !control.enabled ? "#525C73"
             : (control.variant === "primary" || control.variant === "success" || control.variant === "danger" ? "#FFFFFF" : "#E6ECF5")
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        leftPadding: control.hPad
        rightPadding: control.hPad
    }
}
