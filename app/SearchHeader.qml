import QtQuick

Item {
    id: root

    implicitWidth: 480
    implicitHeight: 72

    property alias field: input
    property bool locked: false
    property string placeholderText: qsTr("Nasıl yardımcı olabilirim?")

    signal dismissed()
    signal submitted()
    signal moveRequested(int delta)

    function clearSearch() {
        if (input.text.length > 0)
            input.text = ""
        input.forceActiveFocus()
    }

    Canvas {
        id: searchIcon
        anchors.left: parent.left
        anchors.leftMargin: 18
        anchors.verticalCenter: parent.verticalCenter
        width: 24
        height: 24
        antialiasing: true

        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            ctx.strokeStyle = "#adbbff"
            ctx.lineWidth = 2
            ctx.lineCap = "round"
            ctx.lineJoin = "round"
            ctx.beginPath()
            ctx.arc(10, 10, 6.2, 0, Math.PI * 2)
            ctx.moveTo(14.38, 14.38)
            ctx.lineTo(20.5, 20.5)
            ctx.stroke()
        }
    }

    Text {
        id: placeholder
        anchors.left: input.left
        anchors.right: input.right
        anchors.verticalCenter: input.verticalCenter
        visible: input.text.length === 0 && input.preeditText.length === 0
        text: root.placeholderText
        color: "#8a93a8"
        font: input.font
        elide: Text.ElideRight
        textFormat: Text.PlainText
    }

    TextInput {
        id: input
        objectName: "searchInput"
        anchors.left: searchIcon.right
        anchors.leftMargin: 11
        anchors.right: clearButton.visible ? clearButton.left : escKey.left
        anchors.rightMargin: clearButton.visible ? 8 : 10
        anchors.verticalCenter: parent.verticalCenter
        height: Math.ceil(metrics.height) + 4
        padding: 0
        topPadding: 0
        bottomPadding: 0
        leftPadding: 0
        rightPadding: 0
        color: "#f4f6fb"
        selectionColor: "#6d80ff"
        selectedTextColor: "#ffffff"
        font.family: "Adwaita Sans"
        font.pixelSize: 22
        verticalAlignment: TextInput.AlignVCenter
        wrapMode: TextInput.NoWrap
        clip: true
        autoScroll: true
        selectByMouse: true
        enabled: !root.locked
        readOnly: root.locked

        cursorDelegate: Rectangle {
            width: 2
            radius: 1
            color: "#adbbff"
        }

        Accessible.role: Accessible.EditableText
        Accessible.name: qsTr("DockDock’ta ara")
        Accessible.description: qsTr("Arama girişi")

        Keys.onUpPressed: function(event) {
            root.moveRequested(-1)
            event.accepted = true
        }

        Keys.onDownPressed: function(event) {
            root.moveRequested(1)
            event.accepted = true
        }

        onAccepted: {
            if (input.preeditText.length === 0)
                root.submitted()
        }
    }

    FontMetrics {
        id: metrics
        font: input.font
    }

    Item {
        id: clearButton
        anchors.right: escKey.left
        anchors.rightMargin: 6
        anchors.verticalCenter: parent.verticalCenter
        width: 28
        height: 28
        visible: input.text.length > 0 && !root.locked
        enabled: !root.locked
        scale: clearMouse.pressed ? 0.9 : 1
        opacity: clearMouse.containsMouse ? 1 : 0.78

        Behavior on scale {
            NumberAnimation {
                duration: 80
                easing.type: Easing.OutCubic
            }
        }

        Behavior on opacity {
            NumberAnimation {
                duration: 110
                easing.type: Easing.OutCubic
            }
        }

        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Aramayı temizle")
        Accessible.description: qsTr("Arama alanını temizle")
        Accessible.onPressAction: root.clearSearch()

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: clearMouse.pressed ? "#33adbbff" : clearMouse.containsMouse ? "#24adbbff" : "transparent"
            border.width: 1
            border.color: clearMouse.containsMouse ? "#55adbbff" : "transparent"
        }

        Canvas {
            id: clearIcon
            anchors.centerIn: parent
            width: 16
            height: 16
            antialiasing: true
            property bool hovered: clearMouse.containsMouse

            onHoveredChanged: requestPaint()

            onPaint: {
                var ctx = getContext("2d")
                ctx.reset()
                ctx.strokeStyle = hovered ? "#f2f5ff" : "#a8b3ca"
                ctx.lineWidth = 1.8
                ctx.lineCap = "round"
                ctx.lineJoin = "round"
                ctx.beginPath()
                ctx.moveTo(4, 4)
                ctx.lineTo(12, 12)
                ctx.moveTo(12, 4)
                ctx.lineTo(4, 12)
                ctx.stroke()
            }
        }

        MouseArea {
            id: clearMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.clearSearch()
        }
    }

    Item {
        id: escKey
        anchors.right: parent.right
        anchors.rightMargin: 16
        anchors.verticalCenter: parent.verticalCenter
        width: 38
        height: 26
        scale: escMouse.pressed ? 0.95 : 1

        Behavior on scale {
            NumberAnimation {
                duration: 80
                easing.type: Easing.OutCubic
            }
        }

        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Esc")
        Accessible.description: qsTr("Aramayı kapat")
        Accessible.onPressAction: root.dismissed()

        Rectangle {
            anchors.fill: parent
            radius: 7
            color: escMouse.pressed ? "#283146" : escMouse.containsMouse ? "#222a3b" : "#181d29"
            border.width: 1
            border.color: escMouse.pressed ? "#adbbff" : escMouse.containsMouse ? "#8796bb" : "#3c4559"

            Behavior on color {
                ColorAnimation { duration: 110 }
            }
        }

        Rectangle {
            anchors.top: parent.top
            anchors.topMargin: 2
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width - 14
            height: 1
            radius: 1
            color: "#24ffffff"
            opacity: escMouse.containsMouse ? 1 : 0.5

            Behavior on opacity {
                NumberAnimation { duration: 110 }
            }
        }

        Text {
            anchors.centerIn: parent
            text: qsTr("Esc")
            color: escMouse.containsMouse || escMouse.pressed ? "#f2f5ff" : "#b8c2d6"
            font.family: "Adwaita Sans"
            font.pixelSize: 11
            font.weight: Font.DemiBold
            font.letterSpacing: 0.2
        }

        MouseArea {
            id: escMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.dismissed()
        }
    }
}
