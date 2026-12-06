import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// The temperature limit: a switch, a limit in °C, and what the guard is doing
// about it right now. Changes go to the root service through polkit.
Rectangle {
    id: card
    property int pending: monitor.guardLimit
    readonly property bool dirty: pending !== monitor.guardLimit
    function nudge(delta) { pending = Math.max(50, Math.min(100, pending + delta)) }
    function apply() { monitor.setGuard(true, pending) }

    Connections { target: monitor; function onGuardChanged() { if (!monitor.guardBusy) card.pending = monitor.guardLimit } }

    radius: theme.radius
    color: monitor.guardThrottling ? Pal.amber : Pal.cream2
    implicitHeight: col.implicitHeight + 28
    Behavior on color { ColorAnimation { duration: 250 } }

    Column {
        id: col
        x: 16; y: 14; width: parent.width - 32; spacing: 8

        Item {
            width: parent.width; height: Math.max(sw.height, 34)
            // Wraps instead of running under the switch when the sidebar is narrow.
            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - sw.width + 6
                wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight
                lineHeight: 1.1
                text: qsTr("Temperature limit"); color: Pal.inkMuted
                font.family: Pal.label; font.weight: Font.DemiBold; font.pixelSize: 12; font.letterSpacing: 1.7; font.capitalization: Font.AllUppercase
            }
            Switch {
                id: sw
                anchors.right: parent.right; anchors.rightMargin: -10
                anchors.verticalCenter: parent.verticalCenter
                Material.accent: Pal.ink
                checked: monitor.guardEnabled
                enabled: monitor.guardSupported && !monitor.guardBusy
                onToggled: monitor.setGuard(checked, card.pending)
            }
        }

        Row {
            spacing: 10
            Text { id: lim; text: card.pending; color: Pal.ink; font.family: Pal.ui; font.weight: Font.DemiBold; font.pixelSize: 46; font.letterSpacing: -2 }
            Text { text: "°C"; color: Pal.inkMuted; font.family: Pal.ui; font.weight: Font.DemiBold; font.pixelSize: 16; anchors.baseline: lim.baseline }
            Item { width: 1; height: 1 }
            Repeater {
                model: [{ t: "−", d: -1 }, { t: "+", d: 1 }]
                Rectangle {
                    anchors.verticalCenter: lim.verticalCenter
                    width: 34; height: 34; radius: Math.min(height / 2, theme.radius); color: stepMouse.containsMouse ? "#1a000000" : "transparent"; border.color: "#40000000"
                    Text { anchors.centerIn: parent; text: modelData.t; color: Pal.ink; font.family: Pal.ui; font.pixelSize: 18 }
                    MouseArea { id: stepMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: card.nudge(modelData.d); onPressAndHold: card.nudge(modelData.d * 5) }
                }
            }
        }

        Text {
            width: parent.width; wrapMode: Text.WordWrap
            color: Pal.ink; font.family: Pal.ui; font.pixelSize: 12
            text: !monitor.guardSupported ? qsTr("This computer doesn't let programs limit the CPU speed, so the limit is unavailable.")
                : monitor.guardBusy ? qsTr("Waiting for authorization…")
                : monitor.guardError !== "" ? monitor.guardError
                : !monitor.guardEnabled ? qsTr("Off: the CPU runs at full speed.")
                : !monitor.guardRunning ? qsTr("The limit is on, but the pulso-guard service isn't running. See: systemctl status pulso-guard")
                : monitor.guardThrottling ? qsTr("Holding the CPU at %1% of its top speed to stay under %2 °C.").arg(monitor.guardCap).arg(monitor.guardLimit)
                : qsTr("Watching: full speed while under %1 °C.").arg(monitor.guardLimit)
        }

        Rectangle {
            visible: card.dirty && monitor.guardSupported
            width: applyText.implicitWidth + 32; height: 32; radius: Math.min(height / 2, theme.radius); color: Pal.ink
            Text { id: applyText; anchors.centerIn: parent; text: qsTr("Apply %1 °C").arg(card.pending); color: Pal.cream; font.family: Pal.ui; font.pixelSize: 13 }
            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: card.apply() }
        }
    }
}
