import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.plasma.components as PlasmaComponents3

PlasmaComponents3.ToolButton {
    id: swatchBtn

    property color swatchColor: "#ffffff"
    property string toolTipText: ""

    implicitWidth: Kirigami.Units.gridUnit * 1.8
    implicitHeight: Kirigami.Units.gridUnit * 1.8
    padding: Kirigami.Units.smallSpacing

    PlasmaComponents3.ToolTip.text: toolTipText
    PlasmaComponents3.ToolTip.visible: hovered && toolTipText.length > 0
    PlasmaComponents3.ToolTip.delay: Kirigami.Units.toolTipDelay

    contentItem: Item {
        Rectangle {
            anchors.centerIn: parent
            width: Kirigami.Units.iconSizes.small
            height: Kirigami.Units.iconSizes.small
            radius: width / 2
            color: swatchBtn.enabled ? swatchBtn.swatchColor : "transparent"
            border.width: 1
            border.color: swatchBtn.enabled
                ? Qt.rgba(Kirigami.Theme.textColor.r, Kirigami.Theme.textColor.g, Kirigami.Theme.textColor.b, 0.35)
                : Kirigami.Theme.disabledTextColor
            opacity: swatchBtn.enabled ? 1.0 : 0.4
        }
    }
}
