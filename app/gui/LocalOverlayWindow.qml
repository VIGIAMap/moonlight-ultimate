import QtQuick 2.9
import QtQuick.Window 2.2
import QtQuick.Controls 2.2

import LocalGameOverlay 1.0

Window {
    id: overlayWin
    title: "Luar Play Overlay"
    visible: LocalGameOverlay.visible
    color: "transparent"
    flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.Tool | Qt.WindowTransparentForInput | Qt.WindowDoesNotAcceptFocus
    width: hudBox.width
    height: hudBox.height

    property int marginPx: 16
    x: Screen.virtualX + ((LocalGameOverlay.corner === "top-right" || LocalGameOverlay.corner === "bottom-right")
       ? Math.max(0, Screen.desktopAvailableWidth - width - marginPx)
       : marginPx)
    y: Screen.virtualY + ((LocalGameOverlay.corner === "bottom-left" || LocalGameOverlay.corner === "bottom-right")
       ? Math.max(0, Screen.desktopAvailableHeight - height - marginPx)
       : marginPx)

    Rectangle {
        id: hudBox
        width: hudContent.implicitWidth + 24
        height: hudContent.implicitHeight + 16
        radius: 10
        color: "#D80D1721"
        border.color: "#35D6E8"
        border.width: 1

        Column {
            id: hudContent
            x: 12
            y: 8
            spacing: 3

            Row {
                spacing: 8
                Label {
                    text: "LUAR PLAY"
                    color: "#35D6E8"
                    font.pixelSize: 10
                    font.bold: true
                    font.letterSpacing: 1
                }
                Label {
                    text: LocalGameOverlay.sessionElapsed
                    color: "#9FB2C2"
                    font.pixelSize: 10
                }
                Label {
                    text: LocalGameOverlay.hotkeyLabel
                    color: "#71899A"
                    font.pixelSize: 9
                }
            }

            Label {
                text: LocalGameOverlay.activeAppTitle
                color: "#EAF2F8"
                font.pixelSize: 11
                font.bold: true
                width: Math.min(implicitWidth, 260)
                elide: Text.ElideRight
            }

            Row {
                spacing: 12
                Label {
                    text: "CPU " + LocalGameOverlay.cpuPercent + "%"
                    color: "#27C58B"
                    font.pixelSize: 12
                    font.bold: true
                }
                Label {
                    text: "RAM " + LocalGameOverlay.ramUsedGb.toFixed(1) + "/" + LocalGameOverlay.ramTotalGb.toFixed(0) + " GB"
                    color: "#EAF2F8"
                    font.pixelSize: 12
                    font.bold: true
                }
                Label {
                    text: LocalGameOverlay.refreshHz + " Hz"
                    color: "#35D6E8"
                    font.pixelSize: 12
                    font.bold: true
                }
            }
        }
    }
}
