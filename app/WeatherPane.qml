pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: root

    property var service: null
    property bool copied: false
    property bool searchOpen: false
    property bool permissionDismissed: false
    property int selectedCityIndex: 0

    readonly property bool ready: service !== null && service !== undefined
    readonly property bool active: ready && service.active === true
    readonly property bool cityQueryActive: ready && service.cityQueryActive === true
    readonly property bool loading: ready && service.loading === true
    readonly property bool stale: ready && service.stale === true
    readonly property bool hasData: ready && service.hasData === true
    readonly property string errorLabel: ready && service.error ? String(service.error) : ""

    readonly property string locationMode: ready && service.locationMode
        ? String(service.locationMode) : "unconfigured"
    readonly property bool locationReady: ready && service.locationReady === true
    readonly property string locationLabel: ready && service.locationLabel
        ? String(service.locationLabel) : ""
    readonly property string locationError: ready && service.locationError
        ? String(service.locationError) : ""
    readonly property string locationDisplay: locationLabel.length > 0
        ? locationLabel : qsTr("Konum seç")

    readonly property string temperatureValue: hasData && service.temperatureText
        ? String(service.temperatureText) : "—"
    readonly property string conditionText: hasData && service.description
        ? String(service.description) : (loading ? qsTr("Hava durumu alınıyor…") : "")
    readonly property string iconKindValue: hasData && service.iconKind
        ? String(service.iconKind) : "clear-day"
    readonly property string apparentLabel: hasData && service.apparentText
        ? String(service.apparentText) : ""
    readonly property string humidityLabel: hasData && service.humidityText
        ? String(service.humidityText) : ""
    readonly property string windLabel: hasData && service.windText
        ? String(service.windText) : ""
    readonly property var hourly: hasData && service.hourly ? service.hourly : []
    readonly property var daily: hasData && service.daily ? service.daily : []

    readonly property var searchResults: ready && service.searchResults
        ? service.searchResults : []
    readonly property bool searchLoading: ready && service.searchLoading === true
    readonly property string searchError: ready && service.searchError
        ? String(service.searchError) : ""

    readonly property bool needsPermission: active && locationMode === "unconfigured"
        && !cityQueryActive
    readonly property bool liveError: active && locationMode === "live"
        && locationError.length > 0 && !locationReady && !cityQueryActive
    readonly property bool permissionVisible: (needsPermission || liveError)
        && !permissionDismissed
    readonly property bool manualNeedsLocation: active && locationMode === "manual"
        && !locationReady && !cityQueryActive
    readonly property bool overlayOpen: permissionVisible || searchOpen

    readonly property real hourlyColumnWidth: Math.max(1, (width - 36) / 8)
    readonly property real dailyRowHeight: 27

    signal overlayClosed()

    function openSearch() {
        permissionDismissed = false
        searchOpen = true
        selectedCityIndex = 0
        if (ready)
            service.searchCities("")
        cityInput.text = ""
        focusSearchLater()
    }

    function moveCitySelection(delta) {
        var count = searchResults.length
        if (count <= 0)
            return
        selectedCityIndex = (selectedCityIndex + delta + count) % count
    }

    function acceptCitySearch() {
        if (searchResults.length > 0) {
            const idx = Math.max(0, Math.min(searchResults.length - 1, selectedCityIndex))
            selectSearchResult(idx)
            return
        }
        runCitySearch()
    }

    function closeSearch() {
        if (!searchOpen)
            return false
        searchOpen = false
        cityInput.focus = false
        cityInput.text = ""
        if (ready)
            service.searchCities("")
        return true
    }

    function focusSearchLater() {
        Qt.callLater(function() {
            if (root.searchOpen && cityInput)
                cityInput.forceActiveFocus()
        })
    }

    function runCitySearch() {
        if (!ready)
            return
        var query = cityInput.text.trim()
        if (query.length < 2) {
            service.searchCities("")
            return
        }
        service.searchCities(query)
    }

    function selectSearchResult(index) {
        if (!ready)
            return
        service.chooseSearchResult(index)
        searchOpen = false
        cityInput.focus = false
        cityInput.text = ""
    }

    function useLiveLocationFromSearch() {
        searchOpen = false
        permissionDismissed = false
        cityInput.focus = false
        if (ready)
            service.acceptLiveLocation()
    }

    function closeOverlay() {
        if (searchOpen) {
            closeSearch()
            overlayClosed()
            return true
        }
        if (permissionVisible) {
            permissionDismissed = true
            overlayClosed()
            return true
        }
        return false
    }

    function copySummary() {
        if (!ready)
            return false
        if (service.copySummary() === true) {
            copied = true
            feedbackTimer.restart()
            return true
        }
        return false
    }

    function refreshWeather() {
        if (ready)
            service.refresh()
    }

    Connections {
        target: root.service
        ignoreUnknownSignals: true

        function onActiveChanged() {
            if (!root.active) {
                feedbackTimer.stop()
                root.copied = false
                root.searchOpen = false
                root.permissionDismissed = false
                root.selectedCityIndex = 0
            } else if (root.manualNeedsLocation) {
                root.searchOpen = true
                root.focusSearchLater()
            }
        }

        function onSearchChanged() {
            root.selectedCityIndex = 0
        }

        function onLocationModeChanged() {
            root.permissionDismissed = false
            if (root.active && !root.cityQueryActive
                    && root.locationMode === "manual" && !root.locationReady) {
                root.searchOpen = true
                root.focusSearchLater()
            } else if (root.active && root.locationMode === "live"
                       && root.locationError.length === 0) {
                root.searchOpen = false
            }
        }

        function onManualLocationRequested() {
            if (root.cityQueryActive)
                return
            root.permissionDismissed = false
            root.searchOpen = true
            root.focusSearchLater()
        }

        function onLocationChanged() {
            if (root.active && root.locationMode === "manual" && root.locationReady)
                root.searchOpen = false
        }

        function onLocationErrorChanged() {
            if (root.active && root.locationError.length > 0) {
                root.permissionDismissed = false
                root.searchOpen = false
            }
        }
    }

    Timer {
        id: feedbackTimer
        interval: 1200
        repeat: false
        onTriggered: root.copied = false
    }

    // Summary header
    Item {
        id: summaryArea
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 104

        Rectangle {
            id: locationPill
            anchors.left: parent.left
            anchors.leftMargin: 18
            anchors.top: parent.top
            anchors.topMargin: 9
            width: Math.min(240, locationText.implicitWidth + 30)
            height: 26
            radius: 13
            color: locationMouse.containsMouse ? "#2b9fb4ff" : "#14ffffff"
            border.width: 1
            border.color: locationMouse.containsMouse ? "#66aab8ff" : "#2effffff"
            scale: locationMouse.pressed ? 0.96 : 1
            Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutCubic } }

            Behavior on color { ColorAnimation { duration: 100 } }

            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Konumu değiştir: %1").arg(root.locationDisplay)
            Accessible.onPressAction: root.openSearch()

            Text {
                id: locationText
                anchors.left: parent.left
                anchors.leftMargin: 11
                anchors.right: parent.right
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                text: root.locationDisplay + " ▾"
                color: "#eaf0ff"
                font.family: "Adwaita Sans"
                font.pixelSize: 12
                font.weight: Font.DemiBold
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }

            MouseArea {
                id: locationMouse
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton
                cursorShape: Qt.PointingHandCursor
                onClicked: root.openSearch()
            }
        }

        Rectangle {
            id: refreshButton
            anchors.right: copyButton.left
            anchors.rightMargin: 8
            anchors.top: parent.top
            anchors.topMargin: 8
            width: 30
            height: 28
            radius: 9
            color: refreshMouse.containsMouse ? "#2b9fb4ff" : "#12ffffff"
            border.width: 1
            border.color: refreshMouse.containsMouse ? "#66aab8ff" : "#2effffff"
            scale: refreshMouse.pressed ? 0.96 : 1
            Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutCubic } }

            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Hava durumunu yenile")
            Accessible.onPressAction: root.refreshWeather()

            Text {
                anchors.centerIn: parent
                text: "↻"
                color: root.loading ? "#8fb4ff" : "#dce6ff"
                font.family: "Adwaita Sans"
                font.pixelSize: 15
                font.weight: Font.DemiBold
                textFormat: Text.PlainText
                rotation: root.loading ? 180 : 0
                Behavior on rotation {
                    NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
                }
            }

            MouseArea {
                id: refreshMouse
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton
                cursorShape: Qt.PointingHandCursor
                onClicked: root.refreshWeather()
            }
        }

        Rectangle {
            id: copyButton
            anchors.right: parent.right
            anchors.rightMargin: 14
            anchors.top: parent.top
            anchors.topMargin: 8
            width: 96
            height: 28
            radius: 9
            color: root.copied ? "#2a9fd6a8" : (copyMouse.containsMouse ? "#2b9fb4ff" : "#12ffffff")
            border.width: 1
            border.color: root.copied ? "#559fd6a8" : (copyMouse.containsMouse ? "#66aab8ff" : "#2effffff")
            scale: copyMouse.pressed ? 0.96 : 1
            Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutCubic } }

            Behavior on color { ColorAnimation { duration: 100 } }

            Accessible.role: Accessible.Button
            Accessible.name: root.copied ? qsTr("Özet kopyalandı") : qsTr("Hava durumu özetini kopyala")
            Accessible.onPressAction: root.copySummary()

            Text {
                anchors.centerIn: parent
                text: root.copied ? qsTr("✓ Kopyalandı") : qsTr("↵ Kopyala")
                color: root.copied ? "#c9f2d2" : "#e6edff"
                font.family: "Adwaita Sans"
                font.pixelSize: 11
                font.weight: Font.DemiBold
                textFormat: Text.PlainText
            }

            MouseArea {
                id: copyMouse
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton
                cursorShape: Qt.PointingHandCursor
                onClicked: root.copySummary()
            }
        }

        Text {
            id: bigTemp
            anchors.left: parent.left
            anchors.leftMargin: 18
            anchors.top: locationPill.bottom
            anchors.topMargin: 1
            text: root.temperatureValue
            color: "#f6f8ff"
            font.family: "Adwaita Sans"
            font.pixelSize: 46
            font.weight: Font.DemiBold
            textFormat: Text.PlainText
        }

        WeatherIcon {
            id: mainIcon
            anchors.left: bigTemp.right
            anchors.leftMargin: 8
            anchors.top: bigTemp.top
            anchors.topMargin: 12
            width: 44
            height: 44
            kind: root.iconKindValue
        }

        Column {
            anchors.left: mainIcon.right
            anchors.leftMargin: 10
            anchors.right: parent.right
            anchors.rightMargin: 126
            anchors.top: locationPill.bottom
            anchors.topMargin: 8
            spacing: 2

            Item {
                width: parent.width
                height: conditionLine.implicitHeight

                Text {
                    id: conditionLine
                    anchors.left: parent.left
                    anchors.right: staleBadge.visible ? staleBadge.left : parent.right
                    anchors.rightMargin: staleBadge.visible ? 6 : 0
                    text: root.conditionText
                    color: "#f2f5ff"
                    font.family: "Adwaita Sans"
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                }

                Rectangle {
                    id: staleBadge
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    visible: root.hasData && root.stale
                    width: visible ? staleLabel.implicitWidth + 12 : 0
                    height: 16
                    radius: 8
                    color: "#2ed8b47a"
                    border.width: 1
                    border.color: "#55d8b47a"

                    Text {
                        id: staleLabel
                        anchors.centerIn: parent
                        text: qsTr("Önbellekten")
                        color: "#e8c48a"
                        font.family: "Adwaita Sans"
                        font.pixelSize: 9
                        font.weight: Font.DemiBold
                        textFormat: Text.PlainText
                    }
                }
            }

            Text {
                width: parent.width
                visible: root.hasData
                text: root.apparentLabel
                color: "#b7c3dc"
                font.family: "Adwaita Sans"
                font.pixelSize: 11
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }

            Text {
                width: parent.width
                visible: root.hasData
                text: root.humidityLabel + " · " + root.windLabel
                color: "#a4b0c8"
                font.family: "Adwaita Sans"
                font.pixelSize: 11
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }
        }

        Text {
            anchors.centerIn: parent
            visible: root.active && !root.hasData && root.errorLabel.length > 0
                && !root.permissionVisible && !root.searchOpen
            width: parent.width - 80
            text: root.errorLabel
            color: "#d9a6ad"
            font.family: "Adwaita Sans"
            font.pixelSize: 13
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
        }
    }

    Rectangle {
        id: topDivider
        anchors.top: summaryArea.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        height: 1
        color: "#1fffffff"
    }

    // Today hourly strip
    Item {
        id: hourlyArea
        anchors.top: topDivider.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        height: 88

        Text {
            id: hourlyTitle
            anchors.top: parent.top
            anchors.topMargin: 6
            text: qsTr("Bugün")
            color: "#8f9ab0"
            font.family: "Adwaita Sans"
            font.pixelSize: 11
            font.weight: Font.DemiBold
            textFormat: Text.PlainText
        }

        Row {
            anchors.top: hourlyTitle.bottom
            anchors.topMargin: 3
            anchors.left: parent.left
            anchors.right: parent.right
            height: 66
            spacing: 0

            Repeater {
                model: root.hourly

                delegate: Item {
                    id: hourCell
                    required property int index
                    required property var modelData
                    width: root.hourlyColumnWidth
                    height: 66

                    Column {
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: 1

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: hourCell.modelData && hourCell.modelData.timeLabel
                                ? String(hourCell.modelData.timeLabel) : ""
                            color: hourCell.index === 0 ? "#eef3ff" : "#9aa6bd"
                            font.family: "Adwaita Sans"
                            font.pixelSize: 10
                            font.weight: hourCell.index === 0 ? Font.DemiBold : Font.Normal
                            textFormat: Text.PlainText
                        }

                        WeatherIcon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 26
                            height: 26
                            kind: hourCell.modelData && hourCell.modelData.iconKind
                                ? String(hourCell.modelData.iconKind) : "clear-day"
                        }

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: hourCell.modelData && hourCell.modelData.tempText
                                ? String(hourCell.modelData.tempText) : ""
                            color: "#f2f5ff"
                            font.family: "Adwaita Sans"
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            textFormat: Text.PlainText
                        }

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: hourCell.modelData && hourCell.modelData.precipText
                                ? String(hourCell.modelData.precipText) : ""
                            color: "#7fb7ff"
                            font.family: "Adwaita Sans"
                            font.pixelSize: 9
                            textFormat: Text.PlainText
                        }
                    }
                }
            }
        }
    }

    Rectangle {
        id: midDivider
        anchors.top: hourlyArea.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        height: 1
        color: "#1fffffff"
    }

    // Seven day forecast
    Item {
        id: dailyArea
        anchors.top: midDivider.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        anchors.bottomMargin: 8

        Text {
            id: dailyTitle
            anchors.top: parent.top
            anchors.topMargin: 5
            text: qsTr("7 günlük tahmin")
            color: "#8f9ab0"
            font.family: "Adwaita Sans"
            font.pixelSize: 10
            font.weight: Font.DemiBold
            textFormat: Text.PlainText
        }

        Column {
            anchors.top: dailyTitle.bottom
            anchors.topMargin: 2
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 0

            Repeater {
                model: root.daily

                delegate: Item {
                    id: dayRow
                    required property int index
                    required property var modelData
                    readonly property real barStartRatio: modelData && modelData.barStart !== undefined
                        ? Math.max(0, Math.min(1, Number(modelData.barStart))) : 0
                    readonly property real barEndRatio: modelData && modelData.barEnd !== undefined
                        ? Math.max(0, Math.min(1, Number(modelData.barEnd))) : 1
                    width: parent.width
                    height: root.dailyRowHeight

                    Text {
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        width: 44
                        text: dayRow.modelData && dayRow.modelData.dayLabel
                            ? String(dayRow.modelData.dayLabel) : ""
                        color: dayRow.index === 0 ? "#f2f5ff" : "#c5cee0"
                        font.family: "Adwaita Sans"
                        font.pixelSize: 11
                        font.weight: dayRow.index === 0 ? Font.DemiBold : Font.Normal
                        textFormat: Text.PlainText
                    }

                    WeatherIcon {
                        anchors.left: parent.left
                        anchors.leftMargin: 48
                        anchors.verticalCenter: parent.verticalCenter
                        width: 26
                        height: 26
                        kind: dayRow.modelData && dayRow.modelData.iconKind
                            ? String(dayRow.modelData.iconKind) : "clear-day"
                    }

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 82
                        anchors.verticalCenter: parent.verticalCenter
                        width: 40
                        horizontalAlignment: Text.AlignRight
                        text: dayRow.modelData && dayRow.modelData.precipText
                            ? String(dayRow.modelData.precipText) : ""
                        color: "#7fb7ff"
                        font.family: "Adwaita Sans"
                        font.pixelSize: 10
                        textFormat: Text.PlainText
                    }

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 132
                        anchors.verticalCenter: parent.verticalCenter
                        width: 32
                        horizontalAlignment: Text.AlignRight
                        text: dayRow.modelData && dayRow.modelData.minText
                            ? String(dayRow.modelData.minText) : ""
                        color: "#9aa6bd"
                        font.family: "Adwaita Sans"
                        font.pixelSize: 11
                        textFormat: Text.PlainText
                    }

                    Rectangle {
                        id: barTrack
                        anchors.left: parent.left
                        anchors.leftMargin: 174
                        anchors.right: maxLabel.left
                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        height: 5
                        radius: 2.5
                        color: "#1affffff"

                        Rectangle {
                            id: barFill
                            readonly property real fillWidth: Math.max(4,
                                barTrack.width * (dayRow.barEndRatio - dayRow.barStartRatio))
                            x: Math.min(Math.max(0, barTrack.width - fillWidth),
                                        barTrack.width * dayRow.barStartRatio)
                            width: fillWidth
                            height: parent.height
                            radius: parent.radius
                            gradient: Gradient {
                                GradientStop { position: 0.0; color: "#7fb4ff" }
                                GradientStop { position: 1.0; color: "#ffc66d" }
                            }
                        }
                    }

                    Text {
                        id: maxLabel
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        width: 36
                        horizontalAlignment: Text.AlignRight
                        text: dayRow.modelData && dayRow.modelData.maxText
                            ? String(dayRow.modelData.maxText) : ""
                        color: "#e6edff"
                        font.family: "Adwaita Sans"
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        textFormat: Text.PlainText
                    }
                }
            }
        }
    }

    // First-run location permission / live location error card (in-window).
    Rectangle {
        id: permissionOverlay
        anchors.fill: parent
        z: 40
        visible: opacity > 0.005
        enabled: root.permissionVisible
        opacity: root.permissionVisible ? 1 : 0
        color: "#cc070910"

        Behavior on opacity {
            NumberAnimation { duration: 155; easing.type: Easing.OutCubic }
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton
        }

        Rectangle {
            id: permissionCard
            anchors.centerIn: parent
            width: Math.min(parent.width - 64, 440)
            height: 188
            radius: 16
            color: "#f41a1e29"
            border.width: 1
            border.color: "#38ffffff"
            scale: root.permissionVisible ? 1 : 0.96
            opacity: root.permissionVisible ? 1 : 0
            transformOrigin: Item.Center

            transform: Translate {
                y: root.permissionVisible ? 0 : 10
                Behavior on y {
                    NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
                }
            }
            Behavior on scale {
                NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
            }
            Behavior on opacity {
                NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
            }

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton
            }

            Rectangle {
                id: permissionIcon
                anchors.left: parent.left
                anchors.leftMargin: 18
                anchors.top: parent.top
                anchors.topMargin: 18
                width: 40
                height: 40
                radius: 12
                color: "#339fb4ff"
                border.width: 1
                border.color: "#66aab8ff"

                Canvas {
                    anchors.centerIn: parent
                    width: 24
                    height: 24
                    renderStrategy: Canvas.Cooperative
                    antialiasing: true
                    onPaint: {
                        var ctx = getContext("2d")
                        ctx.reset()
                        ctx.translate(12, 12)
                        ctx.strokeStyle = "#dce9ff"
                        ctx.fillStyle = "#dce9ff"
                        ctx.lineWidth = 1.8
                        ctx.lineCap = "round"
                        ctx.lineJoin = "round"
                        ctx.beginPath()
                        ctx.arc(0, -2.5, 4.4, 0, Math.PI * 2)
                        ctx.stroke()
                        ctx.beginPath()
                        ctx.moveTo(-3.8, -1.2)
                        ctx.bezierCurveTo(-3.8, 3.0, -1.2, 6.0, 0, 7.6)
                        ctx.bezierCurveTo(1.2, 6.0, 3.8, 3.0, 3.8, -1.2)
                        ctx.stroke()
                        ctx.beginPath()
                        ctx.arc(0, -2.2, 1.7, 0, Math.PI * 2)
                        ctx.fill()
                    }
                }
            }

            Text {
                id: permissionTitle
                anchors.left: permissionIcon.right
                anchors.leftMargin: 13
                anchors.right: parent.right
                anchors.rightMargin: 16
                anchors.top: parent.top
                anchors.topMargin: 18
                text: root.liveError ? qsTr("Canlı konum kullanılamadı") : qsTr("Konum izni")
                color: "#f2f5ff"
                font.family: "Adwaita Sans"
                font.pixelSize: 15
                font.weight: Font.DemiBold
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }

            Text {
                id: permissionBody
                anchors.left: permissionTitle.left
                anchors.right: parent.right
                anchors.rightMargin: 18
                anchors.top: permissionTitle.bottom
                anchors.topMargin: 5
                text: root.liveError
                    ? root.locationError + qsTr(" İstersen tekrar deneyebilir veya şehri elle seçebilirsin.")
                    : qsTr("Hava durumunu göstermek için canlı konumu kullanabilirsin. Konumun yalnızca bu cihazda saklanır.")
                color: root.liveError ? "#e6b7bd" : "#b7c3dc"
                font.family: "Adwaita Sans"
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                lineHeight: 1.15
                textFormat: Text.PlainText
            }

            Row {
                anchors.right: parent.right
                anchors.rightMargin: 16
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 16
                spacing: 8

                Rectangle {
                    id: retryButton
                    visible: root.liveError
                    width: visible ? retryLabel.implicitWidth + 26 : 0
                    height: 32
                    radius: 9
                    color: retryMouse.containsMouse ? "#2b9fb4ff" : "#14ffffff"
                    border.width: 1
                    border.color: retryMouse.containsMouse ? "#66aab8ff" : "#2effffff"
                    scale: retryMouse.pressed ? 0.96 : 1
                    Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutCubic } }

                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Canlı konumu tekrar dene")
                    Accessible.onPressAction: {
                        if (root.ready)
                            root.service.retryLiveLocation()
                    }

                    Text {
                        id: retryLabel
                        anchors.centerIn: parent
                        text: qsTr("Tekrar dene")
                        color: "#eaf0ff"
                        font.family: "Adwaita Sans"
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        textFormat: Text.PlainText
                    }

                    MouseArea {
                        id: retryMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (root.ready)
                                root.service.retryLiveLocation()
                        }
                    }
                }

                Rectangle {
                    id: acceptButton
                    visible: !root.liveError
                    width: visible ? acceptLabel.implicitWidth + 28 : 0
                    height: 32
                    radius: 9
                    color: acceptMouse.containsMouse ? "#4aa7b8ff" : "#339fb4ff"
                    border.width: 1
                    border.color: "#6fb8c8ff"
                    scale: acceptMouse.pressed ? 0.96 : 1
                    Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutCubic } }

                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Canlı konum kullan")
                    Accessible.onPressAction: {
                        if (root.ready)
                            root.service.acceptLiveLocation()
                    }

                    Text {
                        id: acceptLabel
                        anchors.centerIn: parent
                        text: qsTr("Canlı konum kullan")
                        color: "#f5f8ff"
                        font.family: "Adwaita Sans"
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        textFormat: Text.PlainText
                    }

                    MouseArea {
                        id: acceptMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (root.ready)
                                root.service.acceptLiveLocation()
                        }
                    }
                }

                Rectangle {
                    id: manualButton
                    width: manualLabel.implicitWidth + 26
                    height: 32
                    radius: 9
                    color: manualMouse.containsMouse ? "#2b9fb4ff" : "#14ffffff"
                    border.width: 1
                    border.color: manualMouse.containsMouse ? "#66aab8ff" : "#2effffff"
                    scale: manualMouse.pressed ? 0.96 : 1
                    Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutCubic } }

                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Elle konum seç")
                    Accessible.onPressAction: {
                        if (root.ready)
                            root.service.declineLiveLocation()
                    }

                    Text {
                        id: manualLabel
                        anchors.centerIn: parent
                        text: qsTr("Elle konum seç")
                        color: "#eaf0ff"
                        font.family: "Adwaita Sans"
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        textFormat: Text.PlainText
                    }

                    MouseArea {
                        id: manualMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (root.ready)
                                root.service.declineLiveLocation()
                        }
                    }
                }
            }
        }
    }

    // In-window city search overlay (never opens a separate popup/ComboBox).
    Rectangle {
        id: searchOverlay
        anchors.fill: parent
        z: 41
        visible: opacity > 0.005
        enabled: root.searchOpen
        opacity: root.searchOpen ? 1 : 0
        color: "#d9070910"

        Behavior on opacity {
            NumberAnimation { duration: 155; easing.type: Easing.OutCubic }
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton
            onClicked: root.closeSearch()
        }

        Rectangle {
            id: searchCard
            anchors.centerIn: parent
            width: Math.min(parent.width - 56, 520)
            height: Math.min(parent.height - 12, 318)
            radius: 16
            color: "#f41a1e29"
            border.width: 1
            border.color: "#38ffffff"
            scale: root.searchOpen ? 1 : 0.96
            opacity: root.searchOpen ? 1 : 0
            transformOrigin: Item.Center

            transform: Translate {
                y: root.searchOpen ? 0 : 10
                Behavior on y {
                    NumberAnimation { duration: 165; easing.type: Easing.OutCubic }
                }
            }
            Behavior on scale {
                NumberAnimation { duration: 165; easing.type: Easing.OutCubic }
            }
            Behavior on opacity {
                NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
            }

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton
            }

            Text {
                id: searchTitle
                anchors.left: parent.left
                anchors.leftMargin: 14
                anchors.top: parent.top
                anchors.topMargin: 10
                text: qsTr("Konum seç")
                color: "#f2f5ff"
                font.family: "Adwaita Sans"
                font.pixelSize: 13
                font.weight: Font.DemiBold
                textFormat: Text.PlainText
            }

            Rectangle {
                id: liveButton
                anchors.right: searchClose.left
                anchors.rightMargin: 6
                anchors.top: parent.top
                anchors.topMargin: 6
                width: liveLabel.implicitWidth + 22
                height: 24
                radius: 8
                color: liveMouse.containsMouse ? "#2b9fb4ff" : "#0dffffff"
                border.width: 1
                border.color: liveMouse.containsMouse ? "#66aab8ff" : "#2effffff"
                scale: liveMouse.pressed ? 0.96 : 1
                Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutCubic } }

                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Canlı konumu kullan")
                Accessible.onPressAction: root.useLiveLocationFromSearch()

                Text {
                    id: liveLabel
                    anchors.centerIn: parent
                    text: qsTr("Canlı konum kullan")
                    color: "#cfe0ff"
                    font.family: "Adwaita Sans"
                    font.pixelSize: 11
                    font.weight: Font.Medium
                    textFormat: Text.PlainText
                }

                MouseArea {
                    id: liveMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.useLiveLocationFromSearch()
                }
            }

            Rectangle {
                id: searchClose
                anchors.right: parent.right
                anchors.rightMargin: 10
                anchors.top: parent.top
                anchors.topMargin: 6
                width: 56
                height: 24
                radius: 8
                color: searchCloseMouse.containsMouse ? "#20ffffff" : "#0dffffff"
                border.width: 1
                border.color: "#2effffff"
                scale: searchCloseMouse.pressed ? 0.96 : 1
                Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutCubic } }

                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Şehir aramayı kapat")
                Accessible.onPressAction: root.closeSearch()

                Text {
                    anchors.centerIn: parent
                    text: qsTr("Kapat")
                    color: "#c7d0e8"
                    font.family: "Adwaita Sans"
                    font.pixelSize: 11
                    font.weight: Font.Medium
                    textFormat: Text.PlainText
                }

                MouseArea {
                    id: searchCloseMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.closeSearch()
                }
            }

            Rectangle {
                id: cityFieldBox
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                anchors.top: searchTitle.bottom
                anchors.topMargin: 8
                height: 34
                radius: 10
                color: "#12ffffff"
                border.width: 1
                border.color: cityInput.activeFocus ? "#66aab8ff" : "#2effffff"

                TextInput {
                    id: cityInput
                    objectName: "weatherCityInput"
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    height: Math.ceil(cityMetrics.height) + 4
                    padding: 0
                    leftPadding: 0
                    rightPadding: 0
                    topPadding: 0
                    bottomPadding: 0
                    color: "#f4f6fb"
                    selectionColor: "#6d80ff"
                    selectedTextColor: "#ffffff"
                    font.family: "Adwaita Sans"
                    font.pixelSize: 13
                    verticalAlignment: TextInput.AlignVCenter
                    clip: true
                    selectByMouse: true
                    maximumLength: 64

                    Accessible.role: Accessible.EditableText
                    Accessible.name: qsTr("Şehir ara")

                    Keys.onUpPressed: function(event) {
                        root.moveCitySelection(-1)
                        event.accepted = true
                    }
                    Keys.onDownPressed: function(event) {
                        root.moveCitySelection(1)
                        event.accepted = true
                    }

                    onTextEdited: root.runCitySearch()
                    onAccepted: root.acceptCitySearch()
                }

                FontMetrics {
                    id: cityMetrics
                    font: cityInput.font
                }

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 10
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    visible: cityInput.text.length === 0 && cityInput.preeditText.length === 0
                    text: qsTr("Şehir adı yaz…")
                    color: "#8a93a8"
                    font: cityInput.font
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                }
            }

            ListView {
                id: searchList
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                anchors.top: cityFieldBox.bottom
                anchors.topMargin: 8
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 10
                clip: true
                spacing: 4
                interactive: false
                model: root.searchResults

                delegate: Rectangle {
                    id: cityRow
                    required property int index
                    required property var modelData
                    readonly property bool highlighted: cityMouse.containsMouse || cityRow.index === root.selectedCityIndex
                    width: searchList.width
                    height: 32
                    radius: 9
                    color: highlighted ? "#2b9fb4ff" : "#0dffffff"
                    border.width: 1
                    border.color: highlighted ? "#66aab8ff" : "#22ffffff"

                    Behavior on color { ColorAnimation { duration: 90 } }

                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Şehir: %1").arg(cityRow.modelData && cityRow.modelData.label
                        ? String(cityRow.modelData.label) : "")
                    Accessible.onPressAction: root.selectSearchResult(cityRow.index)

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.right: parent.right
                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        text: {
                            if (!cityRow.modelData)
                                return ""
                            if (cityRow.modelData.label)
                                return String(cityRow.modelData.label)
                            return String(cityRow.modelData.name || "")
                        }
                        color: "#eef3ff"
                        font.family: "Adwaita Sans"
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                    }

                    MouseArea {
                        id: cityMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton
                        cursorShape: Qt.PointingHandCursor
                        onEntered: root.selectedCityIndex = cityRow.index
                        onClicked: root.selectSearchResult(cityRow.index)
                    }
                }
            }

            Text {
                anchors.centerIn: searchList
                visible: root.searchResults.length === 0
                width: Math.min(parent.width - 40, 360)
                text: {
                    if (root.searchLoading)
                        return qsTr("Aranıyor…")
                    if (root.searchError.length > 0)
                        return root.searchError
                    if (cityInput.text.trim().length < 2)
                        return qsTr("Şehir adı yaz")
                    return qsTr("Şehir bulunamadı")
                }
                color: root.searchError.length > 0 && !root.searchLoading ? "#d9a6ad" : "#8f9ab0"
                font.family: "Adwaita Sans"
                font.pixelSize: 12
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
        }
    }
}
