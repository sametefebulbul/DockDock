import QtQuick
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore

PlasmoidItem {
    id: root

    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    preferredRepresentation: compactRepresentation
    compactRepresentation: Item {
        implicitWidth: 1
        implicitHeight: 1
    }
    fullRepresentation: Item {
        implicitWidth: 1
        implicitHeight: 1
    }

    Component.onCompleted: Plasmoid.attach(root)
    Component.onDestruction: Plasmoid.detach()
}
