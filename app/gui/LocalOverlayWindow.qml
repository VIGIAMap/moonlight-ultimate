import QtQuick 2.9
import QtQuick.Window 2.2
import QtQuick.Controls 2.2
import QtQuick.Layouts 1.2

import LocalGameOverlay 1.0
import SunshineHostManager 1.0
import SystemOptimizer 1.0

Window {
    id: overlayWin
    title: "Luar Play Overlay"
    visible: LocalGameOverlay.visible
    color: "transparent"
    flags: LocalGameOverlay.quickMenuOpen
           ? (Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.Tool)
           : (Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.Tool | Qt.WindowTransparentForInput | Qt.WindowDoesNotAcceptFocus)
    width: hudBox.width
    height: hudBox.height

    property int marginPx: 16
    x: Screen.virtualX + ((LocalGameOverlay.corner === "top-right" || LocalGameOverlay.corner === "bottom-right")
       ? Math.max(0, Screen.desktopAvailableWidth - width - marginPx)
       : marginPx)
    y: Screen.virtualY + ((LocalGameOverlay.corner === "bottom-left" || LocalGameOverlay.corner === "bottom-right")
       ? Math.max(0, Screen.desktopAvailableHeight - height - marginPx)
       : marginPx)

    QtObject {
        id: hudTheme
        readonly property string currentId: SunshineHostManager.themeId
        readonly property bool isLight: currentId === "paper"
        readonly property color bg:       currentId === "obsidian" ? "#121212" : (currentId === "ember" ? "#241236" : (isLight ? "#FFFFFF" : "#0D1721"))
        readonly property color surface:  currentId === "obsidian" ? "#1E1E1E" : (currentId === "ember" ? "#351B4D" : (isLight ? "#E6ECF2" : "#12202E"))
        readonly property color border:   currentId === "obsidian" ? "#454545" : (currentId === "ember" ? "#7E4AA6" : (isLight ? "#9FB0C2" : "#1C3443"))
        readonly property color fg:       isLight ? "#13202B" : (currentId === "ember" ? "#FFF4E8" : "#EAF2F8")
        readonly property color fgMuted:  isLight ? "#4A5D6E" : (currentId === "ember" ? "#D6B6DD" : "#9FB2C2")
        readonly property color fgSubtle: isLight ? "#6E8294" : (currentId === "ember" ? "#A686BA" : "#71899A")
        readonly property color accent:   currentId === "obsidian" ? "#E6EDF3" : (currentId === "ember" ? "#FFB64D" : (isLight ? "#0086A8" : "#35D6E8"))
        readonly property color accentFg: isLight ? "#FFFFFF" : (currentId === "obsidian" ? "#0C0C0C" : (currentId === "ember" ? "#1B0D2A" : "#08141B"))
        readonly property color ok:       isLight ? "#0E8A5F" : (currentId === "ember" ? "#6EE7B0" : "#27C58B")
        readonly property color warn:     isLight ? "#B86E00" : (currentId === "ember" ? "#FFDF7A" : "#F5A623")
        readonly property color danger:   isLight ? "#C6384B" : "#FF6B7D"
    }

    function cpuColor() {
        if (LocalGameOverlay.cpuPercent >= 85) return hudTheme.danger
        if (LocalGameOverlay.cpuPercent >= 65) return hudTheme.warn
        return hudTheme.ok
    }

    function fmtFps(val, ok) {
        return (ok && val >= 0) ? (val.toFixed(1) + " FPS") : qsTr("Indisponível")
    }

    function fmtMsInt(val, ok) {
        return (ok && val >= 0) ? (val + " ms") : qsTr("Indisponível")
    }

    function fmtMsFloat(val, ok) {
        return (ok && val >= 0) ? (val.toFixed(2) + " ms") : qsTr("Indisponível")
    }

    function fmtPct(val, ok) {
        return (ok && val >= 0) ? (val.toFixed(2) + "%") : qsTr("Indisponível")
    }

    function fmtMbps(val, ok) {
        return (ok && val >= 0) ? (val.toFixed(1) + " Mbps") : qsTr("Indisponível")
    }

    function fmtQuality(q) {
        if (q === "excellent") return qsTr("Excelente")
        if (q === "good") return qsTr("Boa")
        if (q === "fair") return qsTr("Razoável")
        if (q === "poor") return qsTr("Fraca")
        return qsTr("Indisponível")
    }

    function qualityColor(q) {
        if (q === "excellent" || q === "good") return hudTheme.ok
        if (q === "fair") return hudTheme.warn
        if (q === "poor") return hudTheme.danger
        return hudTheme.fgMuted
    }

    Rectangle {
        id: hudBox
        width: hudContent.implicitWidth + 24
        height: hudContent.implicitHeight + 16
        radius: 10
        opacity: LocalGameOverlay.opacity
        color: hudTheme.bg
        border.color: LocalGameOverlay.quickMenuOpen ? hudTheme.accent : hudTheme.border
        border.width: LocalGameOverlay.quickMenuOpen ? 1.5 : 1

        Column {
            id: hudContent
            x: 12
            y: 8
            spacing: 6

            // Compact 1-line HUD mode
            Row {
                visible: LocalGameOverlay.compactMode && !LocalGameOverlay.quickMenuOpen
                spacing: 10

                Label {
                    text: "LUAR"
                    color: hudTheme.accent
                    font.pixelSize: 10
                    font.bold: true
                    font.letterSpacing: 0.8
                }
                Label {
                    text: "CPU " + LocalGameOverlay.cpuPercent + "%"
                    color: overlayWin.cpuColor()
                    font.pixelSize: 11
                    font.bold: true
                }
                Label {
                    text: LocalGameOverlay.ramUsedGb.toFixed(1) + " GB"
                    color: hudTheme.fg
                    font.pixelSize: 11
                    font.bold: true
                }
                Label {
                    text: LocalGameOverlay.refreshHz + " Hz"
                    color: hudTheme.accent
                    font.pixelSize: 11
                    font.bold: true
                }
                Label {
                    visible: LocalGameOverlay.streamActive
                    text: overlayWin.fmtFps(LocalGameOverlay.streamFps, LocalGameOverlay.streamStatsAvailable)
                    color: hudTheme.fg
                    font.pixelSize: 11
                    font.bold: true
                }
                Label {
                    visible: LocalGameOverlay.streamActive
                    text: "RTT " + overlayWin.fmtMsInt(LocalGameOverlay.streamRttMs, LocalGameOverlay.streamStatsAvailable)
                    color: overlayWin.qualityColor(LocalGameOverlay.streamLinkQuality)
                    font.pixelSize: 11
                    font.bold: true
                }
                Label {
                    visible: LocalGameOverlay.streamActive
                    text: overlayWin.fmtMbps(LocalGameOverlay.streamBitrateMbps, LocalGameOverlay.streamBandwidthAvailable)
                    color: hudTheme.accent
                    font.pixelSize: 11
                    font.bold: true
                }
                Label {
                    text: LocalGameOverlay.sessionElapsed
                    color: hudTheme.fgMuted
                    font.pixelSize: 10
                }
            }

            // Full HUD card mode
            Column {
                visible: !LocalGameOverlay.compactMode || LocalGameOverlay.quickMenuOpen
                spacing: 3

                Row {
                    spacing: 8
                    Label {
                        text: "LUAR PLAY"
                        color: hudTheme.accent
                        font.pixelSize: 10
                        font.bold: true
                        font.letterSpacing: 1
                    }
                    Label {
                        text: LocalGameOverlay.sessionElapsed
                        color: hudTheme.fgMuted
                        font.pixelSize: 10
                    }
                    Label {
                        text: LocalGameOverlay.quickMenuOpen
                              ? LocalGameOverlay.menuHotkeyLabel
                              : LocalGameOverlay.hotkeyLabel
                        color: hudTheme.fgSubtle
                        font.pixelSize: 9
                    }
                }

                Label {
                    text: LocalGameOverlay.activeAppTitle
                    color: hudTheme.fg
                    font.pixelSize: 11
                    font.bold: true
                    width: Math.min(implicitWidth, 280)
                    elide: Text.ElideRight
                }

                Row {
                    spacing: 12
                    Label {
                        text: "CPU " + LocalGameOverlay.cpuPercent + "%"
                        color: overlayWin.cpuColor()
                        font.pixelSize: 12
                        font.bold: true
                    }
                    Label {
                        text: "RAM " + LocalGameOverlay.ramUsedGb.toFixed(1) + "/" + LocalGameOverlay.ramTotalGb.toFixed(0) + " GB"
                        color: hudTheme.fg
                        font.pixelSize: 12
                        font.bold: true
                    }
                    Label {
                        text: LocalGameOverlay.refreshHz + " Hz"
                        color: hudTheme.accent
                        font.pixelSize: 12
                        font.bold: true
                    }
                }

                // Real stream telemetry section (only visible during active streaming session)
                Column {
                    visible: LocalGameOverlay.streamActive
                    spacing: 3
                    topPadding: 3

                    Rectangle {
                        width: Math.max(240, streamRow.implicitWidth)
                        height: 1
                        color: hudTheme.border
                    }

                    Row {
                        spacing: 8
                        Label {
                            text: LocalGameOverlay.streamCodecLabel.length > 0
                                  ? LocalGameOverlay.streamCodecLabel
                                  : qsTr("Codec Indisponível")
                            color: hudTheme.accent
                            font.pixelSize: 10
                            font.bold: true
                        }
                        Label {
                            text: LocalGameOverlay.streamResolutionLabel.length > 0
                                  ? LocalGameOverlay.streamResolutionLabel
                                  : qsTr("Indisponível")
                            color: hudTheme.fgMuted
                            font.pixelSize: 10
                        }
                        Rectangle {
                            radius: 4
                            height: 16
                            width: hudQualLbl.implicitWidth + 10
                            color: hudTheme.surface
                            border.width: 1
                            border.color: overlayWin.qualityColor(LocalGameOverlay.streamLinkQuality)
                            Label {
                                id: hudQualLbl
                                anchors.centerIn: parent
                                text: overlayWin.fmtQuality(LocalGameOverlay.streamLinkQuality)
                                color: overlayWin.qualityColor(LocalGameOverlay.streamLinkQuality)
                                font.pixelSize: 9
                                font.bold: true
                            }
                        }
                    }

                    Row {
                        id: streamRow
                        spacing: 10
                        Label {
                            text: "FPS " + overlayWin.fmtFps(LocalGameOverlay.streamFps, LocalGameOverlay.streamStatsAvailable)
                            color: hudTheme.fg
                            font.pixelSize: 11
                            font.bold: true
                        }
                        Label {
                            text: overlayWin.fmtMbps(LocalGameOverlay.streamBitrateMbps, LocalGameOverlay.streamBandwidthAvailable)
                            color: hudTheme.accent
                            font.pixelSize: 11
                            font.bold: true
                        }
                        Label {
                            text: "RTT " + overlayWin.fmtMsInt(LocalGameOverlay.streamRttMs, LocalGameOverlay.streamStatsAvailable)
                            color: hudTheme.fg
                            font.pixelSize: 11
                        }
                        Label {
                            text: "Loss " + overlayWin.fmtPct(LocalGameOverlay.streamPacketLossPct, LocalGameOverlay.streamStatsAvailable)
                            color: (LocalGameOverlay.streamStatsAvailable && LocalGameOverlay.streamPacketLossPct >= 2.0)
                                   ? hudTheme.danger
                                   : hudTheme.fg
                            font.pixelSize: 11
                        }
                        Label {
                            text: "Dec " + overlayWin.fmtMsFloat(LocalGameOverlay.streamDecodeMs, LocalGameOverlay.streamStatsAvailable)
                            color: hudTheme.fgMuted
                            font.pixelSize: 11
                        }
                    }
                }
            }

            // Interactive Quick Menu drawer (toggled via Ctrl + Shift + M)
            Column {
                visible: LocalGameOverlay.quickMenuOpen
                width: 280
                spacing: 7

                Rectangle {
                    width: parent.width
                    height: 1
                    color: hudTheme.border
                }

                // Mode toggle
                Row {
                    width: parent.width
                    spacing: 6
                    Label {
                        width: 64
                        text: qsTr("Modo:")
                        color: hudTheme.fgMuted
                        font.pixelSize: 10
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Repeater {
                        model: [
                            { compact: false, label: qsTr("Completo") },
                            { compact: true, label: qsTr("Compacto") }
                        ]
                        delegate: Rectangle {
                            height: 22
                            width: modeLbl.implicitWidth + 14
                            radius: 6
                            color: LocalGameOverlay.compactMode === modelData.compact ? hudTheme.accent : hudTheme.surface
                            border.color: hudTheme.border
                            border.width: 1
                            Label {
                                id: modeLbl
                                anchors.centerIn: parent
                                text: modelData.label
                                color: LocalGameOverlay.compactMode === modelData.compact ? hudTheme.accentFg : hudTheme.fg
                                font.pixelSize: 10
                                font.bold: LocalGameOverlay.compactMode === modelData.compact
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: LocalGameOverlay.compactMode = modelData.compact
                            }
                        }
                    }
                }

                // Corner pills
                Row {
                    width: parent.width
                    spacing: 6
                    Label {
                        width: 64
                        text: qsTr("Canto:")
                        color: hudTheme.fgMuted
                        font.pixelSize: 10
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Repeater {
                        model: [
                            { id: "top-left", label: "TE" },
                            { id: "top-right", label: "TD" },
                            { id: "bottom-left", label: "BE" },
                            { id: "bottom-right", label: "BD" }
                        ]
                        delegate: Rectangle {
                            height: 22
                            width: 34
                            radius: 6
                            color: LocalGameOverlay.corner === modelData.id ? hudTheme.accent : hudTheme.surface
                            border.color: hudTheme.border
                            border.width: 1
                            Label {
                                anchors.centerIn: parent
                                text: modelData.label
                                color: LocalGameOverlay.corner === modelData.id ? hudTheme.accentFg : hudTheme.fg
                                font.pixelSize: 10
                                font.bold: true
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: LocalGameOverlay.corner = modelData.id
                            }
                        }
                    }
                }

                // Opacity pills
                Row {
                    width: parent.width
                    spacing: 6
                    Label {
                        width: 64
                        text: qsTr("Opacidade:")
                        color: hudTheme.fgMuted
                        font.pixelSize: 10
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Repeater {
                        model: [
                            { val: 0.60, label: "60%" },
                            { val: 0.80, label: "80%" },
                            { val: 1.00, label: "100%" }
                        ]
                        delegate: Rectangle {
                            property bool active: Math.abs(LocalGameOverlay.opacity - modelData.val) < 0.08
                            height: 22
                            width: 44
                            radius: 6
                            color: active ? hudTheme.accent : hudTheme.surface
                            border.color: hudTheme.border
                            border.width: 1
                            Label {
                                anchors.centerIn: parent
                                text: modelData.label
                                color: parent.active ? hudTheme.accentFg : hudTheme.fg
                                font.pixelSize: 10
                                font.bold: parent.active
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: LocalGameOverlay.opacity = modelData.val
                            }
                        }
                    }
                }

                // Theme pills
                Row {
                    width: parent.width
                    spacing: 5
                    Label {
                        width: 64
                        text: qsTr("Tema:")
                        color: hudTheme.fgMuted
                        font.pixelSize: 10
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Repeater {
                        model: [
                            { id: "luar", label: "Luar" },
                            { id: "obsidian", label: "Obs." },
                            { id: "ember", label: "Ember" },
                            { id: "paper", label: "Paper" }
                        ]
                        delegate: Rectangle {
                            height: 22
                            width: thLbl.implicitWidth + 10
                            radius: 6
                            color: SunshineHostManager.themeId === modelData.id ? hudTheme.accent : hudTheme.surface
                            border.color: hudTheme.border
                            border.width: 1
                            Label {
                                id: thLbl
                                anchors.centerIn: parent
                                text: modelData.label
                                color: SunshineHostManager.themeId === modelData.id ? hudTheme.accentFg : hudTheme.fg
                                font.pixelSize: 9
                                font.bold: SunshineHostManager.themeId === modelData.id
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: SunshineHostManager.themeId = modelData.id
                            }
                        }
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 1
                    color: hudTheme.border
                }

                // Quick actions
                Row {
                    width: parent.width
                    spacing: 6

                    Rectangle {
                        height: 26
                        width: boostLbl.implicitWidth + 14
                        radius: 6
                        visible: SystemOptimizer.isWindows
                        color: SystemOptimizer.gameBoostActive ? hudTheme.ok : hudTheme.surface
                        border.color: SystemOptimizer.gameBoostActive ? hudTheme.ok : hudTheme.border
                        border.width: 1
                        Label {
                            id: boostLbl
                            anchors.centerIn: parent
                            text: SystemOptimizer.gameBoostActive ? qsTr("Boost ON") : qsTr("Safe Boost")
                            color: SystemOptimizer.gameBoostActive ? hudTheme.accentFg : hudTheme.fg
                            font.pixelSize: 10
                            font.bold: true
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: SystemOptimizer.setGameBoostActive(!SystemOptimizer.gameBoostActive)
                        }
                    }

                    Rectangle {
                        height: 26
                        width: invLbl.implicitWidth + 14
                        radius: 6
                        visible: SunshineHostManager.hasPendingPairRequest || SunshineHostManager.running
                        color: SunshineHostManager.hasPendingPairRequest ? hudTheme.ok : hudTheme.surface
                        border.color: SunshineHostManager.hasPendingPairRequest ? hudTheme.ok : hudTheme.border
                        border.width: 1
                        Label {
                            id: invLbl
                            anchors.centerIn: parent
                            text: SunshineHostManager.hasPendingPairRequest
                                  ? qsTr("Aceitar Convite")
                                  : qsTr("Copiar Convite")
                            color: SunshineHostManager.hasPendingPairRequest ? hudTheme.accentFg : hudTheme.fg
                            font.pixelSize: 10
                            font.bold: true
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (SunshineHostManager.hasPendingPairRequest) {
                                    SunshineHostManager.approvePendingPair()
                                } else if (SunshineHostManager.inviteActive) {
                                    SunshineHostManager.copyText(SunshineHostManager.inviteCode)
                                } else {
                                    SunshineHostManager.createInvite()
                                }
                            }
                        }
                    }

                    Rectangle {
                        height: 26
                        width: closeLbl.implicitWidth + 14
                        radius: 6
                        color: hudTheme.surface
                        border.color: hudTheme.border
                        border.width: 1
                        Label {
                            id: closeLbl
                            anchors.centerIn: parent
                            text: qsTr("Fechar")
                            color: hudTheme.fgMuted
                            font.pixelSize: 10
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: LocalGameOverlay.quickMenuOpen = false
                        }
                    }
                }
            }
        }
    }
}
