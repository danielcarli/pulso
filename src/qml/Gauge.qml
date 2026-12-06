import QtQuick

// Speedometer dial: a 240° scale with ticks, the value as an accent arc and a
// needle, and the reading printed in the middle.
Item {
    id: gauge
    property real value: 0          // 0..max
    property real max: 100
    property string label: ""
    property string valueText: Math.round(value).toString()
    property string unit: "%"
    property string detail: ""
    property color arcColor: theme.accent

    property real fraction: Math.max(0, Math.min(1, value / max))
    Behavior on fraction { NumberAnimation { duration: 450; easing.type: Easing.OutCubic } }

    Canvas {
        id: dial
        anchors.centerIn: parent
        width: Math.min(gauge.width, gauge.height)
        height: width
        renderStrategy: Canvas.Cooperative
        property real f: gauge.fraction
        onFChanged: requestPaint()
        onWidthChanged: requestPaint()
        property color arc: gauge.arcColor
        onArcChanged: requestPaint()

        onPaint: {
            const ctx = getContext("2d")
            const w = width, cx = w / 2, cy = w / 2, r = w / 2 - 12
            const start = Math.PI * 5 / 6, sweep = Math.PI * 4 / 3
            ctx.reset()
            ctx.lineCap = "round"

            ctx.lineWidth = 9
            ctx.strokeStyle = "#1affffff"
            ctx.beginPath(); ctx.arc(cx, cy, r, start, start + sweep); ctx.stroke()

            ctx.strokeStyle = arc
            ctx.beginPath(); ctx.arc(cx, cy, r, start, start + sweep * Math.max(0.002, f)); ctx.stroke()

            // Ticks every 10%, longer every 50%.
            for (let i = 0; i <= 10; ++i) {
                const a = start + sweep * i / 10
                const inner = r - (i % 5 === 0 ? 22 : 17), outer = r - 12
                ctx.lineWidth = i % 5 === 0 ? 2 : 1
                ctx.strokeStyle = i / 10 <= f ? "#c8f1ece2" : "#4d8f887c"
                ctx.beginPath()
                ctx.moveTo(cx + Math.cos(a) * inner, cy + Math.sin(a) * inner)
                ctx.lineTo(cx + Math.cos(a) * outer, cy + Math.sin(a) * outer)
                ctx.stroke()
            }

            const a = start + sweep * f
            ctx.lineWidth = 3
            ctx.strokeStyle = "#f1ece2"
            ctx.beginPath()
            ctx.moveTo(cx - Math.cos(a) * 8, cy - Math.sin(a) * 8)
            ctx.lineTo(cx + Math.cos(a) * (r - 26), cy + Math.sin(a) * (r - 26))
            ctx.stroke()
            ctx.fillStyle = "#f1ece2"
            ctx.beginPath(); ctx.arc(cx, cy, 6, 0, Math.PI * 2); ctx.fill()
            ctx.fillStyle = "#151413"
            ctx.beginPath(); ctx.arc(cx, cy, 2.5, 0, Math.PI * 2); ctx.fill()
        }
    }

    Column {
        anchors.horizontalCenter: dial.horizontalCenter
        y: dial.y + dial.height * 0.58
        width: gauge.width
        spacing: 0
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 3
            Text { id: big; text: gauge.valueText; color: Pal.text; font.family: Pal.ui; font.weight: Font.DemiBold; font.pixelSize: Math.max(18, dial.width * 0.17); font.letterSpacing: -1 }
            Text { text: gauge.unit; color: gauge.arcColor; font.family: Pal.ui; font.weight: Font.DemiBold; font.pixelSize: Math.max(11, dial.width * 0.07); anchors.baseline: big.baseline }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: gauge.label; color: Pal.muted
            font.family: Pal.label; font.weight: Font.DemiBold; font.pixelSize: 12; font.letterSpacing: 1.7; font.capitalization: Font.AllUppercase
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: gauge.detail !== ""
            width: Math.min(implicitWidth, gauge.width); elide: Text.ElideRight
            text: gauge.detail; color: Pal.faint; font.family: Pal.mono; font.pixelSize: 11
        }
    }
}
