pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: root

    property var service: null
    property bool copied: false
    property string pickerKind: "from"
    property bool pickerOpen: false
    property int hoverIndex: -1
    readonly property var currencyNames: ({
        "AUD": "A$", "BRL": "Real", "CAD": "C$", "CHF": "Frank",
        "CNY": "Yuan", "CZK": "Koruna", "DKK": "Kron", "EUR": "€",
        "GBP": "£", "HKD": "HK$", "HUF": "Forint", "IDR": "Rupi",
        "ILS": "Şekel", "INR": "Rupi", "ISK": "Króna", "JPY": "¥",
        "KRW": "Won", "MXN": "Peso", "MYR": "Ringgit", "NOK": "Kron",
        "NZD": "NZ$", "PHP": "Peso", "PLN": "Zloti", "RON": "Ley",
        "SEK": "Kron", "SGD": "S$", "THB": "Baht", "TRY": "₺",
        "USD": "$", "ZAR": "Rand"
    })

    readonly property bool ready: service !== null && service !== undefined
    readonly property string amountDisplay: ready && service.amountText !== undefined
        ? String(service.amountText) : ""
    readonly property string currentQuery: ready && service.query !== undefined
        ? String(service.query) : ""
    readonly property string currentFrom: ready && service.fromCurrency ? String(service.fromCurrency) : "USD"
    readonly property string currentTo: ready && service.toCurrency ? String(service.toCurrency) : "TRY"
    readonly property string currentRange: ready && service.range ? String(service.range) : "1A"
    readonly property string resultValue: ready && service.resultText ? String(service.resultText) : "—"
    readonly property string rateLabel: ready && service.rateText ? String(service.rateText) : ""
    readonly property string dateLabel: ready && service.updatedText ? String(service.updatedText) : ""
    readonly property string errorLabel: ready && service.error ? String(service.error) : ""
    readonly property bool loading: ready && service.loading === true
    readonly property bool stale: ready && service.stale === true
    readonly property var points: ready && service.history ? service.history : []
    readonly property bool historyLoading: ready && service.historyLoading === true
    readonly property string historyError: ready && service.historyError ? String(service.historyError) : ""
    readonly property real chartMin: ready && service.historyMin !== undefined ? Number(service.historyMin) : 0
    readonly property real chartMax: ready && service.historyMax !== undefined ? Number(service.historyMax) : 0
    readonly property string changeText: ready && service.historyChangeText ? String(service.historyChangeText) : ""
    readonly property bool changePositive: ready && service.historyPositive === true
    readonly property string minLabel: ready && service.historyMinText ? String(service.historyMinText) : ""
    readonly property string maxLabel: ready && service.historyMaxText ? String(service.historyMaxText) : ""
    readonly property bool hasChart: points.length > 0
    readonly property string chartMessage: {
        if (!ready)
            return ""
        if (historyLoading && points.length === 0)
            return qsTr("Grafik yükleniyor…")
        if (historyError.length > 0 && points.length === 0)
            return historyError
        if (points.length === 0)
            return qsTr("Grafik verisi yok")
        return ""
    }

    signal pickerClosed()

    function currencyShortName(code) {
        var key = String(code).toUpperCase()
        return currencyNames[key] ? String(currencyNames[key]) : key
    }

    function currencyLabel(code) {
        var key = String(code).toUpperCase()
        var shortName = currencyShortName(key)
        return shortName.length > 0 && shortName !== key ? key + " · " + shortName : key
    }

    function selectCurrency(code) {
        if (!ready)
            return
        if (pickerKind === "from")
            service.setFromCurrency(code)
        else
            service.setToCurrency(code)
        closePicker()
    }

    function copyResult() {
        if (!ready)
            return false
        if (service.copyResult() === true) {
            copied = true
            feedbackTimer.restart()
            return true
        }
        return false
    }

    function commitAmount() {
        if (!ready)
            return
        var text = amountInput.text.trim()
        if (text.length > 0)
            service.setAmountText(text)
    }

    function openPicker(kind) {
        commitAmount()
        amountInput.focus = false
        pickerKind = kind
        pickerOpen = true
    }

    function closePicker() {
        if (!pickerOpen)
            return false
        pickerOpen = false
        pickerClosed()
        return true
    }

    function chartX(index) {
        var count = points.length
        var left = 54
        var right = Math.max(left + 2, chartCanvas.width - 12)
        if (count <= 1)
            return (left + right) / 2
        return left + (right - left) * index / (count - 1)
    }

    function chartY(value) {
        var top = 8
        var bottom = Math.max(top + 2, chartCanvas.height - 10)
        var minV = chartMin
        var maxV = chartMax
        if (!(maxV > minV)) {
            const pad = Math.max(Math.abs(minV) * 0.01, 0.0001)
            minV = minV - pad
            maxV = maxV + pad
        }
        var span = maxV - minV
        if (span <= 0)
            span = 1
        return top + (bottom - top) * (1 - (value - minV) / span)
    }

    onCurrentQueryChanged: {
        feedbackTimer.stop()
        copied = false
        hoverIndex = -1
        if (pickerOpen) {
            pickerOpen = false
            pickerClosed()
        }
    }

    onAmountDisplayChanged: {
        if (!amountInput.activeFocus)
            amountInput.text = amountDisplay
    }

    onCurrentFromChanged: {
        hoverIndex = -1
        if (!amountInput.activeFocus)
            amountInput.text = amountDisplay
    }

    onCurrentToChanged: {
        hoverIndex = -1
        if (!amountInput.activeFocus)
            amountInput.text = amountDisplay
    }

    onCurrentRangeChanged: {
        hoverIndex = -1
    }

    Component.onCompleted: amountInput.text = amountDisplay

    Timer {
        id: feedbackTimer
        interval: 1200
        repeat: false
        onTriggered: root.copied = false
    }

    // Result summary
    Item {
        id: resultArea
        enabled: !root.pickerOpen
        anchors.top: parent.top
        anchors.topMargin: 6
        anchors.left: parent.left
        anchors.right: parent.right
        height: 64

        Column {
            anchors.left: parent.left
            anchors.leftMargin: 18
            anchors.right: copyButton.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            spacing: 1

            Row {
                width: parent.width
                spacing: 8

                Text {
                    id: resultNumberText
                    width: Math.min(implicitWidth, Math.max(0, parent.width - resultUnitText.implicitWidth - 8))
                    text: root.resultValue
                    color: root.errorLabel.length > 0 && root.resultValue === "—" ? "#c4aab0" : "#f6f8ff"
                    font.family: "Adwaita Sans"
                    font.pixelSize: 30
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                }

                Text {
                    id: resultUnitText
                    anchors.baseline: resultNumberText.baseline
                    visible: root.resultValue !== "—"
                    text: root.currentTo
                    color: "#98a7c7"
                    font.family: "Adwaita Sans"
                    font.pixelSize: 17
                    font.weight: Font.Medium
                    textFormat: Text.PlainText
                }
            }

            Row {
                spacing: 10

                Text {
                    text: root.errorLabel.length > 0 ? root.errorLabel : root.rateLabel
                    color: root.errorLabel.length > 0 ? "#d9a6ad" : "#b7c3dc"
                    font.family: "Adwaita Sans"
                    font.pixelSize: 12
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                }

                Text {
                    visible: root.errorLabel.length === 0 && root.dateLabel.length > 0
                    text: root.dateLabel
                    color: root.stale ? "#d8b47a" : "#7f8ba3"
                    font.family: "Adwaita Sans"
                    font.pixelSize: 11
                    textFormat: Text.PlainText
                }
            }
        }

        Rectangle {
            id: copyButton
            anchors.right: parent.right
            anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            width: 98
            height: 32
            radius: 9
            color: root.copied ? "#2a9fd6a8" : (copyMouse.containsMouse ? "#2b9fb4ff" : "#14ffffff")
            border.width: 1
            border.color: root.copied ? "#559fd6a8" : (copyMouse.containsMouse ? "#66aab8ff" : "#2effffff")
            scale: copyMouse.pressed ? 0.96 : 1
            Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutCubic } }

            Behavior on color { ColorAnimation { duration: 100 } }

            Accessible.role: Accessible.Button
            Accessible.name: root.copied ? qsTr("Kopyalandı") : qsTr("Sonucu kopyala")
            Accessible.onPressAction: root.copyResult()

            Text {
                anchors.centerIn: parent
                text: root.copied ? qsTr("✓ Kopyalandı") : qsTr("↵ Kopyala")
                color: root.copied ? "#c9f2d2" : "#e6edff"
                font.family: "Adwaita Sans"
                font.pixelSize: 12
                font.weight: Font.DemiBold
                textFormat: Text.PlainText
            }

            MouseArea {
                id: copyMouse
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton
                cursorShape: Qt.PointingHandCursor
                onClicked: root.copyResult()
            }
        }
    }

    // Controls: amount, source, swap, target
    Item {
        id: controls
        enabled: !root.pickerOpen
        anchors.top: resultArea.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        height: 34

        Rectangle {
            id: amountBox
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            width: 122
            height: 32
            radius: 9
            color: "#12ffffff"
            border.width: 1
            border.color: amountInput.activeFocus ? "#66aab8ff" : "#2effffff"

            TextInput {
                id: amountInput
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                color: "#f2f5ff"
                selectionColor: "#6d80ff"
                selectedTextColor: "#ffffff"
                font.family: "Adwaita Sans"
                font.pixelSize: 14
                font.weight: Font.DemiBold
                verticalAlignment: TextInput.AlignVCenter
                horizontalAlignment: TextInput.AlignLeft
                clip: true
                selectByMouse: true
                maximumLength: 18
                inputMethodHints: Qt.ImhFormattedNumbersOnly

                Accessible.role: Accessible.EditableText
                Accessible.name: qsTr("Tutar")

                onTextEdited: {
                    var edited = text.trim()
                    if (root.ready && edited.length > 0)
                        root.service.setAmountText(edited)
                }

                onActiveFocusChanged: {
                    if (!activeFocus)
                        root.commitAmount()
                    if (!activeFocus)
                        amountInput.text = root.amountDisplay
                }

                onAccepted: {
                    root.commitAmount()
                    amountInput.text = root.amountDisplay
                    root.copyResult()
                }
            }
        }

        Rectangle {
            id: fromButton
            anchors.left: amountBox.right
            anchors.leftMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            width: 108
            height: 32
            radius: 9
            color: fromMouse.containsMouse || (root.pickerOpen && root.pickerKind === "from") ? "#2b9fb4ff" : "#12ffffff"
            border.width: 1
            border.color: (root.pickerOpen && root.pickerKind === "from") ? "#66aab8ff" : "#2effffff"
            scale: fromMouse.pressed ? 0.96 : 1
            Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutCubic } }

            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Kaynak para birimi: %1").arg(root.currentFrom)
            Accessible.onPressAction: root.openPicker("from")

            Text {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 6
                anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: root.currencyLabel(root.currentFrom) + " ▾"
                color: "#eef2ff"
                font.family: "Adwaita Sans"
                font.pixelSize: 12
                font.weight: Font.DemiBold
                textFormat: Text.PlainText
            }

            MouseArea {
                id: fromMouse
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton
                cursorShape: Qt.PointingHandCursor
                onClicked: root.openPicker("from")
            }
        }

        Rectangle {
            id: swapButton
            anchors.left: fromButton.right
            anchors.leftMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            width: 34
            height: 32
            radius: 9
            color: swapMouse.containsMouse ? "#2b9fb4ff" : "#12ffffff"
            border.width: 1
            border.color: "#2effffff"
            scale: swapMouse.pressed ? 0.96 : 1
            Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutCubic } }

            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Para birimlerini ters çevir")
            Accessible.onPressAction: {
                root.commitAmount()
                if (root.ready)
                    root.service.swapCurrencies()
            }

            Text {
                anchors.centerIn: parent
                text: "⇄"
                color: "#e6edff"
                font.family: "Adwaita Sans"
                font.pixelSize: 17
                font.weight: Font.DemiBold
                textFormat: Text.PlainText
            }

            MouseArea {
                id: swapMouse
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    root.commitAmount()
                    if (root.ready)
                        root.service.swapCurrencies()
                }
            }
        }

        Rectangle {
            id: toButton
            anchors.left: swapButton.right
            anchors.leftMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            width: 108
            height: 32
            radius: 9
            color: toMouse.containsMouse || (root.pickerOpen && root.pickerKind === "to") ? "#2b9fb4ff" : "#12ffffff"
            border.width: 1
            border.color: (root.pickerOpen && root.pickerKind === "to") ? "#66aab8ff" : "#2effffff"
            scale: toMouse.pressed ? 0.96 : 1
            Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutCubic } }

            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Hedef para birimi: %1").arg(root.currentTo)
            Accessible.onPressAction: root.openPicker("to")

            Text {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 6
                anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: root.currencyLabel(root.currentTo) + " ▾"
                color: "#eef2ff"
                font.family: "Adwaita Sans"
                font.pixelSize: 12
                font.weight: Font.DemiBold
                textFormat: Text.PlainText
            }

            MouseArea {
                id: toMouse
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton
                cursorShape: Qt.PointingHandCursor
                onClicked: root.openPicker("to")
            }
        }

        Text {
            anchors.left: toButton.right
            anchors.leftMargin: 12
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            visible: root.loading && root.resultValue !== "—"
            text: qsTr("Güncelleniyor…")
            color: "#8f9ab0"
            font.family: "Adwaita Sans"
            font.pixelSize: 11
            horizontalAlignment: Text.AlignRight
            elide: Text.ElideRight
            textFormat: Text.PlainText
        }
    }

    // Range pills and change badge
    Item {
        id: chartHeader
        anchors.top: controls.bottom
        anchors.topMargin: 6
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        height: 24

        Row {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            spacing: 5

            Repeater {
                model: root.ready && root.service.ranges ? root.service.ranges : []

                delegate: Rectangle {
                    id: rangePill
                    required property string modelData
                    readonly property bool selected: root.currentRange === modelData
                    width: 36
                    height: 22
                    radius: 11
                    color: selected ? "#3b9fb4ff" : (rangeMouse.containsMouse ? "#18ffffff" : "#0dffffff")
                    border.width: 1
                    border.color: selected ? "#6fb8c8ff" : "#22ffffff"
                    scale: rangeMouse.pressed ? 0.95 : 1
                    Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutCubic } }
                    Behavior on color { ColorAnimation { duration: 100 } }

                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Grafik aralığı: %1").arg(rangePill.modelData)
                    Accessible.onPressAction: {
                        root.commitAmount()
                        if (root.ready)
                            root.service.setRange(rangePill.modelData)
                    }

                    Text {
                        anchors.centerIn: parent
                        text: rangePill.modelData
                        color: rangePill.selected ? "#f5f8ff" : "#aab6cc"
                        font.family: "Adwaita Sans"
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        textFormat: Text.PlainText
                    }

                    MouseArea {
                        id: rangeMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            root.commitAmount()
                            if (root.ready)
                                root.service.setRange(rangePill.modelData)
                        }
                    }
                }
            }
        }

        Rectangle {
            id: changeBadge
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            visible: root.changeText.length > 0
            width: visible ? changeLabel.implicitWidth + 18 : 0
            height: 22
            radius: 11
            color: root.changePositive ? "#2a9fd6a8" : "#2ae58b9a"
            border.width: 1
            border.color: root.changePositive ? "#559fd6a8" : "#55e58b9a"

            Text {
                id: changeLabel
                anchors.centerIn: parent
                text: root.changeText
                color: root.changePositive ? "#b9f0cc" : "#f3bdc3"
                font.family: "Adwaita Sans"
                font.pixelSize: 11
                font.weight: Font.DemiBold
                textFormat: Text.PlainText
            }
        }
    }

    // Interactive chart
    Item {
        id: chartBox
        enabled: !root.pickerOpen
        anchors.top: chartHeader.bottom
        anchors.topMargin: 4
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        anchors.bottomMargin: 8

        Canvas {
            id: chartCanvas
            anchors.fill: parent
            renderStrategy: Canvas.Cooperative

            property var chartPoints: root.points
            property real chartMinValue: root.chartMin
            property real chartMaxValue: root.chartMax

            onChartPointsChanged: requestPaint()
            onChartMinValueChanged: requestPaint()
            onChartMaxValueChanged: requestPaint()
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()

            onPaint: {
                var ctx = getContext("2d")
                ctx.reset()
                var w = width
                var h = height
                if (w <= 0 || h <= 0)
                    return

                var left = 54
                var right = Math.max(left + 2, w - 12)
                var top = 8
                var bottom = Math.max(top + 2, h - 10)
                var plotW = right - left
                var plotH = bottom - top

                // Horizontal guide lines
                ctx.lineWidth = 1
                ctx.strokeStyle = "rgba(255,255,255,0.08)"
                for (let gi = 0; gi < 4; ++gi) {
                    const gy = top + plotH * gi / 3
                    ctx.beginPath()
                    ctx.moveTo(left, gy)
                    ctx.lineTo(right, gy)
                    ctx.stroke()
                }
                // Vertical guide lines
                for (let vi = 0; vi <= 4; ++vi) {
                    const gx = left + plotW * vi / 4
                    ctx.beginPath()
                    ctx.moveTo(gx, top)
                    ctx.lineTo(gx, bottom)
                    ctx.stroke()
                }

                var pts = chartPoints
                if (!pts || pts.length === 0)
                    return

                var minV = chartMinValue
                var maxV = chartMaxValue
                if (!(maxV > minV)) {
                    const pad = Math.max(Math.abs(minV) * 0.01, 0.0001)
                    minV = minV - pad
                    maxV = maxV + pad
                }
                var span = maxV - minV
                if (span <= 0)
                    span = 1

                function xFor(index) {
                    if (pts.length <= 1)
                        return left + plotW / 2
                    return left + plotW * index / (pts.length - 1)
                }
                function yFor(value) {
                    return top + plotH * (1 - (value - minV) / span)
                }
                function traceLine(context) {
                    context.moveTo(xFor(0), yFor(Number(pts[0].rate)))
                    if (pts.length === 2) {
                        context.lineTo(xFor(1), yFor(Number(pts[1].rate)))
                        return
                    }
                    for (let i = 1; i < pts.length - 1; ++i) {
                        const cx = xFor(i)
                        const cy = yFor(Number(pts[i].rate))
                        const nx = xFor(i + 1)
                        const ny = yFor(Number(pts[i + 1].rate))
                        context.quadraticCurveTo(cx, cy, (cx + nx) / 2, (cy + ny) / 2)
                    }
                    if (pts.length > 2) {
                        const lx = xFor(pts.length - 1)
                        const ly = yFor(Number(pts[pts.length - 1].rate))
                        context.quadraticCurveTo(lx, ly, lx, ly)
                    }
                }

                var firstX = xFor(0)
                var lastX = xFor(pts.length - 1)

                // Gradient fill under the line
                ctx.beginPath()
                traceLine(ctx)
                ctx.lineTo(lastX, bottom)
                ctx.lineTo(firstX, bottom)
                ctx.closePath()
                var gradient = ctx.createLinearGradient(0, top, 0, bottom)
                gradient.addColorStop(0, "rgba(126,170,255,0.36)")
                gradient.addColorStop(1, "rgba(126,170,255,0.02)")
                ctx.fillStyle = gradient
                ctx.fill()

                // Price line
                ctx.beginPath()
                traceLine(ctx)
                ctx.strokeStyle = "#8fb4ff"
                ctx.lineWidth = 2
                ctx.lineJoin = "round"
                ctx.lineCap = "round"
                ctx.stroke()

                // Last point marker
                var lastY = yFor(Number(pts[pts.length - 1].rate))
                ctx.beginPath()
                ctx.arc(lastX, lastY, 3.2, 0, Math.PI * 2)
                ctx.fillStyle = "#d4e2ff"
                ctx.fill()
            }
        }

        Text {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.topMargin: 1
            width: 48
            text: root.maxLabel
            visible: root.hasChart && text.length > 0
            color: "#8f9bb3"
            font.family: "Adwaita Sans"
            font.pixelSize: 10
            horizontalAlignment: Text.AlignRight
            elide: Text.ElideRight
            textFormat: Text.PlainText
        }

        Text {
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 4
            width: 48
            text: root.minLabel
            visible: root.hasChart && text.length > 0
            color: "#8f9bb3"
            font.family: "Adwaita Sans"
            font.pixelSize: 10
            horizontalAlignment: Text.AlignRight
            elide: Text.ElideRight
            textFormat: Text.PlainText
        }

        Text {
            anchors.centerIn: parent
            visible: root.chartMessage.length > 0
            text: root.chartMessage
            color: root.historyError.length > 0 && root.points.length === 0 ? "#c4aab0" : "#8f9ab0"
            font.family: "Adwaita Sans"
            font.pixelSize: 12
            textFormat: Text.PlainText
        }

        MouseArea {
            id: chartMouse
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton
            enabled: root.hasChart

            onPositionChanged: function(mouse) {
                var count = root.points.length
                if (count <= 0) {
                    root.hoverIndex = -1
                    return
                }
                var left = 54
                var right = Math.max(left + 2, width - 12)
                var x = Math.max(left, Math.min(right, mouse.x))
                var index = count <= 1 ? 0 : Math.round((x - left) / (right - left) * (count - 1))
                root.hoverIndex = Math.max(0, Math.min(count - 1, index))
            }

            onExited: root.hoverIndex = -1
        }

        Rectangle {
            id: hoverLine
            visible: hoverTip.visible
            x: visible ? Math.round(root.chartX(root.hoverIndex)) : 0
            y: 8
            width: 1
            height: Math.max(0, chartCanvas.height - 18)
            color: "#61ffffff"
            z: 2
        }

        Rectangle {
            id: hoverDot
            visible: hoverTip.visible
            width: 8
            height: 8
            radius: 4
            color: "#ffffff"
            x: visible ? root.chartX(root.hoverIndex) - 4 : 0
            y: visible && hoverTip.point ? root.chartY(Number(hoverTip.point.rate)) - 4 : 0
            z: 2
        }

        Rectangle {
            id: hoverTip
            readonly property var point: root.hoverIndex >= 0 && root.hoverIndex < root.points.length
                ? root.points[root.hoverIndex] : null
            visible: point !== null
            x: {
                if (!visible)
                    return 0
                var target = root.chartX(root.hoverIndex) - width / 2
                return Math.max(56, Math.min(chartBox.width - width, target))
            }
            y: 1
            width: tipLabel.implicitWidth + 16
            height: 22
            radius: 7
            color: "#f01b2130"
            border.width: 1
            border.color: "#3cffffff"
            z: 3

            Text {
                id: tipLabel
                anchors.centerIn: parent
                text: {
                    var p = hoverTip.point
                    if (!p)
                        return ""
                    return String(p.label || "") + " · " + String(p.rateText || "")
                }
                color: "#f2f5ff"
                font.family: "Adwaita Sans"
                font.pixelSize: 11
                font.weight: Font.Medium
                textFormat: Text.PlainText
            }
        }
    }

    // In-window currency picker overlay (avoids separate popup windows on Wayland).
    Rectangle {
        id: pickerOverlay
        anchors.fill: parent
        z: 30
        visible: opacity > 0.005
        enabled: root.pickerOpen
        opacity: root.pickerOpen ? 1 : 0
        color: "#b8070910"

        Behavior on opacity {
            NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton
            onClicked: root.closePicker()
        }

        Rectangle {
            id: pickerCard
            anchors.centerIn: parent
            width: Math.min(parent.width - 32, 620)
            height: Math.min(parent.height - 12, 264)
            radius: 16
            color: "#f41a1e29"
            border.width: 1
            border.color: "#38ffffff"
            scale: root.pickerOpen ? 1 : 0.96
            transformOrigin: Item.Center
            transform: Translate {
                y: root.pickerOpen ? 0 : 10
                Behavior on y {
                    NumberAnimation { duration: 165; easing.type: Easing.OutCubic }
                }
            }
            Behavior on scale {
                NumberAnimation { duration: 165; easing.type: Easing.OutCubic }
            }

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton
            }

            Text {
                id: pickerTitle
                anchors.left: parent.left
                anchors.leftMargin: 14
                anchors.top: parent.top
                anchors.topMargin: 10
                text: root.pickerKind === "from" ? qsTr("Kaynak para birimi") : qsTr("Hedef para birimi")
                color: "#f2f5ff"
                font.family: "Adwaita Sans"
                font.pixelSize: 13
                font.weight: Font.DemiBold
                textFormat: Text.PlainText
            }

            Rectangle {
                id: pickerClose
                anchors.right: parent.right
                anchors.rightMargin: 10
                anchors.top: parent.top
                anchors.topMargin: 6
                width: 56
                height: 24
                radius: 8
                color: closeMouse.containsMouse ? "#20ffffff" : "#0dffffff"
                border.width: 1
                border.color: "#2effffff"
                scale: closeMouse.pressed ? 0.96 : 1
                Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutCubic } }

                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Para birimi seçicisini kapat")
                Accessible.onPressAction: root.closePicker()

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
                    id: closeMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.closePicker()
                }
            }

            Grid {
                id: currencyGrid
                anchors.top: pickerTitle.bottom
                anchors.topMargin: 8
                anchors.left: parent.left
                anchors.leftMargin: 12
                anchors.right: parent.right
                anchors.rightMargin: 12
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 10
                columns: 5
                rowSpacing: 5
                columnSpacing: 5

                Repeater {
                    model: root.ready && root.service.currencies ? root.service.currencies : []

                    delegate: Rectangle {
                        id: currencyCell
                        required property string modelData
                        readonly property bool selected: root.pickerKind === "from"
                            ? root.currentFrom === modelData
                            : root.currentTo === modelData
                        width: (currencyGrid.width - currencyGrid.columnSpacing * 4) / 5
                        height: 32
                        radius: 8
                        color: selected ? "#3b9fb4ff" : (cellMouse.containsMouse ? "#18ffffff" : "#0dffffff")
                        border.width: 1
                        border.color: selected ? "#6fb8c8ff" : "#22ffffff"
                        scale: cellMouse.pressed ? 0.95 : 1
                        Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutCubic } }
                        Behavior on color { ColorAnimation { duration: 100 } }

                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Para birimi: %1").arg(root.currencyLabel(currencyCell.modelData))
                        Accessible.onPressAction: root.selectCurrency(currencyCell.modelData)

                        Text {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 4
                            anchors.rightMargin: 4
                            anchors.verticalCenter: parent.verticalCenter
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: root.currencyLabel(currencyCell.modelData)
                            color: currencyCell.selected ? "#f5f8ff" : "#cfd8ea"
                            font.family: "Adwaita Sans"
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            textFormat: Text.PlainText
                        }

                        MouseArea {
                            id: cellMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.selectCurrency(currencyCell.modelData)
                        }
                    }
                }
            }
        }
    }
}
