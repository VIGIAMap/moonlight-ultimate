import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Layouts 1.2
import QtQuick.Controls.Material 2.2

import SystemOptimizer 1.0

Flickable {
    id: optimizerPage
    objectName: qsTr("Otimizador PC")

    boundsBehavior: Flickable.OvershootBounds
    clip: true
    contentWidth: width
    contentHeight: contentColumn.implicitHeight + 48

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

    ScrollBar.vertical: ScrollBar {
        anchors {
            right: parent.right
            rightMargin: 2
        }
    }

    Column {
        id: contentColumn
        width: Math.min(parent.width - 40, 960)
        x: 20
        y: 16
        spacing: 14

        // Header card
        Rectangle {
            width: parent.width
            implicitHeight: headerLayout.implicitHeight + 28
            radius: 14
            color: luarTheme.surface
            border.color: luarTheme.border
            border.width: 1

            Column {
                id: headerLayout
                anchors.fill: parent
                anchors.margins: 14
                spacing: 12

                RowLayout {
                    width: parent.width
                    spacing: 12

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3

                        Label {
                            text: qsTr("Otimizador PC & Modo Jogo Seguro")
                            color: luarTheme.fg
                            font.pixelSize: 18
                            font.bold: true
                            wrapMode: Text.WordWrap
                        }
                        Label {
                            text: qsTr("Deteção automática do hardware de cada PC da comunidade — 100% nativo, sem executáveis de terceiros e reversível em 1 clique.")
                            color: luarTheme.fgMuted
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }

                    Button {
                        text: SystemOptimizer.scanning ? qsTr("A analisar…") : qsTr("Reanalisar PC")
                        enabled: !SystemOptimizer.scanning
                        onClicked: SystemOptimizer.refreshProfile()
                    }

                    Button {
                        text: SystemOptimizer.gameBoostActive ? qsTr("Modo Jogo: ATIVO") : qsTr("Ativar Modo Jogo")
                        highlighted: true
                        contentItem: Label {
                            text: parent.text
                            color: parent.enabled ? luarTheme.accentFg : luarTheme.fgSubtle
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: SystemOptimizer.setGameBoostActive(!SystemOptimizer.gameBoostActive)
                    }
                }

                // Health summary strip
                Rectangle {
                    width: parent.width
                    implicitHeight: summaryRow.implicitHeight + 16
                    radius: 10
                    color: luarTheme.bgElevated
                    border.color: luarTheme.borderStrong
                    border.width: 1

                    RowLayout {
                        id: summaryRow
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 12

                        Rectangle {
                            width: 74
                            height: 36
                            radius: 8
                            color: optimizerPage.scoreColor(SystemOptimizer.healthScore)

                            Label {
                                anchors.centerIn: parent
                                text: SystemOptimizer.healthScore + "/100"
                                color: "#0B1118"
                                font.pixelSize: 14
                                font.bold: true
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Label {
                                text: SystemOptimizer.profileSummary.length > 0
                                      ? SystemOptimizer.profileSummary
                                      : qsTr("A identificar perfil deste PC…")
                                color: luarTheme.fg
                                font.pixelSize: 13
                                font.bold: true
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Label {
                                text: SystemOptimizer.statusMessage
                                color: luarTheme.fgMuted
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }
                    }
                }
            }
        }

        // Detected hardware cards (2x3 responsive grid)
        GridLayout {
            width: parent.width
            columns: parent.width >= 740 ? 3 : (parent.width >= 480 ? 2 : 1)
            columnSpacing: 12
            rowSpacing: 12

            // Card 1: OS & CPU
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 112
                radius: 12
                color: luarTheme.surface
                border.color: luarTheme.border
                border.width: 1
                Column {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 4
                    Label { text: qsTr("SISTEMA & PROCESSADOR"); color: luarTheme.accent; font.pixelSize: 10; font.bold: true }
                    Label { text: SystemOptimizer.osName; color: luarTheme.fg; font.pixelSize: 12; font.bold: true; width: parent.width; elide: Text.ElideRight }
                    Label { text: SystemOptimizer.cpuName; color: luarTheme.fgMuted; font.pixelSize: 11; width: parent.width; elide: Text.ElideRight }
                    Label { text: qsTr("%1 threads lógicas").arg(SystemOptimizer.cpuThreads); color: luarTheme.fgSubtle; font.pixelSize: 11 }
                }
            }

            // Card 2: GPU & Encoder
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 112
                radius: 12
                color: luarTheme.surface
                border.color: luarTheme.border
                border.width: 1
                Column {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 4
                    Label { text: qsTr("PLACA GRÁFICA & ENCODER"); color: luarTheme.accent; font.pixelSize: 10; font.bold: true }
                    Label { text: SystemOptimizer.gpuName; color: luarTheme.fg; font.pixelSize: 12; font.bold: true; width: parent.width; elide: Text.ElideRight }
                    Label { text: qsTr("Recomendado: %1").arg(SystemOptimizer.recommendedEncoder); color: luarTheme.ok; font.pixelSize: 11; font.bold: true }
                    Label {
                        text: SystemOptimizer.isWindows
                              ? (SystemOptimizer.hagsEnabled ? qsTr("HAGS: Ativo") : qsTr("HAGS: Desativado / Padrão"))
                              : qsTr("Aceleração gerida pelo sistema")
                        color: luarTheme.fgSubtle
                        font.pixelSize: 11
                    }
                }
            }

            // Card 3: RAM & Disk
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 112
                radius: 12
                color: luarTheme.surface
                border.color: luarTheme.border
                border.width: 1
                Column {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 4
                    Label { text: qsTr("MEMÓRIA & ARMAZENAMENTO"); color: luarTheme.accent; font.pixelSize: 10; font.bold: true }
                    Label {
                        text: qsTr("%1 GB RAM total").arg(SystemOptimizer.ramTotalGb.toFixed(1))
                        color: luarTheme.fg
                        font.pixelSize: 12
                        font.bold: true
                    }
                    Label {
                        text: qsTr("%1 GB livres agora").arg(SystemOptimizer.ramFreeGb.toFixed(1))
                        color: luarTheme.fgMuted
                        font.pixelSize: 11
                    }
                    Label {
                        text: qsTr("Disco: %1 GB livres de %2 GB")
                              .arg(SystemOptimizer.diskFreeGb.toFixed(0))
                              .arg(SystemOptimizer.diskTotalGb.toFixed(0))
                        color: luarTheme.fgSubtle
                        font.pixelSize: 11
                    }
                }
            }

            // Card 4: Power
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 112
                radius: 12
                color: luarTheme.surface
                border.color: luarTheme.border
                border.width: 1
                Column {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 4
                    Label { text: qsTr("ENERGIA & PERFIL"); color: luarTheme.accent; font.pixelSize: 10; font.bold: true }
                    Label { text: SystemOptimizer.powerPlanName; color: luarTheme.fg; font.pixelSize: 12; font.bold: true; width: parent.width; elide: Text.ElideRight }
                    Label {
                        text: SystemOptimizer.isLaptop
                              ? (SystemOptimizer.onBattery ? qsTr("Portátil em Bateria") : qsTr("Portátil ligado à Tomada"))
                              : qsTr("Desktop ligado à Tomada")
                        color: SystemOptimizer.onBattery ? luarTheme.warn : luarTheme.ok
                        font.pixelSize: 11
                    }
                    Label {
                        text: SystemOptimizer.gameBoostActive
                              ? qsTr("Prioridade: AboveNormal")
                              : qsTr("Prioridade: Normal (padrão)")
                        color: luarTheme.fgSubtle
                        font.pixelSize: 11
                    }
                }
            }

            // Card 5: Network
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 112
                radius: 12
                color: luarTheme.surface
                border.color: luarTheme.border
                border.width: 1
                Column {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 4
                    Label { text: qsTr("REDE & STREAMING"); color: luarTheme.accent; font.pixelSize: 10; font.bold: true }
                    Label {
                        text: SystemOptimizer.networkType
                        color: luarTheme.fg
                        font.pixelSize: 12
                        font.bold: true
                    }
                    Label {
                        text: SystemOptimizer.networkType === "Ethernet"
                              ? qsTr("Cabo ideal para baixa latência")
                              : qsTr("Usa 5 GHz ou cabo se possível")
                        color: SystemOptimizer.networkType === "Ethernet" ? luarTheme.ok : luarTheme.warn
                        font.pixelSize: 11
                    }
                    Label {
                        text: qsTr("DNS testável logo abaixo")
                        color: luarTheme.fgSubtle
                        font.pixelSize: 11
                    }
                }
            }

            // Card 6: Windows Gaming flags
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 112
                radius: 12
                color: luarTheme.surface
                border.color: luarTheme.border
                border.width: 1
                Column {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 4
                    Label { text: qsTr("MODO GAMING DO WINDOWS"); color: luarTheme.accent; font.pixelSize: 10; font.bold: true }
                    Label {
                        text: SystemOptimizer.isWindows
                              ? (SystemOptimizer.gameModeEnabled ? qsTr("Modo de Jogo: Ativo") : qsTr("Modo de Jogo: Desativado"))
                              : qsTr("Modo específico do Windows")
                        color: luarTheme.fg
                        font.pixelSize: 12
                        font.bold: true
                    }
                    Label {
                        text: SystemOptimizer.isWindows
                              ? (SystemOptimizer.gameDvrDisabled ? qsTr("Game DVR: Desativado") : qsTr("Game DVR: Ativo"))
                              : qsTr("Perfil seguro multiplataforma")
                        color: (SystemOptimizer.isWindows && !SystemOptimizer.gameDvrDisabled) ? luarTheme.warn : luarTheme.ok
                        font.pixelSize: 11
                    }
                    Label {
                        text: qsTr("Ajustes apenas em HKCU (sem admin)")
                        color: luarTheme.fgSubtle
                        font.pixelSize: 11
                    }
                }
            }
        }

        // Dynamic Recommendations section
        Rectangle {
            width: parent.width
            implicitHeight: recColumn.implicitHeight + 28
            radius: 14
            color: luarTheme.surface
            border.color: luarTheme.border
            border.width: 1

            Column {
                id: recColumn
                anchors.fill: parent
                anchors.margins: 14
                spacing: 8

                Label {
                    text: qsTr("Recomendações para este PC (%1)").arg(SystemOptimizer.recommendations.length)
                    color: luarTheme.fg
                    font.pixelSize: 15
                    font.bold: true
                }

                Repeater {
                    model: SystemOptimizer.recommendations

                    delegate: Rectangle {
                        width: recColumn.width
                        implicitHeight: recRow.implicitHeight + 16
                        radius: 10
                        color: luarTheme.bgElevated
                        border.color: luarTheme.border
                        border.width: 1

                        Rectangle {
                            width: 4
                            height: parent.height - 12
                            anchors.left: parent.left
                            anchors.leftMargin: 6
                            anchors.verticalCenter: parent.verticalCenter
                            radius: 2
                            color: optimizerPage.severityColor(modelData.severity)
                        }

                        RowLayout {
                            id: recRow
                            anchors.fill: parent
                            anchors.leftMargin: 20
                            anchors.rightMargin: 10
                            anchors.topMargin: 8
                            anchors.bottomMargin: 8
                            spacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Label {
                                    text: modelData.title || ""
                                    color: luarTheme.fg
                                    font.pixelSize: 12
                                    font.bold: true
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                                Label {
                                    text: modelData.detail || ""
                                    color: luarTheme.fgMuted
                                    font.pixelSize: 11
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }

                            Button {
                                visible: (modelData.actionId || "").length > 0
                                text: modelData.actionLabel || qsTr("Aplicar")
                                highlighted: modelData.severity === "warn"
                                contentItem: Label {
                                    text: parent.text
                                    color: parent.highlighted
                                           ? (parent.enabled ? luarTheme.accentFg : luarTheme.fgSubtle)
                                           : (parent.enabled ? luarTheme.fg : luarTheme.fgSubtle)
                                    font.bold: parent.highlighted
                                    font.pixelSize: 11
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                onClicked: SystemOptimizer.applyAction(modelData.actionId)
                            }
                        }
                    }
                }
            }
        }

        // Bottom tools row: DNS Benchmark + Safe Maintenance
        GridLayout {
            width: parent.width
            columns: parent.width >= 680 ? 2 : 1
            columnSpacing: 12
            rowSpacing: 12

            // DNS Benchmark card
            Rectangle {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                implicitHeight: dnsCol.implicitHeight + 28
                radius: 14
                color: luarTheme.surface
                border.color: luarTheme.border
                border.width: 1

                Column {
                    id: dnsCol
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 8

                    Label {
                        text: qsTr("Benchmark de DNS Integrado")
                        color: luarTheme.fg
                        font.pixelSize: 15
                        font.bold: true
                    }
                    Label {
                        text: qsTr("Mede latência real sem instalar apps externos (como DnsJumper).")
                        color: luarTheme.fgMuted
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        width: parent.width
                    }

                    Repeater {
                        model: SystemOptimizer.dnsResults

                        delegate: Rectangle {
                            width: dnsCol.width
                            height: 32
                            radius: 7
                            color: modelData.best ? luarTheme.surfaceHover : luarTheme.bgElevated
                            border.color: modelData.best ? luarTheme.ok : luarTheme.border
                            border.width: 1

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10

                                Label {
                                    text: modelData.name + " (" + modelData.ip + ")"
                                    color: luarTheme.fg
                                    font.pixelSize: 11
                                    font.bold: modelData.best
                                    Layout.fillWidth: true
                                }
                                Label {
                                    visible: modelData.best
                                    text: qsTr("Mais rápido")
                                    color: luarTheme.ok
                                    font.pixelSize: 10
                                    font.bold: true
                                }
                                Label {
                                    text: modelData.latencyMs >= 0
                                          ? (modelData.latencyMs + " ms")
                                          : qsTr("—")
                                    color: modelData.best ? luarTheme.ok : luarTheme.fgMuted
                                    font.pixelSize: 11
                                    font.bold: true
                                }
                            }
                        }
                    }

                    RowLayout {
                        width: parent.width
                        spacing: 8

                        Button {
                            text: SystemOptimizer.dnsTesting ? qsTr("A testar…") : qsTr("Testar Latência DNS")
                            enabled: !SystemOptimizer.dnsTesting
                            highlighted: true
                            contentItem: Label {
                                text: parent.text
                                color: parent.enabled ? luarTheme.accentFg : luarTheme.fgSubtle
                                font.bold: true
                                font.pixelSize: 11
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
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

            // Safe Maintenance card
            Rectangle {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                implicitHeight: maintCol.implicitHeight + 28
                radius: 14
                color: luarTheme.surface
                border.color: luarTheme.border
                border.width: 1

                Column {
                    id: maintCol
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    Label {
                        text: qsTr("Manutenção Segura")
                        color: luarTheme.fg
                        font.pixelSize: 15
                        font.bold: true
                    }

                    Rectangle {
                        width: parent.width
                        implicitHeight: tempInfoCol.implicitHeight + 16
                        radius: 9
                        color: luarTheme.bgElevated
                        border.color: luarTheme.border
                        border.width: 1

                        Column {
                            id: tempInfoCol
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 4

                            Label {
                                text: qsTr("Temporários (%TEMP%): %1 MB").arg(SystemOptimizer.tempSizeMb.toFixed(1))
                                color: luarTheme.fg
                                font.pixelSize: 12
                                font.bold: true
                            }
                            Label {
                                text: qsTr("Remove apenas ficheiros antigos (>5 min) desbloqueados. Nunca apaga a Reciclagem, jogos ou documentos.")
                                color: luarTheme.fgMuted
                                font.pixelSize: 11
                                wrapMode: Text.WordWrap
                                width: parent.width
                            }
                        }
                    }

                    RowLayout {
                        width: parent.width
                        spacing: 8

                        Button {
                            text: SystemOptimizer.cleaningTemp ? qsTr("A limpar…") : qsTr("Limpar Temporários")
                            enabled: !SystemOptimizer.cleaningTemp
                            onClicked: SystemOptimizer.cleanSafeTempFiles()
                        }

                        Button {
                            text: SystemOptimizer.gameDvrDisabled ? qsTr("Reativar Game DVR") : qsTr("Desativar Game DVR")
                            visible: SystemOptimizer.isWindows
                            onClicked: SystemOptimizer.toggleGameDvr()
                        }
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
