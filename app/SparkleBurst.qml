pragma ComponentBehavior: Bound

import QtQuick

Item {
    id: root
    objectName: "sparkleBurst"
    enabled: false

    property bool effectsEnabled: true
    property color accentColor: "#ffd699"
    property real progress: 1
    property real _originX: 0
    property real _originY: 0

    readonly property var _palette: ["#ffd699", "#adbbff", "#f7b7c4", "#b9f0cc"]
    readonly property var _particles: [
        { angle: -95, distance: 34, size: 7.0, tone: 0, useAccent: true },
        { angle: -55, distance: 29, size: 5.0, tone: 1, useAccent: false },
        { angle: -135, distance: 26, size: 5.0, tone: 2, useAccent: false },
        { angle: -25, distance: 22, size: 4.0, tone: 3, useAccent: false },
        { angle: -155, distance: 21, size: 4.0, tone: 1, useAccent: false },
        { angle: -78, distance: 24, size: 3.5, tone: 2, useAccent: false },
        { angle: -112, distance: 23, size: 3.5, tone: 3, useAccent: false }
    ]

    function burst(originX, originY) {
        if (!root.effectsEnabled)
            return
        root._originX = originX
        root._originY = originY
        root.progress = 0
        burstAnimation.restart()
    }

    function cancel() {
        burstAnimation.stop()
        root.progress = 1
    }

    NumberAnimation {
        id: burstAnimation
        target: root
        property: "progress"
        from: 0
        to: 1
        duration: 420
        easing.type: Easing.OutCubic
    }

    Repeater {
        model: root._particles
        delegate: Rectangle {
            id: spark
            required property var modelData

            width: spark.modelData.size
            height: spark.modelData.size
            radius: width / 2
            antialiasing: true
            visible: root.progress > 0 && root.progress < 1
            opacity: root.progress >= 1 ? 0 : Math.max(0, 1 - root.progress)
            scale: 0.35 + root.progress * 0.95
            color: spark.modelData.useAccent
                ? root.accentColor
                : root._palette[spark.modelData.tone]
            x: root._originX - width / 2
            y: root._originY - height / 2

            transform: Translate {
                x: Math.cos(spark.modelData.angle * Math.PI / 180)
                    * spark.modelData.distance * root.progress
                y: Math.sin(spark.modelData.angle * Math.PI / 180)
                    * spark.modelData.distance * root.progress
            }
        }
    }
}
