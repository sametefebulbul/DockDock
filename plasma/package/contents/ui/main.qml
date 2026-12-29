import QtQuick
import org.kde.plasma.plasmoid

PlasmoidItem {
    id: root

    preferredRepresentation: compactRepresentation
    compactRepresentation: Item {
        implicitWidth: 24
        implicitHeight: 24

        Rectangle {
            anchors.centerIn: parent
            width: 8
            height: 8
            radius: 4
            color: "#3daee9"
        }
    }
    fullRepresentation: Item {
        implicitWidth: 48
        implicitHeight: 48
    }

    Component.onCompleted: Plasmoid.attach(root)
    Component.onDestruction: Plasmoid.detach()
}
