import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import P2Probe 1.0

Window {
    id: root
    width: 1280
    height: 800
    visible: true
    title: "P2 — Sonda de Entrada Stylus (" + activeBackendLabel + ")"
    color: "#16181d"

    Rectangle {
        id: topBar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 88
        color: "#22262e"

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 8
            spacing: 4

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    text: "Prueba:"
                    color: "#c5ccd8"
                }

                ComboBox {
                    id: testCombo
                    model: ["slow", "fast", "zigzag", "circle", "pressure_ramp", "tilt_twist", "hover_buttons"]
                    onActivated: (idx) => probe.currentTestTag = model[idx]
                }

                Button {
                    text: "Limpiar"
                    onClicked: probe.clearStrokes()
                }

                Button {
                    text: "Exportar CSV/JSON"
                    onClicked: exportMsg.text = probe.exportResults(outDirPath, activeBackendLabel)
                }

                Label {
                    id: exportMsg
                    text: "Ruta Qt: " + activeBackendLabel + " | " + rawProbeSummary
                    color: "#9aa2b1"
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 14

                Label {
                    text: "Dispositivo: " + probe.deviceSummary + " | Herramienta: " + probe.lastTool + " | Muestras: " + probe.sampleCount
                    color: "#e6e8ec"
                    font.pixelSize: 12
                }

                Label {
                    text: probe.liveCapabilities
                    color: "#8dd3c7"
                    font.pixelSize: 12
                }
            }
        }
    }

    QtStylusProbeItem {
        id: probe
        objectName: "stylusProbe"
        anchors.top: topBar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: hudBottom.top
    }

    Rectangle {
        id: hudBottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        height: 54
        color: "#1e222a"

        RowLayout {
            anchors.fill: parent
            anchors.margins: 10
            spacing: 20

            RowLayout {
                spacing: 8
                Label {
                    text: probe.pressureAvailable
                          ? ("Presión: " + probe.livePressure.toFixed(3))
                          : "Presión: N/A"
                    color: probe.pressureAvailable ? "#ffffff" : "#888"
                }
                Rectangle {
                    width: 140
                    height: 12
                    color: "#333945"
                    Rectangle {
                        width: probe.pressureAvailable ? (140 * Math.min(1.0, Math.max(0.0, probe.livePressure))) : 0
                        height: 12
                        color: "#4da6ff"
                    }
                }
            }

            Label {
                text: probe.tiltAvailable
                      ? ("Inclinación X/Y: " + probe.liveTiltX.toFixed(1) + "° / " + probe.liveTiltY.toFixed(1) + "°")
                      : "Inclinación: N/A"
                color: probe.tiltAvailable ? "#ffffff" : "#888"
            }

            Label {
                text: probe.twistAvailable
                      ? ("Twist: " + probe.liveTwist.toFixed(1) + "°")
                      : "Twist: N/A"
                color: probe.twistAvailable ? "#ffffff" : "#888"
            }
        }
    }
}
