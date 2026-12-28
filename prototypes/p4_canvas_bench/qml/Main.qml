import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Window {
    width: 820
    height: 620
    visible: true
    title: "P4 — Formato .canvas (SQLite WAL + LZ4 + Recuperación)"
    color: "#111317"

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 14

        Rectangle {
            Layout.fillWidth: true
            height: 48
            radius: 6
            color: p4vm.allPassed ? "#064E3B" : "#7F1D1D"
            border.color: p4vm.allPassed ? "#10B981" : "#EF4444"

            Label {
                anchors.centerIn: parent
                text: p4vm.summaryText
                color: "#F9FAFB"
                font.pixelSize: 15
                font.bold: true
            }
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true

            TextArea {
                readOnly: true
                text: p4vm.detailText
                color: "#E5E7EB"
                font.family: "Consolas"
                font.pixelSize: 13
                wrapMode: Text.Wrap
                background: Rectangle {
                    color: "#181B22"
                    radius: 6
                    border.color: "#2B313E"
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Item { Layout.fillWidth: true }

            Button {
                text: "Volver a ejecutar suite P4"
                palette.buttonText: "#F3F4F6"
                background: Rectangle { radius: 4; color: parent.hovered ? "#2D3340" : "#222630"; border.color: "#343B4A" }
                onClicked: p4vm.runSuite()
            }

            Button {
                text: "Cerrar"
                palette.buttonText: "#0B111A"
                background: Rectangle { radius: 4; color: parent.hovered ? "#38BDF8" : "#0EA5E9" }
                onClicked: Qt.quit()
            }
        }
    }
}
