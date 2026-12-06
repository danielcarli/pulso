import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1180
    height: 760
    minimumWidth: 720
    minimumHeight: 560
    visible: true
    title: "pulso"
    color: Pal.bg

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    readonly property bool narrow: width < 980
    property bool helpVisible: false
    property var stopTarget: null

    function memPercent() { return monitor.memTotal ? 100 * monitor.memUsed / monitor.memTotal : 0 }
    function rate(bytes) { return monitor.bytes(bytes) + "/s" }
    function uptimeText(s) {
        const d = Math.floor(s / 86400), h = Math.floor(s % 86400 / 3600), m = Math.floor(s % 3600 / 60)
        return d > 0 ? qsTr("%1d %2h").arg(d).arg(h) : qsTr("%1h %2min").arg(h).arg(m)
    }
    function tempText(c) { return c < 0 ? "—" : Math.round(c).toString() }

    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Esc"; context: Qt.ApplicationShortcut; onActivated: { win.helpVisible = false; win.stopTarget = null } }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; onActivated: Qt.quit() }
    Shortcut { sequence: "G"; context: Qt.ApplicationShortcut; onActivated: monitor.setGuard(!monitor.guardEnabled, guardCard.pending) }
    Shortcut { sequence: "+"; context: Qt.ApplicationShortcut; onActivated: guardCard.nudge(1) }
    Shortcut { sequence: "="; context: Qt.ApplicationShortcut; onActivated: guardCard.nudge(1) }
    Shortcut { sequence: "-"; context: Qt.ApplicationShortcut; onActivated: guardCard.nudge(-1) }
    Shortcut { sequence: "Return"; context: Qt.ApplicationShortcut; enabled: guardCard.dirty && !win.stopTarget; onActivated: guardCard.apply() }
    Shortcut {
        sequence: "Del"; context: Qt.ApplicationShortcut
        onActivated: {
            const list = cpuList.selectedPid > 0 ? cpuList : memList
            for (const row of list.model) if (row.pid === list.selectedPid) win.stopTarget = row
        }
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Title bar
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 56
                color: Pal.bg
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: 18; anchors.rightMargin: 14; spacing: 12
                    Logo {}
                    Text { text: "pulso"; color: Pal.text; font.family: Pal.ui; font.weight: Font.Bold; font.pixelSize: 20 }
                    Text { text: qsTr("monitor"); color: Pal.muted; font.family: Pal.ui; font.pixelSize: 15; Layout.leftMargin: -6 }
                    Item { Layout.fillWidth: true }
                    Rectangle {
                        visible: monitor.guardEnabled
                        implicitWidth: gRow.width + 26; implicitHeight: 32; radius: Math.min(height / 2, theme.radius)
                        color: monitor.guardThrottling ? Pal.amber : Pal.panel; border.color: Pal.line
                        Row {
                            id: gRow; anchors.centerIn: parent; spacing: 8
                            Text {
                                text: monitor.guardThrottling ? qsTr("Limiting · %1%").arg(monitor.guardCap) : qsTr("Limit %1 °C").arg(monitor.guardLimit)
                                color: monitor.guardThrottling ? Pal.ink : Pal.text
                                font.family: Pal.label; font.weight: Font.DemiBold; font.pixelSize: 13; font.letterSpacing: 1.2; font.capitalization: Font.AllUppercase
                            }
                        }
                    }
                    Rectangle {
                        implicitWidth: pillRow.width + 26; implicitHeight: 32; radius: Math.min(height / 2, theme.radius)
                        color: Pal.panel; border.color: Pal.line
                        Row {
                            id: pillRow; anchors.centerIn: parent; spacing: 9
                            Rectangle {
                                width: 9; height: 9; radius: 4.5; anchors.verticalCenter: parent.verticalCenter
                                color: Pal.tempColor(monitor.temp)
                                SequentialAnimation on opacity { running: monitor.temp >= 82; loops: Animation.Infinite; NumberAnimation { to: 0.25; duration: 500 } NumberAnimation { to: 1; duration: 500 } }
                            }
                            Text {
                                text: "CPU " + win.tempText(monitor.temp) + " °C"
                                color: Pal.text; font.family: Pal.label; font.weight: Font.DemiBold; font.pixelSize: 13; font.letterSpacing: 1.2
                            }
                        }
                    }
                }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Pal.lineSoft }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                // Sidebar: temperature, sensors, fans, and the limit.
                Flickable {
                    Layout.preferredWidth: win.narrow ? 250 : 290
                    Layout.fillHeight: true
                    contentHeight: side.height + 28
                    boundsBehavior: Flickable.StopAtBounds
                    clip: true
                    Column {
                        id: side
                        x: 14; y: 14; width: parent.width - 28; spacing: 10

                        Rectangle {
                            width: parent.width; height: 196; radius: theme.radius; color: Pal.cream
                            Text {
                                x: 18; y: 16; text: qsTr("CPU temperature"); color: Pal.inkMuted
                                font.family: Pal.label; font.weight: Font.DemiBold; font.pixelSize: 12; font.letterSpacing: 1.7; font.capitalization: Font.AllUppercase
                            }
                            Row {
                                x: 16; y: 36; spacing: 4
                                Text { id: bigT; text: win.tempText(monitor.temp); color: Pal.ink; font.family: Pal.ui; font.weight: Font.DemiBold; font.pixelSize: 86; font.letterSpacing: -4 }
                                Text { text: "°C"; color: Pal.tempColor(monitor.temp); font.family: Pal.ui; font.weight: Font.DemiBold; font.pixelSize: 20; anchors.baseline: bigT.baseline }
                            }
                            Spark {
                                x: 18; y: 146; width: parent.width - 80; height: 34
                                values: monitor.tempHistory; max: 105
                                lineColor: Pal.tempColor(monitor.temp)
                            }
                            Thermometer {
                                anchors.right: parent.right; anchors.rightMargin: 16
                                y: 18; height: parent.height - 36
                                celsius: monitor.temp
                                limit: monitor.guardEnabled ? monitor.guardLimit : -1
                            }
                        }

                        GuardCard { id: guardCard; width: parent.width }

                        SectionLabel { text: qsTr("Sensors"); topPadding: 6 }
                        Repeater {
                            model: monitor.sensors
                            Rectangle {
                                width: side.width; height: 44; radius: theme.radius; color: Pal.taupe
                                Text { x: 14; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 90; elide: Text.ElideRight; textFormat: Text.PlainText; text: modelData.label; color: Pal.ink; font.family: Pal.ui; font.pixelSize: 13 }
                                Text { anchors.right: parent.right; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter; text: Math.round(modelData.celsius) + " °C"; color: Pal.ink; font.family: Pal.ui; font.weight: Font.DemiBold; font.pixelSize: 17 }
                            }
                        }
                        Repeater {
                            model: monitor.fans
                            Rectangle {
                                width: side.width; height: 44; radius: theme.radius; color: Pal.cream2
                                Text { x: 14; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 120; elide: Text.ElideRight; textFormat: Text.PlainText; text: qsTr("Fan %1").arg(modelData.label); color: Pal.ink; font.family: Pal.ui; font.pixelSize: 13 }
                                Text { anchors.right: parent.right; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter; text: modelData.rpm + " rpm"; color: Pal.ink; font.family: Pal.ui; font.weight: Font.DemiBold; font.pixelSize: 17 }
                            }
                        }
                        Text {
                            visible: monitor.sensors.length === 0
                            width: parent.width; wrapMode: Text.WordWrap
                            text: qsTr("No temperature sensor found. Load your CPU's driver (coretemp or k10temp).")
                            color: Pal.amber; font.family: Pal.ui; font.pixelSize: 12
                        }
                    }
                }
                Rectangle { Layout.fillHeight: true; width: 1; color: Pal.lineSoft }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.margins: 16
                    spacing: 12

                    // Three dials: processor, memory, network.
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: false
                        Layout.preferredHeight: Math.max(190, Math.min(250, win.height * 0.3))
                        spacing: 12
                        Repeater {
                            model: 3
                            Rectangle {
                                Layout.fillWidth: true; Layout.fillHeight: true
                                radius: theme.radius; color: Pal.bg2; border.color: Pal.lineSoft
                                SectionLabel {
                                    id: dialTitle
                                    x: 18; y: 14
                                    width: Math.min(implicitWidth, parent.width - 36); elide: Text.ElideRight
                                    text: [qsTr("Processor"), qsTr("Memory"), qsTr("Network")][index]
                                }
                                // Only shown when it fits beside the title.
                                Text {
                                    anchors.right: parent.right; anchors.rightMargin: 18; y: 14
                                    visible: implicitWidth <= parent.width - dialTitle.implicitWidth - 48
                                    color: Pal.faint; font.family: Pal.mono; font.pixelSize: 11
                                    text: index === 0 ? qsTr("%n cores", "", monitor.cores.length)
                                        : index === 1 ? monitor.bytes(monitor.memTotal)
                                        : "↓ " + monitor.bytes(monitor.rxTotal) + "  ↑ " + monitor.bytes(monitor.txTotal)
                                }
                                Gauge {
                                    anchors.fill: parent; anchors.topMargin: 34; anchors.bottomMargin: index === 0 ? 40 : 14
                                    anchors.leftMargin: 10; anchors.rightMargin: 10
                                    label: index === 0 ? qsTr("in use") : index === 1 ? monitor.bytes(monitor.memUsed) : qsTr("download")
                                    value: index === 0 ? monitor.cpu : index === 1 ? win.memPercent() : Math.min(100, Math.log10(1 + monitor.rxRate / 1024) * 20)
                                    valueText: index === 2 ? monitor.bytes(monitor.rxRate).split(" ")[0] : Math.round(value).toString()
                                    unit: index === 2 ? monitor.bytes(monitor.rxRate).split(" ")[1] + "/s" : "%"
                                    detail: index === 0 ? qsTr("load %1").arg(width < 200 ? monitor.load.split("  ")[0] : monitor.load)
                                        : index === 1 ? (monitor.swapTotal ? qsTr("swap %1").arg(monitor.bytes(monitor.swapUsed)) : "")
                                        : "↑ " + win.rate(monitor.txRate)
                                    arcColor: index === 0 ? Pal.loadColor(monitor.cpu) === Pal.green ? theme.accent : Pal.loadColor(monitor.cpu)
                                        : index === 1 ? (win.memPercent() > 85 ? Pal.red : theme.accent) : theme.accent
                                }
                                // Per-core bars under the processor dial.
                                Row {
                                    visible: index === 0
                                    anchors.bottom: parent.bottom; anchors.bottomMargin: 16; anchors.horizontalCenter: parent.horizontalCenter
                                    spacing: 5
                                    Repeater {
                                        model: index === 0 ? monitor.cores : []
                                        Rectangle {
                                            width: Math.min(26, (parent.parent.width - 60) / Math.max(1, monitor.cores.length) - 5); height: 16; radius: Math.min(4, theme.radius); color: "#12ffffff"
                                            Rectangle { anchors.bottom: parent.bottom; width: parent.width; radius: Math.min(4, theme.radius); height: Math.max(2, parent.height * modelData / 100); color: modelData > 85 ? Pal.red : Pal.taupe
                                                Behavior on height { NumberAnimation { duration: 400 } } }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // The last minute.
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: false
                        Layout.preferredHeight: 96
                        spacing: 12
                        Repeater {
                            model: 3
                            Rectangle {
                                Layout.fillWidth: true; Layout.fillHeight: true
                                radius: theme.radius; color: Pal.panel; border.color: Pal.lineSoft
                                SectionLabel {
                                    id: sparkTitle
                                    x: 16; y: 10; width: Math.min(implicitWidth, parent.width - 32); elide: Text.ElideRight
                                    text: [qsTr("CPU · 60 s"), qsTr("Memory · 60 s"), qsTr("Network · 60 s")][index]
                                }
                                Text {
                                    anchors.right: parent.right; anchors.rightMargin: 16; y: 10
                                    visible: implicitWidth <= parent.width - sparkTitle.implicitWidth - 44
                                    color: Pal.muted; font.family: Pal.mono; font.pixelSize: 11
                                    text: index === 0 ? Math.round(monitor.cpu) + "%" : index === 1 ? Math.round(win.memPercent()) + "%" : "↓↑"
                                }
                                Spark {
                                    x: 16; y: 34; width: parent.width - 32; height: parent.height - 46
                                    values: [monitor.cpuHistory, monitor.memHistory, monitor.rxHistory][index]
                                    values2: index === 2 ? monitor.txHistory : []
                                    max: index === 2 ? 0 : 100
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: 200
                        spacing: 12
                        ProcessList {
                            id: cpuList
                            Layout.fillWidth: true; Layout.fillHeight: true
                            title: qsTr("Top processor"); byCpu: true; model: monitor.topCpu
                            onSelectedPidChanged: if (selectedPid > 0) memList.selectedPid = -1
                            onStopRequested: (pid, name) => win.stopTarget = { pid: pid, name: name }
                        }
                        ProcessList {
                            id: memList
                            Layout.fillWidth: true; Layout.fillHeight: true
                            title: qsTr("Top memory"); byCpu: false; model: monitor.topMem; total: monitor.memTotal
                            onSelectedPidChanged: if (selectedPid > 0) cpuList.selectedPid = -1
                            onStopRequested: (pid, name) => win.stopTarget = { pid: pid, name: name }
                        }
                    }
                }
            }

            // Status bar
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 26
                color: "#0e0e0d"
                Rectangle { width: parent.width; height: 1; color: Pal.lineSoft }
                Row {
                    id: statusRow
                    anchors.verticalCenter: parent.verticalCenter; x: 16; spacing: 18
                    Text { text: qsTr("Up %1").arg(win.uptimeText(monitor.uptime)); color: Pal.muted; font.family: Pal.ui; font.pixelSize: 12 }
                    Text { text: qsTr("%n processes", "", monitor.processCount); color: Pal.muted; font.family: Pal.ui; font.pixelSize: 12 }
                    Text { id: statusMsg; color: Pal.amber; font.family: Pal.ui; font.pixelSize: 12 }
                }
                Text { anchors.right: parent.right; anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter; text: qsTr("v%1  ·  ? shortcuts").arg(Qt.application.version); color: Pal.muted; font.family: Pal.ui; font.pixelSize: 12 }
            }
        }

        // Confirm stopping a process.
        Rectangle {
            anchors.fill: parent
            visible: win.stopTarget !== null
            color: "#b3000000"
            MouseArea { anchors.fill: parent; onClicked: win.stopTarget = null }
            Rectangle {
                anchors.centerIn: parent
                width: 380; height: stopCol.height + 40; radius: theme.radius; color: Pal.panel; border.color: Pal.line
                Column {
                    id: stopCol
                    x: 20; y: 20; width: parent.width - 40; spacing: 14
                    Text { width: parent.width; wrapMode: Text.WordWrap; textFormat: Text.PlainText; text: win.stopTarget ? qsTr("Stop %1?").arg(win.stopTarget.name) : ""; color: Pal.text; font.family: Pal.ui; font.weight: Font.DemiBold; font.pixelSize: 18 }
                    Text { width: parent.width; wrapMode: Text.WordWrap; text: qsTr("It gets a polite request to quit (SIGTERM) and can save its work first. Unsaved changes in it may be lost."); color: Pal.muted; font.family: Pal.ui; font.pixelSize: 13 }
                    Row {
                        spacing: 10; anchors.right: parent.right
                        Button { text: qsTr("Cancel"); flat: true; onClicked: win.stopTarget = null }
                        Button {
                            text: qsTr("Stop process"); highlighted: true
                            onClicked: {
                                const error = monitor.terminate(win.stopTarget.pid)
                                statusMsg.text = error
                                win.stopTarget = null
                            }
                        }
                    }
                }
            }
        }

        // Shortcut overlay
        Rectangle {
            anchors.fill: parent
            visible: win.helpVisible
            color: "#cc000000"
            MouseArea { anchors.fill: parent; onClicked: win.helpVisible = false }
            Rectangle {
                anchors.centerIn: parent
                width: 400; height: helpCol.height + 40; radius: theme.radius; color: Pal.panel; border.color: Pal.line
                Column {
                    id: helpCol
                    x: 20; y: 20; width: parent.width - 40; spacing: 8
                    SectionLabel { text: qsTr("Shortcuts"); bottomPadding: 6 }
                    Repeater {
                        model: [
                            ["G", qsTr("Turn the temperature limit on or off")],
                            ["+ / −", qsTr("Raise or lower the limit")],
                            ["Enter", qsTr("Apply the new limit")],
                            [qsTr("Right-click"), qsTr("Stop a process")],
                            ["Del", qsTr("Stop the selected process")],
                            ["?", qsTr("Show or hide this help")],
                            ["Q", qsTr("Quit")]
                        ]
                        Row {
                            spacing: 14
                            Rectangle { width: 92; height: 24; radius: Math.min(6, theme.radius); color: Pal.bg2; border.color: Pal.line
                                Text { anchors.centerIn: parent; text: modelData[0]; color: Pal.text; font.family: Pal.mono; font.pixelSize: 12 } }
                            Text { anchors.verticalCenter: parent.verticalCenter; text: modelData[1]; color: Pal.muted; font.family: Pal.ui; font.pixelSize: 13 }
                        }
                    }
                }
            }
        }
    }
}
