import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Layouts 1.2
import QtQuick.Controls.Material 2.2

import SystemOptimizer 1.0
import SunshineHostManager 1.0
import LocalGameOverlay 1.0

Flickable {
    id: optimizerPage
    objectName: qsTr("Sistema")

    property string activeSubTab: "integrity"
    property bool diagCopiedLocal: false

    boundsBehavior: Flickable.OvershootBounds
    clip: true
    contentWidth: width
    contentHeight: contentColumn.implicitHeight + 56

    Timer {
        id: optDiagTimer
        interval: 2000
        onTriggered: optimizerPage.diagCopiedLocal = false
    }

    function scoreColor(score) {
        if (score >= 85) return luarTheme.ok
        if (score >= 65) return luarTheme.warn
        return luarTheme.danger
    }

    function severityColor(sev) {
        if (sev === "ok") return luarTheme.ok
        if (sev === "warn") return luarTheme.warn
        return luarTheme.accent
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

    function fmtLinkQuality(q, active) {
        if (!active) return qsTr("Indisponível")
        if (q === "excellent") return qsTr("Excelente")
        if (q === "good") return qsTr("Boa")
        if (q === "fair") return qsTr("Razoável")
        if (q === "poor") return qsTr("Fraca")
        return qsTr("Indisponível")
    }

    function linkQualityColor(q, active) {
        if (!active) return luarTheme.fgMuted
        if (q === "excellent" || q === "good") return luarTheme.ok
        if (q === "fair") return luarTheme.warn
        if (q === "poor") return luarTheme.danger
        return luarTheme.fgMuted
    }

    ScrollBar.vertical: ScrollBar {
        anchors { right: parent.right; rightMargin: 2 }
    }

    Column {
        id: contentColumn
        width: Math.min(parent.width - 72, 1120)
        x: Math.max(36, Math.floor((parent.width - width) / 2))
        y: 26
        spacing: 18

        // Vodka-style "Sistema" header + amber underlined sub-tabs
        Column {
            width: parent.width
            spacing: 12

            Label {
                text: qsTr("Sistema")
                color: luarTheme.fg
                font.pixelSize: 30
                font.bold: true
            }

            Row {
                spacing: 22

                Repeater {
                    model: [
                        { id: "integrity", label: qsTr("Integridade") },
                        { id: "telemetry", label: qsTr("Desempenho & Rede") },
                        { id: "dns", label: qsTr("Benchmark DNS") },
                        { id: "maintenance", label: qsTr("Manutenção") }
                    ]

                    delegate: Item {
                        width: stLbl.implicitWidth
                        height: 30

                        Label {
                            id: stLbl
                            text: modelData.label
                            color: optimizerPage.activeSubTab === modelData.id ? luarTheme.fg : luarTheme.fgMuted
                            font.pixelSize: 13
                            font.bold: optimizerPage.activeSubTab === modelData.id
                        }

                        Rectangle {
                            anchors.bottom: parent.bottom
                            anchors.left: parent.left
                            anchors.right: parent.right
                            height: 2
                            radius: 1
                            color: luarTheme.accent
                            visible: optimizerPage.activeSubTab === modelData.id
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: optimizerPage.activeSubTab = modelData.id
                        }
                    }
                }
            }

            Rectangle { width: parent.width; height: 1; color: luarTheme.border }
        }

        // Status Hero row + Refresh & Game Boost buttons (matches Vodka screenshot 3)
        RowLayout {
            width: parent.width
            spacing: 14

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Label {
                    text: (SystemOptimizer.healthScore >= 80 ? qsTr("Pronto para jogar") : qsTr("Atenção recomendada")) +
                          " · " + SystemOptimizer.healthScore + "/100"
                    color: luarTheme.fg
                    font.pixelSize: 20
                    font.bold: true
                }
                Label {
                    text: SystemOptimizer.profileSummary.length > 0
                          ? SystemOptimizer.profileSummary + " · " + SystemOptimizer.statusMessage
                          : qsTr("Deteção nativa e reversível do hardware deste PC.")
                    color: luarTheme.fgMuted
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }

            Rectangle {
                implicitWidth: rescanLbl.implicitWidth + 28
                implicitHeight: 36
                radius: 18
                color: rescanArea.containsMouse ? luarTheme.surfaceHover : luarTheme.surface
                border.color: luarTheme.borderStrong
                border.width: 1
                opacity: SystemOptimizer.scanning ? 0.6 : 1.0
                Label {
                    id: rescanLbl
                    anchors.centerIn: parent
                    text: SystemOptimizer.scanning ? qsTr("A analisar…") : qsTr("↻  Verificar tudo de novo")
                    color: luarTheme.fg
                    font.pixelSize: 12
                    font.bold: true
                }
                MouseArea {
                    id: rescanArea
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: !SystemOptimizer.scanning
                    cursorShape: Qt.PointingHandCursor
                    onClicked: SystemOptimizer.refreshProfile()
                }
            }

            Rectangle {
                implicitWidth: boostLbl.implicitWidth + 28
                implicitHeight: 36
                radius: 18
                color: SystemOptimizer.gameBoostActive
                       ? luarTheme.ok
                       : (boostArea.containsMouse ? Qt.lighter(luarTheme.accent, 1.08) : luarTheme.accent)
                Label {
                    id: boostLbl
                    anchors.centerIn: parent
                    text: SystemOptimizer.gameBoostActive ? qsTr("Modo Jogo: ATIVO") : qsTr("Ativar Modo Jogo")
                    color: luarTheme.accentFg
                    font.pixelSize: 12
                    font.bold: true
                }
                MouseArea {
                    id: boostArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: SystemOptimizer.setGameBoostActive(!SystemOptimizer.gameBoostActive)
                }
            }
        }

        // Clean 5-column horizontal hardware spec strip (matches Vodka screenshot 3!)
        RowLayout {
            width: parent.width
            spacing: 20

            ColumnLayout {
                Layout.fillWidth: true; spacing: 2
                Label { text: qsTr("Gráficos"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                Label { text: SystemOptimizer.gpuName; color: luarTheme.fg; font.pixelSize: 13; font.bold: true; elide: Text.ElideRight; Layout.fillWidth: true }
            }
            ColumnLayout {
                Layout.fillWidth: true; spacing: 2
                Label { text: qsTr("RAM"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                Label { text: SystemOptimizer.ramTotalGb.toFixed(0) + " GB (" + SystemOptimizer.ramFreeGb.toFixed(1) + " livres)"; color: luarTheme.fg; font.pixelSize: 13; font.bold: true; elide: Text.ElideRight; Layout.fillWidth: true }
            }
            ColumnLayout {
                Layout.fillWidth: true; spacing: 2
                Label { text: qsTr("Encoder"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                Label { text: SystemOptimizer.recommendedEncoder; color: luarTheme.ok; font.pixelSize: 13; font.bold: true; elide: Text.ElideRight; Layout.fillWidth: true }
            }
            ColumnLayout {
                Layout.fillWidth: true; spacing: 2
                Label { text: qsTr("CPU"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                Label { text: SystemOptimizer.cpuThreads + " threads"; color: luarTheme.fg; font.pixelSize: 13; font.bold: true; elide: Text.ElideRight; Layout.fillWidth: true }
            }
            ColumnLayout {
                Layout.fillWidth: true; spacing: 2
                Label { text: qsTr("SO"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                Label { text: SystemOptimizer.osName; color: luarTheme.fg; font.pixelSize: 13; font.bold: true; elide: Text.ElideRight; Layout.fillWidth: true }
            }
        }

        Rectangle { width: parent.width; height: 1; color: luarTheme.border }

        // Sub-tab 1: Integridade (2-column: checklist left + Need Help card right)
        RowLayout {
            width: parent.width
            spacing: 24
            visible: optimizerPage.activeSubTab === "integrity"

            Column {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                spacing: 0

                // Core status rows
                Repeater {
                    model: [
                        {
                            ok: !SystemOptimizer.isWindows || SystemOptimizer.gameModeEnabled,
                            title: qsTr("Modo de Jogo do Windows"),
                            detail: SystemOptimizer.isWindows
                                    ? (SystemOptimizer.gameModeEnabled ? qsTr("Ativo — prioriza desempenho de jogos") : qsTr("Desativado — recomendado ativar"))
                                    : qsTr("Gerido pelo sistema operativo"),
                            action: (SystemOptimizer.isWindows && !SystemOptimizer.gameModeEnabled) ? "enable_gamemode" : "",
                            actionLabel: qsTr("Ativar")
                        },
                        {
                            ok: !SystemOptimizer.isWindows || SystemOptimizer.gameDvrDisabled,
                            title: qsTr("Game DVR em segundo plano"),
                            detail: SystemOptimizer.isWindows
                                    ? (SystemOptimizer.gameDvrDisabled ? qsTr("Desativado — sem captura a competir com o streaming") : qsTr("Ativo — pode aumentar a latência"))
                                    : qsTr("Não aplicável neste SO"),
                            action: SystemOptimizer.isWindows ? "toggle_dvr" : "",
                            actionLabel: SystemOptimizer.gameDvrDisabled ? qsTr("Reativar") : qsTr("Desativar")
                        },
                        {
                            ok: SystemOptimizer.networkType === "Ethernet",
                            title: qsTr("Rede (%1)").arg(SystemOptimizer.networkType),
                            detail: SystemOptimizer.networkType === "Ethernet"
                                    ? qsTr("Cabo Ethernet ideal para baixa latência e zero jitter")
                                    : qsTr("Wi-Fi detetado — prefira 5 GHz ou cabo para 120 FPS"),
                            action: "go_dns",
                            actionLabel: qsTr("Testar DNS")
                        },
                        {
                            ok: SystemOptimizer.diskFreeGb >= 10,
                            title: qsTr("Espaço em disco"),
                            detail: qsTr("%1 GB livres de %2 GB · %3 MB temporários (%TEMP%)")
                                    .arg(SystemOptimizer.diskFreeGb.toFixed(0))
                                    .arg(SystemOptimizer.diskTotalGb.toFixed(0))
                                    .arg(SystemOptimizer.tempSizeMb.toFixed(0)),
                            action: "go_maint",
                            actionLabel: qsTr("Limpar")
                        }
                    ]

                    delegate: Item {
                        width: parent.width
                        height: 62

                        RowLayout {
                            anchors.fill: parent
                            spacing: 14

                            Rectangle {
                                width: 32; height: 32; radius: 16
                                color: modelData.ok ? "#1A4ADE80" : "#1AF5A64B"
                                border.width: 1
                                border.color: modelData.ok ? luarTheme.ok : luarTheme.warn
                                Label {
                                    anchors.centerIn: parent
                                    text: modelData.ok ? "✓" : "!"
                                    color: modelData.ok ? luarTheme.ok : luarTheme.warn
                                    font.pixelSize: 13; font.bold: true
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                Label { text: modelData.title; color: luarTheme.fg; font.pixelSize: 13; font.bold: true }
                                Label { text: modelData.detail; color: luarTheme.fgMuted; font.pixelSize: 11; elide: Text.ElideRight; Layout.fillWidth: true }
                            }

                            Rectangle {
                                visible: modelData.action.length > 0
                                implicitWidth: rowActLbl.implicitWidth + 24
                                implicitHeight: 30
                                radius: 15
                                color: rowActArea.containsMouse ? luarTheme.surfaceHover : luarTheme.surface
                                border.color: luarTheme.borderStrong
                                border.width: 1
                                Label {
                                    id: rowActLbl
                                    anchors.centerIn: parent
                                    text: modelData.actionLabel
                                    color: luarTheme.fg
                                    font.pixelSize: 11
                                    font.bold: true
                                }
                                MouseArea {
                                    id: rowActArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        if (modelData.action === "go_dns") optimizerPage.activeSubTab = "dns"
                                        else if (modelData.action === "go_maint") optimizerPage.activeSubTab = "maintenance"
                                        else if (modelData.action === "toggle_dvr") SystemOptimizer.toggleGameDvr()
                                        else SystemOptimizer.applyAction(modelData.action)
                                    }
                                }
                            }
                        }

                        Rectangle {
                            anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right
                            height: 1; color: luarTheme.border
                        }
                    }
                }

                Item { width: 1; height: 22 }

                Label {
                    text: qsTr("Recomendações para este PC (%1)").arg(SystemOptimizer.recommendations.length)
                    color: luarTheme.fg
                    font.pixelSize: 15
                    font.bold: true
                    bottomPadding: 8
                }

                Repeater {
                    model: SystemOptimizer.recommendations

                    delegate: Item {
                        width: parent.width
                        implicitHeight: recRowInner.implicitHeight + 22

                        RowLayout {
                            id: recRowInner
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 12

                            Rectangle {
                                width: 4; height: 28; radius: 2
                                color: optimizerPage.severityColor(modelData.severity)
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Row {
                                    spacing: 8
                                    Label {
                                        text: modelData.title || ""
                                        color: luarTheme.fg; font.pixelSize: 13; font.bold: true
                                    }
                                    Rectangle {
                                        radius: 4; color: luarTheme.surface; border.color: luarTheme.border; border.width: 1
                                        implicitWidth: tagLbl.implicitWidth + 10; implicitHeight: 18
                                        anchors.verticalCenter: parent.verticalCenter
                                        Label {
                                            id: tagLbl; anchors.centerIn: parent
                                            text: modelData.severity === "ok" ? qsTr("Ótimo") : (modelData.severity === "warn" ? qsTr("Atenção") : qsTr("Info"))
                                            color: optimizerPage.severityColor(modelData.severity)
                                            font.pixelSize: 9; font.bold: true
                                        }
                                    }
                                }
                                Label {
                                    text: modelData.detail || ""
                                    color: luarTheme.fgMuted; font.pixelSize: 11; wrapMode: Text.WordWrap; Layout.fillWidth: true
                                }
                            }

                            Button {
                                visible: (modelData.actionId || "").length > 0
                                text: modelData.actionLabel || qsTr("Aplicar")
                                onClicked: SystemOptimizer.applyAction(modelData.actionId)
                            }
                        }

                        Rectangle {
                            anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right
                            height: 1; color: luarTheme.border
                        }
                    }
                }
            }

            // Right card: "Precisa de ajuda?" (matches Vodka screenshot 3!)
            Rectangle {
                Layout.preferredWidth: 278
                Layout.alignment: Qt.AlignTop
                implicitHeight: helpCardCol.implicitHeight + 36
                radius: 14
                color: luarTheme.surface
                border.color: luarTheme.border
                border.width: 1

                Column {
                    id: helpCardCol
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 12

                    Label {
                        text: qsTr("Precisa de ajuda?")
                        color: luarTheme.fg; font.pixelSize: 16; font.bold: true
                    }
                    Label {
                        width: parent.width; wrapMode: Text.WordWrap
                        text: qsTr("Copie o diagnóstico seguro (sem palavras-passe) para partilhar num relato ou verifique se existe nova versão.")
                        color: luarTheme.fgMuted; font.pixelSize: 12; lineHeight: 1.3
                    }

                    Button {
                        width: parent.width
                        text: optimizerPage.diagCopiedLocal ? qsTr("✓ Diagnóstico Copiado") : qsTr("Copiar diagnóstico")
                        onClicked: {
                            SunshineHostManager.copyText(SunshineHostManager.buildDiagnosticsReport())
                            optimizerPage.diagCopiedLocal = true
                            optDiagTimer.restart()
                        }
                    }
                    Button {
                        width: parent.width
                        text: qsTr("Verificar atualizações")
                        onClicked: window.openUpdateCheck()
                    }
                    Button {
                        width: parent.width
                        text: qsTr("Backup do Perfil")
                        onClicked: SunshineHostManager.exportProfileBackup()
                    }
                    Button {
                        width: parent.width
                        text: qsTr("Restaurar Perfil")
                        onClicked: SunshineHostManager.importProfileBackup()
                    }
                }
            }
        }

        // Sub-tab 1b: Desempenho & Rede (real telemetry bridged from Session via LocalGameOverlay)
        Column {
            width: parent.width
            spacing: 16
            visible: optimizerPage.activeSubTab === "telemetry"

            // Card 1: Session Performance Panel
            Rectangle {
                width: parent.width
                implicitHeight: perfCol.implicitHeight + 32
                radius: 14
                color: luarTheme.surface
                border.color: LocalGameOverlay.streamActive ? luarTheme.borderStrong : luarTheme.border
                border.width: 1

                Column {
                    id: perfCol
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 14

                    RowLayout {
                        width: parent.width
                        spacing: 12

                        Column {
                            Layout.fillWidth: true
                            spacing: 2
                            Label {
                                text: qsTr("Desempenho da Sessão")
                                color: luarTheme.fg
                                font.pixelSize: 16
                                font.bold: true
                            }
                            Label {
                                text: qsTr("Métricas reais do descodificador. Valores sem amostra aparecem como «Indisponível».")
                                color: luarTheme.fgMuted
                                font.pixelSize: 11
                            }
                        }

                        Rectangle {
                            radius: 12
                            implicitWidth: sessStateLbl.implicitWidth + 20
                            implicitHeight: 24
                            color: LocalGameOverlay.streamActive ? "#1A4ADE80" : luarTheme.bgElevated
                            border.width: 1
                            border.color: LocalGameOverlay.streamActive ? luarTheme.ok : luarTheme.border
                            Label {
                                id: sessStateLbl
                                anchors.centerIn: parent
                                text: LocalGameOverlay.streamActive ? qsTr("Sessão ativa") : qsTr("Sem sessão ativa")
                                color: LocalGameOverlay.streamActive ? luarTheme.ok : luarTheme.fgMuted
                                font.pixelSize: 11
                                font.bold: true
                            }
                        }
                    }

                    RowLayout {
                        width: parent.width
                        spacing: 16

                        ColumnLayout {
                            Layout.fillWidth: true; spacing: 2
                            Label { text: qsTr("Codec ativo"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                            Label {
                                text: (LocalGameOverlay.streamActive && LocalGameOverlay.streamCodecLabel.length > 0)
                                      ? LocalGameOverlay.streamCodecLabel
                                      : qsTr("Indisponível")
                                color: luarTheme.fg; font.pixelSize: 14; font.bold: true
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true; spacing: 2
                            Label { text: qsTr("Resolução & FPS alvo"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                            Label {
                                text: (LocalGameOverlay.streamActive && LocalGameOverlay.streamResolutionLabel.length > 0)
                                      ? LocalGameOverlay.streamResolutionLabel
                                      : qsTr("Indisponível")
                                color: luarTheme.fg; font.pixelSize: 14; font.bold: true
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true; spacing: 2
                            Label { text: qsTr("Bitrate dinâmico em sessão"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                            Label {
                                text: LocalGameOverlay.streamInBandAbrSupported ? qsTr("Suportado") : qsTr("Não suportado pelo protocolo")
                                color: luarTheme.fgMuted; font.pixelSize: 12; font.bold: true
                            }
                        }
                    }

                    Rectangle { width: parent.width; height: 1; color: luarTheme.border }

                    RowLayout {
                        width: parent.width
                        spacing: 12

                        Rectangle {
                            Layout.fillWidth: true; height: 64; radius: 10
                            color: luarTheme.bgElevated; border.color: luarTheme.border; border.width: 1
                            Column {
                                anchors.left: parent.left; anchors.leftMargin: 12; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                Label { text: qsTr("FPS real"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                                Label {
                                    text: optimizerPage.fmtFps(LocalGameOverlay.streamFps, LocalGameOverlay.streamActive && LocalGameOverlay.streamStatsAvailable)
                                    color: luarTheme.fg; font.pixelSize: 15; font.bold: true
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true; height: 64; radius: 10
                            color: luarTheme.bgElevated; border.color: luarTheme.border; border.width: 1
                            Column {
                                anchors.left: parent.left; anchors.leftMargin: 12; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                Label { text: qsTr("Bitrate atual"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                                Label {
                                    text: optimizerPage.fmtMbps(LocalGameOverlay.streamBitrateMbps, LocalGameOverlay.streamActive && LocalGameOverlay.streamBandwidthAvailable)
                                    color: luarTheme.accent; font.pixelSize: 15; font.bold: true
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true; height: 64; radius: 10
                            color: luarTheme.bgElevated; border.color: luarTheme.border; border.width: 1
                            Column {
                                anchors.left: parent.left; anchors.leftMargin: 12; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                Label { text: qsTr("Bitrate de pico"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                                Label {
                                    text: optimizerPage.fmtMbps(LocalGameOverlay.streamPeakBitrateMbps, LocalGameOverlay.streamActive && LocalGameOverlay.streamBandwidthAvailable)
                                    color: luarTheme.fg; font.pixelSize: 15; font.bold: true
                                }
                            }
                        }
                    }

                    RowLayout {
                        width: parent.width
                        spacing: 12

                        Rectangle {
                            Layout.fillWidth: true; height: 64; radius: 10
                            color: luarTheme.bgElevated; border.color: luarTheme.border; border.width: 1
                            Column {
                                anchors.left: parent.left; anchors.leftMargin: 12; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                Label { text: qsTr("Tempo de descodificação"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                                Label {
                                    text: optimizerPage.fmtMsFloat(LocalGameOverlay.streamDecodeMs, LocalGameOverlay.streamActive && LocalGameOverlay.streamStatsAvailable)
                                    color: luarTheme.fg; font.pixelSize: 15; font.bold: true
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true; height: 64; radius: 10
                            color: luarTheme.bgElevated; border.color: luarTheme.border; border.width: 1
                            Column {
                                anchors.left: parent.left; anchors.leftMargin: 12; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                Label { text: qsTr("Tempo de renderização"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                                Label {
                                    text: optimizerPage.fmtMsFloat(LocalGameOverlay.streamRenderMs, LocalGameOverlay.streamActive && LocalGameOverlay.streamStatsAvailable)
                                    color: luarTheme.fg; font.pixelSize: 15; font.bold: true
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true; height: 64; radius: 10
                            color: luarTheme.bgElevated; border.color: luarTheme.border; border.width: 1
                            Column {
                                anchors.left: parent.left; anchors.leftMargin: 12; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                Label { text: qsTr("Bitrate recomendado"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                                Label {
                                    text: optimizerPage.fmtMbps(LocalGameOverlay.streamRecommendedBitrateMbps, LocalGameOverlay.streamActive)
                                    color: luarTheme.accent; font.pixelSize: 15; font.bold: true
                                }
                            }
                        }
                    }

                    Label {
                        width: parent.width
                        wrapMode: Text.WordWrap
                        color: luarTheme.fgSubtle
                        font.pixelSize: 11
                        text: qsTr("Nota: o protocolo Moonlight/Sunshine fixa o bitrate ao iniciar a sessão (STREAM_CONFIGURATION). O bitrate recomendado é apenas consultivo para ajuste manual ou próxima sessão.")
                    }
                }
            }

            // Card 2: Network Panel
            Rectangle {
                width: parent.width
                implicitHeight: netCol.implicitHeight + 32
                radius: 14
                color: luarTheme.surface
                border.color: luarTheme.border
                border.width: 1

                Column {
                    id: netCol
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 14

                    RowLayout {
                        width: parent.width
                        spacing: 12

                        Column {
                            Layout.fillWidth: true
                            spacing: 2
                            Label {
                                text: qsTr("Rede e Ligação")
                                color: luarTheme.fg
                                font.pixelSize: 16
                                font.bold: true
                            }
                            Label {
                                text: qsTr("Latência, perda de pacotes e endereços detetados neste computador.")
                                color: luarTheme.fgMuted
                                font.pixelSize: 11
                            }
                        }

                        Rectangle {
                            radius: 12
                            implicitWidth: lqLbl.implicitWidth + 20
                            implicitHeight: 24
                            color: luarTheme.bgElevated
                            border.width: 1
                            border.color: optimizerPage.linkQualityColor(LocalGameOverlay.streamLinkQuality, LocalGameOverlay.streamActive)
                            Label {
                                id: lqLbl
                                anchors.centerIn: parent
                                text: qsTr("Qualidade: %1").arg(optimizerPage.fmtLinkQuality(LocalGameOverlay.streamLinkQuality, LocalGameOverlay.streamActive))
                                color: optimizerPage.linkQualityColor(LocalGameOverlay.streamLinkQuality, LocalGameOverlay.streamActive)
                                font.pixelSize: 11
                                font.bold: true
                            }
                        }

                        Button {
                            text: qsTr("Benchmark DNS")
                            onClicked: optimizerPage.activeSubTab = "dns"
                        }
                    }

                    RowLayout {
                        width: parent.width
                        spacing: 12

                        Rectangle {
                            Layout.fillWidth: true; height: 64; radius: 10
                            color: luarTheme.bgElevated; border.color: luarTheme.border; border.width: 1
                            Column {
                                anchors.left: parent.left; anchors.leftMargin: 12; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                Label { text: qsTr("RTT"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                                Label {
                                    text: optimizerPage.fmtMsInt(LocalGameOverlay.streamRttMs, LocalGameOverlay.streamActive && LocalGameOverlay.streamStatsAvailable)
                                    color: luarTheme.fg; font.pixelSize: 15; font.bold: true
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true; height: 64; radius: 10
                            color: luarTheme.bgElevated; border.color: luarTheme.border; border.width: 1
                            Column {
                                anchors.left: parent.left; anchors.leftMargin: 12; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                Label { text: qsTr("Jitter (variância RTT)"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                                Label {
                                    text: optimizerPage.fmtMsInt(LocalGameOverlay.streamRttVarianceMs, LocalGameOverlay.streamActive && LocalGameOverlay.streamStatsAvailable)
                                    color: luarTheme.fg; font.pixelSize: 15; font.bold: true
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true; height: 64; radius: 10
                            color: luarTheme.bgElevated; border.color: luarTheme.border; border.width: 1
                            Column {
                                anchors.left: parent.left; anchors.leftMargin: 12; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                Label { text: qsTr("Packet Loss"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                                Label {
                                    text: optimizerPage.fmtPct(LocalGameOverlay.streamPacketLossPct, LocalGameOverlay.streamActive && LocalGameOverlay.streamStatsAvailable)
                                    color: (LocalGameOverlay.streamActive && LocalGameOverlay.streamStatsAvailable && LocalGameOverlay.streamPacketLossPct >= 2.0)
                                           ? luarTheme.danger
                                           : luarTheme.fg
                                    font.pixelSize: 15; font.bold: true
                                }
                            }
                        }
                    }

                    RowLayout {
                        width: parent.width
                        spacing: 12

                        Rectangle {
                            Layout.fillWidth: true; height: 60; radius: 10
                            color: luarTheme.bgElevated; border.color: luarTheme.border; border.width: 1
                            Column {
                                anchors.left: parent.left; anchors.leftMargin: 12; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                Label { text: qsTr("Tipo de ligação"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                                Label {
                                    text: (SystemOptimizer.networkType && SystemOptimizer.networkType.length > 0)
                                          ? SystemOptimizer.networkType
                                          : qsTr("Indisponível")
                                    color: luarTheme.fg; font.pixelSize: 13; font.bold: true
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true; height: 60; radius: 10
                            color: luarTheme.bgElevated; border.color: luarTheme.border; border.width: 1
                            Column {
                                anchors.left: parent.left; anchors.leftMargin: 12; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                Label { text: qsTr("IP LAN"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                                Label {
                                    text: (SunshineHostManager.localIp && SunshineHostManager.localIp.length > 0)
                                          ? SunshineHostManager.localIp
                                          : qsTr("Indisponível")
                                    color: luarTheme.fg; font.pixelSize: 13; font.bold: true
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true; height: 60; radius: 10
                            color: luarTheme.bgElevated; border.color: luarTheme.border; border.width: 1
                            Column {
                                anchors.left: parent.left; anchors.leftMargin: 12; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                Label { text: qsTr("IP Tailscale"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                                Label {
                                    text: (SunshineHostManager.tailscaleIp && SunshineHostManager.tailscaleIp.length > 0)
                                          ? SunshineHostManager.tailscaleIp
                                          : qsTr("Indisponível")
                                    color: luarTheme.fg; font.pixelSize: 13; font.bold: true
                                }
                            }
                        }
                    }
                }
            }
        }

        // Sub-tab 2: Benchmark DNS
        Rectangle {
            width: parent.width
            visible: optimizerPage.activeSubTab === "dns"
            implicitHeight: dnsCol.implicitHeight + 32
            radius: 14
            color: luarTheme.surface
            border.color: luarTheme.border
            border.width: 1

            Column {
                id: dnsCol
                anchors.fill: parent
                anchors.margins: 16
                spacing: 10

                Label { text: qsTr("Benchmark de DNS Integrado"); color: luarTheme.fg; font.pixelSize: 16; font.bold: true }
                Label { text: qsTr("Mede latência real sem instalar apps externos (como DnsJumper)."); color: luarTheme.fgMuted; font.pixelSize: 12; wrapMode: Text.WordWrap; width: parent.width }

                Repeater {
                    model: SystemOptimizer.dnsResults
                    delegate: Rectangle {
                        width: dnsCol.width
                        height: 38
                        radius: 8
                        color: modelData.best ? luarTheme.surfaceHover : luarTheme.bgElevated
                        border.color: modelData.best ? luarTheme.ok : luarTheme.border
                        border.width: 1
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                            Label { text: modelData.name + " (" + modelData.ip + ")"; color: luarTheme.fg; font.pixelSize: 12; font.bold: modelData.best; Layout.fillWidth: true }
                            Label { visible: modelData.best; text: qsTr("Mais rápido"); color: luarTheme.ok; font.pixelSize: 11; font.bold: true }
                            Label { text: modelData.latencyMs >= 0 ? (modelData.latencyMs + " ms") : qsTr("—"); color: modelData.best ? luarTheme.ok : luarTheme.fgMuted; font.pixelSize: 12; font.bold: true }
                        }
                    }
                }

                Row {
                    spacing: 10
                    Button {
                        text: SystemOptimizer.dnsTesting ? qsTr("A testar…") : qsTr("Testar Latência DNS")
                        enabled: !SystemOptimizer.dnsTesting
                        highlighted: true
                        Material.accent: luarTheme.accent
                        contentItem: Label { text: parent.text; color: parent.enabled ? luarTheme.accentFg : luarTheme.fgSubtle; font.bold: true; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                        onClicked: SystemOptimizer.runDnsBenchmark()
                    }
                    Button {
                        text: qsTr("Limpar Cache DNS")
                        visible: SystemOptimizer.isWindows
                        onClicked: SystemOptimizer.flushDnsCache()
                    }
                }
            }
        }

        // Sub-tab 3: Manutenção Segura
        Rectangle {
            width: parent.width
            visible: optimizerPage.activeSubTab === "maintenance"
            implicitHeight: maintCol.implicitHeight + 32
            radius: 14
            color: luarTheme.surface
            border.color: luarTheme.border
            border.width: 1

            Column {
                id: maintCol
                anchors.fill: parent
                anchors.margins: 16
                spacing: 12

                Label { text: qsTr("Manutenção Segura"); color: luarTheme.fg; font.pixelSize: 16; font.bold: true }
                Rectangle {
                    width: parent.width
                    implicitHeight: tempInfoCol.implicitHeight + 20
                    radius: 10
                    color: luarTheme.bgElevated
                    border.color: luarTheme.border
                    border.width: 1
                    Column {
                        id: tempInfoCol
                        anchors.fill: parent; anchors.margins: 10; spacing: 4
                        Label { text: qsTr("Temporários (%TEMP%): %1 MB").arg(SystemOptimizer.tempSizeMb.toFixed(1)); color: luarTheme.fg; font.pixelSize: 13; font.bold: true }
                        Label { text: qsTr("Remove apenas ficheiros antigos (>5 min) desbloqueados. Nunca apaga a Reciclagem, jogos ou documentos."); color: luarTheme.fgMuted; font.pixelSize: 11; wrapMode: Text.WordWrap; width: parent.width }
                    }
                }
                Flow {
                    width: parent.width; spacing: 10
                    Button {
                        text: SystemOptimizer.cleaningTemp ? qsTr("A limpar…") : qsTr("Limpar Temporários")
                        enabled: !SystemOptimizer.cleaningTemp
                        highlighted: true
                        Material.accent: luarTheme.accent
                        contentItem: Label { text: parent.text; color: parent.enabled ? luarTheme.accentFg : luarTheme.fgSubtle; font.bold: true; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                        onClicked: SystemOptimizer.cleanSafeTempFiles()
                    }
                    Button {
                        text: SystemOptimizer.gameDvrDisabled ? qsTr("Reativar Game DVR") : qsTr("Desativar Game DVR")
                        visible: SystemOptimizer.isWindows
                        onClicked: SystemOptimizer.toggleGameDvr()
                    }
                    Button {
                        text: qsTr("Criar Ponto de Restauro (Windows)")
                        visible: SystemOptimizer.isWindows
                        onClicked: SystemOptimizer.openRestorePointDialog()
                    }
                }
            }
        }
    }
}
