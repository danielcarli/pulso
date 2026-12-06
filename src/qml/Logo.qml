import QtQuick

// pulso's mark, live: a thermometer filled to the CPU temperature and a gauge
// whose arc and needle follow the load, each in its status colour. The same
// drawing as the bar widget, at title-bar size.
Canvas {
    id: logo
    property real temp: monitor.temp
    property real load: monitor.cpu
    width: 40; height: 26
    renderStrategy: Canvas.Cooperative
    onTempChanged: requestPaint()
    onLoadChanged: requestPaint()

    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        ctx.scale(width / 22, height / 14)
        ctx.lineCap = "round"
        const hot = Pal.tempColor(temp < 0 ? 40 : temp), busy = Pal.loadColor(load)

        ctx.strokeStyle = Pal.cream
        ctx.lineWidth = 1.2
        ctx.beginPath()
        ctx.moveTo(1.6, 9.2); ctx.lineTo(1.6, 2.2)
        ctx.arc(3.2, 2.2, 1.6, Math.PI, 0)
        ctx.lineTo(4.8, 9.2)
        ctx.stroke()
        ctx.fillStyle = hot
        ctx.beginPath(); ctx.arc(3.2, 11.2, 2.6, 0, Math.PI * 2); ctx.fill()
        const f = temp < 0 ? 0 : Math.max(0, Math.min(1, (temp - 30) / 70))
        ctx.fillRect(2.4, 9.6 - 7 * f, 1.6, 7 * f + 0.4)

        const cx = 15, cy = 8, r = 6, start = Math.PI * 5 / 6, sweep = Math.PI * 4 / 3
        ctx.lineWidth = 1.4
        ctx.strokeStyle = Pal.taupe
        ctx.beginPath(); ctx.arc(cx, cy, r, start, start + sweep); ctx.stroke()
        ctx.strokeStyle = busy
        ctx.beginPath(); ctx.arc(cx, cy, r, start, start + sweep * Math.max(0.03, load / 100)); ctx.stroke()
        const a = start + sweep * load / 100
        ctx.strokeStyle = Pal.cream
        ctx.fillStyle = Pal.cream
        ctx.lineWidth = 1.5
        ctx.beginPath(); ctx.moveTo(cx, cy); ctx.lineTo(cx + Math.cos(a) * (r - 1.8), cy + Math.sin(a) * (r - 1.8)); ctx.stroke()
        ctx.beginPath(); ctx.arc(cx, cy, 1.3, 0, Math.PI * 2); ctx.fill()
    }
}
