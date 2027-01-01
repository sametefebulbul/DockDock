import QtQuick

Item {
    id: root

    property string query: ""
    property var knownSite: null
    property bool calculatorActive: false
    property string calculatorResult: ""
    property string calculatorError: ""
    property bool copied: false
    readonly property bool knownSiteActive: query.trim().length > 0
        && knownSite !== null && knownSite.matched === true
    readonly property string knownSiteName: knownSiteActive && knownSite.name
        ? String(knownSite.name) : ""
    readonly property string knownSiteHost: knownSiteActive && knownSite.host
        ? String(knownSite.host) : ""
    readonly property bool hasCalculationError: calculatorActive && calculatorError.length > 0
    readonly property bool canCopy: calculatorActive
        ? (!hasCalculationError && calculatorResult.length > 0)
        : query.trim().length > 0
    readonly property string actionLabel: {
        if (calculatorActive)
            return hasCalculationError ? qsTr("Hesaplanamadı") : (copied ? qsTr("Kopyalandı") : qsTr("Sonucu kopyala"))
        if (copied)
            return qsTr("Kopyalandı")
        if (knownSiteActive && knownSiteName.length > 0)
            return qsTr("%1 sitesini aç").arg(knownSiteName)
        return qsTr("Web’de ara")
    }

    signal copyRequested()
    signal webSearchRequested()

    implicitWidth: 674
    implicitHeight: 74

    Accessible.role: Accessible.Button
    Accessible.name: root.actionLabel
    Accessible.description: root.calculatorActive
        ? (root.hasCalculationError ? qsTr("Hesaplama hatası") : qsTr("Hesaplama sonucunu panoya kopyala"))
        : (root.knownSiteActive && root.knownSiteName.length > 0
            ? qsTr("%1 sitesini varsayılan tarayıcıda aç").arg(root.knownSiteName)
            : qsTr("Sorguyu varsayılan tarayıcıda ara"))
    Accessible.onPressAction: root.activate()

    function activate() {
        if (calculatorActive) {
            if (hasCalculationError || calculatorResult.length === 0)
                return
            // qmllint disable unqualified
            if (typeof calculatorBackend !== "undefined" && calculatorBackend !== null && typeof calculatorBackend.copy === "function")
                calculatorBackend.copy(calculatorResult)
            // qmllint enable unqualified
            copied = true
            feedbackTimer.restart()
            return
        }
        if (query.trim().length === 0)
            return
        webSearchRequested()
    }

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

    onCalculatorActiveChanged: {
        feedbackTimer.stop()
        copied = false
    }

    Timer {
        id: feedbackTimer
        interval: 900
        repeat: false
        onTriggered: root.copied = false
    }

    // Fine divider above the actionable row.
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
        opacity: pointer.containsMouse && root.canCopy ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 110; easing.type: Easing.OutCubic } }
    }

    MouseArea {
        id: pointer
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        cursorShape: root.canCopy ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: root.activate()
    }

    // Normal fallback: open the typed query as a web search in the default browser.
    Item {
        id: normalContent
        anchors.fill: parent
        visible: opacity > 0.005
        opacity: root.calculatorActive ? 0 : 1
        enabled: !root.calculatorActive
        transform: Translate {
            y: root.calculatorActive ? -6 : 0
            Behavior on y { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
        }
        Behavior on opacity { NumberAnimation { duration: 130; easing.type: Easing.OutCubic } }

        Canvas {
            id: webIcon
            width: 20
            height: 20
            anchors.left: parent.left
            anchors.leftMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            antialiasing: true

            onPaint: {
                var c = getContext("2d")
                c.reset()
                c.lineWidth = 1.6
                c.lineCap = "round"
                c.lineJoin = "round"
                c.strokeStyle = "#adbbff"

                c.beginPath()
                c.arc(10, 10, 7.2, 0, Math.PI * 2)
                c.stroke()

                c.strokeStyle = "#f2f5ff"
                c.lineWidth = 1.4
                c.save()
                c.translate(10, 10)
                c.scale(0.45, 1)
                c.beginPath()
                c.arc(0, 0, 7.2, 0, Math.PI * 2)
                c.restore()
                c.stroke()

                c.beginPath()
                c.moveTo(2.8, 10)
                c.lineTo(17.2, 10)
                c.stroke()
            }
        }

        Column {
            anchors.left: webIcon.right
            anchors.leftMargin: 11
            anchors.right: fallbackCopyButton.left
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2

            Text {
                width: parent.width
                text: root.knownSiteActive && root.knownSiteName.length > 0
                    ? qsTr("%1 sitesini aç").arg(root.knownSiteName)
                    : qsTr("Web’de ara")
                color: "#f5f7fb"
                font.family: "Adwaita Sans"
                font.pixelSize: 15
                font.weight: Font.Medium
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }

            Text {
                width: parent.width
                text: root.knownSiteActive
                    ? (root.knownSiteHost.length > 0
                        ? qsTr("%1 · Tarayıcıda yeni sekmede aç").arg(root.knownSiteHost)
                        : qsTr("Tarayıcıda yeni sekmede aç"))
                    : qsTr("Tarayıcıda yeni sekmede aç · %1").arg(root.query.trim())
                color: "#9aa6bf"
                font.family: "Adwaita Sans"
                font.pixelSize: 12
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }
        }

        Rectangle {
            id: fallbackCopyButton
            objectName: "fallbackCopyButton"
            anchors.right: keycap.left
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            width: 28
            height: 26
            radius: 8
            color: root.copied
                ? "#2a9fd6a8"
                : (fallbackCopyMouse.containsMouse ? "#2b9fb4ff" : "#14ffffff")
            border.width: 1
            border.color: root.copied
                ? "#559fd6a8"
                : (fallbackCopyMouse.containsMouse ? "#66aab8ff" : "#2effffff")
            scale: fallbackCopyMouse.pressed ? 0.94 : 1

            Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutCubic } }
            Behavior on color { ColorAnimation { duration: 100 } }

            Accessible.role: Accessible.Button
            Accessible.name: root.copied ? qsTr("Sorgu kopyalandı") : qsTr("Sorguyu kopyala")
            Accessible.description: qsTr("Arama sorgusunu panoya kopyala")
            Accessible.onPressAction: root.copyQuery()

            Canvas {
                id: fallbackCopyIcon
                anchors.centerIn: parent
                width: 14
                height: 14
                antialiasing: true
                property bool copiedState: root.copied
                property bool hovered: fallbackCopyMouse.containsMouse

                onCopiedStateChanged: requestPaint()
                onHoveredChanged: requestPaint()

                onPaint: {
                    var c = getContext("2d")
                    c.reset()
                    c.lineWidth = 1.5
                    c.lineCap = "round"
                    c.lineJoin = "round"
                    c.strokeStyle = copiedState ? "#c9f2d2" : (hovered ? "#f2f5ff" : "#b9c5e8")

                    if (copiedState) {
                        c.beginPath()
                        c.moveTo(2.5, 7.5)
                        c.lineTo(5.5, 10.5)
                        c.lineTo(11.5, 3.5)
                        c.stroke()
                        return
                    }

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

                    c.strokeStyle = copiedState ? "#c9f2d2" : "#9fb0d6"
                    roundedRect(6.5, 2.5, 5.5, 7, 1.4)
                    c.stroke()

                    c.strokeStyle = copiedState ? "#c9f2d2" : (hovered ? "#f2f5ff" : "#b9c5e8")
                    roundedRect(2.5, 4.5, 5.5, 7, 1.4)
                    c.stroke()
                }
            }

            MouseArea {
                id: fallbackCopyMouse
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton
                cursorShape: Qt.PointingHandCursor
                onClicked: root.copyQuery()
            }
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

    // Live calculator result or muted Turkish error.
    Item {
        id: calculatorContent
        anchors.fill: parent
        visible: opacity > 0.005
        opacity: root.calculatorActive ? 1 : 0
        enabled: root.calculatorActive
        transform: Translate {
            y: root.calculatorActive ? 0 : 8
            Behavior on y { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
        }
        Behavior on opacity { NumberAnimation { duration: 145; easing.type: Easing.OutCubic } }

        Rectangle {
            id: calcBadge
            anchors.left: parent.left
            anchors.leftMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            width: 36
            height: 36
            radius: 10
            color: root.hasCalculationError ? "#24e58b9a" : "#339fb4ff"
            border.width: 1
            border.color: root.hasCalculationError ? "#55e58b9a" : "#66aab8ff"

            Text {
                anchors.centerIn: parent
                text: root.hasCalculationError ? "!" : "="
                color: root.hasCalculationError ? "#d9a6ad" : "#e6f0ff"
                font.family: "Adwaita Sans"
                font.pixelSize: 19
                font.weight: Font.DemiBold
                textFormat: Text.PlainText
            }
        }

        Column {
            anchors.left: calcBadge.right
            anchors.leftMargin: 13
            anchors.right: calcKeycap.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2

            Text {
                width: parent.width
                text: root.hasCalculationError ? root.calculatorError : root.calculatorResult
                color: root.hasCalculationError ? "#c4aab0" : "#f6f8ff"
                font.family: "Adwaita Sans"
                font.pixelSize: root.hasCalculationError ? 15 : 24
                font.weight: root.hasCalculationError ? Font.Medium : Font.DemiBold
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }

            Text {
                width: parent.width
                text: root.hasCalculationError
                    ? qsTr("Geçerli bir ifade dene")
                    : (root.copied ? qsTr("Panoya kopyalandı") : qsTr("Enter ile kopyala"))
                color: root.hasCalculationError
                    ? "#8e7d82"
                    : (root.copied ? "#a6d9b0" : "#8f9ab0")
                font.family: "Adwaita Sans"
                font.pixelSize: 12
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }
        }

        Rectangle {
            id: calcKeycap
            anchors.right: parent.right
            anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            width: 30
            height: 24
            radius: 7
            color: root.hasCalculationError ? "#0dffffff" : (root.copied ? "#2a9fd6a8" : "#1cffffff")
            border.width: 1
            border.color: root.hasCalculationError ? "#1effffff" : (root.copied ? "#559fd6a8" : "#33ffffff")
            opacity: root.canCopy ? 1 : 0.32

            Behavior on opacity { NumberAnimation { duration: 110; easing.type: Easing.OutCubic } }

            Text {
                anchors.centerIn: parent
                text: root.copied ? "✓" : "↵"
                color: root.copied ? "#c9f2d2" : "#dce5ff"
                font.family: "Adwaita Sans"
                font.pixelSize: 12
                font.weight: Font.Medium
                textFormat: Text.PlainText
            }
        }
    }
}
