import QtQuick
import QtQuick.Window
import QtQuick.Effects

Window {
    id: win
    title: "DockDock"
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    visible: false

    readonly property int outerMargin: 20
    readonly property int maxBarWidth: 714
    readonly property int collapsedPanelHeight: 72
    readonly property int expandedPanelHeight: 146
    readonly property int expandedHeight: 2 * outerMargin + expandedPanelHeight
    readonly property real panelHeight: panel.height
    readonly property int panelRadius: panel.radius
    readonly property bool blurActive: win.visible && !win.closing && bar.opacity >= 0.99 && bar.scale >= 0.999

    property alias field: header.field
    property bool expanded: field.text.trim().length > 0
    property bool closing: false

    width: Screen.width > 0
           ? Math.min(maxBarWidth, Screen.width)
           : maxBarWidth
    height: expandedHeight
    x: Screen.width > 0 ? Math.round((Screen.width - width) / 2) : 0
    y: Screen.height > 0
       ? Math.round(Math.max(outerMargin, Math.min(Screen.height - expandedHeight - outerMargin, Screen.height * 0.18)))
       : outerMargin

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

    MouseArea {
        anchors.fill: parent
        onClicked: win.closeBar()
    }

    Item {
        id: bar
        anchors.fill: parent
        opacity: 0
        scale: 0.985
        transformOrigin: Item.Top

        RectangularShadow {
            anchors.fill: panel
            radius: panel.radius
            blur: 18
            offset: Qt.vector2d(0, 4)
            color: "#66000000"
        }

        Rectangle {
            id: panel
            objectName: "panel"
            anchors.top: parent.top
            anchors.topMargin: win.outerMargin
            anchors.left: parent.left
            anchors.leftMargin: win.outerMargin
            anchors.right: parent.right
            anchors.rightMargin: win.outerMargin
            height: win.expanded ? win.expandedPanelHeight : win.collapsedPanelHeight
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
                NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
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
                onDismissed: win.closeBar()
                onSubmitted: actions.copyQuery()
            }

            ActionPane {
                id: actions
                y: 72
                width: parent.width
                height: 74
                z: 1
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
