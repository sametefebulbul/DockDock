pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: root

    property var service: null

    readonly property string selectedKind: {
        if (service !== null && service !== undefined && typeof service.petKind === "string")
            return service.petKind
        return "cat"
    }
    readonly property bool petOn: service !== null && service !== undefined && service.petEnabled === true
    readonly property bool effectsOn: service !== null && service !== undefined && service.effectsEnabled === true

    signal closed()

    function selectPet(kind) {
        if (service === null || service === undefined)
            return
        service.setPetKind(kind)
        if (!petOn)
            service.setPetEnabled(true)
    }

    function togglePet() {
        if (service === null || service === undefined)
            return
        service.setPetEnabled(!petOn)
    }

    function toggleEffects() {
        if (service === null || service === undefined)
            return
        service.setEffectsEnabled(!effectsOn)
    }

    implicitWidth: 674
    implicitHeight: 196

    // Fine divider separating the pet settings from the search header.
    Rectangle {
        id: divider
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 1
        color: "#1fffffff"
    }

    Column {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: divider.bottom
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        anchors.topMargin: 10
        spacing: 10

        // Header row: title on the left, tactile done pill on the right.
        Item {
            width: parent.width
            height: 34

            Text {
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Yoldaş & Efektler")
                color: "#f5f7fb"
                font.family: "Adwaita Sans"
                font.pixelSize: 15
                font.weight: Font.DemiBold
                textFormat: Text.PlainText
            }

            Rectangle {
                id: doneButton
                objectName: "petSettingsDoneButton"
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                width: doneLabel.implicitWidth + 28
                height: 32
                radius: 11
                color: doneMouse.containsMouse ? "#4aa7b8ff" : "#339fb4ff"
                border.width: 1
                border.color: "#6fb8c8ff"
                scale: doneMouse.pressed ? 0.96 : 1

                Behavior on scale {
                    NumberAnimation { duration: 85; easing.type: Easing.OutCubic }
                }

                Behavior on color {
                    ColorAnimation { duration: 100 }
                }

                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Tamam")
                Accessible.description: qsTr("Yoldaş ayarlarını kapat")
                Accessible.onPressAction: root.closed()

                Text {
                    id: doneLabel
                    anchors.centerIn: parent
                    text: qsTr("Tamam")
                    color: "#f5f8ff"
                    font.family: "Adwaita Sans"
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    textFormat: Text.PlainText
                }

                MouseArea {
                    id: doneMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.closed()
                }
            }
        }

        // Three selectable companion cards.
        Row {
            width: parent.width
            height: 78
            spacing: 10

            // Cat
            Rectangle {
                id: catCard
                width: (parent.width - parent.spacing * 2) / 3
                height: 78
                radius: 14
                color: root.selectedKind === "cat"
                    ? "#339fb4ff"
                    : (catMouse.containsMouse ? "#22ffffff" : "#12ffffff")
                border.width: 1
                border.color: root.selectedKind === "cat" ? "#6fb8c8ff" : "#26ffffff"
                scale: catMouse.pressed ? 0.97 : 1

                Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutCubic } }
                Behavior on color { ColorAnimation { duration: 100 } }
                Behavior on border.color { ColorAnimation { duration: 100 } }

                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Kedi")
                Accessible.description: qsTr("Yoldaş olarak kediyi seç")
                Accessible.checkable: true
                Accessible.checked: root.selectedKind === "cat"
                Accessible.onPressAction: root.selectPet("cat")

                Column {
                    anchors.centerIn: parent
                    spacing: 4

                    Canvas {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 30
                        height: 28
                        antialiasing: true

                        onPaint: {
                            var c = getContext("2d")
                            c.reset()

                            // Ears
                            c.fillStyle = "#e09a60"
                            c.beginPath()
                            c.moveTo(5.5, 12)
                            c.lineTo(7.5, 3.5)
                            c.lineTo(12.5, 8.5)
                            c.closePath()
                            c.fill()
                            c.beginPath()
                            c.moveTo(17.5, 8.5)
                            c.lineTo(22.5, 3.5)
                            c.lineTo(24.5, 12)
                            c.closePath()
                            c.fill()

                            // Inner ears
                            c.fillStyle = "#f5c9a2"
                            c.beginPath()
                            c.moveTo(7.8, 9.5)
                            c.lineTo(8.3, 5.8)
                            c.lineTo(10.8, 8.4)
                            c.closePath()
                            c.fill()
                            c.beginPath()
                            c.moveTo(19.2, 8.4)
                            c.lineTo(21.7, 5.8)
                            c.lineTo(22.2, 9.5)
                            c.closePath()
                            c.fill()

                            // Head
                            c.fillStyle = "#f0b57f"
                            c.beginPath()
                            c.ellipse(4.5, 7.5, 21, 17)
                            c.fill()

                            // Muzzle
                            c.fillStyle = "#fbe7d2"
                            c.beginPath()
                            c.ellipse(9.5, 15, 11, 8)
                            c.fill()

                            // Eyes
                            c.fillStyle = "#3a2a24"
                            c.beginPath()
                            c.arc(11, 14.3, 1.15, 0, Math.PI * 2)
                            c.fill()
                            c.beginPath()
                            c.arc(19, 14.3, 1.15, 0, Math.PI * 2)
                            c.fill()

                            // Nose
                            c.fillStyle = "#d9826b"
                            c.beginPath()
                            c.moveTo(13.9, 16.3)
                            c.lineTo(16.1, 16.3)
                            c.lineTo(15, 17.6)
                            c.closePath()
                            c.fill()

                            // Whiskers
                            c.strokeStyle = "#c9976e"
                            c.lineWidth = 1
                            c.lineCap = "round"
                            c.beginPath()
                            c.moveTo(4.5, 16.5)
                            c.lineTo(8.5, 17)
                            c.moveTo(4.8, 19.2)
                            c.lineTo(8.6, 18.6)
                            c.moveTo(25.5, 16.5)
                            c.lineTo(21.5, 17)
                            c.moveTo(25.2, 19.2)
                            c.lineTo(21.4, 18.6)
                            c.stroke()
                        }
                    }

                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: qsTr("Kedi")
                        color: "#f5f7fb"
                        font.family: "Adwaita Sans"
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        textFormat: Text.PlainText
                    }
                }

                MouseArea {
                    id: catMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.selectPet("cat")
                }
            }

            // Fox
            Rectangle {
                id: foxCard
                width: (parent.width - parent.spacing * 2) / 3
                height: 78
                radius: 14
                color: root.selectedKind === "fox"
                    ? "#339fb4ff"
                    : (foxMouse.containsMouse ? "#22ffffff" : "#12ffffff")
                border.width: 1
                border.color: root.selectedKind === "fox" ? "#6fb8c8ff" : "#26ffffff"
                scale: foxMouse.pressed ? 0.97 : 1

                Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutCubic } }
                Behavior on color { ColorAnimation { duration: 100 } }
                Behavior on border.color { ColorAnimation { duration: 100 } }

                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Tilki")
                Accessible.description: qsTr("Yoldaş olarak tilkiyi seç")
                Accessible.checkable: true
                Accessible.checked: root.selectedKind === "fox"
                Accessible.onPressAction: root.selectPet("fox")

                Column {
                    anchors.centerIn: parent
                    spacing: 4

                    Canvas {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 30
                        height: 28
                        antialiasing: true

                        onPaint: {
                            var c = getContext("2d")
                            c.reset()

                            // Ears
                            c.fillStyle = "#d97b45"
                            c.beginPath()
                            c.moveTo(4.5, 13)
                            c.lineTo(7, 3)
                            c.lineTo(12.8, 8.5)
                            c.closePath()
                            c.fill()
                            c.beginPath()
                            c.moveTo(17.2, 8.5)
                            c.lineTo(23, 3)
                            c.lineTo(25.5, 13)
                            c.closePath()
                            c.fill()

                            // Inner ears
                            c.fillStyle = "#f3ddc3"
                            c.beginPath()
                            c.moveTo(7, 10)
                            c.lineTo(8, 5.3)
                            c.lineTo(10.8, 8.2)
                            c.closePath()
                            c.fill()
                            c.beginPath()
                            c.moveTo(19.2, 8.2)
                            c.lineTo(22, 5.3)
                            c.lineTo(23, 10)
                            c.closePath()
                            c.fill()

                            // Head
                            c.fillStyle = "#e58f55"
                            c.beginPath()
                            c.moveTo(15, 6.5)
                            c.lineTo(25, 12)
                            c.lineTo(22, 21)
                            c.lineTo(15, 25)
                            c.lineTo(8, 21)
                            c.lineTo(5, 12)
                            c.closePath()
                            c.fill()

                            // Cream cheeks and snout
                            c.fillStyle = "#f7e6cb"
                            c.beginPath()
                            c.moveTo(5.6, 14.5)
                            c.lineTo(12.5, 15)
                            c.lineTo(10, 22.5)
                            c.lineTo(8.4, 20.5)
                            c.closePath()
                            c.fill()
                            c.beginPath()
                            c.moveTo(24.4, 14.5)
                            c.lineTo(17.5, 15)
                            c.lineTo(20, 22.5)
                            c.lineTo(21.6, 20.5)
                            c.closePath()
                            c.fill()
                            c.beginPath()
                            c.moveTo(11.8, 17)
                            c.lineTo(15, 15.5)
                            c.lineTo(18.2, 17)
                            c.lineTo(15, 24)
                            c.closePath()
                            c.fill()

                            // Eyes
                            c.fillStyle = "#3a2a24"
                            c.beginPath()
                            c.arc(11, 14.2, 1.15, 0, Math.PI * 2)
                            c.fill()
                            c.beginPath()
                            c.arc(19, 14.2, 1.15, 0, Math.PI * 2)
                            c.fill()

                            // Nose
                            c.fillStyle = "#43302a"
                            c.beginPath()
                            c.arc(15, 21.8, 1.3, 0, Math.PI * 2)
                            c.fill()
                        }
                    }

                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: qsTr("Tilki")
                        color: "#f5f7fb"
                        font.family: "Adwaita Sans"
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        textFormat: Text.PlainText
                    }
                }

                MouseArea {
                    id: foxMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.selectPet("fox")
                }
            }

            // Frog
            Rectangle {
                id: frogCard
                width: (parent.width - parent.spacing * 2) / 3
                height: 78
                radius: 14
                color: root.selectedKind === "frog"
                    ? "#339fb4ff"
                    : (frogMouse.containsMouse ? "#22ffffff" : "#12ffffff")
                border.width: 1
                border.color: root.selectedKind === "frog" ? "#6fb8c8ff" : "#26ffffff"
                scale: frogMouse.pressed ? 0.97 : 1

                Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutCubic } }
                Behavior on color { ColorAnimation { duration: 100 } }
                Behavior on border.color { ColorAnimation { duration: 100 } }

                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Kurbağa")
                Accessible.description: qsTr("Yoldaş olarak kurbağayı seç")
                Accessible.checkable: true
                Accessible.checked: root.selectedKind === "frog"
                Accessible.onPressAction: root.selectPet("frog")

                Column {
                    anchors.centerIn: parent
                    spacing: 4

                    Canvas {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 30
                        height: 28
                        antialiasing: true

                        onPaint: {
                            var c = getContext("2d")
                            c.reset()

                            // Eye mounds
                            c.fillStyle = "#7fae7a"
                            c.beginPath()
                            c.arc(9, 8.5, 5.5, 0, Math.PI * 2)
                            c.fill()
                            c.beginPath()
                            c.arc(21, 8.5, 5.5, 0, Math.PI * 2)
                            c.fill()

                            // Head
                            c.fillStyle = "#8fbc88"
                            c.beginPath()
                            c.ellipse(4, 10, 22, 14)
                            c.fill()

                            // Belly / chin
                            c.fillStyle = "#cbe3bd"
                            c.beginPath()
                            c.ellipse(8, 17.5, 14, 7)
                            c.fill()

                            // Eyes
                            c.fillStyle = "#f5fbef"
                            c.beginPath()
                            c.arc(9, 8.5, 3.2, 0, Math.PI * 2)
                            c.fill()
                            c.beginPath()
                            c.arc(21, 8.5, 3.2, 0, Math.PI * 2)
                            c.fill()
                            c.fillStyle = "#2f3b31"
                            c.beginPath()
                            c.arc(9.4, 8.7, 1.5, 0, Math.PI * 2)
                            c.fill()
                            c.beginPath()
                            c.arc(20.6, 8.7, 1.5, 0, Math.PI * 2)
                            c.fill()
                            c.fillStyle = "#ffffff"
                            c.beginPath()
                            c.arc(9.9, 8.1, 0.55, 0, Math.PI * 2)
                            c.fill()
                            c.beginPath()
                            c.arc(21.1, 8.1, 0.55, 0, Math.PI * 2)
                            c.fill()

                            // Smile
                            c.strokeStyle = "#5b8357"
                            c.lineWidth = 1.2
                            c.lineCap = "round"
                            c.beginPath()
                            c.moveTo(9.5, 17)
                            c.quadraticCurveTo(15, 21, 20.5, 17)
                            c.stroke()

                            // Cheek dots
                            c.fillStyle = "#b9d6a8"
                            c.beginPath()
                            c.arc(6.7, 15.2, 1.1, 0, Math.PI * 2)
                            c.fill()
                            c.beginPath()
                            c.arc(23.3, 15.2, 1.1, 0, Math.PI * 2)
                            c.fill()
                        }
                    }

                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: qsTr("Kurbağa")
                        color: "#f5f7fb"
                        font.family: "Adwaita Sans"
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        textFormat: Text.PlainText
                    }
                }

                MouseArea {
                    id: frogMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.selectPet("frog")
                }
            }
        }

        // Two compact on/off rows.
        Row {
            width: parent.width
            height: 36
            spacing: 10

            // Companion above the bar
            Rectangle {
                id: petToggleRow
                width: (parent.width - parent.spacing) / 2
                height: 36
                radius: 10
                color: petRowMouse.containsMouse ? "#22ffffff" : "#12ffffff"
                border.width: 1
                border.color: root.petOn ? "#4d6fb8c8" : "#22ffffff"

                Behavior on color { ColorAnimation { duration: 100 } }
                Behavior on border.color { ColorAnimation { duration: 100 } }

                Accessible.role: Accessible.CheckBox
                Accessible.name: qsTr("Bar üstü yoldaş")
                Accessible.checkable: true
                Accessible.checked: root.petOn
                Accessible.onPressAction: root.togglePet()

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 12
                    anchors.right: petSwitch.left
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Bar üstü yoldaş")
                    color: "#f5f7fb"
                    font.family: "Adwaita Sans"
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                }

                Rectangle {
                    id: petSwitch
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    width: 40
                    height: 22
                    radius: 11
                    color: root.petOn ? "#669fb4ff" : "#22ffffff"
                    border.width: 1
                    border.color: root.petOn ? "#6fb8c8ff" : "#2effffff"

                    Behavior on color { ColorAnimation { duration: 120 } }
                    Behavior on border.color { ColorAnimation { duration: 120 } }

                    Rectangle {
                        id: petKnob
                        y: 3
                        width: 16
                        height: 16
                        radius: 8
                        color: root.petOn ? "#adbbff" : "#98a2b8"
                        x: root.petOn ? petSwitch.width - width - 3 : 3

                        Behavior on x {
                            NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
                        }

                        Behavior on color { ColorAnimation { duration: 120 } }
                    }
                }

                MouseArea {
                    id: petRowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.togglePet()
                }
            }

            // Micro glow effects
            Rectangle {
                id: effectsToggleRow
                width: (parent.width - parent.spacing) / 2
                height: 36
                radius: 10
                color: effectsRowMouse.containsMouse ? "#22ffffff" : "#12ffffff"
                border.width: 1
                border.color: root.effectsOn ? "#4d6fb8c8" : "#22ffffff"

                Behavior on color { ColorAnimation { duration: 100 } }
                Behavior on border.color { ColorAnimation { duration: 100 } }

                Accessible.role: Accessible.CheckBox
                Accessible.name: qsTr("Mikro parıltı efektleri")
                Accessible.checkable: true
                Accessible.checked: root.effectsOn
                Accessible.onPressAction: root.toggleEffects()

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 12
                    anchors.right: effectsSwitch.left
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Mikro parıltı efektleri")
                    color: "#f5f7fb"
                    font.family: "Adwaita Sans"
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                }

                Rectangle {
                    id: effectsSwitch
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    width: 40
                    height: 22
                    radius: 11
                    color: root.effectsOn ? "#669fb4ff" : "#22ffffff"
                    border.width: 1
                    border.color: root.effectsOn ? "#6fb8c8ff" : "#2effffff"

                    Behavior on color { ColorAnimation { duration: 120 } }
                    Behavior on border.color { ColorAnimation { duration: 120 } }

                    Rectangle {
                        id: effectsKnob
                        y: 3
                        width: 16
                        height: 16
                        radius: 8
                        color: root.effectsOn ? "#adbbff" : "#98a2b8"
                        x: root.effectsOn ? effectsSwitch.width - width - 3 : 3

                        Behavior on x {
                            NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
                        }

                        Behavior on color { ColorAnimation { duration: 120 } }
                    }
                }

                MouseArea {
                    id: effectsRowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.toggleEffects()
                }
            }
        }
    }
}
