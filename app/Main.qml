import QtQuick
import QtQuick.Window

Window {
    id: win
    title: "DockDock"
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    visible: false

    readonly property int outerMargin: 10
    readonly property int maxBarWidth: 694
    readonly property int collapsedHeight: 2 * outerMargin + 72
    readonly property int expandedHeight: collapsedHeight + 74

    property alias field: header.field
    property bool expanded: field.text.trim().length > 0
    property bool closing: false

    width: Screen.width > 0
           ? Math.min(maxBarWidth, Math.max(0, Screen.width - 2 * outerMargin))
           : maxBarWidth
    height: expanded ? expandedHeight : collapsedHeight
    x: Screen.width > 0 ? Math.round((Screen.width - width) / 2) : 0
    y: Screen.height > 0
       ? Math.round(Math.max(outerMargin, Math.min(Screen.height - expandedHeight - outerMargin, Screen.height * 0.18)))
       : outerMargin

    Behavior on height {
        enabled: win.visible
        NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
    }

    onActiveChanged: {
        if (active) {
            if (visible && !closing)
                field.forceActiveFocus()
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
            bar.scale = 0.985
            show()
        }

        requestActivate()
        field.forceActiveFocus()
        openAnim.restart()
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
        bar.opacity = 0
        bar.scale = 0.985
        closing = false
    }

    Shortcut {
        sequence: "Escape"
        enabled: win.visible
        onActivated: win.closeBar()
    }

    ParallelAnimation {
        id: openAnim
        NumberAnimation {
            target: bar
            property: "opacity"
            to: 1
            duration: 125
            easing.type: Easing.OutCubic
        }
        NumberAnimation {
            target: bar
            property: "scale"
            to: 1
            duration: 125
            easing.type: Easing.OutCubic
        }
    }

    NumberAnimation {
        id: closeAnim
        target: bar
        property: "opacity"
        to: 0
        duration: 85
        easing.type: Easing.OutCubic
        onFinished: {
            if (!win.closing)
                return
            win.hide()
            win.resetBar()
        }
    }

    Item {
        id: bar
        anchors.fill: parent
        opacity: 0
        scale: 0.985
        transformOrigin: Item.Top

        Canvas {
            id: shadowCanvas
            anchors.fill: parent
            antialiasing: true
            onPaint: {
                var ctx = getContext("2d")
                ctx.reset()
                ctx.clearRect(0, 0, width, height)
                if (width <= 0 || height <= 0)
                    return

                var m = win.outerMargin
                var w = width - 2 * m
                var h = height - 2 * m
                var r = 22
                if (w <= 0 || h <= 0)
                    return
                var rr = Math.min(r, w / 2, h / 2)

                ctx.save()
                ctx.shadowColor = "#5c000000"
                ctx.shadowBlur = 14
                ctx.shadowOffsetX = 0
                ctx.shadowOffsetY = 4
                ctx.fillStyle = "#0c0d12"
                ctx.beginPath()
                ctx.moveTo(m + rr, m)
                ctx.lineTo(m + w - rr, m)
                ctx.quadraticCurveTo(m + w, m, m + w, m + rr)
                ctx.lineTo(m + w, m + h - rr)
                ctx.quadraticCurveTo(m + w, m + h, m + w - rr, m + h)
                ctx.lineTo(m + rr, m + h)
                ctx.quadraticCurveTo(m, m + h, m, m + h - rr)
                ctx.lineTo(m, m + rr)
                ctx.quadraticCurveTo(m, m, m + rr, m)
                ctx.closePath()
                ctx.fill()
                ctx.restore()
            }
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
        }

        Rectangle {
            id: panel
            anchors.fill: parent
            anchors.margins: win.outerMargin
            radius: 22
            clip: true
            border.width: 1
            border.color: "#29ffffff"
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#eb1b1e27" }
                GradientStop { position: 1.0; color: "#e5161820" }
            }

            SearchHeader {
                id: header
                width: parent.width
                height: 72
                z: 1
                onDismissed: win.closeBar()
                onSubmitted: actions.copyQuery()
            }

            ActionPane {
                id: actions
                y: 72
                width: parent.width
                height: 74
                query: header.field.text
                enabled: win.expanded
                opacity: win.expanded ? 1 : 0
                Behavior on opacity {
                    NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
                }
                onCopyRequested: {
                    header.field.selectAll()
                    header.field.copy()
                    header.field.deselect()
                    header.field.cursorPosition = header.field.length
                    header.field.forceActiveFocus()
                }
            }
        }
    }
}
