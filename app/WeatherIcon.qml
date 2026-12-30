import QtQuick

Canvas {
    id: root
    objectName: "weatherIcon"

    property string kind: "clear-day"

    renderStrategy: Canvas.Cooperative
    antialiasing: true

    onKindChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()

    onPaint: {
        var ctx = getContext("2d")
        ctx.reset()
        var size = Math.min(width, height)
        if (size <= 0)
            return
        ctx.save()
        ctx.translate((width - size) / 2, (height - size) / 2)
        ctx.scale(size / 24, size / 24)
        ctx.lineCap = "round"
        ctx.lineJoin = "round"

        function drawSun(cx, cy, radius, rayLength) {
            ctx.save()
            ctx.translate(cx, cy)
            ctx.fillStyle = "#ffd166"
            ctx.beginPath()
            ctx.arc(0, 0, radius, 0, Math.PI * 2)
            ctx.fill()
            ctx.fillStyle = "#ffe29a"
            ctx.beginPath()
            ctx.arc(-radius * 0.28, -radius * 0.28, radius * 0.34, 0, Math.PI * 2)
            ctx.fill()
            ctx.strokeStyle = "#ffc857"
            ctx.lineWidth = 1.7
            for (let i = 0; i < 8; ++i) {
                const a = i * Math.PI / 4
                ctx.beginPath()
                ctx.moveTo(Math.cos(a) * (radius + 1.4), Math.sin(a) * (radius + 1.4))
                ctx.lineTo(Math.cos(a) * (radius + rayLength), Math.sin(a) * (radius + rayLength))
                ctx.stroke()
            }
            ctx.restore()
        }

        function drawMoon(cx, cy, scale) {
            ctx.save()
            ctx.translate(cx, cy)
            ctx.scale(scale, scale)
            ctx.fillStyle = "#f6e7a8"
            ctx.beginPath()
            ctx.moveTo(3.0, -7.2)
            ctx.bezierCurveTo(-2.6, -6.8, -6.1, -2.0, -4.3, 2.8)
            ctx.bezierCurveTo(-2.8, 6.6, 1.2, 8.1, 5.2, 6.4)
            ctx.bezierCurveTo(1.0, 6.2, -1.8, 3.0, -1.4, -0.7)
            ctx.bezierCurveTo(-1.1, -3.6, 0.6, -6.0, 3.0, -7.2)
            ctx.closePath()
            ctx.fill()
            ctx.fillStyle = "#d9c98b"
            ctx.beginPath()
            ctx.arc(-2.1, 1.6, 1.05, 0, Math.PI * 2)
            ctx.fill()
            ctx.beginPath()
            ctx.arc(0.8, 4.0, 0.75, 0, Math.PI * 2)
            ctx.fill()
            ctx.fillStyle = "#fff3c4"
            ctx.beginPath()
            ctx.arc(6.2, -5.4, 0.85, 0, Math.PI * 2)
            ctx.fill()
            ctx.beginPath()
            ctx.arc(8.1, -1.2, 0.55, 0, Math.PI * 2)
            ctx.fill()
            ctx.restore()
        }

        function cloudPath() {
            ctx.beginPath()
            ctx.moveTo(6.8, 18.2)
            ctx.bezierCurveTo(4.0, 18.2, 1.9, 16.0, 1.9, 13.4)
            ctx.bezierCurveTo(1.9, 11.1, 3.6, 9.2, 5.9, 8.8)
            ctx.bezierCurveTo(6.8, 5.8, 9.5, 3.8, 12.6, 3.8)
            ctx.bezierCurveTo(16.2, 3.8, 19.0, 6.1, 19.7, 9.1)
            ctx.bezierCurveTo(21.5, 9.4, 22.9, 11.0, 22.9, 13.0)
            ctx.bezierCurveTo(22.9, 15.9, 20.5, 18.2, 17.6, 18.2)
            ctx.closePath()
        }

        function drawCloud(alpha) {
            ctx.save()
            ctx.globalAlpha = alpha
            cloudPath()
            var grad = ctx.createLinearGradient(0, 3, 0, 19)
            grad.addColorStop(0, "#f2f8ff")
            grad.addColorStop(1, "#cfe0fb")
            ctx.fillStyle = grad
            ctx.fill()
            ctx.strokeStyle = "#9fb9e8"
            ctx.lineWidth = 0.9
            ctx.stroke()
            ctx.restore()
        }

        function drawRainDrops(style) {
            ctx.save()
            ctx.strokeStyle = "#6fb3ff"
            ctx.lineWidth = 1.8
            if (style === "drizzle") {
                ctx.lineWidth = 1.3
                ctx.strokeStyle = "#8fc6ff"
                const xs = [8.2, 12.0, 15.8]
                for (let d = 0; d < xs.length; ++d) {
                    ctx.beginPath()
                    ctx.moveTo(xs[d], 18.4)
                    ctx.lineTo(xs[d] - 0.8, 20.4)
                    ctx.stroke()
                }
            } else {
                const rx = [8.0, 12.0, 16.0]
                for (let r = 0; r < rx.length; ++r) {
                    ctx.beginPath()
                    ctx.moveTo(rx[r] + 0.5, 17.8)
                    ctx.lineTo(rx[r] - 0.7, 21.2)
                    ctx.stroke()
                }
            }
            ctx.restore()
        }

        function drawSnow() {
            ctx.save()
            ctx.fillStyle = "#eef7ff"
            ctx.strokeStyle = "#bfe0ff"
            ctx.lineWidth = 0.7
            const xs = [8.0, 12.0, 16.0]
            const ys = [19.0, 20.6, 18.8]
            for (let s = 0; s < xs.length; ++s) {
                ctx.beginPath()
                ctx.arc(xs[s], ys[s], 1.45, 0, Math.PI * 2)
                ctx.fill()
                ctx.stroke()
            }
            ctx.restore()
        }

        function drawThunder() {
            ctx.save()
            ctx.fillStyle = "#ffd45e"
            ctx.strokeStyle = "#e9b23c"
            ctx.lineWidth = 0.8
            ctx.beginPath()
            ctx.moveTo(12.8, 15.6)
            ctx.lineTo(9.2, 20.1)
            ctx.lineTo(11.8, 20.1)
            ctx.lineTo(10.3, 23.4)
            ctx.lineTo(15.4, 18.4)
            ctx.lineTo(12.6, 18.4)
            ctx.lineTo(14.4, 15.6)
            ctx.closePath()
            ctx.fill()
            ctx.stroke()
            ctx.restore()
        }

        switch (kind) {
        case "clear-night":
            drawMoon(12, 12, 1.0)
            break
        case "partly-cloudy-night":
            drawMoon(8.8, 8.4, 0.62)
            ctx.save()
            ctx.translate(4.0, 4.8)
            ctx.scale(0.78, 0.78)
            drawCloud(1.0)
            ctx.restore()
            break
        case "partly-cloudy-day":
            drawSun(8.6, 8.4, 3.6, 2.0)
            ctx.save()
            ctx.translate(4.2, 4.8)
            ctx.scale(0.78, 0.78)
            drawCloud(1.0)
            ctx.restore()
            break
        case "cloudy":
            ctx.save()
            ctx.translate(-2.2, -1.4)
            ctx.scale(0.72, 0.72)
            drawCloud(0.55)
            ctx.restore()
            ctx.save()
            ctx.translate(1.4, 3.2)
            ctx.scale(0.86, 0.86)
            drawCloud(1.0)
            ctx.restore()
            break
        case "fog":
            ctx.save()
            ctx.translate(0, -2.0)
            ctx.scale(0.92, 0.92)
            drawCloud(0.92)
            ctx.restore()
            ctx.save()
            ctx.strokeStyle = "#c7d5ee"
            ctx.lineWidth = 1.6
            ctx.beginPath()
            ctx.moveTo(5.0, 17.6)
            ctx.lineTo(19.0, 17.6)
            ctx.moveTo(7.2, 20.1)
            ctx.lineTo(21.0, 20.1)
            ctx.moveTo(4.2, 22.2)
            ctx.lineTo(14.8, 22.2)
            ctx.stroke()
            ctx.restore()
            break
        case "drizzle":
            ctx.save()
            ctx.translate(0, -2.5)
            ctx.scale(0.92, 0.92)
            drawCloud(1.0)
            ctx.restore()
            drawRainDrops("drizzle")
            break
        case "rain":
            ctx.save()
            ctx.translate(0, -2.5)
            ctx.scale(0.92, 0.92)
            drawCloud(1.0)
            ctx.restore()
            drawRainDrops("rain")
            break
        case "snow":
            ctx.save()
            ctx.translate(0, -2.8)
            ctx.scale(0.92, 0.92)
            drawCloud(1.0)
            ctx.restore()
            drawSnow()
            break
        case "thunder":
            ctx.save()
            ctx.translate(0, -3.0)
            ctx.scale(0.92, 0.92)
            drawCloud(1.0)
            ctx.restore()
            drawThunder()
            break
        default:
            drawSun(12, 12, 4.5, 3.4)
            break
        }
        ctx.restore()
    }
}
