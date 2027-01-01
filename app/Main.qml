pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window

Window {
    id: win
    title: "DockDock"
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    visible: false

    readonly property int outerMargin: 20
    readonly property int topMargin: 48
    readonly property int panelTopMargin: topMargin
    readonly property int maxBarWidth: 714
    readonly property int windowHeight: 558
    readonly property int maxPanelHeight: 490
    readonly property int collapsedPanelHeight: 72
    readonly property int expandedPanelHeight: 146
    readonly property int calculatorPanelHeight: 158
    readonly property int currencyPanelHeight: 366
    readonly property int marketPanelHeight: 386
    readonly property int weatherPanelHeight: 486
    readonly property int welcomePanelHeight: 196
    readonly property int petSettingsPanelHeight: 268
    readonly property int resultsTopPadding: 10
    readonly property int resultItemHeight: 46
    readonly property int resultSpacing: 2
    readonly property int resultRowHeight: resultItemHeight + resultSpacing
    readonly property real panelHeight: panel.height
    readonly property int panelRadius: panel.radius
    readonly property bool blurActive: win.visible && !win.closing && bar.opacity >= 0.98 && bar.scale >= 0.995

    property alias field: header.field
    property bool expanded: field.text.trim().length > 0
    property bool closing: false
    property bool petSettingsManualOpen: false
    property int selectedIndex: 0
    readonly property int maxResultCount: 6

    // calculatorBackend is injected as a QML context property from C++.
    // qmllint disable unqualified
    readonly property var calculation: {
        var query = field.text.trim()
        if (query.length === 0)
            return ({ active: false, result: "", error: "" })
        if (typeof calculatorBackend === "undefined" || calculatorBackend === null || typeof calculatorBackend.evaluate !== "function")
            return ({ active: false, result: "", error: "" })
        var value = calculatorBackend.evaluate(query)
        if (!value)
            return ({ active: false, result: "", error: "" })
        return value
    }
    // qmllint enable unqualified
    readonly property bool calcActive: calculation && calculation.active === true
    readonly property string calcResult: calcActive && calculation.result ? String(calculation.result) : ""
    readonly property string calcError: calcActive && calculation.error ? String(calculation.error) : ""

    // currencyBackend is injected as a QML context property from C++.
    // qmllint disable unqualified
    property var currencyService: typeof currencyBackend !== "undefined" ? currencyBackend : null
    readonly property bool currencyActive: !petSettingsManualOpen && field.text.length > 0
        && currencyService !== null && currencyService.active === true
    // qmllint enable unqualified

    // weatherBackend is injected as a QML context property from C++.
    // qmllint disable unqualified
    property var weatherService: typeof weatherBackend !== "undefined" ? weatherBackend : null
    readonly property bool weatherActive: !petSettingsManualOpen && field.text.length > 0
        && weatherService !== null && weatherService.active === true
    // qmllint enable unqualified

    // marketBackend is injected as a QML context property from C++.
    // qmllint disable unqualified
    property var marketService: typeof marketBackend !== "undefined" ? marketBackend : null
    readonly property bool marketActive: !petSettingsManualOpen && field.text.length > 0
        && !calcActive && !currencyActive && !weatherActive
        && marketService !== null && marketService.active === true
    // qmllint enable unqualified

    // profileBackend is injected as a QML context property from C++.
    // qmllint disable unqualified
    property var profileService: typeof profileBackend !== "undefined" ? profileBackend : null
    // qmllint enable unqualified
    readonly property bool petEnabled: profileService !== null && profileService.petEnabled === true
    readonly property string petKind: profileService && profileService.petKind
        ? String(profileService.petKind) : "cat"
    readonly property bool effectsEnabled: profileService === null || profileService.effectsEnabled === true
    readonly property var petCommand: {
        var query = field.text.trim()
        if (query.length === 0 || profileService === null
                || typeof profileService.matchPetCommand !== "function")
            return ({ active: false, action: "", petKind: "" })
        var matched = profileService.matchPetCommand(query)
        return matched ? matched : ({ active: false, action: "", petKind: "" })
    }
    readonly property bool petCommandActive: petCommand && petCommand.active === true
    readonly property bool petSettingsActive: petSettingsManualOpen
        || (petCommandActive && !calcActive && !currencyActive && !weatherActive && !marketActive)

    // webSearchBackend is injected as a QML context property from C++.
    // qmllint disable unqualified
    property var webSearchService: typeof webSearchBackend !== "undefined" ? webSearchBackend : null
    // qmllint enable unqualified

    readonly property var knownSite: {
        var query = field.text.trim()
        if (query.length === 0 || calcActive || currencyActive || weatherActive || marketActive || petSettingsActive)
            return ({ matched: false })
        if (win.webSearchService === null || typeof win.webSearchService.knownSite !== "function")
            return ({ matched: false })
        var site = win.webSearchService.knownSite(query)
        return site ? site : ({ matched: false })
    }

    readonly property bool welcomeActive: !petSettingsManualOpen && profileService !== null
        && profileService.needsOnboarding === true && !expanded

    // Top matches for the current query, or an empty list when appSearchBackend is unavailable.
    // appSearchBackend is injected as a QML context property from C++.
    // qmllint disable unqualified
    readonly property var results: {
        var query = field.text.trim()
        if (query.length === 0 || calcActive || currencyActive || weatherActive || marketActive || petSettingsActive)
            return []
        if (typeof appSearchBackend === "undefined" || appSearchBackend === null || typeof appSearchBackend.search !== "function")
            return []
        var found = appSearchBackend.search(query)
        if (!found)
            return []
        var items = []
        for (let i = 0; i < found.length && i < maxResultCount; ++i)
            items.push(found[i])
        return items
    }
    // qmllint enable unqualified
    readonly property bool hasResults: results.length > 0
    readonly property int resultsPanelHeight: Math.min(370,
        collapsedPanelHeight + resultsTopPadding + resultRowHeight * results.length)
    readonly property int targetPanelHeight: petSettingsManualOpen
        ? petSettingsPanelHeight
        : (calcActive
            ? calculatorPanelHeight
            : (currencyActive
                ? currencyPanelHeight
                : (weatherActive
                    ? weatherPanelHeight
                    : (marketActive
                        ? marketPanelHeight
                        : (petSettingsActive
                            ? petSettingsPanelHeight
                            : (hasResults
                                ? resultsPanelHeight
                                : (expanded
                                    ? expandedPanelHeight
                                    : (welcomeActive ? welcomePanelHeight : collapsedPanelHeight))))))))

    onResultsChanged: {
        selectedIndex = 0
        if (resultsList)
            resultsList.positionViewAtBeginning()
    }

    width: Screen.width > 0 ? Math.min(maxBarWidth, Screen.width) : maxBarWidth
    height: windowHeight
    x: Screen.width > 0 ? Math.round((Screen.width - width) / 2) : 0
    y: Screen.height > 0
       ? Math.round(Math.max(outerMargin, Math.min(Screen.height - windowHeight - outerMargin, Screen.height * 0.18)))
       : outerMargin

    onActiveChanged: {
        if (active) {
            if (visible && !closing) {
                if (welcomeActive)
                    welcomePane.focusNameField()
                else
                    field.forceActiveFocus()
            }
        } else if (visible && !closing) {
            closeBar()
        }
    }

    onClosing: close => {
        close.accepted = false
        closeBar()
    }

    function showBar() {
        closeAnim.stop()
        openAnim.stop()
        closing = false

        if (field.text.length > 0)
            field.text = ""

        if (!visible) {
            bar.opacity = 0
            bar.scale = 0.965
            barOffset.y = -12
            show()
        }

        requestActivate()
        if (welcomeActive) {
            welcomePane.focusNameField()
            Qt.callLater(welcomePane.focusNameField)
        } else {
            field.forceActiveFocus()
        }
        openAnim.restart()
    }

    function syncCurrencyQuery() {
        // qmllint disable unqualified
        if (typeof currencyBackend !== "undefined" && currencyBackend !== null
                && typeof currencyBackend.setQuery === "function")
            currencyBackend.setQuery(header.field.text)
        if (typeof weatherBackend !== "undefined" && weatherBackend !== null
                && typeof weatherBackend.setQuery === "function")
            weatherBackend.setQuery(header.field.text)
        if (typeof marketBackend !== "undefined" && marketBackend !== null
                && typeof marketBackend.setQuery === "function")
            marketBackend.setQuery(header.field.text)
        // qmllint enable unqualified
    }

    function closeBar() {
        openAnim.stop()
        if (!visible) {
            closeAnim.stop()
            closing = false
            resetBar()
            return
        }
        if (closing)
            return
        closing = true
        closeAnim.restart()
    }

    function resetBar() {
        field.text = ""
        welcomePane.resetInput()
        petSettingsManualOpen = false
        selectedIndex = 0
        bar.opacity = 0
        bar.scale = 0.965
        barOffset.y = -12
        closing = false
    }

    function moveSelection(delta) {
        if (!hasResults)
            return
        var count = results.length
        selectedIndex = (selectedIndex + delta + count) % count
        resultsList.positionViewAtIndex(selectedIndex, ListView.Contain)
    }

    function closePetSettings() {
        if (!petSettingsActive)
            return false
        petSettingsManualOpen = false
        if (petCommandActive)
            field.text = ""
        if (visible && !closing)
            field.forceActiveFocus()
        return true
    }

    function applyPetCommand() {
        if (!petCommandActive || profileService === null)
            return false
        var action = petCommand.action ? String(petCommand.action) : ""
        if (action === "select" && petCommand.petKind) {
            profileService.setPetKind(String(petCommand.petKind))
            if (!profileService.petEnabled)
                profileService.setPetEnabled(true)
            field.text = ""
            petSettingsManualOpen = false
            petCompanion.reactHappy()
            return true
        }
        if (action === "enable") {
            profileService.setPetEnabled(true)
            field.text = ""
            petSettingsManualOpen = false
            petCompanion.reactHappy()
            return true
        }
        if (action === "disable") {
            profileService.setPetEnabled(false)
            field.text = ""
            petSettingsManualOpen = false
            return true
        }
        return false
    }

    function activateSelection() {
        if (petSettingsActive) {
            applyPetCommand()
            return
        }
        if (calcActive) {
            actions.activate()
            if (win.calcError.length === 0 && win.calcResult.length > 0)
                petCompanion.reactHappy()
            return
        }
        if (currencyActive) {
            if (currencyPane.copyResult())
                petCompanion.reactHappy()
            return
        }
        if (weatherActive) {
            if (weatherPane.copySummary())
                petCompanion.reactHappy()
            return
        }
        if (marketActive) {
            if (marketPane.copyResult())
                petCompanion.reactHappy()
            return
        }
        if (!calcActive && !currencyActive && !weatherActive && !marketActive && !hasResults) {
            openWebSearch(field.text)
            return
        }
        var item = results[selectedIndex]
        if (item)
            launchResult(item)
    }

    function openWebSearch(query) {
        if (typeof webSearchService === "undefined" || webSearchService === null
                || typeof webSearchService.openSearch !== "function")
            return
        if (webSearchService.openSearch(query))
            closeBar()
    }

    function launchResult(item) {
        if (!item)
            return
        // qmllint disable unqualified
        if (typeof appSearchBackend === "undefined" || appSearchBackend === null || typeof appSearchBackend.launch !== "function")
            return
        if (appSearchBackend.launch(item.id))
            closeBar()
        // qmllint enable unqualified
    }

    Connections {
        target: win.field
        function onTextChanged() {
            if (win.field.text.length > 0 && win.petSettingsManualOpen)
                win.petSettingsManualOpen = false
            if (win.field.text.length > 0)
                petCompanion.reactTyping()
            win.syncCurrencyQuery()
        }
    }

    Component.onCompleted: win.syncCurrencyQuery()

    function handleDismiss() {
        if (petSettingsActive && closePetSettings())
            return
        if (currencyActive && currencyPane.closePicker())
            return
        if (weatherActive && weatherPane.closeOverlay())
            return
        closeBar()
    }

    Shortcut {
        sequence: "Escape"
        enabled: win.visible
        onActivated: win.handleDismiss()
    }

    ParallelAnimation {
        id: openAnim
        NumberAnimation {
            target: bar
            property: "opacity"
            from: 0
            to: 1
            duration: 155
            easing.type: Easing.OutQuart
        }
        NumberAnimation {
            target: bar
            property: "scale"
            from: 0.965
            to: 1.0
            duration: 155
            easing.type: Easing.OutQuart
        }
        NumberAnimation {
            target: barOffset
            property: "y"
            from: -12
            to: 0
            duration: 155
            easing.type: Easing.OutQuart
        }
    }

    ParallelAnimation {
        id: closeAnim
        NumberAnimation {
            target: bar
            property: "opacity"
            from: 1
            to: 0
            duration: 105
            easing.type: Easing.OutCubic
        }
        NumberAnimation {
            target: bar
            property: "scale"
            from: 1.0
            to: 0.975
            duration: 105
            easing.type: Easing.OutCubic
        }
        NumberAnimation {
            target: barOffset
            property: "y"
            from: 0
            to: -8
            duration: 105
            easing.type: Easing.OutCubic
        }
        onFinished: {
            if (!win.closing)
                return
            win.hide()
            win.resetBar()
        }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: win.closeBar()
    }

    Item {
        id: bar
        anchors.fill: parent
        opacity: 0
        scale: 0.965
        transformOrigin: Item.Top
        transform: Translate {
            id: barOffset
            y: -12
        }

        // Pure QtQuick layered soft drop shadow (Qt 6.4+ compatible, GPU batched).
        Item {
            anchors.fill: panel

            Rectangle {
                anchors.fill: parent
                anchors.leftMargin: -12
                anchors.rightMargin: -12
                anchors.topMargin: -6
                anchors.bottomMargin: -18
                radius: panel.radius + 12
                color: "#16000000"
            }

            Rectangle {
                anchors.fill: parent
                anchors.leftMargin: -7
                anchors.rightMargin: -7
                anchors.topMargin: -3
                anchors.bottomMargin: -11
                radius: panel.radius + 7
                color: "#22000000"
            }

            Rectangle {
                anchors.fill: parent
                anchors.leftMargin: -3
                anchors.rightMargin: -3
                anchors.topMargin: -1
                anchors.bottomMargin: -5
                radius: panel.radius + 3
                color: "#2e000000"
            }
        }

        PetCompanion {
            id: petCompanion
            anchors.left: panel.left
            anchors.right: panel.right
            y: panel.y - height + 4
            z: 5
            petKind: win.petKind
            activeHost: win.visible && !win.closing && win.petEnabled
            typingActive: win.expanded
            effectsEnabled: win.effectsEnabled
            visible: opacity > 0.005
            opacity: win.petEnabled ? 1 : 0
            scale: win.petEnabled ? 1 : 0.85
            transformOrigin: Item.Bottom
            Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
            Behavior on scale { NumberAnimation { duration: 165; easing.type: Easing.OutBack } }
            onSettingsRequested: {
                win.petSettingsManualOpen = !win.petSettingsManualOpen
                if (!win.petSettingsManualOpen && win.visible && !win.closing)
                    header.field.forceActiveFocus()
            }
        }

        Rectangle {
            id: panel
            objectName: "panel"
            anchors.top: parent.top
            anchors.topMargin: win.topMargin
            anchors.left: parent.left
            anchors.leftMargin: win.outerMargin
            anchors.right: parent.right
            anchors.rightMargin: win.outerMargin
            height: win.targetPanelHeight
            radius: 22
            clip: true
            border.width: 1
            border.color: "#29ffffff"
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#eb1b1e27" }
                GradientStop { position: 1.0; color: "#e5161820" }
            }

            Behavior on height {
                enabled: win.visible
                NumberAnimation { duration: 175; easing.type: Easing.OutQuart }
            }

            MouseArea {
                anchors.fill: parent
                z: 0
            }

            SearchHeader {
                id: header
                width: parent.width
                height: 72
                z: 1
                placeholderText: win.profileService && win.profileService.placeholderText
                    ? String(win.profileService.placeholderText)
                    : qsTr("Nasıl yardımcı olabilirim?")
                locked: currencyPane.pickerOpen || weatherPane.overlayOpen || win.welcomeActive
                onDismissed: win.handleDismiss()
                onSubmitted: win.activateSelection()
                onMoveRequested: function(delta) { win.moveSelection(delta) }
            }

            WelcomePane {
                id: welcomePane
                objectName: "welcomePane"
                y: 72
                width: parent.width
                height: win.welcomePanelHeight - 72
                z: 2
                service: win.profileService
                enabled: win.welcomeActive
                visible: opacity > 0.005
                opacity: win.welcomeActive ? 1 : 0
                scale: win.welcomeActive ? 1 : 0.985
                transformOrigin: Item.Top
                transform: Translate {
                    y: win.welcomeActive ? 0 : 10
                    Behavior on y {
                        NumberAnimation { duration: 165; easing.type: Easing.OutCubic }
                    }
                }
                Behavior on opacity {
                    NumberAnimation { duration: 155; easing.type: Easing.OutCubic }
                }
                Behavior on scale {
                    NumberAnimation { duration: 165; easing.type: Easing.OutCubic }
                }
                onCompleted: {
                    petCompanion.reactHappy()
                    if (win.visible && !win.closing)
                        header.field.forceActiveFocus()
                }
            }

            PetSettingsPane {
                id: petSettingsPane
                objectName: "petSettingsPane"
                y: 72
                width: parent.width
                height: win.petSettingsPanelHeight - 72
                z: 3
                service: win.profileService
                enabled: win.petSettingsActive
                visible: opacity > 0.005
                opacity: win.petSettingsActive ? 1 : 0
                scale: win.petSettingsActive ? 1 : 0.985
                transformOrigin: Item.Top
                transform: Translate {
                    y: win.petSettingsActive ? 0 : 10
                    Behavior on y {
                        NumberAnimation { duration: 165; easing.type: Easing.OutCubic }
                    }
                }
                Behavior on opacity {
                    NumberAnimation { duration: 155; easing.type: Easing.OutCubic }
                }
                Behavior on scale {
                    NumberAnimation { duration: 165; easing.type: Easing.OutCubic }
                }
                onClosed: win.closePetSettings()
            }

            ActionPane {
                id: actions
                y: 72
                width: parent.width
                height: win.calcActive ? win.calculatorPanelHeight - 72 : 74
                z: 1
                readonly property bool activeView: win.expanded && !win.hasResults && !win.currencyActive
                    && !win.weatherActive && !win.marketActive && !win.petSettingsActive && !win.welcomeActive
                query: header.field.text
                knownSite: win.knownSite
                calculatorActive: win.calcActive
                calculatorResult: win.calcResult
                calculatorError: win.calcError
                enabled: activeView
                visible: opacity > 0.005
                opacity: activeView ? 1 : 0
                transform: Translate {
                    y: actions.activeView ? 0 : 8
                    Behavior on y {
                        NumberAnimation { duration: 155; easing.type: Easing.OutCubic }
                    }
                }
                Behavior on opacity {
                    NumberAnimation { duration: 145; easing.type: Easing.OutCubic }
                }
                onCopyRequested: {
                    header.field.selectAll()
                    header.field.copy()
                    header.field.deselect()
                    header.field.cursorPosition = header.field.length
                    header.field.forceActiveFocus()
                }
                onWebSearchRequested: win.openWebSearch(header.field.text)
            }

            CurrencyPane {
                id: currencyPane
                objectName: "currencyPane"
                y: 72
                width: parent.width
                height: win.currencyPanelHeight - 72
                z: 2
                service: win.currencyService
                enabled: win.currencyActive
                visible: opacity > 0.005
                opacity: win.currencyActive ? 1 : 0
                scale: win.currencyActive ? 1 : 0.985
                transformOrigin: Item.Top
                transform: Translate {
                    y: win.currencyActive ? 0 : 10
                    Behavior on y {
                        NumberAnimation { duration: 165; easing.type: Easing.OutCubic }
                    }
                }
                Behavior on opacity {
                    NumberAnimation { duration: 155; easing.type: Easing.OutCubic }
                }
                Behavior on scale {
                    NumberAnimation { duration: 165; easing.type: Easing.OutCubic }
                }
                onPickerClosed: header.field.forceActiveFocus()
            }

            MarketPane {
                id: marketPane
                objectName: "marketPane"
                y: 72
                width: parent.width
                height: win.marketPanelHeight - 72
                z: 2
                service: win.marketService
                enabled: win.marketActive
                visible: opacity > 0.005
                opacity: win.marketActive ? 1 : 0
                scale: win.marketActive ? 1 : 0.985
                transformOrigin: Item.Top
                transform: Translate {
                    y: win.marketActive ? 0 : 10
                    Behavior on y {
                        NumberAnimation { duration: 165; easing.type: Easing.OutCubic }
                    }
                }
                Behavior on opacity {
                    NumberAnimation { duration: 155; easing.type: Easing.OutCubic }
                }
                Behavior on scale {
                    NumberAnimation { duration: 165; easing.type: Easing.OutCubic }
                }
            }

            WeatherPane {
                id: weatherPane
                objectName: "weatherPane"
                y: 72
                width: parent.width
                height: win.weatherPanelHeight - 72
                z: 2
                service: win.weatherService
                enabled: win.weatherActive
                visible: opacity > 0.005
                opacity: win.weatherActive ? 1 : 0
                scale: win.weatherActive ? 1 : 0.985
                transformOrigin: Item.Top
                transform: Translate {
                    y: win.weatherActive ? 0 : 10
                    Behavior on y {
                        NumberAnimation { duration: 165; easing.type: Easing.OutCubic }
                    }
                }
                Behavior on opacity {
                    NumberAnimation { duration: 155; easing.type: Easing.OutCubic }
                }
                Behavior on scale {
                    NumberAnimation { duration: 165; easing.type: Easing.OutCubic }
                }
                onOverlayOpenChanged: {
                    if (!overlayOpen && win.visible && !win.closing)
                        header.field.forceActiveFocus()
                }
            }

            Item {
                id: resultsPane
                objectName: "resultsPane"
                y: 72
                width: parent.width
                height: Math.max(0, parent.height - 72)
                z: 1
                enabled: win.hasResults
                visible: opacity > 0.005
                opacity: win.hasResults ? 1 : 0
                transform: Translate {
                    y: win.hasResults ? 0 : 8
                    Behavior on y {
                        NumberAnimation { duration: 155; easing.type: Easing.OutCubic }
                    }
                }
                Behavior on opacity {
                    NumberAnimation { duration: 145; easing.type: Easing.OutCubic }
                }
                Accessible.role: Accessible.List
                Accessible.name: qsTr("Uygulama sonuçları")

                Rectangle {
                    id: resultsDivider
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: 1
                    color: "#1fffffff"
                }

                ListView {
                    id: resultsList
                    objectName: "resultsList"
                    anchors.fill: parent
                    anchors.topMargin: 5
                    anchors.bottomMargin: 5
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    clip: true
                    spacing: win.resultSpacing
                    interactive: false
                    model: win.results

                    Rectangle {
                        id: selectionHighlight
                        objectName: "selectionHighlight"
                        z: 0
                        x: 0
                        y: win.selectedIndex * win.resultRowHeight
                        width: resultsList.width
                        height: win.resultItemHeight
                        radius: 12
                        color: "#2b9fb4ff"
                        border.width: 1
                        border.color: "#2eaab8ff"
                        visible: win.hasResults
                        Behavior on y {
                            NumberAnimation { duration: 115; easing.type: Easing.OutQuart }
                        }
                    }

                    delegate: Item {
                        id: resultRow
                        z: 1
                        required property int index
                        required property var modelData
                        width: ListView.view.width
                        height: win.resultItemHeight
                        readonly property int rowIndex: index
                        readonly property bool selected: rowIndex === win.selectedIndex
                        readonly property var entry: modelData

                        Item {
                            id: resultIconSlot
                            anchors.left: parent.left
                            anchors.leftMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            width: 30
                            height: 30
                            readonly property string iconSource: resultRow.entry && resultRow.entry.icon ? String(resultRow.entry.icon) : ""
                            property bool iconFailed: false
                            onIconSourceChanged: iconFailed = false

                            Image {
                                id: appIcon
                                anchors.fill: parent
                                source: resultIconSlot.iconSource
                                sourceSize: Qt.size(64, 64)
                                smooth: true
                                mipmap: true
                                fillMode: Image.PreserveAspectFit
                                visible: resultIconSlot.iconSource.length > 0 && !resultIconSlot.iconFailed && status === Image.Ready
                                onStatusChanged: {
                                    if (status === Image.Error)
                                        resultIconSlot.iconFailed = true
                                }
                            }

                            Rectangle {
                                id: resultIcon
                                anchors.centerIn: parent
                                width: 26
                                height: 26
                                radius: 7
                                color: resultRow.selected ? "#3aadbbff" : "#1cffffff"
                                border.width: 1
                                border.color: resultRow.selected ? "#66adbbff" : "#24ffffff"
                                visible: !appIcon.visible

                                Text {
                                    anchors.centerIn: parent
                                    text: (resultRow.entry && resultRow.entry.name ? resultRow.entry.name : "?").charAt(0).toUpperCase()
                                    color: resultRow.selected ? "#ffffff" : "#d7def0"
                                    font.family: "Adwaita Sans"
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    textFormat: Text.PlainText
                                }
                            }
                        }

                        Column {
                            anchors.left: resultIconSlot.right
                            anchors.leftMargin: 9
                            anchors.right: resultKeycap.left
                            anchors.rightMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 1

                            Text {
                                width: parent.width
                                text: resultRow.entry && resultRow.entry.name ? resultRow.entry.name : ""
                                color: "#f5f7fb"
                                font.family: "Adwaita Sans"
                                font.pixelSize: 15
                                font.weight: Font.Medium
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                            }

                            Text {
                                width: parent.width
                                visible: text.length > 0
                                text: resultRow.entry && resultRow.entry.detail ? resultRow.entry.detail : ""
                                color: resultRow.selected ? "#d5dff7" : "#a5b0c7"
                                font.family: "Adwaita Sans"
                                font.pixelSize: 12
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                            }
                        }

                        Rectangle {
                            id: resultKeycap
                            anchors.right: parent.right
                            anchors.rightMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            visible: resultRow.selected
                            width: 28
                            height: 22
                            radius: 6
                            color: "#1cffffff"
                            border.width: 1
                            border.color: "#33ffffff"

                            Text {
                                anchors.centerIn: parent
                                text: "↵"
                                color: "#dce5ff"
                                font.family: "Adwaita Sans"
                                font.pixelSize: 12
                                font.weight: Font.Medium
                                textFormat: Text.PlainText
                            }
                        }

                        MouseArea {
                            id: windowMatch
                            anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                win.selectedIndex = resultRow.rowIndex
                                win.launchResult(resultRow.entry)
                            }
                            onPositionChanged: {
                                if (win.hasResults && containsMouse)
                                    win.selectedIndex = resultRow.rowIndex
                            }
                        }

                        Accessible.role: Accessible.Button
                        Accessible.name: resultRow.entry && resultRow.entry.name ? resultRow.entry.name : qsTr("Uygulama")
                        Accessible.description: resultRow.entry && resultRow.entry.detail ? resultRow.entry.detail : qsTr("Uygulamayı aç")
                        Accessible.onPressAction: win.launchResult(resultRow.entry)
                    }
                }
            }
        }
    }
}
