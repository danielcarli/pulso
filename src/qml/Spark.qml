import QtQuick

// The last minute as a line with a soft fill. A second series (upload, say)
// draws as a thinner line on top, scaled to the same maximum.
Canvas {
    id: spark
    property var values: []
    property var values2: []
    property real max: 0            // 0: scale to the data
    property color lineColor: theme.accent
    property color line2Color: Pal.taupe
    renderStrategy: Canvas.Cooperative

    onValuesChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    onLineColorChanged: requestPaint()

    function peak() {
        let m = max
        if (m > 0) return m
        for (const v of values) m = Math.max(m, v)
        for (const v of values2) m = Math.max(m, v)
        return Math.max(m, 1)
    }

    function trace(ctx, data, top, fill, color, width) {
        if (!data.length) return
        const step = spark.width / Math.max(1, data.length - 1)
        const y = v => spark.height - 2 - (spark.height - 4) * Math.min(1, v / top)
        ctx.beginPath()
        ctx.moveTo(0, y(data[0]))
        for (let i = 1; i < data.length; ++i) ctx.lineTo(i * step, y(data[i]))
        ctx.lineWidth = width
        ctx.strokeStyle = color
        ctx.lineJoin = "round"
        ctx.stroke()
        if (fill) {
            ctx.lineTo(spark.width, spark.height)
            ctx.lineTo(0, spark.height)
            ctx.closePath()
            const g = ctx.createLinearGradient(0, 0, 0, spark.height)
            g.addColorStop(0, Qt.rgba(color.r, color.g, color.b, 0.28))
            g.addColorStop(1, Qt.rgba(color.r, color.g, color.b, 0.0))
            ctx.fillStyle = g
            ctx.fill()
        }
    }

    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        ctx.strokeStyle = "#10ffffff"
        ctx.lineWidth = 1
        for (let i = 1; i < 4; ++i) {
            const gy = Math.round(height * i / 4) + 0.5
            ctx.beginPath(); ctx.moveTo(0, gy); ctx.lineTo(width, gy); ctx.stroke()
        }
        const top = peak()
        trace(ctx, values, top, true, lineColor, 2)
        trace(ctx, values2, top, false, line2Color, 1.5)
    }
}
