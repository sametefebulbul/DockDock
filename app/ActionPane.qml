import QtQuick

Item {
    id: root

    property string query: ""
    property bool copied: false
    readonly property string actionLabel: copied ? qsTr("Kopyalandı") : qsTr("Metni kopyala")

    signal copyRequested()

    implicitWidth: 674
    implicitHeight: 74

    Accessible.role: Accessible.Button
    Accessible.name: root.actionLabel
    Accessible.description: qsTr("Sorguyu panoya kopyala")
    Accessible.onPressAction: root.copyQuery()

    function copyQuery() {
        if (query.trim().length === 0)
            return
        copyRequested()
        copied = true
        feedbackTimer.restart()
    }

    onQueryChanged: {
        feedbackTimer.stop()
        copied = false
    }

    Timer {
        id: feedbackTimer
        interval: 900
        repeat: false
        onTriggered: root.copied = false
    }

    // Fine divider above the single actionable row.
    Rectangle {
        id: divider
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 1
        color: "#1fffffff"
    }

    // Inset rounded hover fill.
    Rectangle {
        id: hoverFill
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: divider.bottom
        anchors.bottom: parent.bottom
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        anchors.topMargin: 6
        anchors.bottomMargin: 6
        radius: 13
        color: "#2b9fb4ff"
        border.width: 1
        border.color: "#2eaab8ff"
        opacity: pointer.containsMouse ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 110; easing.type: Easing.OutCubic } }
    }

    MouseArea {
        id: pointer
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        cursorShape: Qt.PointingHandCursor
        onClicked: root.copyQuery()
    }

    Canvas {
        id: copyIcon
        width: 20
        height: 20
        anchors.left: parent.left
        anchors.leftMargin: 16
        anchors.verticalCenter: parent.verticalCenter
        onPaint: {
            var c = getContext("2d")
            c.reset()
            c.lineWidth = 1.6
            c.lineCap = "round"
            c.lineJoin = "round"

            function roundedRect(x, y, w, h, r) {
                c.beginPath()
                c.moveTo(x + r, y)
                c.lineTo(x + w - r, y)
                c.quadraticCurveTo(x + w, y, x + w, y + r)
                c.lineTo(x + w, y + h - r)
                c.quadraticCurveTo(x + w, y + h, x + w - r, y + h)
                c.lineTo(x + r, y + h)
                c.quadraticCurveTo(x, y + h, x, y + h - r)
                c.lineTo(x, y + r)
                c.quadraticCurveTo(x, y, x + r, y)
                c.closePath()
            }

            // Back sheet, slightly dimmer for depth.
            c.strokeStyle = "#b9c5e8"
            roundedRect(7, 3, 9.5, 11.5, 2.2)
            c.stroke()

            // Front sheet.
            c.strokeStyle = "#f2f5ff"
            roundedRect(3.5, 6, 9.5, 11, 2.2)
            c.stroke()
        }
    }

    Text {
        id: label
        anchors.left: copyIcon.right
        anchors.leftMargin: 11
        anchors.right: keycap.left
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        text: root.actionLabel
        color: "#f5f7fb"
        font.family: "Adwaita Sans"
        font.pixelSize: 15
        font.weight: Font.Medium
        elide: Text.ElideRight
    }

    Rectangle {
        id: keycap
        anchors.right: parent.right
        anchors.rightMargin: 14
        anchors.verticalCenter: parent.verticalCenter
        width: 27
        height: 22
        radius: 6
        color: "#14ffffff"
        border.width: 1
        border.color: "#2effffff"

        Text {
            anchors.centerIn: parent
            text: "↵"
            color: "#c7d0e8"
            font.family: "Adwaita Sans"
            font.pixelSize: 12
            font.weight: Font.Medium
        }
    }
}
