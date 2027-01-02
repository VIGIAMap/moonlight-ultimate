import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Layouts 1.2
import QtQuick.Controls.Material 2.2

import SunshineHostManager 1.0
import IdeCompanion 1.0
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
    property bool vpnCopied: false
    property bool publicIpCopied: false
    property bool inviteCopied: false
    property bool hostDiagCopied: false
    property bool idePinCopied: false
    property bool ideFpCopied: false
    property string credsFeedback: ""
    property bool credsOk: false

    function maybeAutoFetchApps() {
        if (SunshineHostManager.running && SunshineHostManager.hasSavedCredentials &&
            SunshineHostManager.hostApps.length === 0) {
            SunshineHostManager.fetchSunshineApps("", "")
        }
    }

    function syncExternalHostField() {
        if (typeof externalHostField !== "undefined" && externalHostField &&
            !externalHostField.activeFocus &&
            externalHostField.text !== SunshineHostManager.customExternalHost) {
            externalHostField.text = SunshineHostManager.customExternalHost
        }
    }

    Component.onCompleted: {
        SunshineHostManager.refreshStatus()
        SunshineHostManager.checkNetworkAndFirewall()
        if (SunshineHostManager.savedUsername.length > 0) {
            sunshineUserField.text = SunshineHostManager.savedUsername
        }
        externalHostField.text = SunshineHostManager.customExternalHost
        SunshineHostManager.runningChanged.connect(hostPage.maybeAutoFetchApps)
        SunshineHostManager.customExternalHostChanged.connect(hostPage.syncExternalHostField)
        hostPage.maybeAutoFetchApps()
    }

    Component.onDestruction: {
        SunshineHostManager.runningChanged.disconnect(hostPage.maybeAutoFetchApps)
        SunshineHostManager.customExternalHostChanged.disconnect(hostPage.syncExternalHostField)
    }

    Timer {
        id: copyResetTimer
        interval: 2000
        onTriggered: {
            hostPage.lanCopied = false
            hostPage.tailscaleCopied = false
            hostPage.vpnCopied = false
            hostPage.publicIpCopied = false
            hostPage.inviteCopied = false
            hostPage.hostDiagCopied = false
            hostPage.idePinCopied = false
            hostPage.ideFpCopied = false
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
        width: Math.min(parent.width - 56, 1080)
        x: Math.max(28, Math.floor((parent.width - width) / 2))
        y: 20
        spacing: 16

        // Card 0: Guided 4-step Host Setup Checklist
        Rectangle {
            id: checklistCard
            width: parent.width
            implicitHeight: checklistLayout.implicitHeight + 28
            radius: 12
            color: luarTheme.bgElevated
            border.color: readyCount === 4 ? luarTheme.ok : luarTheme.border
            border.width: 1

            property bool step1Ok: SunshineHostManager.running
            property bool step2Ok: SunshineHostManager.hasSavedCredentials
            property bool step3Ok: SunshineHostManager.hostApps.length > 0
            property bool step4Ok: SunshineHostManager.localIp.length > 0 || SunshineHostManager.tailscaleIp.length > 0
            property int readyCount: (step1Ok ? 1 : 0) + (step2Ok ? 1 : 0) + (step3Ok ? 1 : 0) + (step4Ok ? 1 : 0)

            Column {
                id: checklistLayout
                anchors.fill: parent
                anchors.margins: 14
                spacing: 10

                RowLayout {
                    width: parent.width
                    spacing: 10

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Checklist do Host")
                        color: luarTheme.accent
                        font.pixelSize: 15
                        font.bold: true
                    }

                    Rectangle {
                        radius: 10
                        color: luarTheme.surface
                        border.color: checklistCard.readyCount === 4 ? luarTheme.ok : luarTheme.borderStrong
                        border.width: 1
                        implicitWidth: readyLabel.implicitWidth + 16
                        implicitHeight: 24

                        Label {
                            id: readyLabel
                            anchors.centerIn: parent
                            text: qsTr("%1/4 prontos").arg(checklistCard.readyCount)
                            color: checklistCard.readyCount === 4 ? luarTheme.ok : luarTheme.fg
                            font.pixelSize: 11
                            font.bold: true
                        }
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 6
                    radius: 3
                    color: luarTheme.border

                    Rectangle {
                        height: parent.height
                        radius: 3
                        width: parent.width * (checklistCard.readyCount / 4.0)
                        color: checklistCard.readyCount === 4 ? luarTheme.ok : luarTheme.accent
                    }
                }

                Repeater {
                    model: [
                        { ok: checklistCard.step1Ok, title: qsTr("1. Sunshine ativo (porta 47989)"), status: checklistCard.step1Ok ? qsTr("Online") : qsTr("Parado") },
                        { ok: checklistCard.step2Ok, title: qsTr("2. Credenciais guardadas (DPAPI)"), status: checklistCard.step2Ok ? qsTr("OK") : qsTr("Configurar") },
                        { ok: checklistCard.step3Ok, title: qsTr("3. Apps e capas sincronizadas"), status: checklistCard.step3Ok ? qsTr("%1 app(s)").arg(SunshineHostManager.hostApps.length) : qsTr("Carregar") },
                        { ok: checklistCard.step4Ok, title: qsTr("4. Rede pronta (LAN / Tailscale)"), status: SunshineHostManager.tailscaleIp.length > 0 ? qsTr("LAN + Tailscale") : (SunshineHostManager.localIp.length > 0 ? qsTr("LAN") : qsTr("Sem IP")) }
                    ]

                    delegate: RowLayout {
                        width: checklistLayout.width
                        spacing: 8

                        Rectangle {
                            Layout.preferredWidth: 10
                            Layout.preferredHeight: 10
                            radius: 5
                            color: modelData.ok ? luarTheme.ok : luarTheme.warn
                        }

                        Label {
                            Layout.fillWidth: true
                            text: modelData.title
                            color: modelData.ok ? luarTheme.fg : luarTheme.fgMuted
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }

                        Label {
                            text: modelData.status
                            color: modelData.ok ? luarTheme.ok : luarTheme.fgSubtle
                            font.pixelSize: 11
                            font.bold: modelData.ok
                        }
                    }
                }
            }
        }

        // Card 1: Sunshine sidecar host status and controls
        Rectangle {
            width: parent.width
            implicitHeight: statusLayout.implicitHeight + 32
            radius: 12
            color: luarTheme.surface
            border.color: SunshineHostManager.running ? luarTheme.ok : luarTheme.border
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
                               ? luarTheme.ok
                               : (SunshineHostManager.installed ? luarTheme.warn : luarTheme.fgSubtle)
                    }

                    Label {
                        text: SunshineHostManager.running
                              ? qsTr("Partilha Ativa (Host Online)")
                              : (SunshineHostManager.installed
                                 ? qsTr("Host Parado")
                                 : qsTr("Sunshine não instalado"))
                        color: luarTheme.fg
                        font.pixelSize: 18
                        font.bold: true
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }

                Label {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: SunshineHostManager.statusText
                    color: luarTheme.fgMuted
                    font.pixelSize: 13
                }

                Label {
                    width: parent.width
                    visible: SunshineHostManager.executablePath.length > 0
                    elide: Text.ElideMiddle
                    text: qsTr("Executável: %1").arg(SunshineHostManager.executablePath)
                    color: luarTheme.fgSubtle
                    font.pixelSize: 11
                }

                Flow {
                    width: parent.width
                    spacing: 10

                    Button {
                        text: qsTr("Iniciar Partilha")
                        enabled: !SunshineHostManager.busy && SunshineHostManager.installed && !SunshineHostManager.running
                        highlighted: true
                        Material.accent: luarTheme.accent
                        contentItem: Label {
                            text: parent.text
                            color: parent.enabled ? luarTheme.accentFg : luarTheme.fgSubtle
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: SunshineHostManager.startHost()
                    }

                    Button {
                        text: qsTr("Parar Partilha")
                        enabled: !SunshineHostManager.busy && SunshineHostManager.running
                        onClicked: SunshineHostManager.stopHost()
                    }

                    Button {
                        text: qsTr("Reiniciar Limpo")
                        enabled: !SunshineHostManager.busy && SunshineHostManager.installed
                        onClicked: SunshineHostManager.restartHostClean()
                    }

                    Button {
                        text: qsTr("Cortar Sessão Atual")
                        enabled: SunshineHostManager.running
                        onClicked: SunshineHostManager.terminateCurrentHostSession(sunshineUserField.text, sunshinePassField.text)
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
                        text: hostPage.hostDiagCopied ? qsTr("Diagnóstico Copiado!") : qsTr("Copiar Diagnóstico")
                        onClicked: {
                            SunshineHostManager.copyText(SunshineHostManager.buildDiagnosticsReport())
                            hostPage.hostDiagCopied = true
                            copyResetTimer.restart()
                        }
                    }

                    Button {
                        text: qsTr("Baixar Sunshine")
                        visible: !SunshineHostManager.installed
                        highlighted: true
                        Material.accent: luarTheme.accent
                        contentItem: Label {
                            text: parent.text
                            color: parent.enabled ? luarTheme.accentFg : luarTheme.fgSubtle
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: SunshineHostManager.openInstallPage()
                    }
                }

                Label {
                    width: parent.width
                    visible: SunshineHostManager.hostActionFeedback.length > 0
                    wrapMode: Text.WordWrap
                    text: SunshineHostManager.hostActionFeedback
                    color: luarTheme.accent
                    font.pixelSize: 12
                }
            }
        }

        // Card 1b: Optional Sunshine + Tailscale installer/updater (always latest official release)
        Rectangle {
            width: parent.width
            implicitHeight: compLayout.implicitHeight + 32
            radius: 12
            color: luarTheme.surface
            border.color: luarTheme.border
            border.width: 1

            Column {
                id: compLayout
                anchors.fill: parent
                anchors.margins: 16
                spacing: 10

                RowLayout {
                    width: parent.width
                    spacing: 10
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Instalar / Atualizar Sunshine & Tailscale (Última Versão)")
                        color: luarTheme.accent
                        font.pixelSize: 15
                        font.bold: true
                        wrapMode: Text.WordWrap
                    }
                    Rectangle {
                        radius: 10
                        color: luarTheme.bgElevated
                        border.width: 1
                        border.color: SunshineHostManager.installed ? luarTheme.ok : luarTheme.border
                        implicitWidth: sunBadge.implicitWidth + 16
                        implicitHeight: 22
                        Label {
                            id: sunBadge
                            anchors.centerIn: parent
                            text: SunshineHostManager.installed ? qsTr("Sunshine: Instalado") : qsTr("Sunshine: Não instalado")
                            color: SunshineHostManager.installed ? luarTheme.ok : luarTheme.fgMuted
                            font.pixelSize: 10
                            font.bold: true
                        }
                    }
                    Rectangle {
                        radius: 10
                        color: luarTheme.bgElevated
                        border.width: 1
                        border.color: SunshineHostManager.tailscaleInstalled ? luarTheme.ok : luarTheme.border
                        implicitWidth: tsBadge.implicitWidth + 16
                        implicitHeight: 22
                        Label {
                            id: tsBadge
                            anchors.centerIn: parent
                            text: SunshineHostManager.tailscaleInstalled ? qsTr("Tailscale: Instalado") : qsTr("Tailscale: Não instalado")
                            color: SunshineHostManager.tailscaleInstalled ? luarTheme.ok : luarTheme.fgMuted
                            font.pixelSize: 10
                            font.bold: true
                        }
                    }
                }

                Label {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    color: luarTheme.fgMuted
                    font.pixelSize: 12
                    text: qsTr("Escolha exatamente o que pretende instalar, atualizar ou configurar. No Windows usa winget (ou download oficial HTTPS verificado) para obter sempre a última versão estável.")
                }

                Column {
                    width: parent.width
                    spacing: 4
                    CheckBox {
                        id: hostInstallSunshineBox
                        text: qsTr("Instalar / atualizar Sunshine (última versão oficial)")
                        checked: !SunshineHostManager.installed
                    }
                    CheckBox {
                        id: hostAutoConfigSunshineBox
                        text: qsTr("Auto-configurar Sunshine (encoder GPU, backup de sunshine.conf e firewall privada)")
                        checked: false
                    }
                    CheckBox {
                        id: hostInstallTailscaleBox
                        text: qsTr("Instalar / atualizar Tailscale (última versão oficial)")
                        checked: !SunshineHostManager.tailscaleInstalled
                    }
                }

                Flow {
                    width: parent.width
                    spacing: 10

                    Button {
                        text: SunshineHostManager.companionBusy ? qsTr("A executar…") : qsTr("Executar Selecionados")
                        enabled: !SunshineHostManager.companionBusy &&
                                 (hostInstallSunshineBox.checked || hostAutoConfigSunshineBox.checked || hostInstallTailscaleBox.checked)
                        highlighted: true
                        Material.accent: luarTheme.accent
                        contentItem: Label {
                            text: parent.text
                            color: parent.enabled ? luarTheme.accentFg : luarTheme.fgSubtle
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: SunshineHostManager.runCompanionSetup(
                                       hostInstallSunshineBox.checked,
                                       hostAutoConfigSunshineBox.checked,
                                       hostInstallTailscaleBox.checked)
                    }

                    Button {
                        text: qsTr("Abrir Página Sunshine")
                        onClicked: SunshineHostManager.openInstallPage()
                    }

                    Button {
                        text: qsTr("Abrir Página Tailscale")
                        onClicked: SunshineHostManager.openTailscalePage()
                    }
                }

                Label {
                    width: parent.width
                    visible: SunshineHostManager.companionStatusText.length > 0
                    wrapMode: Text.WordWrap
                    text: SunshineHostManager.companionStatusText
                    color: luarTheme.fg
                    font.pixelSize: 12
                }
            }
        }

        // Card 2: Parsec-style 1-Click Invite Pairing
        Rectangle {
            width: parent.width
            implicitHeight: inviteLayout.implicitHeight + 32
            radius: 12
            color: luarTheme.surface
            border.color: SunshineHostManager.inviteActive ? luarTheme.accent : luarTheme.border
            border.width: 1

            Column {
                id: inviteLayout
                anchors.fill: parent
                anchors.margins: 16
                spacing: 12

                Row {
                    width: parent.width
                    spacing: 10

                    Label {
                        text: qsTr("Convite Rápido (1 Clique — Estilo Parsec)")
                        color: luarTheme.accent
                        font.pixelSize: 15
                        font.bold: true
                        anchors.verticalCenter: parent.verticalCenter
                    }

                    Rectangle {
                        visible: SunshineHostManager.inviteActive
                        radius: 10
                        color: luarTheme.surfaceHover
                        border.color: luarTheme.accent
                        border.width: 1
                        implicitWidth: expiryLabel.implicitWidth + 18
                        implicitHeight: 24
                        anchors.verticalCenter: parent.verticalCenter

                        Label {
                            id: expiryLabel
                            anchors.centerIn: parent
                            text: qsTr("Expira em %1s").arg(SunshineHostManager.inviteRemainingSeconds)
                            color: luarTheme.accent
                            font.pixelSize: 11
                            font.bold: true
                        }
                    }
                }

                Label {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: qsTr("Envie um link ou QR Code de uso único para outra pessoa ligar-se sem digitar PIN de 4 dígitos. Suporta LAN, Tailscale, ZeroTier/VPN e (opcional) IP público da operadora ou DDNS.")
                    color: luarTheme.fgMuted
                    font.pixelSize: 12
                }

                CheckBox {
                    id: includeExternalCheck
                    checked: SunshineHostManager.includeExternalInInvite
                    text: qsTr("Incluir IP da operadora / externo (WAN / DDNS)")
                    onToggled: SunshineHostManager.includeExternalInInvite = checked
                }

                Column {
                    width: parent.width
                    visible: SunshineHostManager.includeExternalInInvite
                    spacing: 6

                    RowLayout {
                        width: parent.width
                        spacing: 8

                        TextField {
                            id: externalHostField
                            Layout.fillWidth: true
                            placeholderText: qsTr("IP público ou DDNS (ex.: casa.duckdns.org)")
                            selectByMouse: true
                            onTextEdited: SunshineHostManager.customExternalHost = text
                        }

                        Button {
                            text: SunshineHostManager.publicIpBusy ? qsTr("A detetar…") : qsTr("Detetar IP Público")
                            enabled: !SunshineHostManager.publicIpBusy
                            onClicked: SunshineHostManager.detectPublicIp()
                        }
                    }

                    Label {
                        width: parent.width
                        wrapMode: Text.WordWrap
                        text: qsTr("Nota: usar o IP da operadora sem Tailscale/VPN exige encaminhamento de portas no router (TCP 47984, 47989, 47990, 47995, 48010 + UDP 47998–48000) e operadora sem CGNAT.")
                        color: luarTheme.warn
                        font.pixelSize: 11
                    }
                }

                Flow {
                    width: parent.width
                    spacing: 10

                    Button {
                        text: SunshineHostManager.inviteActive ? qsTr("Gerar Novo Convite") : qsTr("Criar Convite (1 Clique)")
                        enabled: SunshineHostManager.running
                        highlighted: true
                        Material.accent: luarTheme.accent
                        contentItem: Label {
                            text: parent.text
                            color: parent.enabled ? luarTheme.accentFg : luarTheme.fgSubtle
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: SunshineHostManager.createInvite()
                    }

                    Button {
                        text: hostPage.inviteCopied ? qsTr("Copiado!") : qsTr("Copiar Convite")
                        visible: SunshineHostManager.inviteActive
                        onClicked: {
                            SunshineHostManager.copyText(SunshineHostManager.inviteCode)
                            hostPage.inviteCopied = true
                            hostPage.lanCopied = false
                            hostPage.tailscaleCopied = false
                            copyResetTimer.restart()
                        }
                    }

                    Button {
                        text: qsTr("Cancelar Convite")
                        visible: SunshineHostManager.inviteActive
                        onClicked: SunshineHostManager.cancelInvite()
                    }
                }

                RowLayout {
                    width: parent.width
                    visible: SunshineHostManager.inviteActive
                    spacing: 16

                    // Pure white high-contrast QR code container (works in dark & light themes)
                    Rectangle {
                        Layout.preferredWidth: 176
                        Layout.preferredHeight: 176
                        Layout.alignment: Qt.AlignTop
                        radius: 10
                        color: "#FFFFFF"
                        border.color: luarTheme.borderStrong
                        border.width: 1

                        Image {
                            anchors.fill: parent
                            anchors.margins: 8
                            fillMode: Image.PreserveAspectFit
                            smooth: false
                            cache: false
                            source: (SunshineHostManager.inviteActive && SunshineHostManager.inviteCode.length > 0)
                                    ? ("image://qrcode/" + encodeURIComponent(SunshineHostManager.inviteCode))
                                    : ""
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 8

                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            text: qsTr("No telemóvel, aponte a câmara para o QR Code para abrir o Luar Play Android em 1 toque (ou cole o link abaixo no botão CONVITE).")
                            color: luarTheme.fg
                            font.pixelSize: 12
                        }

                        TextField {
                            Layout.fillWidth: true
                            readOnly: true
                            selectByMouse: true
                            text: SunshineHostManager.inviteCode
                            font.pixelSize: 11
                        }

                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            text: SunshineHostManager.inviteScopeSummary.length > 0
                                  ? SunshineHostManager.inviteScopeSummary
                                  : (SunshineHostManager.inviteHasTailscale
                                     ? qsTr("Alcance incluído: Rede local (LAN) + Tailscale.")
                                     : qsTr("Alcance incluído: Rede local (LAN)."))
                            color: SunshineHostManager.inviteHasTailscale ? luarTheme.ok : luarTheme.fgMuted
                            font.pixelSize: 11
                        }
                    }
                }

                Label {
                    width: parent.width
                    visible: SunshineHostManager.inviteFeedback.length > 0 && !SunshineHostManager.inviteActive
                    wrapMode: Text.WordWrap
                    text: SunshineHostManager.inviteFeedback
                    color: luarTheme.warn
                    font.pixelSize: 12
                }

                Label {
                    width: parent.width
                    visible: !SunshineHostManager.hasSavedCredentials
                    wrapMode: Text.WordWrap
                    text: qsTr("Dica: guarde as credenciais do Sunshine no cartão abaixo para aceitar pedidos de ligação com apenas 1 clique.")
                    color: luarTheme.fgSubtle
                    font.pixelSize: 11
                }
            }
        }

        // Card 3: Credentials, Direct PIN pairing & Sunshine apps (no browser required)
        Rectangle {
            width: parent.width
            implicitHeight: pinAppsLayout.implicitHeight + 32
            radius: 12
            color: luarTheme.surface
            border.color: luarTheme.border
            border.width: 1

            Column {
                id: pinAppsLayout
                anchors.fill: parent
                anchors.margins: 16
                spacing: 12

                Row {
                    spacing: 10

                    Label {
                        text: qsTr("Credenciais do Sunshine, PIN Manual e Aplicações")
                        color: luarTheme.accent
                        font.pixelSize: 15
                        font.bold: true
                        anchors.verticalCenter: parent.verticalCenter
                    }

                    Rectangle {
                        visible: SunshineHostManager.hasSavedCredentials
                        radius: 10
                        color: luarTheme.surfaceHover
                        border.color: luarTheme.ok
                        border.width: 1
                        implicitWidth: savedBadgeLabel.implicitWidth + 16
                        implicitHeight: 22
                        anchors.verticalCenter: parent.verticalCenter

                        Label {
                            id: savedBadgeLabel
                            anchors.centerIn: parent
                            text: SunshineHostManager.savedCredentialsPersistent
                                  ? qsTr("Guardadas (Windows DPAPI)")
                                  : qsTr("Guardadas nesta sessão")
                            color: luarTheme.ok
                            font.pixelSize: 10
                            font.bold: true
                        }
                    }
                }

                Label {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: SunshineHostManager.savedCredentialsPersistent
                          ? qsTr("No Windows, as credenciais do Sunshine são cifradas com DPAPI para este utilizador (nunca guardadas em texto simples) e ativam o «Aceitar Ligação» em 1 clique.")
                          : qsTr("Nesta plataforma, as credenciais ficam guardadas apenas em memória durante esta sessão (nunca escritas em disco).")
                    color: luarTheme.fgMuted
                    font.pixelSize: 12
                }

                Row {
                    width: parent.width
                    spacing: 10

                    TextField {
                        id: sunshineUserField
                        width: (parent.width - 10) / 2
                        placeholderText: qsTr("Utilizador do Sunshine")
                        selectByMouse: true
                    }

                    TextField {
                        id: sunshinePassField
                        width: (parent.width - 10) / 2
                        placeholderText: SunshineHostManager.hasSavedCredentials
                                         ? qsTr("•••••••• (guardada)")
                                         : qsTr("Palavra-passe do Sunshine")
                        echoMode: TextInput.Password
                        selectByMouse: true
                    }
                }

                Flow {
                    width: parent.width
                    spacing: 10

                    Button {
                        text: qsTr("Guardar Credenciais")
                        onClicked: {
                            var ok = SunshineHostManager.saveCredentials(
                                sunshineUserField.text,
                                sunshinePassField.text)
                            hostPage.credsOk = ok
                            if (ok) {
                                sunshinePassField.text = ""
                                hostPage.credsFeedback = SunshineHostManager.savedCredentialsPersistent
                                    ? qsTr("Credenciais guardadas com segurança (Windows DPAPI).")
                                    : qsTr("Credenciais guardadas para esta sessão.")
                            } else {
                                hostPage.credsFeedback = qsTr("Preencha o utilizador e a palavra-passe do Sunshine.")
                            }
                        }
                    }

                    Button {
                        text: qsTr("Esquecer")
                        visible: SunshineHostManager.hasSavedCredentials
                        onClicked: {
                            SunshineHostManager.clearSavedCredentials()
                            sunshinePassField.text = ""
                            hostPage.credsOk = true
                            hostPage.credsFeedback = qsTr("Credenciais removidas.")
                        }
                    }

                    Label {
                        visible: hostPage.credsFeedback.length > 0
                        text: hostPage.credsFeedback
                        color: hostPage.credsOk ? luarTheme.ok : luarTheme.warn
                        font.pixelSize: 12
                        height: 36
                        verticalAlignment: Text.AlignVCenter
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 1
                    color: luarTheme.border
                }

                Row {
                    width: parent.width
                    spacing: 10

                    TextField {
                        id: pinField
                        width: 140
                        maximumLength: 4
                        placeholderText: qsTr("PIN (4 dígitos)")
                        selectByMouse: true
                    }

                    TextField {
                        id: deviceNameField
                        width: Math.max(120, parent.width - 140 - acceptPinBtn.width - 20)
                        placeholderText: qsTr("Nome (ex.: Luar Play Android)")
                        selectByMouse: true
                    }

                    Button {
                        id: acceptPinBtn
                        text: SunshineHostManager.pinBusy ? qsTr("A enviar…") : qsTr("Aceitar PIN")
                        enabled: !SunshineHostManager.pinBusy && SunshineHostManager.running
                        highlighted: true
                        Material.accent: luarTheme.accent
                        contentItem: Label {
                            text: parent.text
                            color: parent.enabled ? luarTheme.accentFg : luarTheme.fgSubtle
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: SunshineHostManager.submitPin(
                            pinField.text,
                            deviceNameField.text,
                            sunshineUserField.text,
                            sunshinePassField.text)
                    }
                }

                Label {
                    width: parent.width
                    visible: SunshineHostManager.pinFeedback.length > 0
                    wrapMode: Text.WordWrap
                    text: SunshineHostManager.pinFeedback
                    color: SunshineHostManager.pinFeedback.indexOf("aceite") >= 0 ? luarTheme.ok : luarTheme.warn
                    font.pixelSize: 12
                }

                Rectangle {
                    width: parent.width
                    height: 1
                    color: luarTheme.border
                }

                Row {
                    spacing: 12

                    Button {
                        text: SunshineHostManager.appsBusy ? qsTr("A carregar…") : qsTr("Carregar Apps do Sunshine")
                        enabled: !SunshineHostManager.appsBusy && SunshineHostManager.running
                        onClicked: SunshineHostManager.fetchSunshineApps(
                            sunshineUserField.text,
                            sunshinePassField.text)
                    }

                    Label {
                        visible: SunshineHostManager.appsFeedback.length > 0
                        text: SunshineHostManager.appsFeedback
                        color: luarTheme.fgMuted
                        font.pixelSize: 12
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }

                Column {
                    width: parent.width
                    spacing: 6
                    visible: SunshineHostManager.hostApps.length > 0

                    Repeater {
                        model: SunshineHostManager.hostApps

                        delegate: Rectangle {
                            width: pinAppsLayout.width
                            implicitHeight: appRow.implicitHeight + 16
                            radius: 8
                            color: luarTheme.bgElevated
                            border.color: luarTheme.border
                            border.width: 1

                            RowLayout {
                                id: appRow
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 10

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Label {
                                        Layout.fillWidth: true
                                        elide: Text.ElideRight
                                        text: modelData.name || ""
                                        color: luarTheme.fg
                                        font.pixelSize: 13
                                        font.bold: true
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        visible: (modelData.cmd || "").length > 0
                                        elide: Text.ElideMiddle
                                        text: modelData.cmd || ""
                                        color: luarTheme.fgSubtle
                                        font.pixelSize: 11
                                    }
                                }

                                Button {
                                    text: qsTr("Capa")
                                    implicitHeight: 30
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Escolher imagem PNG/JPG personalizada para este jogo (Desktop e APK)")
                                    onClicked: {
                                        var chosen = SunshineHostManager.pickCoverImageFile()
                                        if (chosen.length > 0) {
                                            SunshineHostManager.setCustomAppCover(modelData.name || "", chosen)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // Card 4: Connecting from Android (Luar Play) or another PC
        Rectangle {
            width: parent.width
            implicitHeight: networkLayout.implicitHeight + 32
            radius: 12
            color: luarTheme.surface
            border.color: luarTheme.border
            border.width: 1

            Column {
                id: networkLayout
                anchors.fill: parent
                anchors.margins: 16
                spacing: 12

                Label {
                    text: qsTr("Ligar Telemóvel (Luar Play Android) ou Outro PC")
                    color: luarTheme.accent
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
                            color: luarTheme.fgSubtle
                            font.pixelSize: 11
                            font.bold: true
                        }
                        Label {
                            text: SunshineHostManager.localIp.length > 0
                                  ? SunshineHostManager.localIp
                                  : qsTr("Sem endereço IPv4 detetado")
                            color: luarTheme.fg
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
                            hostPage.inviteCopied = false
                            copyResetTimer.restart()
                        }
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 1
                    color: luarTheme.border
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
                            color: SunshineHostManager.tailscaleIp.length > 0 ? luarTheme.ok : luarTheme.fgSubtle
                            font.pixelSize: 11
                            font.bold: true
                        }
                        Label {
                            width: parent.width
                            wrapMode: Text.WordWrap
                            text: SunshineHostManager.tailscaleIp.length > 0
                                  ? SunshineHostManager.tailscaleIp
                                  : qsTr("Instale o Tailscale (grátis) neste PC e no telemóvel para jogar fora de casa sem configurar o router nem pagar servidores relay.")
                            color: SunshineHostManager.tailscaleIp.length > 0 ? luarTheme.fg : luarTheme.fgMuted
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
                                hostPage.inviteCopied = false
                                copyResetTimer.restart()
                            } else {
                                SunshineHostManager.openTailscalePage()
                            }
                        }
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 1
                    visible: SunshineHostManager.vpnIp.length > 0
                    color: luarTheme.border
                }

                // Secondary VPN (ZeroTier / WireGuard) row
                Row {
                    width: parent.width
                    spacing: 12
                    visible: SunshineHostManager.vpnIp.length > 0

                    Column {
                        width: parent.width - copyVpnBtn.width - 12
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2

                        Label {
                            text: qsTr("Outra VPN detetada (ZeroTier / WireGuard)")
                            color: luarTheme.ok
                            font.pixelSize: 11
                            font.bold: true
                        }
                        Label {
                            text: SunshineHostManager.vpnIp
                            color: luarTheme.fg
                            font.pixelSize: 15
                            font.bold: true
                        }
                    }

                    Button {
                        id: copyVpnBtn
                        text: hostPage.vpnCopied ? qsTr("Copiado!") : qsTr("Copiar IP VPN")
                        onClicked: {
                            SunshineHostManager.copyText(SunshineHostManager.vpnIp)
                            hostPage.vpnCopied = true
                            hostPage.lanCopied = false
                            hostPage.tailscaleCopied = false
                            hostPage.publicIpCopied = false
                            hostPage.inviteCopied = false
                            copyResetTimer.restart()
                        }
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 1
                    color: luarTheme.border
                }

                // Opt-in public ISP IP row
                Row {
                    width: parent.width
                    spacing: 12

                    Column {
                        width: parent.width - publicIpBtn.width - 12
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2

                        Label {
                            text: qsTr("IP Público da Operadora (opcional / portas no router)")
                            color: SunshineHostManager.publicIp.length > 0 ? luarTheme.accent : luarTheme.fgSubtle
                            font.pixelSize: 11
                            font.bold: true
                        }
                        Label {
                            width: parent.width
                            wrapMode: Text.WordWrap
                            text: SunshineHostManager.publicIp.length > 0
                                  ? SunshineHostManager.publicIp
                                  : qsTr("Por privacidade, só é consultado quando clicar em «Detetar IP Público». Exige portas abertas e sem CGNAT.")
                            color: SunshineHostManager.publicIp.length > 0 ? luarTheme.fg : luarTheme.fgMuted
                            font.pixelSize: SunshineHostManager.publicIp.length > 0 ? 15 : 12
                            font.bold: SunshineHostManager.publicIp.length > 0
                        }
                    }

                    Button {
                        id: publicIpBtn
                        text: SunshineHostManager.publicIpBusy
                              ? qsTr("A detetar…")
                              : (SunshineHostManager.publicIp.length > 0
                                 ? (hostPage.publicIpCopied ? qsTr("Copiado!") : qsTr("Copiar IP"))
                                 : qsTr("Detetar IP Público"))
                        enabled: !SunshineHostManager.publicIpBusy
                        onClicked: {
                            if (SunshineHostManager.publicIp.length > 0) {
                                SunshineHostManager.copyText(SunshineHostManager.publicIp)
                                hostPage.publicIpCopied = true
                                hostPage.lanCopied = false
                                hostPage.tailscaleCopied = false
                                hostPage.vpnCopied = false
                                hostPage.inviteCopied = false
                                copyResetTimer.restart()
                            } else {
                                SunshineHostManager.detectPublicIp()
                            }
                        }
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 1
                    color: luarTheme.border
                }

                // Network & Firewall Diagnostics + 1-Click Fix
                Column {
                    width: parent.width
                    spacing: 8

                    Row {
                        width: parent.width
                        spacing: 8

                        Rectangle {
                            width: 10
                            height: 10
                            radius: 5
                            anchors.verticalCenter: parent.verticalCenter
                            color: SunshineHostManager.firewallReady ? luarTheme.ok : luarTheme.warn
                        }

                        Label {
                            text: qsTr("Firewall & Portas (TCP 47984–48010 · UDP 47998–48000)")
                            color: SunshineHostManager.firewallReady ? luarTheme.ok : luarTheme.fg
                            font.pixelSize: 12
                            font.bold: true
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    Label {
                        width: parent.width
                        wrapMode: Text.WordWrap
                        text: SunshineHostManager.firewallStatusText.length > 0
                              ? SunshineHostManager.firewallStatusText
                              : qsTr("Clique em «Verificar Rede & Firewall» para validar as regras do Luar Play.")
                        color: luarTheme.fgMuted
                        font.pixelSize: 12
                    }

                    Label {
                        width: parent.width
                        visible: SunshineHostManager.internetAdviceText.length > 0
                        wrapMode: Text.WordWrap
                        text: SunshineHostManager.internetAdviceText
                        color: luarTheme.fgSubtle
                        font.pixelSize: 11
                    }

                    Flow {
                        width: parent.width
                        spacing: 10

                        Button {
                            text: SunshineHostManager.firewallBusy
                                  ? qsTr("A verificar…")
                                  : qsTr("Verificar Rede && Firewall")
                            enabled: !SunshineHostManager.firewallBusy
                            onClicked: SunshineHostManager.checkNetworkAndFirewall()
                        }

                        Button {
                            text: qsTr("Abrir Portas na Firewall (1 Clique)")
                            visible: Qt.platform.os === "windows"
                            enabled: !SunshineHostManager.firewallBusy
                            highlighted: !SunshineHostManager.firewallReady
                            Material.accent: luarTheme.accent
                            contentItem: Label {
                                text: parent.text
                                color: parent.highlighted && parent.enabled
                                       ? luarTheme.accentFg
                                       : (parent.enabled ? luarTheme.fg : luarTheme.fgSubtle)
                                font.bold: parent.highlighted
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            onClicked: SunshineHostManager.configureWindowsFirewall()
                        }
                    }
                }
            }
        }

        // Card 4.5: Experimental IDE & Window Companion (OFF by default)
        Rectangle {
            width: parent.width
            implicitHeight: ideLayout.implicitHeight + 32
            radius: 12
            color: luarTheme.surface
            border.color: IdeCompanion.enabled ? luarTheme.accent : luarTheme.border
            border.width: 1

            Column {
                id: ideLayout
                anchors.fill: parent
                anchors.margins: 16
                spacing: 10

                RowLayout {
                    width: parent.width
                    spacing: 10

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Modo IDE & Janelas (Antigravity, VS Code)")
                        color: IdeCompanion.enabled ? luarTheme.accent : luarTheme.fg
                        font.pixelSize: 15
                        font.bold: true
                        elide: Text.ElideRight
                    }

                    Rectangle {
                        radius: 6
                        color: luarTheme.bgElevated
                        border.color: luarTheme.warn
                        border.width: 1
                        implicitWidth: expBadge.implicitWidth + 12
                        implicitHeight: 20

                        Label {
                            id: expBadge
                            anchors.centerIn: parent
                            text: qsTr("EXPERIMENTAL")
                            color: luarTheme.warn
                            font.pixelSize: 9
                            font.bold: true
                        }
                    }

                    Switch {
                        checked: IdeCompanion.enabled
                        Material.accent: luarTheme.accent
                        onToggled: IdeCompanion.enabled = checked
                    }
                }

                Label {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: qsTr("Opcional e desligado por defeito. Quando ativo, permite ao app Android listar janelas abertas no PC e abrir IDEs instalados (porta TCP 47996 em TLS 1.2+ com PBKDF2 + PIN). Não afeta jogos quando desligado.")
                    color: luarTheme.fgMuted
                    font.pixelSize: 12
                }

                Column {
                    width: parent.width
                    visible: IdeCompanion.enabled
                    spacing: 10

                    Label {
                        width: parent.width
                        wrapMode: Text.WordWrap
                        text: IdeCompanion.statusText
                        color: IdeCompanion.listening ? luarTheme.ok : luarTheme.warn
                        font.pixelSize: 12
                    }

                    RowLayout {
                        width: parent.width
                        spacing: 10

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Protocolo v%1 (TLS 1.2+ · PBKDF2 + HMAC-SHA256) · Sessões ativas: %2")
                                  .arg(IdeCompanion.protocolVersion)
                                  .arg(IdeCompanion.activeSessionCount)
                            color: luarTheme.fgSubtle
                            font.pixelSize: 11
                            elide: Text.ElideRight
                        }

                        Button {
                            text: qsTr("Revogar Sessões")
                            enabled: IdeCompanion.activeSessionCount > 0
                            implicitHeight: 30
                            onClicked: IdeCompanion.revokeAllSessions()
                        }
                    }

                    Flow {
                        width: parent.width
                        spacing: 8

                        Rectangle {
                            radius: 8
                            color: luarTheme.bgElevated
                            border.color: IdeCompanion.tlsEnabled ? luarTheme.ok : luarTheme.warn
                            border.width: 1
                            implicitWidth: ideFpLabel.implicitWidth + 20
                            implicitHeight: 32

                            Label {
                                id: ideFpLabel
                                anchors.centerIn: parent
                                text: qsTr("TLS SHA-256: %1").arg(IdeCompanion.certFingerprintShort)
                                color: IdeCompanion.tlsEnabled ? luarTheme.ok : luarTheme.warn
                                font.pixelSize: 11
                                font.bold: true
                            }
                        }

                        Button {
                            text: hostPage.ideFpCopied ? qsTr("Fingerprint Copiada!") : qsTr("Copiar Fingerprint")
                            implicitHeight: 32
                            onClicked: {
                                SunshineHostManager.copyText(IdeCompanion.certFingerprint)
                                hostPage.ideFpCopied = true
                                copyResetTimer.restart()
                            }
                        }

                        Button {
                            text: qsTr("Renovar Cert.")
                            implicitHeight: 32
                            onClicked: IdeCompanion.regenerateTlsCertificate()
                        }
                    }

                    Label {
                        width: parent.width
                        wrapMode: Text.WordWrap
                        text: IdeCompanion.pinStoredSecurely
                              ? qsTr("PIN protegido no disco com Windows DPAPI (nunca guardado em texto simples).")
                              : qsTr("PIN mantido apenas em memória nesta sessão (nunca guardado em texto simples no disco).")
                        color: IdeCompanion.pinStoredSecurely ? luarTheme.ok : luarTheme.fgSubtle
                        font.pixelSize: 11
                    }

                    RowLayout {
                        width: parent.width
                        spacing: 10

                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            text: qsTr("Apenas este PC (loopback 127.0.0.1) — desliga acesso via LAN/Tailscale")
                            color: luarTheme.fgMuted
                            font.pixelSize: 11
                        }

                        Switch {
                            checked: IdeCompanion.networkScope === "loopback_only"
                            Material.accent: luarTheme.accent
                            onToggled: IdeCompanion.networkScope = checked ? "loopback_only" : "lan_tailscale"
                        }
                    }

                    Flow {
                        width: parent.width
                        spacing: 10

                        Rectangle {
                            radius: 8
                            color: luarTheme.bgElevated
                            border.color: luarTheme.borderStrong
                            border.width: 1
                            implicitWidth: idePinLabel.implicitWidth + 24
                            implicitHeight: 36

                            Label {
                                id: idePinLabel
                                anchors.centerIn: parent
                                text: qsTr("PIN IDE: %1").arg(IdeCompanion.pairingPin)
                                color: luarTheme.fg
                                font.pixelSize: 14
                                font.bold: true
                            }
                        }

                        Button {
                            text: hostPage.idePinCopied ? qsTr("PIN Copiado!") : qsTr("Copiar PIN")
                            onClicked: {
                                SunshineHostManager.copyText(IdeCompanion.pairingPin)
                                hostPage.idePinCopied = true
                                copyResetTimer.restart()
                            }
                        }

                        Button {
                            text: qsTr("Novo PIN")
                            onClicked: IdeCompanion.regeneratePin()
                        }

                        Button {
                            text: qsTr("Atualizar")
                            onClicked: IdeCompanion.refreshAll()
                        }
                    }

                    RowLayout {
                        width: parent.width
                        spacing: 10

                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            text: qsTr("Compatibilidade com clientes v1 antigos (PIN direto, menos seguro)")
                            color: luarTheme.fgMuted
                            font.pixelSize: 11
                        }

                        Switch {
                            checked: IdeCompanion.allowLegacyPinAuth
                            Material.accent: luarTheme.warn
                            onToggled: IdeCompanion.allowLegacyPinAuth = checked
                        }
                    }

                    Label {
                        width: parent.width
                        text: qsTr("IDEs detetados: %1 · Janelas abertas: %2")
                              .arg(IdeCompanion.detectedIdes.length)
                              .arg(IdeCompanion.openWindows.length)
                        color: luarTheme.fgSubtle
                        font.pixelSize: 11
                    }

                    Flow {
                        width: parent.width
                        visible: IdeCompanion.detectedIdes.length > 0
                        spacing: 8

                        Repeater {
                            model: IdeCompanion.detectedIdes
                            delegate: Button {
                                text: (modelData.running ? "● " : "") + qsTr("Abrir %1").arg(modelData.name || modelData.id || "")
                                implicitHeight: 32
                                onClicked: IdeCompanion.launchIdeById(modelData.id || "")
                            }
                        }
                    }
                }
            }
        }

        // Card 5: Free, GPLv3 & community support
        Rectangle {
            width: parent.width
            implicitHeight: communityLayout.implicitHeight + 32
            radius: 12
            color: luarTheme.surface
            border.color: luarTheme.border
            border.width: 1

            Column {
                id: communityLayout
                anchors.fill: parent
                anchors.margins: 16
                spacing: 10

                Label {
                    text: qsTr("Luar Play — 100% Gratuito, Open-Source (GPLv3)")
                    color: luarTheme.fg
                    font.pixelSize: 15
                    font.bold: true
                }

                Label {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: qsTr("Construído sobre os projetos open-source Moonlight e Sunshine sob licença GPLv3 — sem planos pagos, sem anúncios e sem funcionalidades bloqueadas.")
                    color: luarTheme.fgMuted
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
