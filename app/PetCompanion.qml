pragma ComponentBehavior: Bound

import QtQuick

Item {
    id: root
    objectName: "petCompanion"

    readonly property int petWidth: 44
    readonly property int petHeight: 36

    property string petKind: "cat"
    property bool activeHost: false
    property bool typingActive: false
    property bool effectsEnabled: true
    property real trackMargin: 28

    property string mood: "idle"
    property real petX: trackMargin
    property real targetX: trackMargin
    property int facing: 1
    property bool blinking: false

    property real jumpY: 0
    property real hopY: 0
    property real breathScale: 1
    property real tailAngle: 0

    signal settingsRequested()

    implicitWidth: 674
    implicitHeight: 40
    height: 40

    function clampPetX(value) {
        var minimum = root.trackMargin
        var maximum = Math.max(minimum, root.width - root.trackMargin - root.petWidth)
        return Math.min(Math.max(minimum, value), maximum)
    }

    function resetSleepTimer() {
        sleepTimer.stop()
        if (root.activeHost && !root.typingActive
                && root.mood !== "sleep" && root.mood !== "happy")
            sleepTimer.start()
    }

    function stopAllTimers() {
        sleepTimer.stop()
        blinkEndTimer.stop()
        happyTimer.stop()
        // wanderTimer and blinkTimer are bound to activeHost and stop on their own.
    }

    function enterSleep() {
        if (!root.activeHost)
            return
        walkAnimation.stop()
        jumpAnimation.stop()
        root.jumpY = 0
        root.hopY = 0
        root.blinking = false
        blinkEndTimer.stop()
        sleepTimer.stop()
        root.mood = "sleep"
    }

    function startWalking() {
        if (!root.activeHost || root.typingActive
                || root.mood === "sleep" || root.mood === "happy"
                || root.mood === "alert")
            return

        var minimum = root.trackMargin
        var maximum = Math.max(minimum, root.width - root.trackMargin - root.petWidth)
        if (maximum - minimum < 12)
            return

        var candidate = minimum + Math.random() * (maximum - minimum)
        if (Math.abs(candidate - root.petX) < 40) {
            const middle = (minimum + maximum) / 2
            if (root.petX <= middle)
                candidate = minimum + (maximum - minimum) * (0.55 + Math.random() * 0.45)
            else
                candidate = minimum + (maximum - minimum) * Math.random() * 0.45
        }

        root.targetX = Math.round(root.clampPetX(candidate))
        root.facing = root.targetX >= root.petX ? 1 : -1
        root.mood = "walking"

        walkAnimation.stop()
        walkAnimation.from = root.petX
        walkAnimation.to = root.targetX
        walkAnimation.duration = Math.max(
            520,
            Math.min(5200, Math.abs(root.targetX - root.petX) / 62 * 1000))
        walkAnimation.restart()
    }

    function reactHappy() {
        if (!root.activeHost)
            return

        sleepTimer.stop()
        walkAnimation.stop()
        root.hopY = 0
        root.jumpY = 0
        blinkEndTimer.stop()
        root.blinking = false
        root.mood = "happy"
        happyTimer.restart()
        jumpAnimation.restart()
        sparkleBurst.burst(root.petX + root.petWidth / 2, 21)
    }

    function reactTyping() {
        if (!root.activeHost)
            return

        if (root.mood !== "happy") {
            if (root.mood === "walking")
                walkAnimation.stop()
            root.mood = "alert"
        }
        root.blinking = false
        blinkEndTimer.stop()
        root.resetSleepTimer()
    }

    function handleHostActive(active) {
        if (active) {
            if (root.mood === "walking" || root.mood === "happy")
                root.mood = "idle"
            if (root.typingActive && root.mood !== "happy")
                root.mood = "alert"
            root.resetSleepTimer()
        } else {
            root.stopAllTimers()
            walkAnimation.stop()
            jumpAnimation.stop()
            root.jumpY = 0
            root.hopY = 0
            root.blinking = false
            root.tailAngle = 0
            root.breathScale = 1
            sparkleBurst.cancel()
            if (root.mood !== "idle")
                root.mood = "idle"
        }
    }

    onActiveHostChanged: root.handleHostActive(activeHost)

    onTypingActiveChanged: {
        if (!root.activeHost)
            return
        if (root.typingActive) {
            sleepTimer.stop()
            if (root.mood === "sleep" || root.mood === "idle" || root.mood === "walking") {
                if (root.mood === "walking")
                    walkAnimation.stop()
                root.mood = "alert"
            }
            root.blinking = false
            blinkEndTimer.stop()
        } else {
            if (root.mood === "alert")
                root.mood = "idle"
            root.resetSleepTimer()
        }
    }

    onMoodChanged: {
        if (mood !== "walking" && walkAnimation.running)
            walkAnimation.stop()
        if (mood === "sleep" || mood === "happy") {
            blinkEndTimer.stop()
            blinking = false
        }
    }

    onWidthChanged: petX = clampPetX(petX)
    onTrackMarginChanged: petX = clampPetX(petX)
    onPetKindChanged: petX = clampPetX(petX)

    Component.onCompleted: {
        petX = clampPetX(petX)
        if (activeHost)
            handleHostActive(true)
    }

    // Sleep countdown: 12 seconds without interaction or typing.
    Timer {
        id: sleepTimer
        interval: 12000
        repeat: false
        onTriggered: root.enterSleep()
    }

    Timer {
        id: happyTimer
        interval: 650
        repeat: false
        onTriggered: {
            if (!root.activeHost)
                return
            root.mood = root.typingActive ? "alert" : "idle"
            root.resetSleepTimer()
        }
    }

    Timer {
        id: blinkTimer
        interval: 3600
        repeat: true
        running: root.activeHost && root.mood !== "sleep" && root.mood !== "happy"
        onTriggered: {
            interval = 2800 + Math.random() * 3400
            if (!root.activeHost || root.mood === "sleep" || root.mood === "happy")
                return
            root.blinking = true
            blinkEndTimer.restart()
        }
    }

    Timer {
        id: blinkEndTimer
        interval: 120
        repeat: false
        onTriggered: root.blinking = false
    }

    Timer {
        id: wanderTimer
        interval: 5200
        repeat: true
        running: root.activeHost && !root.typingActive && root.mood === "idle"
        onTriggered: {
            interval = 4200 + Math.random() * 5200
            if (root.activeHost && !root.typingActive && root.mood === "idle")
                root.startWalking()
        }
    }

    NumberAnimation {
        id: walkAnimation
        target: root
        property: "petX"
        duration: 1200
        easing.type: Easing.InOutQuad
        onFinished: {
            if (root.mood === "walking")
                root.mood = "idle"
        }
    }

    SequentialAnimation {
        id: jumpAnimation
        NumberAnimation {
            target: root
            property: "jumpY"
            from: 0
            to: -11
            duration: 280
            easing.type: Easing.OutCubic
        }
        NumberAnimation {
            target: root
            property: "jumpY"
            from: -11
            to: 0
            duration: 370
            easing.type: Easing.InCubic
        }
        onFinished: root.jumpY = 0
    }

    SequentialAnimation {
        id: hopAnimation
        loops: Animation.Infinite
        running: root.activeHost && root.petKind === "frog" && root.mood === "walking"
        NumberAnimation {
            target: root
            property: "hopY"
            from: 0
            to: -4
            duration: 150
            easing.type: Easing.OutQuad
        }
        NumberAnimation {
            target: root
            property: "hopY"
            from: -4
            to: 0
            duration: 150
            easing.type: Easing.InQuad
        }
        onRunningChanged: {
            if (!running)
                root.hopY = 0
        }
    }

    SequentialAnimation {
        id: breatheAnimation
        loops: Animation.Infinite
        running: root.activeHost && (root.mood === "idle" || root.mood === "alert"
            || root.mood === "walking" || root.mood === "sleep")
        NumberAnimation {
            target: root
            property: "breathScale"
            from: 1
            to: 1.026
            duration: 1900
            easing.type: Easing.InOutSine
        }
        NumberAnimation {
            target: root
            property: "breathScale"
            from: 1.026
            to: 1
            duration: 1900
            easing.type: Easing.InOutSine
        }
        onRunningChanged: {
            if (!running)
                root.breathScale = 1
        }
    }

    SequentialAnimation {
        id: idleTailAnimation
        loops: Animation.Infinite
        running: root.activeHost && (root.mood === "idle" || root.mood === "alert"
            || root.mood === "walking")
            && (root.petKind === "cat" || root.petKind === "fox")
        NumberAnimation {
            target: root
            property: "tailAngle"
            from: 0
            to: 1.8
            duration: 1300
            easing.type: Easing.InOutSine
        }
        NumberAnimation {
            target: root
            property: "tailAngle"
            from: 1.8
            to: -1.8
            duration: 2000
            easing.type: Easing.InOutSine
        }
        NumberAnimation {
            target: root
            property: "tailAngle"
            from: -1.8
            to: 0
            duration: 1300
            easing.type: Easing.InOutSine
        }
        onRunningChanged: {
            if (!running)
                root.tailAngle = 0
        }
    }

    SequentialAnimation {
        id: happyTailAnimation
        loops: Animation.Infinite
        running: root.activeHost && root.mood === "happy" && root.petKind === "fox"
        NumberAnimation {
            target: root
            property: "tailAngle"
            from: 0
            to: 5
            duration: 90
            easing.type: Easing.InOutSine
        }
        NumberAnimation {
            target: root
            property: "tailAngle"
            from: 5
            to: -5
            duration: 180
            easing.type: Easing.InOutSine
        }
        NumberAnimation {
            target: root
            property: "tailAngle"
            from: -5
            to: 0
            duration: 90
            easing.type: Easing.InOutSine
        }
        onRunningChanged: {
            if (!running)
                root.tailAngle = 0
        }
    }

    Item {
        id: petHolder
        x: root.petX
        y: root.height - root.petHeight
        width: root.petWidth
        height: root.petHeight
        z: 2
        scale: petMouse.containsMouse ? 1.05 : 1
        Behavior on scale { NumberAnimation { duration: 100; easing.type: Easing.OutCubic } }

        transform: [
            Translate { y: root.jumpY + root.hopY },
            Scale {
                xScale: root.facing
                origin.x: root.petWidth / 2
                origin.y: root.petHeight
            },
            Scale {
                xScale: root.breathScale
                yScale: 1 + (root.breathScale - 1) * 0.45
                origin.x: root.petWidth / 2
                origin.y: root.petHeight
            },
            Rotation {
                origin.x: root.petWidth / 2
                origin.y: root.petHeight
                angle: root.tailAngle
            }
        ]

        Canvas {
            id: petCanvas
            width: root.petWidth
            height: root.petHeight
            renderStrategy: Canvas.Cooperative
            antialiasing: true

            property string paintedKind: root.petKind
            property string paintedMood: root.mood
            property bool paintedBlink: root.blinking

            onPaintedKindChanged: requestPaint()
            onPaintedMoodChanged: requestPaint()
            onPaintedBlinkChanged: requestPaint()

            onPaint: {
                var ctx = getContext("2d")
                ctx.reset()
                ctx.lineCap = "round"
                ctx.lineJoin = "round"

                var kind = paintedKind
                var moodNow = paintedMood
                var eyeMode = moodNow === "happy" ? "happy"
                    : (moodNow === "sleep" ? "closed"
                        : (paintedBlink ? "closed" : "open"))

                function oval(cx, cy, rx, ry, color) {
                    ctx.save()
                    ctx.translate(cx, cy)
                    ctx.scale(rx, ry)
                    ctx.beginPath()
                    ctx.arc(0, 0, 1, 0, Math.PI * 2)
                    ctx.fillStyle = color
                    ctx.fill()
                    ctx.restore()
                }

                function drawEye(cx, cy, mode, dark, big) {
                    if (mode === "happy") {
                        ctx.strokeStyle = dark
                        ctx.lineWidth = 1.5
                        ctx.beginPath()
                        ctx.moveTo(cx - 2.0, cy + 0.9)
                        ctx.quadraticCurveTo(cx, cy - 1.8, cx + 2.0, cy + 0.9)
                        ctx.stroke()
                    } else if (mode === "closed") {
                        ctx.strokeStyle = dark
                        ctx.lineWidth = 1.4
                        ctx.beginPath()
                        ctx.moveTo(cx - 1.9, cy)
                        ctx.quadraticCurveTo(cx, cy + 1.5, cx + 1.9, cy)
                        ctx.stroke()
                    } else {
                        oval(cx, cy, big ? 1.65 : 1.45, big ? 1.85 : 1.65, dark)
                        oval(cx - 0.45, cy - 0.55, 0.5, 0.5, "#fff8f0")
                    }
                }

                function paintCat() {
                    var sleeping = moodNow === "sleep"
                    var alert = moodNow === "alert"
                    var earLift = alert ? -1.5 : 0

                    if (sleeping) {
                        oval(22, 25.5, 13.2, 8.6, "#f2be96")
                        oval(25, 28.5, 5.6, 4.0, "#fbe3cf")

                        ctx.strokeStyle = "#f2be96"
                        ctx.lineWidth = 4.0
                        ctx.beginPath()
                        ctx.moveTo(34, 26)
                        ctx.bezierCurveTo(37.5, 33.5, 16, 36.5, 10.2, 28)
                        ctx.stroke()
                        ctx.strokeStyle = "#d6895c"
                        ctx.lineWidth = 2.0
                        ctx.beginPath()
                        ctx.moveTo(12.6, 30.6)
                        ctx.quadraticCurveTo(10.8, 29.4, 10.2, 27.8)
                        ctx.stroke()

                        // Drooped sleepy ears.
                        ctx.fillStyle = "#f2be96"
                        ctx.beginPath()
                        ctx.moveTo(13.4, 20.0)
                        ctx.lineTo(12.0, 14.8)
                        ctx.lineTo(17.8, 16.2)
                        ctx.closePath()
                        ctx.fill()
                        ctx.beginPath()
                        ctx.moveTo(28.6, 20.0)
                        ctx.lineTo(30.0, 14.8)
                        ctx.lineTo(24.2, 16.2)
                        ctx.closePath()
                        ctx.fill()
                        ctx.fillStyle = "#f3a2ab"
                        ctx.beginPath()
                        ctx.moveTo(14.3, 19.0)
                        ctx.lineTo(13.4, 16.3)
                        ctx.lineTo(16.4, 17.0)
                        ctx.closePath()
                        ctx.fill()
                        ctx.beginPath()
                        ctx.moveTo(27.7, 19.0)
                        ctx.lineTo(28.6, 16.3)
                        ctx.lineTo(25.6, 17.0)
                        ctx.closePath()
                        ctx.fill()

                        oval(21, 21.5, 8.6, 7.2, "#f2be96")
                        ctx.strokeStyle = "#d6895c"
                        ctx.lineWidth = 1.2
                        ctx.beginPath()
                        ctx.moveTo(21, 15.2)
                        ctx.lineTo(21, 17.0)
                        ctx.moveTo(18.8, 15.5)
                        ctx.lineTo(19.5, 17.1)
                        ctx.moveTo(23.2, 15.5)
                        ctx.lineTo(22.5, 17.1)
                        ctx.stroke()
                        oval(14.8, 24.2, 2.2, 1.4, "#f3a2ab")
                        oval(27.2, 24.2, 2.2, 1.4, "#f3a2ab")
                        drawEye(17.2, 22.0, "closed", "#47322e", false)
                        drawEye(24.8, 22.0, "closed", "#47322e", false)
                        ctx.fillStyle = "#e98d99"
                        ctx.beginPath()
                        ctx.moveTo(20.0, 24.0)
                        ctx.lineTo(22.0, 24.0)
                        ctx.lineTo(21.0, 25.1)
                        ctx.closePath()
                        ctx.fill()
                        ctx.strokeStyle = "#8a5a4a"
                        ctx.lineWidth = 0.9
                        ctx.beginPath()
                        ctx.moveTo(21.0, 25.1)
                        ctx.quadraticCurveTo(20.2, 26.0, 19.2, 25.3)
                        ctx.moveTo(21.0, 25.1)
                        ctx.quadraticCurveTo(21.8, 26.0, 22.8, 25.3)
                        ctx.stroke()
                        return
                    }

                    // Curling tail behind the body.
                    ctx.strokeStyle = "#f2be96"
                    ctx.lineWidth = 4.2
                    ctx.beginPath()
                    ctx.moveTo(30, 29.5)
                    ctx.bezierCurveTo(38.5, 30.5, 41.5, 22.5, 36.5, 16.5)
                    ctx.stroke()
                    ctx.strokeStyle = "#d6895c"
                    ctx.lineWidth = 1.8
                    ctx.beginPath()
                    ctx.moveTo(36.6, 16.8)
                    ctx.lineTo(37.5, 18.5)
                    ctx.stroke()

                    // Cinnamon-trimmed ears.
                    ctx.fillStyle = "#f2be96"
                    ctx.beginPath()
                    ctx.moveTo(12.8, 13.5)
                    ctx.lineTo(11.2, 5.4 + earLift)
                    ctx.lineTo(19.0, 9.0)
                    ctx.closePath()
                    ctx.fill()
                    ctx.beginPath()
                    ctx.moveTo(31.2, 13.5)
                    ctx.lineTo(32.8, 5.4 + earLift)
                    ctx.lineTo(25.0, 9.0)
                    ctx.closePath()
                    ctx.fill()
                    ctx.fillStyle = "#f3a2ab"
                    ctx.beginPath()
                    ctx.moveTo(14.1, 11.6)
                    ctx.lineTo(13.0, 7.3 + earLift)
                    ctx.lineTo(17.1, 9.6)
                    ctx.closePath()
                    ctx.fill()
                    ctx.beginPath()
                    ctx.moveTo(29.9, 11.6)
                    ctx.lineTo(31.0, 7.3 + earLift)
                    ctx.lineTo(26.9, 9.6)
                    ctx.closePath()
                    ctx.fill()

                    // Rounded body, soft belly and paws.
                    oval(22, 27.2, 10.6, 8.2, "#f2be96")
                    oval(22, 28.6, 6.0, 5.4, "#fbe3cf")
                    oval(15.8, 33.2, 3.3, 2.2, "#f2be96")
                    oval(28.2, 33.2, 3.3, 2.2, "#f2be96")
                    ctx.strokeStyle = "#d6895c"
                    ctx.lineWidth = 0.75
                    ctx.beginPath()
                    ctx.moveTo(15.1, 33.9)
                    ctx.lineTo(15.2, 34.5)
                    ctx.moveTo(16.5, 33.9)
                    ctx.lineTo(16.5, 34.5)
                    ctx.moveTo(27.5, 33.9)
                    ctx.lineTo(27.5, 34.5)
                    ctx.moveTo(28.9, 33.9)
                    ctx.lineTo(29.0, 34.5)
                    ctx.stroke()

                    oval(22, 15.6, 9.3, 8.0, "#f2be96")

                    // Warm cinnamon forehead stripes.
                    ctx.strokeStyle = "#d6895c"
                    ctx.lineWidth = 1.25
                    ctx.beginPath()
                    ctx.moveTo(22, 8.1)
                    ctx.lineTo(22, 10.6)
                    ctx.moveTo(19.4, 8.7)
                    ctx.lineTo(20.2, 10.8)
                    ctx.moveTo(24.6, 8.7)
                    ctx.lineTo(23.8, 10.8)
                    ctx.stroke()

                    ctx.save()
                    ctx.globalAlpha = 0.78
                    oval(14.8, 19.0, 2.4, 1.5, "#f3a2ab")
                    oval(29.2, 19.0, 2.4, 1.5, "#f3a2ab")
                    ctx.restore()

                    oval(22, 19.6, 4.2, 3.0, "#fbe3cf")
                    ctx.fillStyle = "#e98d99"
                    ctx.beginPath()
                    ctx.moveTo(20.9, 18.3)
                    ctx.lineTo(23.1, 18.3)
                    ctx.lineTo(22.0, 19.6)
                    ctx.closePath()
                    ctx.fill()
                    ctx.strokeStyle = "#8a5a4a"
                    ctx.lineWidth = 1.0
                    ctx.beginPath()
                    ctx.moveTo(22.0, 19.6)
                    ctx.lineTo(22.0, 20.4)
                    ctx.moveTo(22.0, 20.4)
                    ctx.quadraticCurveTo(20.8, 21.6, 19.5, 20.6)
                    ctx.moveTo(22.0, 20.4)
                    ctx.quadraticCurveTo(23.2, 21.6, 24.5, 20.6)
                    ctx.stroke()

                    drawEye(18.1, 15.3, eyeMode, "#47322e", alert)
                    drawEye(25.9, 15.3, eyeMode, "#47322e", alert)

                    ctx.save()
                    ctx.globalAlpha = 0.55
                    ctx.strokeStyle = "#d6895c"
                    ctx.lineWidth = 0.7
                    ctx.beginPath()
                    ctx.moveTo(13.6, 19.8)
                    ctx.lineTo(11.2, 19.2)
                    ctx.moveTo(13.6, 20.7)
                    ctx.lineTo(11.3, 20.9)
                    ctx.moveTo(30.4, 19.8)
                    ctx.lineTo(32.8, 19.2)
                    ctx.moveTo(30.4, 20.7)
                    ctx.lineTo(32.7, 20.9)
                    ctx.stroke()
                    ctx.restore()
                }

                function paintFox() {
                    var sleeping = moodNow === "sleep"
                    var alert = moodNow === "alert"
                    var earLift = alert ? -1.7 : 0

                    if (sleeping) {
                        oval(22, 25.5, 13.0, 8.5, "#e67e45")

                        // Tail wrapped around the body with a cream tip.
                        ctx.strokeStyle = "#e67e45"
                        ctx.lineWidth = 6.0
                        ctx.beginPath()
                        ctx.moveTo(34, 26.5)
                        ctx.bezierCurveTo(36.5, 34, 15, 36.2, 10.2, 28)
                        ctx.stroke()
                        oval(9.8, 27.5, 3.2, 2.6, "#fdf0e2")

                        // Flattened ears with dark tips.
                        ctx.fillStyle = "#e67e45"
                        ctx.beginPath()
                        ctx.moveTo(13.2, 19.6)
                        ctx.lineTo(11.8, 13.8)
                        ctx.lineTo(18.0, 15.6)
                        ctx.closePath()
                        ctx.fill()
                        ctx.beginPath()
                        ctx.moveTo(28.8, 19.6)
                        ctx.lineTo(30.2, 13.8)
                        ctx.lineTo(24.0, 15.6)
                        ctx.closePath()
                        ctx.fill()
                        ctx.fillStyle = "#38292b"
                        ctx.beginPath()
                        ctx.moveTo(11.8, 13.8)
                        ctx.lineTo(12.8, 15.5)
                        ctx.lineTo(14.5, 14.8)
                        ctx.closePath()
                        ctx.fill()
                        ctx.beginPath()
                        ctx.moveTo(30.2, 13.8)
                        ctx.lineTo(29.2, 15.5)
                        ctx.lineTo(27.5, 14.8)
                        ctx.closePath()
                        ctx.fill()

                        oval(21, 21.5, 8.5, 7.0, "#e67e45")
                        oval(21, 25.0, 5.2, 3.2, "#fdf0e2")
                        ctx.save()
                        ctx.globalAlpha = 0.75
                        oval(15.4, 24.0, 2.2, 1.5, "#fdf0e2")
                        oval(26.6, 24.0, 2.2, 1.5, "#fdf0e2")
                        ctx.restore()
                        drawEye(17.1, 21.8, "closed", "#38292b", false)
                        drawEye(24.9, 21.8, "closed", "#38292b", false)
                        ctx.fillStyle = "#38292b"
                        ctx.beginPath()
                        ctx.moveTo(20.0, 23.9)
                        ctx.lineTo(22.0, 23.9)
                        ctx.lineTo(21.0, 25.0)
                        ctx.closePath()
                        ctx.fill()
                        return
                    }

                    // Bushy tail with cream tip.
                    ctx.fillStyle = "#e67e45"
                    ctx.beginPath()
                    ctx.moveTo(29.0, 30.0)
                    ctx.bezierCurveTo(37.0, 33.5, 43.0, 26.0, 40.5, 17.5)
                    ctx.bezierCurveTo(39.2, 13.5, 34.2, 14.5, 33.6, 19.5)
                    ctx.bezierCurveTo(33.2, 23.0, 31.5, 26.5, 28.0, 27.0)
                    ctx.closePath()
                    ctx.fill()
                    ctx.fillStyle = "#fdf0e2"
                    ctx.beginPath()
                    ctx.moveTo(40.4, 17.4)
                    ctx.bezierCurveTo(39.5, 15.1, 37.2, 14.4, 35.3, 15.4)
                    ctx.bezierCurveTo(37.2, 16.0, 38.4, 17.5, 38.6, 19.4)
                    ctx.bezierCurveTo(39.5, 19.2, 40.1, 18.4, 40.4, 17.4)
                    ctx.closePath()
                    ctx.fill()

                    // Tall ears with dark tips.
                    var apexY = 4.2 + earLift
                    ctx.fillStyle = "#e67e45"
                    ctx.beginPath()
                    ctx.moveTo(13.0, 14.0)
                    ctx.lineTo(10.6, apexY)
                    ctx.lineTo(19.4, 9.2)
                    ctx.closePath()
                    ctx.fill()
                    ctx.beginPath()
                    ctx.moveTo(31.0, 14.0)
                    ctx.lineTo(33.4, apexY)
                    ctx.lineTo(24.6, 9.2)
                    ctx.closePath()
                    ctx.fill()
                    ctx.fillStyle = "#38292b"
                    ctx.beginPath()
                    ctx.moveTo(10.6, apexY)
                    ctx.lineTo(11.45, apexY + (14.0 - apexY) * 0.36)
                    ctx.lineTo(13.5, apexY + (9.2 - apexY) * 0.34)
                    ctx.closePath()
                    ctx.fill()
                    ctx.beginPath()
                    ctx.moveTo(33.4, apexY)
                    ctx.lineTo(32.55, apexY + (14.0 - apexY) * 0.36)
                    ctx.lineTo(30.5, apexY + (9.2 - apexY) * 0.34)
                    ctx.closePath()
                    ctx.fill()
                    ctx.fillStyle = "#fdf0e2"
                    ctx.beginPath()
                    ctx.moveTo(14.5, 11.6)
                    ctx.lineTo(13.4, apexY + 3.7)
                    ctx.lineTo(17.0, 9.9)
                    ctx.closePath()
                    ctx.fill()
                    ctx.beginPath()
                    ctx.moveTo(29.5, 11.6)
                    ctx.lineTo(30.6, apexY + 3.7)
                    ctx.lineTo(27.0, 9.9)
                    ctx.closePath()
                    ctx.fill()

                    // Body, cream chest and dark paws.
                    oval(22, 26.8, 9.6, 8.6, "#e67e45")
                    oval(22, 25.6, 5.0, 6.4, "#fdf0e2")
                    oval(16.0, 33.2, 3.1, 2.0, "#38292b")
                    oval(28.0, 33.2, 3.1, 2.0, "#38292b")

                    ctx.fillStyle = "#e67e45"
                    ctx.beginPath()
                    ctx.moveTo(14.5, 17.5)
                    ctx.lineTo(10.2, 19.2)
                    ctx.lineTo(14.0, 21.5)
                    ctx.closePath()
                    ctx.fill()
                    ctx.beginPath()
                    ctx.moveTo(29.5, 17.5)
                    ctx.lineTo(33.8, 19.2)
                    ctx.lineTo(30.0, 21.5)
                    ctx.closePath()
                    ctx.fill()

                    oval(22, 15.5, 9.2, 7.8, "#e67e45")
                    oval(22, 20.0, 5.8, 3.9, "#fdf0e2")
                    oval(15.2, 19.6, 2.5, 1.9, "#fdf0e2")
                    oval(28.8, 19.6, 2.5, 1.9, "#fdf0e2")

                    ctx.fillStyle = "#38292b"
                    ctx.beginPath()
                    ctx.moveTo(21.0, 18.8)
                    ctx.lineTo(23.0, 18.8)
                    ctx.lineTo(22.0, 20.0)
                    ctx.closePath()
                    ctx.fill()
                    ctx.strokeStyle = "#7b5a4c"
                    ctx.lineWidth = 0.95
                    ctx.beginPath()
                    ctx.moveTo(22.0, 20.0)
                    ctx.lineTo(22.0, 20.7)
                    ctx.moveTo(22.0, 20.7)
                    ctx.quadraticCurveTo(20.9, 21.8, 19.7, 20.9)
                    ctx.moveTo(22.0, 20.7)
                    ctx.quadraticCurveTo(23.1, 21.8, 24.3, 20.9)
                    ctx.stroke()

                    drawEye(18.0, 14.9, eyeMode, "#38292b", alert)
                    drawEye(26.0, 14.9, eyeMode, "#38292b", alert)
                }

                function paintFrog() {
                    var sleeping = moodNow === "sleep"
                    var hopping = moodNow === "walking"

                    if (sleeping) {
                        oval(22, 27.5, 13.3, 7.8, "#7bc989")
                        oval(22, 29.2, 8.4, 5.0, "#dff5d8")
                        oval(22, 33.2, 3.6, 1.6, "#70bd7e")
                        oval(12.4, 29.8, 3.0, 2.2, "#70bd7e")
                        oval(31.6, 29.8, 3.0, 2.2, "#70bd7e")

                        oval(13.9, 12.8, 5.7, 5.5, "#7bc989")
                        oval(30.1, 12.8, 5.7, 5.5, "#7bc989")
                        ctx.strokeStyle = "#2f4a3c"
                        ctx.lineWidth = 1.5
                        ctx.beginPath()
                        ctx.moveTo(11.5, 12.4)
                        ctx.quadraticCurveTo(13.9, 14.2, 16.3, 12.4)
                        ctx.moveTo(27.7, 12.4)
                        ctx.quadraticCurveTo(30.1, 14.2, 32.5, 12.4)
                        ctx.stroke()

                        ctx.save()
                        ctx.globalAlpha = 0.82
                        oval(11.5, 25.4, 2.3, 1.4, "#f3a2ab")
                        oval(32.5, 25.4, 2.3, 1.4, "#f3a2ab")
                        ctx.restore()
                        ctx.strokeStyle = "#3f7450"
                        ctx.lineWidth = 1.35
                        ctx.beginPath()
                        ctx.moveTo(17.6, 25.4)
                        ctx.quadraticCurveTo(22, 27.7, 26.4, 25.4)
                        ctx.stroke()
                        return
                    }

                    oval(22, 25.5, 12.5, 9.0, "#7bc989")
                    oval(22, 27.5, 8.3, 6.0, "#dff5d8")

                    if (hopping) {
                        oval(8.9, 29.0, 4.0, 4.6, "#70bd7e")
                        oval(35.1, 29.0, 4.0, 4.6, "#70bd7e")
                        oval(13.2, 33.7, 3.8, 1.6, "#70bd7e")
                        oval(30.8, 33.7, 3.8, 1.6, "#70bd7e")
                    } else {
                        oval(10.2, 28.5, 4.0, 4.8, "#70bd7e")
                        oval(33.8, 28.5, 4.0, 4.8, "#70bd7e")
                        oval(15.0, 33.4, 3.8, 1.7, "#70bd7e")
                        oval(29.0, 33.4, 3.8, 1.7, "#70bd7e")
                    }

                    oval(13.7, 10.6, 6.3, 6.1, "#7bc989")
                    oval(30.3, 10.6, 6.3, 6.1, "#7bc989")

                    if (eyeMode === "happy") {
                        ctx.strokeStyle = "#2f4a3c"
                        ctx.lineWidth = 1.7
                        ctx.beginPath()
                        ctx.moveTo(11.3, 11.7)
                        ctx.quadraticCurveTo(13.7, 8.7, 16.1, 11.7)
                        ctx.moveTo(27.9, 11.7)
                        ctx.quadraticCurveTo(30.3, 8.7, 32.7, 11.7)
                        ctx.stroke()
                    } else if (eyeMode === "closed") {
                        ctx.strokeStyle = "#2f4a3c"
                        ctx.lineWidth = 1.6
                        ctx.beginPath()
                        ctx.moveTo(11.4, 10.5)
                        ctx.quadraticCurveTo(13.7, 12.4, 16.0, 10.5)
                        ctx.moveTo(28.0, 10.5)
                        ctx.quadraticCurveTo(30.3, 12.4, 32.6, 10.5)
                        ctx.stroke()
                    } else {
                        const eyeRadius = moodNow === "alert" ? 4.6 : 4.2
                        oval(13.7, 10.6, eyeRadius, eyeRadius, "#fdfef8")
                        oval(30.3, 10.6, eyeRadius, eyeRadius, "#fdfef8")
                        oval(14.2, 10.7, 1.4, 1.6, "#2f4a3c")
                        oval(30.8, 10.7, 1.4, 1.6, "#2f4a3c")
                        oval(13.7, 10.0, 0.5, 0.5, "#ffffff")
                        oval(30.3, 10.0, 0.5, 0.5, "#ffffff")
                    }

                    ctx.save()
                    ctx.globalAlpha = 0.82
                    oval(11.4, 23.2, 2.3, 1.4, "#f3a2ab")
                    oval(32.6, 23.2, 2.3, 1.4, "#f3a2ab")
                    ctx.restore()

                    oval(20.4, 20.9, 0.55, 0.45, "#3f7450")
                    oval(23.6, 20.9, 0.55, 0.45, "#3f7450")

                    ctx.strokeStyle = "#3f7450"
                    ctx.lineWidth = 1.4
                    ctx.beginPath()
                    ctx.moveTo(16.5, 23.6)
                    ctx.quadraticCurveTo(22, moodNow === "happy" ? 28.4 : 27.5, 27.5, 23.6)
                    ctx.stroke()
                }

                if (kind === "fox")
                    paintFox()
                else if (kind === "frog")
                    paintFrog()
                else
                    paintCat()
            }
        }

        MouseArea {
            id: petMouse
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            cursorShape: Qt.PointingHandCursor
            onClicked: mouse => {
                if (mouse.button === Qt.LeftButton)
                    root.reactHappy()
                else if (mouse.button === Qt.RightButton)
                    root.settingsRequested()
            }
        }
    }

    // Two tiny "z" letters rising softly while sleeping.
    Item {
        id: sleepZs
        x: root.petX + (root.facing === 1 ? 28 : 2)
        y: 0
        width: 16
        height: 40
        z: 4
        visible: root.mood === "sleep"

        Text {
            id: sleepZ1
            x: 2
            y: 11
            text: "z"
            color: "#d7e0ff"
            opacity: 0
            font.family: "Adwaita Sans"
            font.pixelSize: 9
            font.weight: Font.DemiBold
            textFormat: Text.PlainText
        }

        Text {
            id: sleepZ2
            x: 7
            y: 12
            text: "z"
            color: "#d7e0ff"
            opacity: 0
            font.family: "Adwaita Sans"
            font.pixelSize: 7
            font.weight: Font.DemiBold
            textFormat: Text.PlainText
        }
    }

    SequentialAnimation {
        id: sleepZAnimationA
        loops: Animation.Infinite
        running: root.activeHost && root.mood === "sleep"
        ParallelAnimation {
            NumberAnimation {
                target: sleepZ1
                property: "y"
                from: 11
                to: -3
                duration: 1600
                easing.type: Easing.OutCubic
            }
            SequentialAnimation {
                NumberAnimation {
                    target: sleepZ1
                    property: "opacity"
                    from: 0
                    to: 0.9
                    duration: 300
                    easing.type: Easing.OutCubic
                }
                PauseAnimation { duration: 800 }
                NumberAnimation {
                    target: sleepZ1
                    property: "opacity"
                    to: 0
                    duration: 500
                    easing.type: Easing.InCubic
                }
            }
        }
        PauseAnimation { duration: 500 }
        onRunningChanged: {
            if (!running) {
                sleepZ1.opacity = 0
                sleepZ1.y = 11
            }
        }
    }

    SequentialAnimation {
        id: sleepZAnimationB
        loops: Animation.Infinite
        running: root.activeHost && root.mood === "sleep"
        PauseAnimation { duration: 650 }
        ParallelAnimation {
            NumberAnimation {
                target: sleepZ2
                property: "y"
                from: 12
                to: -4
                duration: 1700
                easing.type: Easing.OutCubic
            }
            SequentialAnimation {
                NumberAnimation {
                    target: sleepZ2
                    property: "opacity"
                    from: 0
                    to: 0.72
                    duration: 320
                    easing.type: Easing.OutCubic
                }
                PauseAnimation { duration: 820 }
                NumberAnimation {
                    target: sleepZ2
                    property: "opacity"
                    to: 0
                    duration: 520
                    easing.type: Easing.InCubic
                }
            }
        }
        PauseAnimation { duration: 350 }
        onRunningChanged: {
            if (!running) {
                sleepZ2.opacity = 0
                sleepZ2.y = 12
            }
        }
    }

    SparkleBurst {
        id: sparkleBurst
        anchors.fill: parent
        z: 6
        effectsEnabled: root.effectsEnabled
    }
}
