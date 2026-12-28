import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import P3Bench 1.0

Window {
    id: root
    width: 1360
    height: 860
    visible: true
    title: "P3 — Motor de Pincel Propio + QSGRenderNode (400 Hz WM_POINTER)"
    color: "#111317"

    Item {
        id: rootScope
        anchors.fill: parent
        focus: true

        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Space && !event.isAutoRepeat) {
                brushCanvas.panMode = true
                event.accepted = true
            }
        }
        Keys.onReleased: (event) => {
            if (event.key === Qt.Key_Space && !event.isAutoRepeat) {
                brushCanvas.panMode = false
                event.accepted = true
            }
        }

        // Barra superior compacta (el lienzo domina la interfaz)
        Rectangle {
            id: topBar
            z: 10
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 52
            color: "#161920"
            border.color: "#262B36"
            border.width: 1

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                spacing: 8

                Repeater {
                    model: ["Entintado", "Lápiz 2B", "Aerógrafo", "Mezcla"]
                    delegate: Button {
                        required property int index
                        required property string modelData
                        text: modelData
                        implicitHeight: 32
                        palette.buttonText: "#F3F4F6"
                        background: Rectangle {
                            radius: 4
                            color: brushCanvas.activePresetIndex === index ? "#2563EB" : (parent.hovered ? "#2D3340" : "#222630")
                            border.color: brushCanvas.activePresetIndex === index ? "#60A5FA" : "#343B4A"
                        }
                        onClicked: brushCanvas.selectPreset(index)
                    }
                }

                Rectangle { width: 1; height: 26; color: "#2D3340" }

                Label {
                    text: Math.round(brushCanvas.brushSizePx) + " px"
                    color: "#D1D5DB"
                    font.pixelSize: 12
                    Layout.preferredWidth: 42
                }
                Slider {
                    from: 4
                    to: 90
                    stepSize: 1
                    value: brushCanvas.brushSizePx
                    Layout.preferredWidth: 100
                    onMoved: brushCanvas.brushSizePx = value
                }

                Row {
                    spacing: 4
                    Repeater {
                        model: ["#181C24", "#C93B3B", "#2563EB", "#15803D", "#D97706", "#F5F2EB"]
                        delegate: Rectangle {
                            required property string modelData
                            width: 20
                            height: 20
                            radius: 3
                            color: modelData
                            border.width: Qt.colorEqual(brushCanvas.brushColor, modelData) ? 2 : 1
                            border.color: Qt.colorEqual(brushCanvas.brushColor, modelData) ? "#38BDF8" : "#4B5563"
                            MouseArea {
                                anchors.fill: parent
                                onClicked: brushCanvas.setBrushColorHex(modelData)
                            }
                        }
                    }
                }

                Rectangle { width: 1; height: 26; color: "#2D3340" }

                Label {
                    text: "Rot " + Math.round(brushCanvas.rotationDeg) + "°"
                    color: "#D1D5DB"
                    font.pixelSize: 12
                    Layout.preferredWidth: 54
                }
                Slider {
                    from: -180
                    to: 180
                    stepSize: 5
                    value: brushCanvas.rotationDeg
                    Layout.preferredWidth: 100
                    onMoved: brushCanvas.rotationDeg = value
                }

                Button {
                    text: "Centrar"
                    implicitHeight: 30
                    palette.buttonText: "#E5E7EB"
                    background: Rectangle { radius: 4; color: parent.hovered ? "#2D3340" : "#222630"; border.color: "#343B4A" }
                    onClicked: brushCanvas.resetCamera()
                }

                Button {
                    text: brushCanvas.panMode ? "Mano ON" : "Mano"
                    implicitHeight: 30
                    palette.buttonText: "#F3F4F6"
                    background: Rectangle {
                        radius: 4
                        color: brushCanvas.panMode ? "#0284C7" : (parent.hovered ? "#2D3340" : "#222630")
                        border.color: brushCanvas.panMode ? "#38BDF8" : "#343B4A"
                    }
                    onClicked: brushCanvas.panMode = !brushCanvas.panMode
                }

                Item { Layout.fillWidth: true }

                Button {
                    text: "Franjas"
                    implicitHeight: 30
                    palette.buttonText: "#E5E7EB"
                    background: Rectangle { radius: 4; color: parent.hovered ? "#2D3340" : "#222630"; border.color: "#343B4A" }
                    onClicked: brushCanvas.seedMixSwatches()
                }

                Button {
                    text: "Limpiar"
                    implicitHeight: 30
                    palette.buttonText: "#E5E7EB"
                    background: Rectangle { radius: 4; color: parent.hovered ? "#2D3340" : "#222630"; border.color: "#343B4A" }
                    onClicked: brushCanvas.clearCanvas()
                }

                Button {
                    text: "Exportar P3"
                    implicitHeight: 30
                    palette.buttonText: "#0B111A"
                    background: Rectangle { radius: 4; color: parent.hovered ? "#34D399" : "#10B981" }
                    onClicked: brushCanvas.exportResults()
                }
            }
        }

        // Área principal del lienzo (>90% de la pantalla)
        Rectangle {
            id: viewportArea
            anchors.top: topBar.bottom
            anchors.bottom: bottomBar.top
            anchors.left: parent.left
            anchors.right: parent.right
            color: "#1B1E24"
            clip: true

            BrushCanvasItem {
                id: brushCanvas
                objectName: "brushCanvas"
                anchors.fill: parent
                clip: true
            }
        }

        // Barra de telemetría discreta en la base
        Rectangle {
            id: bottomBar
            z: 10
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            height: 28
            color: "#12151B"
            border.color: "#242933"
            border.width: 1

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 16

                Label {
                    text: brushCanvas.telemetryText
                    color: "#93C5FD"
                    font.pixelSize: 11
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                Label {
                    text: brushCanvas.compatText
                    color: "#A7F3D0"
                    font.pixelSize: 11
                }

                Label {
                    text: brushCanvas.statusText
                    color: "#D1D5DB"
                    font.pixelSize: 11
                }
            }
        }
    }
}
