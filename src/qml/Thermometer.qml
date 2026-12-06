import QtQuick

// A glass thermometer from 20 °C to 105 °C, with a tick at the guard's limit.
Item {
    id: t
    property real celsius: 0
    property int limit: -1          // -1: no limit to mark
    property color fill: Pal.tempColor(celsius)
    readonly property real low: 20
    readonly property real high: 105
    function at(c) { return Math.max(0, Math.min(1, (c - low) / (high - low))) }

    implicitWidth: 34

    Rectangle {
        id: tube
        anchors.horizontalCenter: parent.horizontalCenter
        y: 0; width: 14; height: parent.height - bulb.height + 8; radius: 7
        color: "#26000000"; border.color: "#33000000"
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom; anchors.bottomMargin: 3
            width: 8; radius: 4; color: t.fill
            height: (parent.height - 6) * t.at(t.celsius) + 4
            Behavior on height { NumberAnimation { duration: 500; easing.type: Easing.OutCubic } }
        }
        Rectangle {
            visible: t.limit > 0
            x: -6; width: parent.width + 12; height: 2; radius: 1; color: Pal.ink
            y: parent.height - 3 - (parent.height - 6) * t.at(t.limit)
        }
    }
    Rectangle {
        id: bulb
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        width: 26; height: 26; radius: 13
        color: t.fill; border.color: "#33000000"; border.width: 3
    }
}
