import QtQuick
import QtQuick.Controls

ComboBox {
    id: control
    implicitHeight: 30

    background: Rectangle {
        radius: 6
        color: control.hovered ? "#1A1F2C" : "#13161F"
        border.color: control.popup.visible ? "#3B82F6" : (control.hovered ? "#3E4861" : "#2A3142")
        border.width: 1
    }

    contentItem: Text {
        leftPadding: 10
        rightPadding: 26
        text: control.displayText
        font.family: "Microsoft YaHei UI"
        font.pixelSize: 12
        color: "#E6ECF5"
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    indicator: Text {
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        text: "▾"
        color: "#8B95A9"
        font.pixelSize: 11
    }

    delegate: ItemDelegate {
        width: control.width
        height: 30
        highlighted: control.highlightedIndex === index
        background: Rectangle {
            color: highlighted ? "#243450" : "transparent"
            radius: 4
        }
        contentItem: Text {
            text: control.textRole ? (Array.isArray(control.model) ? modelData[control.textRole] : model[control.textRole]) : modelData
            color: highlighted ? "#FFFFFF" : "#D8E0EE"
            font.family: "Microsoft YaHei UI"
            font.pixelSize: 12
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            leftPadding: 8
        }
    }

    popup: Popup {
        y: control.height + 3
        width: control.width
        implicitHeight: Math.min(contentItem.implicitHeight + 8, 220)
        padding: 4
        background: Rectangle {
            color: "#181C27"
            border.color: "#2E364A"
            border.width: 1
            radius: 6
        }
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
            ScrollIndicator.vertical: ScrollIndicator {}
        }
    }
}
