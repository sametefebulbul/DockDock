import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
Window {
    id: win
    property bool expanded: false
    width: 680; height: expanded ? 204 : 86
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"
    title: "DockDock"
    visible: false
    Behavior on height { NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }
    onActiveChanged: if (!active && visible) closeBar()
    onClosing: close => { close.accepted = false; closeBar() }
    function showBar() { field.text = ""; expanded = false; show(); requestActivate(); field.forceActiveFocus() }
    function closeBar() { field.text = ""; expanded = false; hide() }
    Shortcut { sequence: "Escape"; onActivated: win.closeBar() }
    Rectangle {
        anchors.fill: parent; anchors.margins: 10
        radius: 24; color: "#e6151720"; border.color: "#33ffffff"
        ColumnLayout {
            anchors.fill: parent; anchors.margins: 16; spacing: 12
            RowLayout {
                Layout.fillWidth: true; spacing: 12
                Canvas {
                    width: 28; height: 28; Layout.alignment: Qt.AlignVCenter
                    onPaint: {
                        var c = getContext("2d"); c.reset(); c.strokeStyle = "#d7e3ff"; c.lineWidth = 2.5; c.lineCap = "round"
                        c.beginPath(); c.arc(12, 12, 7, 0, Math.PI * 2); c.moveTo(17, 17); c.lineTo(24, 24); c.stroke()
                    }
                }
                TextField {
                    id: field; Layout.fillWidth: true; Layout.preferredHeight: 34
                    placeholderText: "DockDock'te ara veya yaz…"; placeholderTextColor: "#8affffff"
                    color: "#f5f7fb"; selectionColor: "#4466ff"; font.pixelSize: 22
                    verticalAlignment: TextInput.AlignVCenter; background: Item {}
                    onTextChanged: win.expanded = text.length > 0
                }
            }
            Text {
                visible: win.expanded; opacity: win.expanded ? 1 : 0
                Layout.fillWidth: true; Layout.fillHeight: true
                text: "Prototip: arama sonuçları henüz bağlı değil."
                color: "#99ffffff"; font.pixelSize: 13; wrapMode: Text.Wrap
                Behavior on opacity { NumberAnimation { duration: 120 } }
            }
        }
    }
}
