import QtQuick

Item {
    id: compass
    objectName: "terrainCompass"
    required property real yaw
    required property real pitch
    readonly property real heading: ((yaw % 360) + 360) % 360
    readonly property vector3d northDirection: projectDirection(0, 0, -1)
    width: 120
    height: 130

    function projectDirection(x, y, z) {
        const azimuth = yaw * Math.PI / 180
        const elevation = pitch * Math.PI / 180
        const depth = Math.sin(azimuth) * x + Math.cos(azimuth) * z
        return Qt.vector3d(Math.cos(azimuth) * x - Math.sin(azimuth) * z, Math.cos(elevation) * y - Math.sin(elevation) * depth, Math.sin(elevation) * y + Math.cos(elevation) * depth)
    }

    Canvas {
        id: sphere
        x: 14
        y: 14
        width: 92
        height: 92
        antialiasing: true
        property real yaw: compass.yaw
        property real pitch: compass.pitch
        onYawChanged: requestPaint()
        onPitchChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            const gradient = ctx.createRadialGradient(29, 23, 2, 46, 46, 46)
            gradient.addColorStop(0, "#29445e")
            gradient.addColorStop(0.65, "#14283e")
            gradient.addColorStop(1, "#081223")
            ctx.beginPath()
            ctx.arc(46, 46, 45, 0, Math.PI * 2)
            ctx.fillStyle = gradient
            ctx.fill()

            function curve(pointAt, front) {
                ctx.beginPath()
                let previous = pointAt(0)
                for (let i = 1; i <= 72; ++i) {
                    const point = pointAt(i * Math.PI / 36)
                    if ((previous.z + point.z >= 0) === front) {
                        ctx.moveTo(46 + previous.x * 44, 46 - previous.y * 44)
                        ctx.lineTo(46 + point.x * 44, 46 - point.y * 44)
                    }
                    previous = point
                }
                ctx.stroke()
            }
            for (const front of [false, true]) {
                ctx.strokeStyle = front ? "rgba(190,210,225,0.55)" : "rgba(100,130,155,0.25)"
                ctx.lineWidth = 1
                for (const latitude of [-60, -30, 0, 30, 60]) {
                    const angle = latitude * Math.PI / 180
                    curve(function (t) {
                        return compass.projectDirection(Math.cos(angle) * Math.sin(t), Math.sin(angle), Math.cos(angle) * Math.cos(t))
                    }, front)
                }
                for (let longitude = 0; longitude < 180; longitude += 30) {
                    const angle = longitude * Math.PI / 180
                    curve(function (t) {
                        return compass.projectDirection(Math.cos(angle) * Math.cos(t), Math.sin(t), Math.sin(angle) * Math.cos(t))
                    }, front)
                }
            }

            const north = compass.northDirection
            const length = Math.hypot(north.x, north.y)
            if (length > 0.15) {
                const dx = north.x / length
                const dy = -north.y / length
                ctx.beginPath()
                ctx.moveTo(46 + north.x * 38, 46 - north.y * 38)
                ctx.lineTo(46 - dx * 8 - dy * 6, 46 - dy * 8 + dx * 6)
                ctx.lineTo(46 - dx * 4, 46 - dy * 4)
                ctx.lineTo(46 - dx * 8 + dy * 6, 46 - dy * 8 - dx * 6)
                ctx.closePath()
                ctx.fillStyle = "rgba(235,75,75,0.9)"
                ctx.fill()
            }
            ctx.beginPath()
            ctx.arc(46, 46, 45, 0, Math.PI * 2)
            ctx.strokeStyle = "rgba(235,235,235,0.82)"
            ctx.lineWidth = 2
            ctx.stroke()
        }
    }

    Repeater {
        model: [
            {
                text: "N",
                x: 0,
                z: -1
            },
            {
                text: "E",
                x: 1,
                z: 0
            },
            {
                text: "S",
                x: 0,
                z: 1
            },
            {
                text: "W",
                x: -1,
                z: 0
            }
        ]
        delegate: Text {
            required property var modelData
            readonly property vector3d direction: compass.projectDirection(modelData.x, 0, modelData.z)
            x: 60 + direction.x * 35 - width / 2
            y: 60 - direction.y * 35 - height / 2
            visible: direction.z > -0.85
            opacity: direction.z >= 0 ? 1 : 0.55
            text: modelData.text
            font.family: "Tahoma"
            font.pixelSize: 12
            font.bold: true
            color: "white"
            style: Text.Outline
            styleColor: "#081223"
        }
    }

    Text {
        objectName: "terrainCompassHeading"
        y: 112
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        text: qsTr("%1\u00b0").arg(Math.round(compass.heading) % 360)
        font.family: "Tahoma"
        font.pixelSize: 10
        color: "#ebebeb"
        style: Text.Outline
        styleColor: "#071327"
    }
}
