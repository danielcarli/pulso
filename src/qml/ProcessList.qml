import QtQuick
import QtQuick.Controls

// The programs costing the most, grouped by name, with a bar per row like the
// parameter list in gt1-editor. Click a row to select it; Delete asks to stop it.
Rectangle {
    id: list
    property string title: ""
    property var model: []
    property bool byCpu: true
    property real total: 1          // for memory bars: the machine's RAM
    property int selectedPid: -1
    signal stopRequested(int pid, string name)

    radius: theme.radius; color: Pal.panel; border.color: Pal.lineSoft
    clip: true

    function share(row) { return byCpu ? Math.min(1, row.cpu / 100) : row.rss / Math.max(1, total) }
    function valueText(row) {
        return byCpu ? row.cpu.toLocaleString(Qt.locale(), 'f', row.cpu < 10 ? 1 : 0) + "%" : monitor.bytes(row.rss)
    }

    Column {
        x: 16; y: 14; width: parent.width - 32; spacing: 2
        Row {
            width: parent.width
            SectionLabel { text: list.title; width: parent.width - hint.width; bottomPadding: 6 }
            Text { id: hint; text: list.byCpu ? qsTr("of one core") : qsTr("resident"); color: Pal.faint; font.family: Pal.mono; font.pixelSize: 11 }
        }
        Repeater {
            model: list.model
            Rectangle {
                width: parent.width; height: Math.max(26, (list.height - 48) / 8)
                radius: Math.min(4, theme.radius)
                color: list.selectedPid === modelData.pid ? "#14ffffff" : rowMouse.containsMouse ? "#0affffff" : "transparent"
                readonly property bool hot: list.byCpu ? modelData.cpu >= 50 : list.share(modelData) >= 0.2

                Text {
                    x: 6; width: parent.width * 0.38; anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    text: modelData.name + (modelData.count > 1 ? " ×" + modelData.count : "")
                    elide: Text.ElideRight
                    color: index === 0 || hot ? Pal.text : Pal.muted
                    font.family: Pal.ui; font.pixelSize: 13
                }
                Rectangle {
                    x: parent.width * 0.38 + 14; width: parent.width - x - 76; height: 6; radius: Math.min(3, theme.radius)
                    anchors.verticalCenter: parent.verticalCenter; color: "#12ffffff"
                    Rectangle {
                        width: Math.max(3, parent.width * list.share(modelData)); height: parent.height; radius: Math.min(3, theme.radius)
                        color: hot ? theme.accent : Pal.taupe
                        Behavior on width { NumberAnimation { duration: 400; easing.type: Easing.OutCubic } }
                    }
                }
                Text {
                    anchors.right: parent.right; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter
                    text: list.valueText(modelData)
                    color: hot ? Pal.text : Pal.muted; font.family: Pal.mono; font.pixelSize: 12
                }
                MouseArea {
                    id: rowMouse
                    anchors.fill: parent; hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: mouse => {
                        list.selectedPid = modelData.pid
                        if (mouse.button === Qt.RightButton) list.stopRequested(modelData.pid, modelData.name)
                    }
                }
                ToolTip.visible: rowMouse.containsMouse
                ToolTip.delay: 700
                ToolTip.text: qsTr("PID %1 · right-click to stop").arg(modelData.pid)
            }
        }
    }
}
