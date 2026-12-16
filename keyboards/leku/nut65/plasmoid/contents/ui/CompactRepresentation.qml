import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.plasma.plasmoid

MouseArea {
    id: compactRoot

    property bool wasExpanded: false

    activeFocusOnTab: true
    hoverEnabled: true

    Accessible.name: Plasmoid.title
    Accessible.description: root.toolTipSubText
    Accessible.role: Accessible.Button

    onPressed: wasExpanded = root.expanded
    onClicked: root.expanded = !wasExpanded

    Kirigami.Icon {
        anchors.fill: parent
        source: "input-keyboard-symbolic"
        active: compactRoot.containsMouse
        isMask: true
        opacity: root.connected ? 1.0 : 0.55
    }
}
