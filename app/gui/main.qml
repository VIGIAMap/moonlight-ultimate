import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Layouts 1.3
import QtQuick.Window 2.2
import QtQuick.Controls.Material 2.2

import ComputerManager 1.0
import AutoUpdateChecker 1.0
import SunshineHostManager 1.0
import StreamingPreferences 1.0
import SystemProperties 1.0
import SdlGamepadKeyNavigation 1.0

ApplicationWindow {
    property bool pollingActive: false

    // Set by SettingsView to force the back operation to pop all
    // pages except the initial view. This is required when doing
    // a retranslate() because AppView breaks for some reason.
    property bool clearOnBack: false

    id: window
    title: qsTr("Luar Play")
    width: 1320
    height: 740
    minimumWidth: 960
    minimumHeight: 600
    color: "#0B1118"

    property bool isDashboardPage: !(stackView.currentItem instanceof SettingsView) &&
                                   !(stackView.currentItem instanceof HostView)

    function openJoinInviteDialog(prefillCode) {
        if (prefillCode && prefillCode.length > 0) {
            inviteInput.text = prefillCode
        }
        joinInviteDialog.open()
    }

    // Moonlight Ultimate visual foundation. Keep the native Qt Quick Controls
    // stack to preserve startup time, input handling, and streaming performance.
    Material.theme: Material.Dark
    Material.accent: "#35D6E8"
    Material.primary: "#142330"
    Material.background: "#0B1118"
    Material.foreground: "#EAF2F8"

    // This function runs prior to creation of the initial StackView item
    function doEarlyInit() {
        SdlGamepadKeyNavigation.enable()
    }

    Component.onCompleted: {
        // Show the window according to the user's preferences
        if (SystemProperties.hasDesktopEnvironment) {
            if (StreamingPreferences.uiDisplayMode == StreamingPreferences.UI_MAXIMIZED) {
                window.showMaximized()
            }
            else if (StreamingPreferences.uiDisplayMode == StreamingPreferences.UI_FULLSCREEN) {
                window.showFullScreen()
            }
            else {
                window.show()
            }
        } else {
            window.showFullScreen()
        }

        if (isGuiLaunch) {
            // Display any modal dialogs for configuration warnings
            if (StreamingPreferences.configurationWarnings) {
                if (SystemProperties.isWow64) {
                    wow64Dialog.open()
                }

                // Hardware acceleration and unmapped gamepads are checked asynchronously
                SystemProperties.hasHardwareAccelerationChanged.connect(hasHardwareAccelerationChanged)
                SystemProperties.unmappedGamepadsChanged.connect(hasUnmappedGamepadsChanged)
            }

            // We still need to load the remaining properties even if config warnings are disabled,
            // since some of them are used by the SettingsView to enable/disable certain options.
            SystemProperties.startAsyncLoad()
        }
    }

    function hasHardwareAccelerationChanged() {
        if (!SystemProperties.hasHardwareAcceleration && StreamingPreferences.videoDecoderSelection !== StreamingPreferences.VDS_FORCE_SOFTWARE) {
            noHwDecoderDialog.open()
        }
    }

    function hasUnmappedGamepadsChanged() {
        if (SystemProperties.unmappedGamepads) {
            unmappedGamepadDialog.unmappedGamepads = SystemProperties.unmappedGamepads
            unmappedGamepadDialog.open()
        }
    }

    // It would be better to use TextMetrics here, but it always lays out
    // the text slightly more compactly than real Text does in ToolTip,
    // causing unexpected line breaks to be inserted
    Text {
        id: tooltipTextLayoutHelper
        visible: false
        font: ToolTip.toolTip.font
        text: ToolTip.toolTip.text
    }

    // This configures the maximum width of the singleton attached QML ToolTip. If left unconstrained,
    // it will never insert a line break and just extend on forever.
    ToolTip.toolTip.contentWidth: Math.min(tooltipTextLayoutHelper.width, 400)

    function goBack() {
        if (stackView.busy) {
            return
        }

        if (clearOnBack) {
            // Pop all items except the first one
            stackView.pop(null)
            clearOnBack = false
        }
        else {
            stackView.pop()
        }
    }

    // Moonlight Ultimate launcher shell. The existing StackView remains the
    // owner of host, game, settings and streaming navigation.
    Rectangle {
        id: ultimateSidebar
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: Math.max(204, Math.min(255, window.width * 0.166))
        color: "#0D1721"
        border.color: "#1C3443"
        border.width: 1
        z: 2

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 4

            Row {
                Layout.fillWidth: true
                Layout.preferredHeight: 60
                spacing: 10
                Label {
                    text: "L"
                    color: "#35D6E8"
                    font.pixelSize: 36
                    font.bold: true
                    anchors.verticalCenter: parent.verticalCenter
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    Label {
                        text: "LUAR PLAY"
                        color: "#EAF2F8"
                        font.pixelSize: 16
                        font.bold: true
                    }
                    Label {
                        text: "HOST & CLIENTE"
                        color: "#35D6E8"
                        font.pixelSize: 10
                        font.letterSpacing: 2
                        font.bold: true
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: "#203746"
            }

            Label {
                Layout.fillWidth: true
                text: "MENU PRINCIPAL"
                color: "#71899A"
                font.pixelSize: 10
                font.bold: true
                font.letterSpacing: 1.5
                leftPadding: 8
                topPadding: 10
                bottomPadding: 4
            }

            Repeater {
                model: [
                    { title: "Início", glyph: "⌂", page: "home" },
                    { title: "Jogos", glyph: "♧", page: "games" },
                    { title: "Partilhar PC (Host)", glyph: "◎", page: "host" },
                    { title: "Definições", glyph: "⚙", page: "settings" },
                    { title: StreamingPreferences.showPerformanceOverlay ? "Overlay FPS (ON)" : "Overlay FPS", glyph: "⌁", page: "performance" },
                    { title: updateButton.visible ? "Atualizações • Nova" : "Atualizações", glyph: "↓", page: "updates" }
                ]

                delegate: ItemDelegate {
                    Layout.fillWidth: true
                    implicitHeight: 40
                    highlighted: (modelData.page === "home" && stackView.currentItem instanceof PcView) ||
                                 (modelData.page === "games" && stackView.currentItem instanceof AppView) ||
                                 (modelData.page === "host" && stackView.currentItem instanceof HostView) ||
                                 (modelData.page === "settings" && stackView.currentItem instanceof SettingsView)
                    background: Rectangle {
                        radius: 9
                        color: parent.highlighted ? "#173746" : (parent.hovered ? "#142633" : "transparent")
                        border.width: parent.highlighted ? 1 : 0
                        border.color: "#35D6E8"
                    }
                    contentItem: Row {
                        spacing: 12
                        Label {
                            text: modelData.glyph
                            color: parent.parent.highlighted ? "#35D6E8" : "#AFC2D0"
                            font.pixelSize: 18
                            width: 22
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Label {
                            text: modelData.title
                            color: "#EAF2F8"
                            font.pixelSize: 13
                            elide: Text.ElideRight
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                    onClicked: {
                        if (modelData.page === "settings") {
                            navigateTo("qrc:/gui/SettingsView.qml", SettingsView)
                        } else if (modelData.page === "host") {
                            navigateTo("qrc:/gui/HostView.qml", HostView)
                        } else if (modelData.page === "performance") {
                            StreamingPreferences.showPerformanceOverlay = !StreamingPreferences.showPerformanceOverlay
                            StreamingPreferences.save()
                        } else if (modelData.page === "updates") {
                            updateButton.openUpdateCheck()
                        } else {
                            navigateTo(initialView, PcView)
                        }
                    }
                }
            }

            Item { Layout.fillHeight: true }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: "#203746"
            }
            Row {
                Layout.fillWidth: true
                Layout.topMargin: 6
                spacing: 10
                Rectangle {
                    width: 36
                    height: 36
                    radius: 18
                    color: "#173746"
                    border.color: "#35D6E8"
                    border.width: 1
                    anchors.verticalCenter: parent.verticalCenter
                    Label {
                        anchors.centerIn: parent
                        text: "L"
                        color: "#35D6E8"
                        font.pixelSize: 16
                        font.bold: true
                    }
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Label {
                        text: "LUAR PLAY"
                        color: "#EAF2F8"
                        font.pixelSize: 11
                        font.bold: true
                    }
                    Label {
                        text: "Open-Source GPLv3"
                        color: "#7F98A9"
                        font.pixelSize: 10
                    }
                }
            }
        }
    }

    // Dashboard title and context (only shown on dashboard views)
    Column {
        id: ultimateHeader
        anchors.left: ultimateSidebar.right
        anchors.leftMargin: 28
        anchors.top: parent.top
        anchors.topMargin: 18
        anchors.right: ultimateRightPanel.left
        anchors.rightMargin: 20
        spacing: 5
        visible: window.isDashboardPage
        z: 1

        Label {
            text: "Bem-vindo ao Luar Play"
            color: "#EAF2F8"
            font.pixelSize: 25
            font.bold: true
        }
        Label {
            text: "O teu centro tudo-em-um de streaming de jogos — cliente e host."
            color: "#9FB2C2"
            font.pixelSize: 12
        }
    }

    // Launcher search (mockup): filters PcView/AppView delegates by name via
    // their `searchFilter` property. No-op on pages without that property
    // (e.g. Settings). The underlying models are untouched, so item indices
    // used by pairing/stream actions stay valid.
    TextField {
        id: ultimateSearch
        anchors.top: parent.top
        anchors.topMargin: 18
        anchors.right: parent.right
        anchors.rightMargin: 16
        width: 266
        height: 40
        placeholderText: "Pesquisar PCs ou jogos…"
        visible: window.isDashboardPage && window.width > 1100
        onTextChanged: {
            var current = stackView.currentItem
            if (current && "searchFilter" in current) {
                current.searchFilter = text
            }
        }
    }

    // Live client-side stream preferences. Values come from the existing
    // StreamingPreferences object; no host or performance metrics are fabricated.
    Rectangle {
        id: ultimateRightPanel
        width: 266
        anchors.top: parent.top
        anchors.topMargin: 82
        anchors.right: parent.right
        anchors.rightMargin: 16
        anchors.bottom: ultimateFooter.top
        anchors.bottomMargin: 14
        radius: 16
        color: "#0D1A24"
        border.color: "#1E3B4B"
        border.width: 1
        clip: true
        visible: window.isDashboardPage && window.width > 1100
        z: 1

        Flickable {
            anchors.fill: parent
            anchors.margins: 14
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: width
            contentHeight: rightPanelCol.implicitHeight

            Column {
                id: rightPanelCol
                width: parent.width
                spacing: 8

            Label {
                text: "PERFIL DE STREAMING"
                color: "#35D6E8"
                font.pixelSize: 12
                font.bold: true
                font.letterSpacing: 0.8
            }

            Rectangle {
                width: parent.width
                height: 42
                radius: 8
                color: "#142633"
                border.color: "#315365"
                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.leftMargin: 12
                    text: "Equilibrado"
                    color: "#EAF2F8"
                    font.pixelSize: 13
                }
                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    text: "BALANCED"
                    color: "#35D6E8"
                    font.pixelSize: 9
                    font.bold: true
                }
            }

            Rectangle { width: parent.width; height: 1; color: "#203746" }

            Label { text: "Resolução"; color: "#91A8B8"; font.pixelSize: 11 }
            Label {
                text: StreamingPreferences.width + " × " + StreamingPreferences.height
                color: "#EAF2F8"
                font.pixelSize: 16
                font.bold: true
            }

            Label { text: "Taxa de atualização"; color: "#91A8B8"; font.pixelSize: 11 }
            Label {
                text: StreamingPreferences.fps + " FPS"
                color: "#EAF2F8"
                font.pixelSize: 16
                font.bold: true
            }

            Label { text: "Codec de vídeo"; color: "#91A8B8"; font.pixelSize: 11 }
            Label {
                text: StreamingPreferences.videoCodecConfig === StreamingPreferences.VCC_FORCE_H264 ? "H.264" :
                      (StreamingPreferences.videoCodecConfig === StreamingPreferences.VCC_FORCE_HEVC ? "HEVC (H.265)" :
                      (StreamingPreferences.videoCodecConfig === StreamingPreferences.VCC_FORCE_AV1 ? "AV1" : "Automático"))
                color: "#EAF2F8"
                font.pixelSize: 15
                font.bold: true
            }

            Label { text: "Bitrate configurado"; color: "#91A8B8"; font.pixelSize: 11 }
            Label {
                text: (StreamingPreferences.bitrateKbps / 1000).toFixed(1) + " Mbps"
                color: "#EAF2F8"
                font.pixelSize: 16
                font.bold: true
            }

            Item { width: 1; height: 8 }

            Button {
                width: parent.width
                text: "Abrir definições"
                onClicked: navigateTo("qrc:/gui/SettingsView.qml", SettingsView)
            }

            Button {
                width: parent.width
                text: StreamingPreferences.showPerformanceOverlay ? "Ocultar overlay de desempenho" : "Mostrar overlay de desempenho"
                onClicked: {
                    StreamingPreferences.showPerformanceOverlay = !StreamingPreferences.showPerformanceOverlay
                    StreamingPreferences.save()
                }
            }
            }
        }
    }

    // Shortcuts stay connected to existing Moonlight settings and controls.
    Rectangle {
        id: ultimateFooter
        height: 76
        anchors.left: ultimateSidebar.right
        anchors.leftMargin: 16
        anchors.right: parent.right
        anchors.rightMargin: 16
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 12
        color: "transparent"
        visible: window.isDashboardPage
        z: 1

        Row {
            anchors.fill: parent
            spacing: 10

            Repeater {
                model: [
                    { title: "Desempenho", subtitle: "Overlay de estatísticas", glyph: "▥", action: "performance" },
                    { title: "Perfis", subtitle: "Resolução e qualidade", glyph: "▰", action: "settings" },
                    { title: "Rede", subtitle: "Definições de ligação", glyph: "⌁", action: "settings" },
                    { title: "Integração Windows", subtitle: "Controlos nativos", glyph: "⊞", action: "windows" },
                    { title: "Atualizações", subtitle: "Versão do Luar Play", glyph: "↓", action: "updates" }
                ]

                delegate: Rectangle {
                    width: (ultimateFooter.width - 40) / 5
                    height: ultimateFooter.height
                    radius: 12
                    color: "#0D1A24"
                    border.color: "#1E3B4B"
                    Row {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 8
                        Label {
                            text: modelData.glyph
                            color: "#35D6E8"
                            font.pixelSize: 24
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - 38
                            Label {
                                text: modelData.title
                                color: "#EAF2F8"
                                font.pixelSize: 11
                                font.bold: true
                                elide: Text.ElideRight
                            }
                            Label {
                                text: modelData.subtitle
                                color: "#91A8B8"
                                font.pixelSize: 9
                                elide: Text.ElideRight
                            }
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            if (modelData.action === "performance") {
                                StreamingPreferences.showPerformanceOverlay = !StreamingPreferences.showPerformanceOverlay
                                StreamingPreferences.save()
                            } else if (modelData.action === "settings") {
                                navigateTo("qrc:/gui/SettingsView.qml", SettingsView)
                            } else if (modelData.action === "updates") {
                                updateButton.openUpdateCheck()
                            }
                        }
                    }
                }
            }
        }
    }

    StackView {
        id: stackView
        anchors.fill: parent
        anchors.leftMargin: ultimateSidebar.width + 16
        anchors.topMargin: window.isDashboardPage ? 82 : 12
        anchors.rightMargin: (window.isDashboardPage && window.width > 1100) ? 298 : 16
        anchors.bottomMargin: window.isDashboardPage ? 96 : 12
        clip: true
        focus: true

        Component.onCompleted: {
            // Perform our early initialization before constructing
            // the initial view and pushing it to the StackView
            doEarlyInit()
            push(initialView)
        }

        onCurrentItemChanged: {
            // Ensure focus travels to the next view when going back
            if (currentItem) {
                currentItem.forceActiveFocus()
            }
            // Re-apply the launcher search filter on the newly shown page
            if (currentItem && "searchFilter" in currentItem) {
                currentItem.searchFilter = ultimateSearch.text
            }
        }

        Keys.onEscapePressed: {
            if (!toolBar.visible || stackView.busy) {
                return
            }

            if (depth > 1) {
                goBack()
            }
            else {
                quitConfirmationDialog.open()
            }
        }

        Keys.onBackPressed: {
            if (!toolBar.visible || stackView.busy) {
                return
            }

            if (depth > 1) {
                goBack()
            }
            else {
                quitConfirmationDialog.open()
            }
        }

        Keys.onMenuPressed: {
            settingsButton.activate()
        }

        // This is a keypress we've reserved for letting the
        // SdlGamepadKeyNavigation object tell us to show settings
        // when Menu is consumed by a focused control.
        Keys.onHangupPressed: {
            settingsButton.activate()
        }
    }

    // This timer keeps us polling for 5 minutes of inactivity
    // to allow the user to work with Moonlight on a second display
    // while dealing with configuration issues. This will ensure
    // machines come online even if the input focus isn't on Moonlight.
    Timer {
        id: inactivityTimer
        interval: 5 * 60000
        onTriggered: {
            if (!active && pollingActive) {
                ComputerManager.stopPollingAsync()
                pollingActive = false
            }
        }
    }

    onVisibleChanged: {
        // Polling is only managed from the window for a normal GUI launch;
        // CLI commands (stream/quit/pair) manage it via the ComputerSeeker.
        if (isGuiLaunch) {
            // When we become invisible while streaming is going on,
            // stop polling immediately.
            if (!visible) {
                inactivityTimer.stop()

                if (pollingActive) {
                    ComputerManager.stopPollingAsync()
                    pollingActive = false
                }
            }
            else if (active) {
                // When we become visible and active again, start polling
                inactivityTimer.stop()

                // Restart polling if it was stopped
                if (!pollingActive) {
                    ComputerManager.startPolling()
                    pollingActive = true
                }
            }
        }

        // Poll for gamepad input only when the window is in focus
        SdlGamepadKeyNavigation.notifyWindowFocus(visible && active)
    }

    onActiveChanged: {
        // Polling is only managed from the window for a normal GUI launch;
        // CLI commands (stream/quit/pair) manage it via the ComputerSeeker.
        if (isGuiLaunch) {
            if (active) {
                // Stop the inactivity timer
                inactivityTimer.stop()

                // Restart polling if it was stopped
                if (!pollingActive) {
                    ComputerManager.startPolling()
                    pollingActive = true
                }
            }
            else {
                // Start the inactivity timer to stop polling
                // if focus does not return within a few minutes.
                inactivityTimer.restart()
            }
        }

        // Poll for gamepad input only when the window is in focus
        SdlGamepadKeyNavigation.notifyWindowFocus(visible && active)
    }

    function navigateTo(url, objectType)
    {
        if (stackView.busy) {
            return
        }

        var existingItem = stackView.find(function(item, index) {
            return item instanceof objectType
        })

        if (existingItem !== null) {
            // Pop to the existing item
            stackView.pop(existingItem)
        }
        else {
            // Create a new item
            stackView.push(url)
        }
    }

    header: ToolBar {
        id: toolBar
        height: 60
        anchors.topMargin: 5
        anchors.bottomMargin: 5
        Material.background: "#111B26"

        Label {
            id: titleLabel
            visible: toolBar.width > 700
            anchors.fill: parent
            text: stackView.currentItem ? stackView.currentItem.objectName : ""
            font.pointSize: 20
            elide: Label.ElideRight
            horizontalAlignment: Qt.AlignHCenter
            verticalAlignment: Qt.AlignVCenter
        }

        RowLayout {
            spacing: 10
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            anchors.fill: parent

            NavigableToolButton {
                // Only make the button visible if the user has navigated somewhere.
                visible: stackView.depth > 1

                iconSource: "qrc:/res/arrow_left.svg"

                onClicked: goBack()

                Keys.onDownPressed: {
                    stackView.currentItem.forceActiveFocus(Qt.TabFocus)
                }
            }

            // This label will appear when the window gets too small and
            // we need to ensure the toolbar controls don't collide
            Label {
                id: titleRowLabel
                font.pointSize: titleLabel.font.pointSize
                elide: Label.ElideRight
                horizontalAlignment: Qt.AlignHCenter
                verticalAlignment: Qt.AlignVCenter
                Layout.fillWidth: true

                // We need this label to always be visible so it can occupy
                // the remaining space in the RowLayout. To "hide" it, we
                // just set the text to empty string.
                text: !titleLabel.visible && stackView.currentItem ? stackView.currentItem.objectName : ""
            }

            Label {
                id: versionLabel
                visible: stackView.currentItem instanceof SettingsView
                text: qsTr("Version %1").arg(SystemProperties.versionString)
                font.pointSize: 12
                horizontalAlignment: Qt.AlignRight
                verticalAlignment: Qt.AlignVCenter
            }

            NavigableToolButton {
                id: discordButton
                visible: SystemProperties.hasBrowser &&
                         stackView.currentItem instanceof SettingsView

                iconSource: "qrc:/res/discord.svg"

                ToolTip.delay: 1000
                ToolTip.timeout: 3000
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Join our community on Discord")

                // TODO need to make sure browser is brought to foreground.
                onClicked: Qt.openUrlExternally("https://moonlight-stream.org/discord");

                Keys.onDownPressed: {
                    stackView.currentItem.forceActiveFocus(Qt.TabFocus)
                }
            }

            NavigableToolButton {
                id: addPcButton
                visible: stackView.currentItem instanceof PcView

                iconSource:  "qrc:/res/ic_add_to_queue_white_48px.svg"

                ToolTip.delay: 1000
                ToolTip.timeout: 3000
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Add PC manually") + (newPcShortcut.nativeText ? (" ("+newPcShortcut.nativeText+")") : "")

                Shortcut {
                    id: newPcShortcut
                    enabled: addPcButton.visible && addPcButton.enabled
                    sequence: StandardKey.New
                    onActivated: addPcButton.activate()
                }

                onClicked: {
                    addPcDialog.open()
                }

                Keys.onDownPressed: {
                    stackView.currentItem.forceActiveFocus(Qt.TabFocus)
                }
            }

            NavigableToolButton {
                property string browserUrl: ""
                property string packageUrl: ""
                property string packageSha256: ""
                property string packageName: ""
                property string latestVersion: ""
                property bool packageReady: false
                property bool downloadInProgress: false
                property bool checkInProgress: false
                property bool updateFound: false
                property bool autoPromptedUpdate: false
                property string downloadedPackagePath: ""
                property string statusMessage: qsTr("A verificar atualizações do Luar Play…")

                id: updateButton

                iconSource: "qrc:/res/update.svg"

                ToolTip.delay: 1000
                ToolTip.timeout: 5000
                ToolTip.visible: hovered || visible

                visible: false

                function openUpdateCheck() {
                    if (!updateButton.downloadInProgress) {
                        updateButton.checkInProgress = true
                        updateButton.statusMessage = qsTr("A verificar atualizações no GitHub…")
                        AutoUpdateChecker.start()
                    }
                    updateDialog.open()
                }

                onClicked: {
                    updateDialog.open()
                }

                function updateAvailable(version, url)
                {
                    updateButton.latestVersion = version
                    updateButton.browserUrl = url
                    updateButton.updateFound = true
                    updateButton.visible = true
                    updateButton.statusMessage = qsTr("Nova versão do Luar Play disponível: %1").arg(version)
                    ToolTip.text = updateButton.statusMessage
                    if (!updateButton.autoPromptedUpdate) {
                        updateButton.autoPromptedUpdate = true
                        updateDialog.open()
                    }
                }

                function updatePackageAvailable(version, assetName, url, sha256)
                {
                    updateButton.latestVersion = version
                    updateButton.packageName = assetName
                    updateButton.packageUrl = url
                    updateButton.packageSha256 = sha256
                    updateButton.packageReady = true
                    updateButton.statusMessage = qsTr("Atualização %1 pronta para transferir e verificar (SHA-256).").arg(version)
                    ToolTip.text = updateButton.statusMessage
                }

                function updateDownloadFinished(success, packagePath, error)
                {
                    updateButton.downloadInProgress = false
                    if (success) {
                        updateButton.downloadedPackagePath = packagePath
                        updateButton.statusMessage = qsTr("Pacote verificado com SHA-256! Clique em «Instalar e Reiniciar».")
                    } else {
                        updateButton.statusMessage = qsTr("Falha ao transferir atualização: %1").arg(error)
                    }
                    ToolTip.text = updateButton.statusMessage
                }

                function updateCheckFinished(available, version, url, error)
                {
                    updateButton.checkInProgress = false
                    if (available) {
                        updateAvailable(version, url)
                    } else if (error.length > 0) {
                        updateButton.statusMessage = qsTr("Falha ao verificar atualizações: %1").arg(error)
                    } else {
                        updateButton.updateFound = false
                        updateButton.statusMessage = qsTr("O Luar Play já está atualizado (versão %1).").arg(SystemProperties.versionString)
                    }
                    ToolTip.text = updateButton.statusMessage
                }

                function updateInstallStarted()
                {
                    updateButton.statusMessage = qsTr("A instalar atualização. O Luar Play vai reiniciar…")
                    ToolTip.text = updateButton.statusMessage
                }

                function updateInstallFailed(error)
                {
                    updateButton.statusMessage = qsTr("Falha ao instalar atualização: %1").arg(error)
                    ToolTip.text = updateButton.statusMessage
                }

                Component.onCompleted: {
                    AutoUpdateChecker.onUpdateAvailable.connect(updateAvailable)
                    AutoUpdateChecker.onUpdatePackageAvailable.connect(updatePackageAvailable)
                    AutoUpdateChecker.onUpdateDownloadFinished.connect(updateDownloadFinished)
                    AutoUpdateChecker.onUpdateInstallStarted.connect(updateInstallStarted)
                    AutoUpdateChecker.onUpdateInstallFailed.connect(updateInstallFailed)
                    AutoUpdateChecker.onUpdateCheckFinished.connect(updateCheckFinished)
                    updateButton.checkInProgress = true
                    AutoUpdateChecker.start()
                }

                Keys.onDownPressed: {
                    stackView.currentItem.forceActiveFocus(Qt.TabFocus)
                }
            }

            NavigableToolButton {
                id: helpButton
                visible: SystemProperties.hasBrowser

                iconSource: "qrc:/res/question_mark.svg"

                ToolTip.delay: 1000
                ToolTip.timeout: 3000
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Help") + (helpShortcut.nativeText ? (" ("+helpShortcut.nativeText+")") : "")

                Shortcut {
                    id: helpShortcut
                    enabled: helpButton.visible && helpButton.enabled
                    sequence: StandardKey.HelpContents
                    onActivated: helpButton.activate()
                }

                // TODO need to make sure browser is brought to foreground.
                onClicked: Qt.openUrlExternally("https://github.com/moonlight-stream/moonlight-docs/wiki/Setup-Guide");

                Keys.onDownPressed: {
                    stackView.currentItem.forceActiveFocus(Qt.TabFocus)
                }
            }

            NavigableToolButton {
                // TODO: Implement gamepad mapping then unhide this button
                visible: false

                ToolTip.delay: 1000
                ToolTip.timeout: 3000
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Gamepad Mapper")

                iconSource: "qrc:/res/ic_videogame_asset_white_48px.svg"

                onClicked: navigateTo("qrc:/gui/GamepadMapper.qml", GamepadMapper)

                Keys.onDownPressed: {
                    stackView.currentItem.forceActiveFocus(Qt.TabFocus)
                }
            }

            NavigableToolButton {
                id: settingsButton

                iconSource:  "qrc:/res/settings.svg"

                onClicked: navigateTo("qrc:/gui/SettingsView.qml", SettingsView)

                Keys.onDownPressed: {
                    stackView.currentItem.forceActiveFocus(Qt.TabFocus)
                }

                Shortcut {
                    id: settingsShortcut
                    enabled: settingsButton.visible && settingsButton.enabled
                    sequence: StandardKey.Preferences
                    onActivated: settingsButton.activate()
                }

                ToolTip.delay: 1000
                ToolTip.timeout: 3000
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Settings") + (settingsShortcut.nativeText ? (" ("+settingsShortcut.nativeText+")") : "")
            }
        }
    }

    ErrorMessageDialog {
        id: noHwDecoderDialog
        text: qsTr("No functioning hardware accelerated video decoder was detected by Moonlight. " +
                   "Your streaming performance may be severely degraded in this configuration.")
        helpText: qsTr("Click the Help button for more information on solving this problem.")
        helpUrl: "https://github.com/moonlight-stream/moonlight-docs/wiki/Fixing-Hardware-Decoding-Problems"
    }

    NavigableMessageDialog {
        id: wow64Dialog
        standardButtons: Dialog.Ok | Dialog.Cancel
        text: qsTr("This version of Moonlight isn't optimized for your PC. Please download the '%1' version of Moonlight for the best streaming performance.").arg(SystemProperties.friendlyNativeArchName)
        onAccepted: {
            Qt.openUrlExternally("https://github.com/moonlight-stream/moonlight-qt/releases");
        }
    }

    ErrorMessageDialog {
        id: unmappedGamepadDialog
        property string unmappedGamepads : ""
        text: qsTr("Moonlight detected gamepads without a mapping:") + "\n" + unmappedGamepads
        helpTextSeparator: "\n\n"
        helpText: qsTr("Click the Help button for information on how to map your gamepads.")
        helpUrl: "https://github.com/moonlight-stream/moonlight-docs/wiki/Gamepad-Mapping"
    }

    // This dialog appears when quitting via keyboard or gamepad button
    NavigableMessageDialog {
        id: quitConfirmationDialog
        standardButtons: Dialog.Yes | Dialog.No
        text: qsTr("Are you sure you want to quit?")
        // For keyboard/gamepad navigation
        onAccepted: Qt.quit()
    }

    // HACK: This belongs in StreamSegue but keeping a dialog around after the parent
    // dies can trigger bugs in Qt 5.12 that cause the app to crash. For now, we will
    // host this dialog in a QML component that is never destroyed.
    //
    // To repro: Start a stream, cut the network connection to trigger the "Connection
    // terminated" dialog, wait until the app grid times out back to the PC grid, then
    // try to dismiss the dialog.
    ErrorMessageDialog {
        id: streamSegueErrorDialog

        property bool quitAfter: false

        onClosed: {
            if (quitAfter) {
                Qt.quit()
            }

            // StreamSegue assumes its dialog will be re-created each time we
            // start streaming, so fake it by wiping out the text each time.
            text = ""
        }
    }

    NavigableDialog {
        id: addPcDialog
        property string label: qsTr("Enter the IP address of your host PC:")

        standardButtons: Dialog.Ok | Dialog.Cancel

        onOpened: {
            // Force keyboard focus on the textbox so keyboard navigation works
            editText.forceActiveFocus()
        }

        onClosed: {
            editText.clear()
        }

        onAccepted: {
            var trimmed = editText.text ? editText.text.trim() : ""
            if (trimmed.indexOf("luar://") === 0) {
                window.openJoinInviteDialog(trimmed)
            } else if (trimmed.length > 0) {
                ComputerManager.addNewHostManually(trimmed)
            }
        }

        ColumnLayout {
            Label {
                text: addPcDialog.label
                font.bold: true
            }

            TextField {
                id: editText
                Layout.fillWidth: true
                focus: true

                Keys.onReturnPressed: {
                    addPcDialog.accept()
                }

                Keys.onEnterPressed: {
                    addPcDialog.accept()
                }
            }
        }
    }

    // Global Parsec-style incoming pairing request dialog (shown on any page)
    NavigableDialog {
        id: incomingPairDialog
        title: qsTr("Pedido de Ligação (Luar Play)")
        modal: true
        closePolicy: Popup.NoAutoClose
        width: Math.min(window.width - 48, 460)
        standardButtons: Dialog.NoButton

        Component.onCompleted: {
            SunshineHostManager.incomingPairRequest.connect(function() {
                incomingPairDialog.open()
            })
            SunshineHostManager.pendingPairChanged.connect(function() {
                if (!SunshineHostManager.hasPendingPairRequest && incomingPairDialog.visible) {
                    incomingPairDialog.close()
                }
            })
        }

        ColumnLayout {
            width: parent.width
            spacing: 12

            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("«%1» quer parear e ligar-se a este PC.").arg(SunshineHostManager.pendingPairClientName)
                color: "#EAF2F8"
                font.pixelSize: 15
                font.bold: true
            }

            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                visible: SunshineHostManager.hasSavedCredentials
                text: qsTr("Clique em «Aceitar Ligação» para autorizar automaticamente sem digitar PIN.")
                color: "#9FB2C2"
                font.pixelSize: 12
            }

            ColumnLayout {
                Layout.fillWidth: true
                visible: !SunshineHostManager.hasSavedCredentials
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: qsTr("Introduza as credenciais locais do Sunshine para aceitar este pedido:")
                    color: "#9FB2C2"
                    font.pixelSize: 12
                }

                TextField {
                    id: pairUserField
                    Layout.fillWidth: true
                    placeholderText: qsTr("Utilizador do Sunshine")
                    selectByMouse: true
                }

                TextField {
                    id: pairPassField
                    Layout.fillWidth: true
                    placeholderText: qsTr("Palavra-passe do Sunshine")
                    echoMode: TextInput.Password
                    selectByMouse: true
                }

                CheckBox {
                    id: rememberCredsCheck
                    checked: true
                    text: SunshineHostManager.savedCredentialsPersistent
                          ? qsTr("Guardar credenciais neste PC (Windows DPAPI)")
                          : qsTr("Guardar credenciais nesta sessão")
                }
            }

            Label {
                Layout.fillWidth: true
                visible: SunshineHostManager.pendingPairFeedback.length > 0
                wrapMode: Text.WordWrap
                text: SunshineHostManager.pendingPairFeedback
                color: SunshineHostManager.pendingPairBusy ? "#35D6E8" : "#F5A623"
                font.pixelSize: 12
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Button {
                    Layout.fillWidth: true
                    text: qsTr("Recusar")
                    enabled: !SunshineHostManager.pendingPairBusy
                    onClicked: SunshineHostManager.rejectPendingPair()
                }

                Button {
                    Layout.fillWidth: true
                    text: SunshineHostManager.pendingPairBusy ? qsTr("A autorizar…") : qsTr("Aceitar Ligação")
                    enabled: !SunshineHostManager.pendingPairBusy
                    highlighted: true
                    Material.accent: "#27C58B"
                    onClicked: SunshineHostManager.approvePendingPair(
                        pairUserField.text,
                        pairPassField.text,
                        rememberCredsCheck.checked)
                }
            }
        }
    }

    // Global Parsec-style join invite dialog
    NavigableDialog {
        id: joinInviteDialog
        title: qsTr("Entrar por Convite (Luar Play)")
        modal: true
        width: Math.min(window.width - 48, 480)
        standardButtons: Dialog.NoButton

        onOpened: {
            inviteInput.forceActiveFocus()
        }

        ColumnLayout {
            width: parent.width
            spacing: 12

            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("Cole o código de convite (luar://pair?…) recebido do PC Host. O pareamento é feito automaticamente — sem digitar PIN.")
                color: "#9FB2C2"
                font.pixelSize: 12
            }

            TextField {
                id: inviteInput
                Layout.fillWidth: true
                placeholderText: "luar://pair?lan=…&port=47995&token=…"
                selectByMouse: true
                Keys.onReturnPressed: {
                    if (!SunshineHostManager.joinBusy) {
                        SunshineHostManager.joinInvite(inviteInput.text, ComputerManager)
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                visible: SunshineHostManager.joinBusy || SunshineHostManager.joinStatusText.length > 0

                BusyIndicator {
                    running: SunshineHostManager.joinBusy
                    visible: SunshineHostManager.joinBusy
                    implicitWidth: 28
                    implicitHeight: 28
                }

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: SunshineHostManager.joinStatusText
                    color: SunshineHostManager.joinSucceeded
                           ? "#27C58B"
                           : (SunshineHostManager.joinBusy ? "#35D6E8" : "#F5A623")
                    font.pixelSize: 12
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Button {
                    text: SunshineHostManager.joinBusy ? qsTr("Cancelar") : qsTr("Fechar")
                    onClicked: {
                        if (SunshineHostManager.joinBusy) {
                            SunshineHostManager.cancelJoin()
                        } else {
                            joinInviteDialog.close()
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                Button {
                    text: qsTr("Ligar com Convite")
                    enabled: !SunshineHostManager.joinBusy && inviteInput.text.trim().length > 0
                    highlighted: true
                    Material.accent: "#35D6E8"
                    onClicked: SunshineHostManager.joinInvite(inviteInput.text, ComputerManager)
                }
            }
        }
    }

    // Global Luar Play Desktop auto-updater dialog
    NavigableDialog {
        id: updateDialog
        title: qsTr("Atualizações do Luar Play")
        modal: true
        width: Math.min(window.width - 48, 480)
        standardButtons: Dialog.NoButton

        ColumnLayout {
            width: parent.width
            spacing: 12

            Label {
                Layout.fillWidth: true
                text: qsTr("Versão instalada: %1").arg(SystemProperties.versionString)
                color: "#9FB2C2"
                font.pixelSize: 12
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                BusyIndicator {
                    running: updateButton.checkInProgress || updateButton.downloadInProgress
                    visible: running
                    implicitWidth: 28
                    implicitHeight: 28
                }

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: updateButton.statusMessage
                    color: updateButton.updateFound ? "#35D6E8" : "#EAF2F8"
                    font.pixelSize: 13
                }
            }

            Flow {
                Layout.fillWidth: true
                spacing: 10

                Button {
                    text: qsTr("Instalar e Reiniciar")
                    visible: updateButton.downloadedPackagePath.length > 0
                    highlighted: true
                    Material.accent: "#27C58B"
                    onClicked: AutoUpdateChecker.installDownloadedPackage(
                        updateButton.downloadedPackagePath,
                        updateButton.packageSha256)
                }

                Button {
                    text: qsTr("Baixar e Instalar")
                    visible: updateButton.packageReady &&
                             updateButton.downloadedPackagePath.length === 0 &&
                             !updateButton.downloadInProgress
                    highlighted: true
                    Material.accent: "#35D6E8"
                    onClicked: {
                        updateButton.downloadInProgress = true
                        updateButton.statusMessage = qsTr("A transferir e verificar SHA-256…")
                        AutoUpdateChecker.downloadPackage(
                            updateButton.packageUrl,
                            updateButton.packageSha256,
                            updateButton.packageName)
                    }
                }

                Button {
                    text: qsTr("Abrir no GitHub")
                    visible: SystemProperties.hasBrowser && updateButton.browserUrl.length > 0
                    onClicked: Qt.openUrlExternally(updateButton.browserUrl)
                }

                Button {
                    text: qsTr("Verificar Novamente")
                    enabled: !updateButton.checkInProgress && !updateButton.downloadInProgress
                    onClicked: {
                        updateButton.checkInProgress = true
                        updateButton.statusMessage = qsTr("A verificar atualizações no GitHub…")
                        AutoUpdateChecker.start()
                    }
                }

                Button {
                    text: qsTr("Fechar")
                    onClicked: updateDialog.close()
                }
            }
        }
    }
}
