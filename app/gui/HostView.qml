import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Layouts 1.2
import QtQuick.Controls.Material 2.2

import SunshineHostManager 1.0
import SystemProperties 1.0

Flickable {
    id: hostPage
    objectName: qsTr("Partilhar este PC (Host)")

    boundsBehavior: Flickable.OvershootBounds
    clip: true
    contentWidth: width
    contentHeight: contentColumn.implicitHeight + 48

    property bool lanCopied: false
    property bool tailscaleCopied: false

    Component.onCompleted: SunshineHostManager.refreshStatus()

    Timer {
        id: copyResetTimer
        interval: 2000
        onTriggered: {
            hostPage.lanCopied = false
            hostPage.tailscaleCopied = false
        }
    }

    ScrollBar.vertical: ScrollBar {
        anchors {
            right: parent.right
            rightMargin: 2
        }
    }

    Column {
        id: contentColumn
        width: Math.min(parent.width - 40, 860)
        x: 20
        y: 16
        spacing: 16

        // Card 1: Sunshine sidecar host status and controls
        Rectangle {
            width: parent.width
            implicitHeight: statusLayout.implicitHeight + 32
            radius: 12
            color: "#12202E"
            border.color: SunshineHostManager.running ? "#27C58B" : "#1C3443"
            border.width: 1

            Column {
                id: statusLayout
                anchors.fill: parent
                anchors.margins: 16
                spacing: 12

                Row {
                    spacing: 12

                    Rectangle {
                        width: 12
                        height: 12
                        radius: 6
                        anchors.verticalCenter: parent.verticalCenter
                        color: SunshineHostManager.running
                               ? "#27C58B"
                               : (SunshineHostManager.installed ? "#F5A623" : "#71899A")
                    }

                    Label {
                        text: SunshineHostManager.running
                              ? qsTr("Partilha Ativa (Host Online)")
                              : (SunshineHostManager.installed
                                 ? qsTr("Host Parado")
                                 : qsTr("Sunshine não instalado"))
                        color: "#EAF2F8"
                        font.pixelSize: 18
                        font.bold: true
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }

                Label {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: SunshineHostManager.statusText
                    color: "#9FB2C2"
                    font.pixelSize: 13
                }

                Label {
                    width: parent.width
                    visible: SunshineHostManager.executablePath.length > 0
                    elide: Text.ElideMiddle
                    text: qsTr("Executável: %1").arg(SunshineHostManager.executablePath)
                    color: "#71899A"
                    font.pixelSize: 11
                }

                Flow {
                    width: parent.width
                    spacing: 10

                    Button {
                        text: qsTr("Iniciar Partilha")
                        enabled: !SunshineHostManager.busy && SunshineHostManager.installed && !SunshineHostManager.running
                        highlighted: true
                        Material.accent: "#35D6E8"
                        onClicked: SunshineHostManager.startHost()
                    }

                    Button {
                        text: qsTr("Parar Partilha")
                        enabled: !SunshineHostManager.busy && SunshineHostManager.running
                        onClicked: SunshineHostManager.stopHost()
                    }

                    Button {
                        text: qsTr("Atualizar Estado")
                        enabled: !SunshineHostManager.busy
                        onClicked: SunshineHostManager.refreshStatus()
                    }

                    Button {
                        text: qsTr("Painel PIN / Apps (localhost:47990)")
                        enabled: SunshineHostManager.webUiReachable || SunshineHostManager.running
                        onClicked: SunshineHostManager.openWebUi()
                    }

                    Button {
                        text: qsTr("Baixar Sunshine")
                        visible: !SunshineHostManager.installed
                        highlighted: true
                        Material.accent: "#35D6E8"
                        onClicked: SunshineHostManager.openInstallPage()
                    }
                }
            }
        }

        // Card 2: Connecting from Android (Luar Play) or another PC
        Rectangle {
            width: parent.width
            implicitHeight: networkLayout.implicitHeight + 32
            radius: 12
            color: "#12202E"
            border.color: "#1C3443"
            border.width: 1

            Column {
                id: networkLayout
                anchors.fill: parent
                anchors.margins: 16
                spacing: 12

                Label {
                    text: qsTr("Ligar Telemóvel (Luar Play Android) ou Outro PC")
                    color: "#35D6E8"
                    font.pixelSize: 15
                    font.bold: true
                }

                // Local LAN IP row
                Row {
                    width: parent.width
                    spacing: 12

                    Column {
                        width: parent.width - copyLanBtn.width - 12
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2

                        Label {
                            text: qsTr("Rede Local (LAN)")
                            color: "#7F98A9"
                            font.pixelSize: 11
                            font.bold: true
                        }
                        Label {
                            text: SunshineHostManager.localIp.length > 0
                                  ? SunshineHostManager.localIp
                                  : qsTr("Sem endereço IPv4 detetado")
                            color: "#EAF2F8"
                            font.pixelSize: 15
                            font.bold: true
                        }
                    }

                    Button {
                        id: copyLanBtn
                        text: hostPage.lanCopied ? qsTr("Copiado!") : qsTr("Copiar IP")
                        enabled: SunshineHostManager.localIp.length > 0
                        onClicked: {
                            SunshineHostManager.copyText(SunshineHostManager.localIp)
                            hostPage.lanCopied = true
                            hostPage.tailscaleCopied = false
                            copyResetTimer.restart()
                        }
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 1
                    color: "#1C3443"
                }

                // Tailscale remote access row
                Row {
                    width: parent.width
                    spacing: 12

                    Column {
                        width: parent.width - tailscaleBtn.width - 12
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2

                        Label {
                            text: qsTr("Acesso Remoto sem abrir portas (Tailscale)")
                            color: SunshineHostManager.tailscaleIp.length > 0 ? "#27C58B" : "#7F98A9"
                            font.pixelSize: 11
                            font.bold: true
                        }
                        Label {
                            width: parent.width
                            wrapMode: Text.WordWrap
                            text: SunshineHostManager.tailscaleIp.length > 0
                                  ? SunshineHostManager.tailscaleIp
                                  : qsTr("Instale o Tailscale (grátis) neste PC e no telemóvel para jogar fora de casa sem configurar o router nem pagar servidores relay.")
                            color: SunshineHostManager.tailscaleIp.length > 0 ? "#EAF2F8" : "#9FB2C2"
                            font.pixelSize: SunshineHostManager.tailscaleIp.length > 0 ? 15 : 12
                            font.bold: SunshineHostManager.tailscaleIp.length > 0
                        }
                    }

                    Button {
                        id: tailscaleBtn
                        text: SunshineHostManager.tailscaleIp.length > 0
                              ? (hostPage.tailscaleCopied ? qsTr("Copiado!") : qsTr("Copiar IP Tailscale"))
                              : qsTr("Instalar Tailscale (Grátis)")
                        onClicked: {
                            if (SunshineHostManager.tailscaleIp.length > 0) {
                                SunshineHostManager.copyText(SunshineHostManager.tailscaleIp)
                                hostPage.tailscaleCopied = true
                                hostPage.lanCopied = false
                                copyResetTimer.restart()
                            } else {
                                SunshineHostManager.openTailscalePage()
                            }
                        }
                    }
                }
            }
        }

        // Card 3: Free, GPLv3 & community support
        Rectangle {
            width: parent.width
            implicitHeight: communityLayout.implicitHeight + 32
            radius: 12
            color: "#12202E"
            border.color: "#1C3443"
            border.width: 1

            Column {
                id: communityLayout
                anchors.fill: parent
                anchors.margins: 16
                spacing: 10

                Label {
                    text: qsTr("100% Gratuito, Open-Source (GPLv3) e Comunidade")
                    color: "#EAF2F8"
                    font.pixelSize: 15
                    font.bold: true
                }

                Label {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: qsTr("Construído sobre os projetos open-source Moonlight e Sunshine sob licença GPLv3 — sem planos pagos, sem anúncios e sem funcionalidades bloqueadas.")
                    color: "#9FB2C2"
                    font.pixelSize: 12
                }

                Button {
                    text: qsTr("Apoiar o Projeto / GitHub")
                    onClicked: SunshineHostManager.openSupportPage()
                }
            }
        }
    }
}
