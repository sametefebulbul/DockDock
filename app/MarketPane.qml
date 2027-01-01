pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: root

    property var service: null
    property bool copied: false
    property int hoverIndex: -1
    property bool inputFocused: amountInput.activeFocus

    readonly property bool ready: service !== null && service !== undefined
    readonly property bool loading: ready && service.loading === true
    readonly property bool stale: ready && service.stale === true
    readonly property bool hasData: ready && service.hasData === true
    readonly property string errorLabel: ready && service.error ? String(service.error) : ""
    readonly property bool errorWithoutData: errorLabel.length > 0 && !hasData

    readonly property string symbolText: ready && service.symbol ? String(service.symbol) : ""
    readonly property string assetNameText: ready && service.assetName ? String(service.assetName) : ""
    readonly property string badgeText: ready && service.badgeText ? String(service.badgeText) : ""
    readonly property string assetTypeText: ready && service.assetType ? String(service.assetType) : ""
    readonly property string badgeKind: {
        var raw = (badgeText.length > 0 ? badgeText : assetTypeText).toUpperCase()
        if (raw.indexOf("BIST") >= 0)
            return "bist"
        if (raw.indexOf("KRİPTO") >= 0 || raw.indexOf("KRIPTO") >= 0)
            return "crypto"
        if (raw.indexOf("HİSSE") >= 0 || raw.indexOf("HISSE") >= 0)
            return "stock"
        return "default"
    }
    readonly property color badgeBackground: {
        if (badgeKind === "bist")
            return "#2b9fb4ff"
        if (badgeKind === "crypto")
            return "#2bf0b85a"
        if (badgeKind === "stock")
            return "#2ba59fff"
        return "#1fffffff"
    }
    readonly property color badgeBorder: {
        if (badgeKind === "bist")
            return "#559fb4ff"
        if (badgeKind === "crypto")
            return "#55f0b85a"
        if (badgeKind === "stock")
            return "#55a59fff"
        return "#33ffffff"
    }
    readonly property color badgeForeground: {
        if (badgeKind === "bist")
            return "#cfe2ff"
        if (badgeKind === "crypto")
            return "#f8d7a2"
        if (badgeKind === "stock")
            return "#d5d6ff"
        return "#c7d0e8"
    }

    readonly property string currentQuery: ready && service.query ? String(service.query) : ""
    readonly property string displayCurrency: ready && service.displayCurrency
        ? String(service.displayCurrency) : "TRY"
    readonly property string amountDisplay: ready && service.amountText !== undefined
        ? String(service.amountText) : ""
    readonly property string currentRange: ready && service.range ? String(service.range) : ""
    readonly property string totalPrice: ready && service.totalPriceText
        ? String(service.totalPriceText) : "—"
    readonly property string unitPrice: ready && service.unitPriceText ? String(service.unitPriceText) : ""
    readonly property string secondaryPrice: ready && service.secondaryPriceText
        ? String(service.secondaryPriceText) : ""
    readonly property string dailyChangeText: ready && service.dailyChangeText
        ? String(service.dailyChangeText) : ""
    readonly property bool dailyPositive: ready && service.dailyPositive === true
    readonly property string periodChangeText: ready && service.periodChangeText
        ? String(service.periodChangeText) : ""
    readonly property bool periodPositive: ready && service.periodPositive === true
    readonly property string updatedLabel: ready && service.updatedText ? String(service.updatedText) : ""
    readonly property var points: ready && service.history ? service.history : []
    readonly property real chartMin: ready && service.historyMin !== undefined
        ? Number(service.historyMin) : 0
    readonly property real chartMax: ready && service.historyMax !== undefined
        ? Number(service.historyMax) : 0
    readonly property string minLabel: ready && service.historyMinText ? String(service.historyMinText) : ""
    readonly property string maxLabel: ready && service.historyMaxText ? String(service.historyMaxText) : ""
    readonly property bool hasChart: points.length > 0
    readonly property string chartMessage: {
        if (!ready)
            return ""
        if (loading && points.length === 0)
            return qsTr("Grafik yükleniyor…")
        if (errorLabel.length > 0 && points.length === 0)
            return errorLabel
        if (points.length === 0)
            return qsTr("Grafik verisi yok")
        return ""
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

    function selectDisplayCurrency(code) {
        commitAmount()
        if (ready)
            service.setDisplayCurrency(code)
    }

    function selectRange(range) {
        commitAmount()
        if (ready)
            service.setRange(range)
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
    }

    onAmountDisplayChanged: {
        if (!amountInput.activeFocus)
            amountInput.text = amountDisplay
    }

    onDisplayCurrencyChanged: {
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

    // Top separator
    Rectangle {
        id: topSeparator
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 1
        color: "#1fffffff"
    }

    // Summary header
    Item {
        id: summaryArea
        anchors.top: topSeparator.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        height: 78

        Column {
            anchors.left: parent.left
            anchors.leftMargin: 18
            anchors.right: copyButton.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2

            Row {
                id: titleRow
                width: parent.width
                height: 18
                spacing: 7

                Rectangle {
                    id: badgePill
                    anchors.verticalCenter: parent.verticalCenter
                    visible: root.badgeText.length > 0
                    width: visible ? badgeLabel.implicitWidth + 14 : 0
                    height: 18
                    radius: 9
                    color: root.badgeBackground
                    border.width: 1
                    border.color: root.badgeBorder

                    Text {
                        id: badgeLabel
                        anchors.centerIn: parent
                        text: root.badgeText
                        color: root.badgeForeground
                        font.family: "Adwaita Sans"
                        font.pixelSize: 9
                        font.weight: Font.DemiBold
                        textFormat: Text.PlainText
                    }
                }

                Text {
                    id: symbolLabel
                    anchors.verticalCenter: parent.verticalCenter
                    visible: text.length > 0
                    text: root.symbolText
                    color: "#f5f7fb"
                    font.family: "Adwaita Sans"
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    textFormat: Text.PlainText
                }

                Text {
                    id: assetNameLabel
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.max(0, titleRow.width - badgePill.width
                        - (badgePill.visible ? 7 : 0)
                        - (symbolLabel.visible ? symbolLabel.implicitWidth + 7 : 0))
                    visible: text.length > 0
                    text: root.assetNameText
                    color: "#98a7c7"
                    font.family: "Adwaita Sans"
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                }
            }

            Row {
                id: priceRow
                width: parent.width
                height: 34
                spacing: 8

                Text {
                    id: totalPriceLabel
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, Math.max(0, priceRow.width
                        - (dailyBadge.visible ? dailyBadge.width + 8 : 0)))
                    text: root.totalPrice
                    color: "#f6f8ff"
                    font.family: "Adwaita Sans"
                    font.pixelSize: 28
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                }

                Rectangle {
                    id: dailyBadge
                    anchors.verticalCenter: parent.verticalCenter
                    visible: root.dailyChangeText.length > 0
                    width: visible ? dailyChangeLabel.implicitWidth + 14 : 0
                    height: 20
                    radius: 10
                    color: root.dailyPositive ? "#2a9fd6a8" : "#2ae58b9a"
                    border.width: 1
                    border.color: root.dailyPositive ? "#559fd6a8" : "#55e58b9a"

                    Text {
                        id: dailyChangeLabel
                        anchors.centerIn: parent
                        text: root.dailyChangeText
                        color: root.dailyPositive ? "#b9f0cc" : "#f3bdc3"
                        font.family: "Adwaita Sans"
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        textFormat: Text.PlainText
                    }
                }
            }

            Item {
                width: parent.width
                height: 15

                Text {
                    id: errorLabelText
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    visible: root.errorWithoutData
                    text: root.errorLabel
                    color: "#d9a6ad"
                    font.family: "Adwaita Sans"
                    font.pixelSize: 11
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                }

                Row {
                    id: metaRow
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !root.errorWithoutData
                    spacing: 5

                    Text {
                        id: unitMetaLabel
                        width: Math.min(implicitWidth, Math.max(0, metaRow.width
                            - (updatedMetaLabel.visible ? updatedMetaLabel.implicitWidth + 5 : 0)))
                        visible: text.length > 0
                        text: {
                            var parts = []
                            if (root.unitPrice.length > 0)
                                parts.push(root.unitPrice)
                            if (root.secondaryPrice.length > 0)
                                parts.push(root.secondaryPrice)
                            return parts.join(" · ")
                        }
                        color: "#b7c3dc"
                        font.family: "Adwaita Sans"
                        font.pixelSize: 11
                        font.weight: Font.Medium
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                    }

                    Text {
                        id: updatedMetaLabel
                        visible: text.length > 0
                        text: root.updatedLabel
                        color: root.stale ? "#d8b47a" : "#7f8ba3"
                        font.family: "Adwaita Sans"
                        font.pixelSize: 11
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                    }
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

    // Controls: amount input, display currency toggle, loading label
    Item {
        id: controls
        anchors.top: summaryArea.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        height: 34

        Rectangle {
            id: amountBox
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            width: 112
            height: 32
            radius: 9
            color: "#12ffffff"
            border.width: 1
            border.color: amountInput.activeFocus ? "#66aab8ff" : "#2effffff"

            TextInput {
                id: amountInput
                objectName: "marketAmountInput"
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

                cursorDelegate: Component {
                    Rectangle {
                        width: 2
                        radius: 1
                        color: "#adbbff"
                    }
                }

                Accessible.role: Accessible.EditableText
                Accessible.name: qsTr("Miktar")

                onTextEdited: {
                    var edited = text.trim()
                    if (root.ready && edited.length > 0)
                        root.service.setAmountText(edited)
                }

                onActiveFocusChanged: {
                    if (!activeFocus) {
                        root.commitAmount()
                        amountInput.text = root.amountDisplay
                    }
                }

                onAccepted: {
                    root.commitAmount()
                    amountInput.text = root.amountDisplay
                    root.copyResult()
                }
            }
        }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            spacing: 4

            Repeater {
                model: ["USD", "TRY"]

                delegate: Rectangle {
                    id: currencyPill
                    required property string modelData
                    readonly property bool selected: root.displayCurrency === modelData
                    width: 44
                    height: 26
                    radius: 13
                    color: selected ? "#3b9fb4ff" : (currencyMouse.containsMouse ? "#18ffffff" : "#0dffffff")
                    border.width: 1
                    border.color: selected ? "#6fb8c8ff" : "#22ffffff"
                    scale: currencyMouse.pressed ? 0.95 : 1
                    Behavior on scale { NumberAnimation { duration: 85; easing.type: Easing.OutCubic } }
                    Behavior on color { ColorAnimation { duration: 100 } }

                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Para birimi: %1").arg(currencyPill.modelData)
                    Accessible.onPressAction: root.selectDisplayCurrency(currencyPill.modelData)

                    Text {
                        anchors.centerIn: parent
                        text: currencyPill.modelData
                        color: currencyPill.selected ? "#f5f8ff" : "#aab6cc"
                        font.family: "Adwaita Sans"
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        textFormat: Text.PlainText
                    }

                    MouseArea {
                        id: currencyMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.selectDisplayCurrency(currencyPill.modelData)
                    }
                }
            }
        }

        Text {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, 92)
            visible: root.loading
            text: qsTr("Güncelleniyor…")
            color: "#8f9ab0"
            font.family: "Adwaita Sans"
            font.pixelSize: 11
            horizontalAlignment: Text.AlignRight
            elide: Text.ElideRight
            textFormat: Text.PlainText
        }
    }

    // Range pills and period change
    Item {
        id: chartHeader
        anchors.top: controls.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        height: 26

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
                    Accessible.onPressAction: root.selectRange(rangePill.modelData)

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
                        onClicked: root.selectRange(rangePill.modelData)
                    }
                }
            }
        }

        Rectangle {
            id: periodBadge
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            visible: root.periodChangeText.length > 0
            width: visible ? periodChangeLabel.implicitWidth + 18 : 0
            height: 22
            radius: 11
            color: root.periodPositive ? "#2a9fd6a8" : "#2ae58b9a"
            border.width: 1
            border.color: root.periodPositive ? "#559fd6a8" : "#55e58b9a"

            Text {
                id: periodChangeLabel
                anchors.centerIn: parent
                text: (root.currentRange.length > 0 ? root.currentRange + ": " : "")
                    + root.periodChangeText
                color: root.periodPositive ? "#b9f0cc" : "#f3bdc3"
                font.family: "Adwaita Sans"
                font.pixelSize: 11
                font.weight: Font.DemiBold
                textFormat: Text.PlainText
            }
        }
    }

    // Interactive trend chart
    Item {
        id: chartBox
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
            property bool chartPositive: root.periodPositive

            onChartPointsChanged: requestPaint()
            onChartMinValueChanged: requestPaint()
            onChartMaxValueChanged: requestPaint()
            onChartPositiveChanged: requestPaint()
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
                    context.moveTo(xFor(0), yFor(Number(pts[0].price)))
                    if (pts.length === 2) {
                        context.lineTo(xFor(1), yFor(Number(pts[1].price)))
                        return
                    }
                    for (let i = 1; i < pts.length - 1; ++i) {
                        const cx = xFor(i)
                        const cy = yFor(Number(pts[i].price))
                        const nx = xFor(i + 1)
                        const ny = yFor(Number(pts[i + 1].price))
                        context.quadraticCurveTo(cx, cy, (cx + nx) / 2, (cy + ny) / 2)
                    }
                    if (pts.length > 2) {
                        const lx = xFor(pts.length - 1)
                        const ly = yFor(Number(pts[pts.length - 1].price))
                        context.quadraticCurveTo(lx, ly, lx, ly)
                    }
                }

                var firstX = xFor(0)
                var lastX = xFor(pts.length - 1)
                var positive = chartPositive

                // Gradient fill under the line
                ctx.beginPath()
                traceLine(ctx)
                ctx.lineTo(lastX, bottom)
                ctx.lineTo(firstX, bottom)
                ctx.closePath()
                var gradient = ctx.createLinearGradient(0, top, 0, bottom)
                gradient.addColorStop(0, positive
                    ? "rgba(125,226,163,0.157)" : "rgba(240,142,157,0.157)")
                gradient.addColorStop(1, positive
                    ? "rgba(125,226,163,0)" : "rgba(240,142,157,0)")
                ctx.fillStyle = gradient
                ctx.fill()

                // Price line
                ctx.beginPath()
                traceLine(ctx)
                ctx.strokeStyle = positive ? "#7de2a3" : "#f08e9d"
                ctx.lineWidth = 2
                ctx.lineJoin = "round"
                ctx.lineCap = "round"
                ctx.stroke()

                // Last point marker
                var lastY = yFor(Number(pts[pts.length - 1].price))
                ctx.beginPath()
                ctx.arc(lastX, lastY, 3.2, 0, Math.PI * 2)
                ctx.fillStyle = positive ? "#c9f7d8" : "#ffd4d9"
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
            color: root.errorLabel.length > 0 && root.points.length === 0 ? "#d9a6ad" : "#8f9ab0"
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
            y: visible && hoverTip.point ? root.chartY(Number(hoverTip.point.price)) - 4 : 0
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
                var maxX = Math.max(4, chartBox.width - width - 4)
                return Math.max(4, Math.min(maxX, target))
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
                    var dateText = String(p.dateLabel || "")
                    var priceText = String(p.priceText || "")
                    return dateText.length > 0 ? dateText + " · " + priceText : priceText
                }
                color: "#f2f5ff"
                font.family: "Adwaita Sans"
                font.pixelSize: 11
                font.weight: Font.Medium
                textFormat: Text.PlainText
            }
        }
    }
}
