pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: root

    property var service: null

    signal completed()

    function focusNameField() {
        nameInput.forceActiveFocus()
    }

    function resetInput() {
        nameInput.text = ""
    }

    function saveName() {
        if (service !== null && service !== undefined) {
            if (nameInput.text.trim().length > 0)
                service.saveName(nameInput.text)
            else
                service.skipOnboarding()
        }
        completed()
    }

    function skipOnboarding() {
        if (service !== null && service !== undefined)
            service.skipOnboarding()
        completed()
    }

    implicitWidth: 674
    implicitHeight: 124

    // Fine divider separating the welcome card from the search header.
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
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        anchors.verticalCenter: parent.verticalCenter
        spacing: 10

        Text {
            width: parent.width
            text: qsTr("Sana nasıl hitap edeyim?")
            color: "#f5f7fb"
            font.family: "Adwaita Sans"
            font.pixelSize: 16
            font.weight: Font.DemiBold
            elide: Text.ElideRight
            textFormat: Text.PlainText
        }

        Item {
            width: parent.width
            height: 40

            Rectangle {
                id: fieldBox
                anchors.left: parent.left
                anchors.right: buttonsRow.left
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                height: 40
                radius: 12
                color: "#14ffffff"
                border.width: 1
                border.color: nameInput.activeFocus ? "#66adbbff" : "#2effffff"

                Behavior on border.color {
                    ColorAnimation { duration: 110 }
                }

                TextInput {
                    id: nameInput
                    objectName: "welcomeNameInput"
                    anchors.fill: parent
                    padding: 0
                    leftPadding: 14
                    rightPadding: 12
                    topPadding: 0
                    bottomPadding: 0
                    maximumLength: 40
                    color: "#f4f6fb"
                    selectionColor: "#6d80ff"
                    selectedTextColor: "#ffffff"
                    font.family: "Adwaita Sans"
                    font.pixelSize: 14
                    verticalAlignment: TextInput.AlignVCenter
                    clip: true
                    selectByMouse: true

                    cursorDelegate: Rectangle {
                        width: 2
                        radius: 1
                        color: "#adbbff"
                    }

                    Accessible.role: Accessible.EditableText
                    Accessible.name: qsTr("Adın")

                    Keys.onEscapePressed: function(event) {
                        event.accepted = false
                    }

                    onAccepted: root.saveName()
                }

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 14
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    visible: nameInput.text.length === 0 && nameInput.preeditText.length === 0
                    text: qsTr("Adın")
                    color: "#7f89a0"
                    font: nameInput.font
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                }
            }

            Row {
                id: buttonsRow
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8

                Rectangle {
                    id: skipButton
                    objectName: "welcomeSkipButton"
                    width: skipLabel.implicitWidth + 26
                    height: 40
                    radius: 11
                    color: skipMouse.containsMouse ? "#2b9fb4ff" : "#14ffffff"
                    border.width: 1
                    border.color: skipMouse.containsMouse ? "#66aab8ff" : "#2effffff"
                    scale: skipMouse.pressed ? 0.96 : 1

                    Behavior on scale {
                        NumberAnimation { duration: 85; easing.type: Easing.OutCubic }
                    }

                    Behavior on color {
                        ColorAnimation { duration: 100 }
                    }

                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Atla")
                    Accessible.description: qsTr("İsim sormadan devam et")
                    Accessible.onPressAction: root.skipOnboarding()

                    Text {
                        id: skipLabel
                        anchors.centerIn: parent
                        text: qsTr("Atla")
                        color: "#e6edff"
                        font.family: "Adwaita Sans"
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        textFormat: Text.PlainText
                    }

                    MouseArea {
                        id: skipMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.skipOnboarding()
                    }
                }

                Rectangle {
                    id: saveButton
                    objectName: "welcomeSaveButton"
                    width: saveLabel.implicitWidth + 28
                    height: 40
                    radius: 11
                    color: saveMouse.containsMouse ? "#4aa7b8ff" : "#339fb4ff"
                    border.width: 1
                    border.color: "#6fb8c8ff"
                    scale: saveMouse.pressed ? 0.96 : 1

                    Behavior on scale {
                        NumberAnimation { duration: 85; easing.type: Easing.OutCubic }
                    }

                    Behavior on color {
                        ColorAnimation { duration: 100 }
                    }

                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Kaydet")
                    Accessible.description: qsTr("Adı kaydet")
                    Accessible.onPressAction: root.saveName()

                    Text {
                        id: saveLabel
                        anchors.centerIn: parent
                        text: qsTr("Kaydet")
                        color: "#f5f8ff"
                        font.family: "Adwaita Sans"
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        textFormat: Text.PlainText
                    }

                    MouseArea {
                        id: saveMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.saveName()
                    }
                }
            }
        }
    }
}
