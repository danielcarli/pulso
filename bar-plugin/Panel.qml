import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons
import qs.Commons as Commons
import qs.Ui

// A thermometer (CPU temperature) beside a speedometer (CPU load), fed by
// `pulso stream`: one small process that prints a JSON line every couple of
// seconds and exits when the shell goes away. Left click opens pulso.
BarWidget {
  id: root
  moduleName: "pulso.bar"

  property real cpu: 0
  property real mem: 0
  property real temp: -1
  property bool guard: false
  property bool throttling: false
  property int limit: 85
  property int cap: 100
  property bool missing: false
  property bool showTemperature: setting("showTemperature", true)
  readonly property int interval: Math.max(1000, Number(setting("interval", 2000)) || 2000)

  Commons.Translations { id: strings; directory: Qt.resolvedUrl("i18n") }

  readonly property color baseColor: bar ? bar.barForeground : Commons.Color.foreground
  readonly property color hotColor: bar ? bar.urgent : Commons.Color.urgent
  readonly property bool hot: temp >= 82 || throttling

  // The same green, amber and red as the pulso window.
  function statusColor(value, warm, hotAt) {
    return value < warm ? "#45d483" : value < hotAt ? "#f4b860" : "#e5484d"
  }

  function apply(line) {
    var data
    try { data = JSON.parse(String(line)) } catch (e) { return }
    if (!data || typeof data !== "object") return
    root.cpu = Math.max(0, Math.min(100, Number(data.cpu) || 0))
    root.mem = Math.max(0, Math.min(100, Number(data.mem) || 0))
    root.temp = Number(data.temp)
    if (!isFinite(root.temp)) root.temp = -1
    root.guard = data.guard === true
    root.throttling = data.throttling === true
    root.limit = Math.round(Number(data.limit) || 85)
    root.cap = Math.round(Number(data.cap) || 100)
    root.missing = false
    icon.requestPaint()
  }

  readonly property string tooltip: {
    if (missing) return strings.t("tooltip.missing")
    var t = strings.t("tooltip").arg(temp < 0 ? "—" : Math.round(temp)).arg(Math.round(cpu)).arg(Math.round(mem))
    if (throttling) t += "\n" + strings.t("tooltip.throttling").arg(cap).arg(limit)
    else if (guard) t += "\n" + strings.t("tooltip.guard").arg(limit)
    return t
  }

  // With pulso uninstalled the widget hides rather than sit there broken.
  visible: !missing
  implicitWidth: missing ? 0 : button.implicitWidth
  implicitHeight: button.implicitHeight

  Process {
    id: feed
    command: ["pulso", "stream", "--interval", String(root.interval)]
    running: true
    stdout: SplitParser { onRead: function(line) { root.apply(line) } }
    onExited: function(code) {
      // 127: no pulso on PATH. Anything else: try again shortly.
      root.missing = code === 127
      restart.interval = root.missing ? 60000 : 10000
      restart.start()
    }
  }
  Timer { id: restart; interval: 10000; onTriggered: { restart.interval = 10000; feed.running = true } }
  // The stream restarts with the new interval when it exits.
  onIntervalChanged: feed.running = false

  BarIconButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    slotSize: Style.bar.statusSlot + (root.showTemperature && !root.vertical ? label.implicitWidth + Style.space(4) : 0) + icon.width - Style.bar.iconSize
    tooltipText: root.tooltip
    iconComponent: Component { Item {} }
    onPressed: function(code) {
      if (code === Qt.RightButton) root.showTemperature = !root.showTemperature
      else if (root.bar) root.bar.run("omarchy-launch-or-focus pulso")
    }
  }

  Row {
    x: Math.round((button.width - width) / 2)
    y: Math.round((button.height - height) / 2)
    spacing: Style.space(4)
    scale: button.pressScale

    // Thermometer and gauge in one 22×14 mark. The thermometer fills green,
    // amber or red with the temperature, the gauge's arc with the load; the
    // outlines keep the bar's colour so the mark sits with the other icons.
    Canvas {
      id: icon
      width: 22; height: 14
      anchors.verticalCenter: parent.verticalCenter
      renderStrategy: Canvas.Cooperative
      property color ink: root.baseColor
      property color heat: root.statusColor(root.temp < 0 ? 40 : root.temp, 65, 82)
      property color busy: root.statusColor(root.cpu, 60, 85)
      onInkChanged: requestPaint()
      onPaint: {
        var ctx = getContext("2d")
        ctx.reset()
        ctx.lineCap = "round"

        // Thermometer: tube, bulb, and a fill by temperature (30–100 °C).
        ctx.strokeStyle = ink
        ctx.lineWidth = 1.3
        ctx.beginPath()
        ctx.moveTo(1.6, 9.2); ctx.lineTo(1.6, 2.2)
        ctx.arc(3.2, 2.2, 1.6, Math.PI, 0)
        ctx.lineTo(4.8, 9.2)
        ctx.stroke()
        ctx.fillStyle = heat
        ctx.beginPath(); ctx.arc(3.2, 11.2, 2.6, 0, Math.PI * 2); ctx.fill()
        var f = root.temp < 0 ? 0 : Math.max(0, Math.min(1, (root.temp - 30) / 70))
        ctx.fillRect(2.4, 9.6 - 7 * f, 1.6, 7 * f + 0.4)

        // Gauge: a dim 240° arc, the load over it in colour, and the needle.
        var cx = 15, cy = 8, r = 6
        var start = Math.PI * 5 / 6, sweep = Math.PI * 4 / 3
        ctx.lineWidth = 1.4
        ctx.globalAlpha = 0.45
        ctx.strokeStyle = ink
        ctx.beginPath(); ctx.arc(cx, cy, r, start, start + sweep); ctx.stroke()
        ctx.globalAlpha = 1
        ctx.strokeStyle = busy
        ctx.beginPath(); ctx.arc(cx, cy, r, start, start + sweep * Math.max(0.03, root.cpu / 100)); ctx.stroke()
        var a = start + sweep * root.cpu / 100
        ctx.strokeStyle = ink
        ctx.fillStyle = ink
        ctx.lineWidth = 1.6
        ctx.beginPath(); ctx.moveTo(cx, cy); ctx.lineTo(cx + Math.cos(a) * (r - 1.6), cy + Math.sin(a) * (r - 1.6)); ctx.stroke()
        ctx.beginPath(); ctx.arc(cx, cy, 1.4, 0, Math.PI * 2); ctx.fill()
      }
    }

    Text {
      id: label
      visible: root.showTemperature && !root.vertical
      anchors.verticalCenter: parent.verticalCenter
      textFormat: Text.PlainText
      text: root.temp < 0 ? "—" : Math.round(root.temp) + "°"
      color: root.hot ? icon.heat : icon.ink
      font.family: root.bar ? root.bar.fontFamily : Style.font.family
      font.pixelSize: Style.bar.iconFont
      renderType: Text.NativeRendering
    }
  }
}
