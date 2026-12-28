import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import P1Bench 1.0

Window {
    id: root
    width: 1280
    height: 800
    visible: true
    title: "P1 — Renderizado QRhi (QQuickRhiItem vs QSGRenderNode)"
    color: "#1b1d21"

    Item {
        id: viewport
        anchors.fill: parent
        anchors.topMargin: 56

        TileRhiItem {
            id: rhiItem
            objectName: "rhiItem"
            anchors.fill: parent
            visible: !bench.useRenderNode
        }

        TileRenderNodeItem {
            id: renderNodeItem
            objectName: "renderNodeItem"
            anchors.fill: parent
            visible: bench.useRenderNode
        }

        MouseArea {
            anchors.fill: parent
            property real lastX: 0
            property real lastY: 0
            onPressed: (mouse) => {
                lastX = mouse.x
                lastY = mouse.y
            }
            onPositionChanged: (mouse) => {
                if (pressed) {
                    const dx = mouse.x - lastX
                    const dy = mouse.y - lastY
                    lastX = mouse.x
                    lastY = mouse.y
                    if (!bench.useRenderNode) {
                        rhiItem.panX += dx
                        rhiItem.panY += dy
                    } else {
                        renderNodeItem.panX += dx
                        renderNodeItem.panY += dy
                    }
                }
            }
            onWheel: (wheel) => {
                const factor = wheel.angleDelta.y > 0 ? 1.1 : 0.9
                if (!bench.useRenderNode) {
                    rhiItem.zoom *= factor
                } else {
                    renderNodeItem.zoom *= factor
                }
            }
        }
    }

    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 56
        color: "#25282e"

        RowLayout {
            anchors.fill: parent
            anchors.margins: 8
            spacing: 8

            ComboBox {
                id: rendererBox
                enabled: !bench.running
                model: ["QQuickRhiItem", "QSGRenderNode"]
                currentIndex: bench.useRenderNode ? 1 : 0
                onActivated: (idx) => bench.useRenderNode = (idx === 1)
            }

            ComboBox {
                id: formatBox
                enabled: !bench.running
                model: ["RGBA8", "RGBA16F"]
                currentIndex: bench.useRgba16F ? 1 : 0
                onActivated: (idx) => bench.useRgba16F = (idx === 1)
            }

            ComboBox {
                id: scenarioBox
                enabled: !bench.running
                model: ["A", "B", "C_full", "C_partial", "D_full", "D_partial", "E_full", "E_partial"]
                onActivated: (idx) => bench.currentScenario = model[idx]
            }

            Button {
                text: "Probar 5s"
                enabled: !bench.running
                onClicked: bench.runSingleScenario(5, 1)
            }

            Button {
                text: "Ejecutar Suite Completa"
                enabled: !bench.running
                onClicked: bench.runFullSuite(4, 2)
            }

            Button {
                text: "Detener"
                enabled: bench.running
                onClicked: bench.stopRun()
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Label {
                    text: bench.statusText
                    color: "#e6e8ec"
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Label {
                    text: bench.hwSummary
                    color: "#9aa2b1"
                    font.pixelSize: 11
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
        }
    }
}
