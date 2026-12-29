import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Layouts 1.3
import QtQuick.Window 2.2
import QtQuick.Controls.Material 2.2

import ComputerManager 1.0
import AutoUpdateChecker 1.0
import LocalGameOverlay 1.0
import SystemOptimizer 1.0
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
    color: luarTheme.bg

    // Unified 14-token design system (shared with Luar Play Web & Android)
    QtObject {
        id: luarTheme
        readonly property string currentId: SunshineHostManager.themeId
        readonly property bool isLight: currentId === "paper"

        readonly property color bg:           currentId === "obsidian" ? "#0C0C0C" : (currentId === "ember" ? "#1B0D2A" : (isLight ? "#F2F5F8" : "#0B1118"))
        readonly property color bgElevated:   currentId === "obsidian" ? "#121212" : (currentId === "ember" ? "#241236" : (isLight ? "#FFFFFF" : "#0D1721"))
        readonly property color surface:      currentId === "obsidian" ? "#1A1A1A" : (currentId === "ember" ? "#311847" : (isLight ? "#E6ECF2" : "#12202E"))
        readonly property color surfaceHover: currentId === "obsidian" ? "#242424" : (currentId === "ember" ? "#3F205A" : (isLight ? "#D9E2EC" : "#173746"))
        readonly property color border:       currentId === "obsidian" ? "#2B2B2B" : (currentId === "ember" ? "#4E2A6E" : (isLight ? "#C7D2DE" : "#1C3443"))
        readonly property color borderStrong: currentId === "obsidian" ? "#454545" : (currentId === "ember" ? "#7E4AA6" : (isLight ? "#9FB0C2" : "#315365"))
        readonly property color fg:           isLight ? "#13202B" : (currentId === "ember" ? "#FFF4E8" : "#EAF2F8")
        readonly property color fgMuted:      isLight ? "#4A5D6E" : (currentId === "ember" ? "#D6B6DD" : "#9FB2C2")
        readonly property color fgSubtle:     isLight ? "#6E8294" : (currentId === "ember" ? "#A686BA" : "#71899A")
        readonly property color accent:       currentId === "obsidian" ? "#E6EDF3" : (currentId === "ember" ? "#FFB64D" : (isLight ? "#0086A8" : "#35D6E8"))
        readonly property color accentFg:     isLight ? "#FFFFFF" : (currentId === "obsidian" ? "#0C0C0C" : (currentId === "ember" ? "#1B0D2A" : "#08141B"))
        readonly property color ok:           isLight ? "#0E8A5F" : (currentId === "ember" ? "#6EE7B0" : "#27C58B")
        readonly property color warn:         isLight ? "#B86E00" : (currentId === "ember" ? "#FFDF7A" : "#F5A623")
        readonly property color danger:       isLight ? "#C6384B" : "#FF6B7D"
    }

    property bool isDashboardPage: !(stackView.currentItem instanceof SettingsView) &&
                                   !(stackView.currentItem instanceof HostView) &&
                                   !(stackView.currentItem instanceof LocalGamesView) &&
                                   !(stackView.currentItem instanceof OptimizerView)

    function openJoinInviteDialog(prefillCode) {
        if (prefillCode && prefillCode.length > 0) {
            inviteInput.text = prefillCode
        }
        joinInviteDialog.open()
    }

    function openThemeDialog() {
        themeDialog.open()
    }

    property bool diagCopied: false

    Timer {
        id: diagResetTimer
        interval: 2000
        onTriggered: window.diagCopied = false
    }

    Timer {
        id: whatsNewTimer
        interval: 600
        repeat: false
        onTriggered: {
            if (isGuiLaunch && SunshineHostManager.hasUnseenWhatsNew && !incomingPairDialog.visible) {
                whatsNewDialog.open()
            }
        }
    }

    // Luar Play visual foundation driven by the 14 semantic tokens above.
    Material.theme: luarTheme.isLight ? Material.Light : Material.Dark
    Material.accent: luarTheme.accent
    Material.primary: luarTheme.surface
    Material.background: luarTheme.bg
    Material.foreground: luarTheme.fg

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
            whatsNewTimer.start()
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

    // Luar Play launcher shell inspired by Clancy Launcher: clean sidebar with
    // left accent bar, "READY TO PLAY" hero banner, and fixed bottom action bar.
    Rectangle {
        id: ultimateSidebar
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: Math.max(210, Math.min(248, window.width * 0.165))
        color: luarTheme.bgElevated
        border.color: luarTheme.border
        border.width: 1
        z: 2

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 14
            spacing: 4

            Row {
                Layout.fillWidth: true
                Layout.preferredHeight: 62
                spacing: 12
                Image {
                    width: 40
                    height: 40
                    source: "qrc:/res/moonlight.svg"
                    sourceSize.width: 80
                    sourceSize.height: 80
                    smooth: true
                    anchors.verticalCenter: parent.verticalCenter
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Label {
                        text: "LUAR PLAY"
                        color: luarTheme.fg
                        font.pixelSize: 17
                        font.bold: true
                        font.letterSpacing: 0.6
                    }
                    Label {
                        text: "v" + SystemProperties.versionString
                        color: luarTheme.fgSubtle
                        font.pixelSize: 11
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                Layout.bottomMargin: 8
                color: luarTheme.border
            }

            Repeater {
                model: [
                    { title: "Início", glyph: "⌂", page: "home" },
                    { title: "Jogos", glyph: "♧", page: "games" },
                    { title: "Partilhar PC (Host)", glyph: "◎", page: "host" },
                    { title: "Otimizador PC", glyph: "⚡", page: "optimizer" },
                    { title: "Definições", glyph: "⚙", page: "settings" },
                    { title: StreamingPreferences.showPerformanceOverlay ? "Overlay FPS (ON)" : "Overlay FPS", glyph: "⌁", page: "performance" },
                    { title: updateButton.visible ? "Atualizações • Nova" : "Atualizações", glyph: "↓", page: "updates" }
                ]

                delegate: ItemDelegate {
                    Layout.fillWidth: true
                    implicitHeight: 42
                    leftPadding: 14
                    highlighted: (modelData.page === "home" && stackView.currentItem instanceof PcView) ||
                                 (modelData.page === "games" && (stackView.currentItem instanceof AppView || stackView.currentItem instanceof LocalGamesView)) ||
                                 (modelData.page === "host" && stackView.currentItem instanceof HostView) ||
                                 (modelData.page === "optimizer" && stackView.currentItem instanceof OptimizerView) ||
                                 (modelData.page === "settings" && stackView.currentItem instanceof SettingsView)
                    background: Rectangle {
                        radius: 10
                        color: parent.highlighted ? luarTheme.surfaceHover : (parent.hovered ? luarTheme.surface : "transparent")

                        Rectangle {
                            width: 3
                            height: 22
                            radius: 2
                            color: luarTheme.accent
                            anchors.left: parent.left
                            anchors.leftMargin: 3
                            anchors.verticalCenter: parent.verticalCenter
                            visible: parent.parent.highlighted
                        }
                    }
                    contentItem: Row {
                        spacing: 12
                        Label {
                            text: modelData.glyph
                            color: parent.parent.highlighted ? luarTheme.accent : luarTheme.fgMuted
                            font.pixelSize: 17
                            width: 22
                            horizontalAlignment: Text.AlignHCenter
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Label {
                            text: modelData.title
                            color: parent.parent.highlighted ? luarTheme.fg : luarTheme.fgMuted
                            font.pixelSize: 13
                            font.bold: parent.parent.highlighted
                            elide: Text.ElideRight
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                    onClicked: {
                        if (modelData.page === "settings") {
                            navigateTo("qrc:/gui/SettingsView.qml", SettingsView)
                        } else if (modelData.page === "games") {
                            navigateTo("qrc:/gui/LocalGamesView.qml", LocalGamesView)
                        } else if (modelData.page === "host") {
                            navigateTo("qrc:/gui/HostView.qml", HostView)
                        } else if (modelData.page === "optimizer") {
                            navigateTo("qrc:/gui/OptimizerView.qml", OptimizerView)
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
                Layout.preferredHeight: 38
                radius: 9
                color: themeBtnArea.containsMouse ? luarTheme.surfaceHover : luarTheme.surface
                border.color: luarTheme.borderStrong
                border.width: 1

                Row {
                    anchors.centerIn: parent
                    spacing: 8
                    Label {
                        text: "◐"
                        color: luarTheme.accent
                        font.pixelSize: 13
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Label {
                        text: qsTr("Aparência / Tema")
                        color: luarTheme.fg
                        font.pixelSize: 12
                        font.bold: true
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }

                MouseArea {
                    id: themeBtnArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: window.openThemeDialog()
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: 4
                Layout.preferredHeight: 38
                radius: 9
                color: supportBtnArea.containsMouse ? luarTheme.surfaceHover : "transparent"
                border.color: luarTheme.borderStrong
                border.width: 1

                Row {
                    anchors.centerIn: parent
                    spacing: 8
                    Label {
                        text: "♡"
                        color: luarTheme.accent
                        font.pixelSize: 13
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Label {
                        text: qsTr("Apoiar / GitHub")
                        color: luarTheme.fg
                        font.pixelSize: 12
                        font.bold: true
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }

                MouseArea {
                    id: supportBtnArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: SunshineHostManager.openSupportPage()
                }
            }
        }
    }

    // Clancy-style "READY TO PLAY" Hero Banner with live specs & quick actions
    Rectangle {
        id: ultimateHeader
        anchors.left: ultimateSidebar.right
        anchors.leftMargin: 16
        anchors.top: parent.top
        anchors.topMargin: 12
        anchors.right: (window.width > 1100) ? ultimateRightPanel.left : parent.right
        anchors.rightMargin: 16
        height: 128
        radius: 12
        color: luarTheme.surface
        border.color: luarTheme.border
        border.width: 1
        clip: true
        visible: window.isDashboardPage
        z: 1

        // Left vertical accent bar
        Rectangle {
            width: 4
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            color: luarTheme.accent
        }

        // Subtle brand watermark on the right
        Image {
            width: 148
            height: 148
            source: "qrc:/res/moonlight.svg"
            sourceSize.width: 256
            sourceSize.height: 256
            opacity: 0.08
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            smooth: true
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.leftMargin: 22
            anchors.rightMargin: 16
            anchors.topMargin: 12
            anchors.bottomMargin: 12
            spacing: 4

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1

                    Label {
                        text: qsTr("PRONTO A JOGAR")
                        color: luarTheme.fg
                        font.pixelSize: 21
                        font.bold: true
                        font.letterSpacing: 0.5
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    Label {
                        text: "Luar Play v" + SystemProperties.versionString + " · " + qsTr("Streaming Host & Cliente de baixa latência")
                        color: luarTheme.fgMuted
                        font.pixelSize: 11
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }

                Rectangle {
                    id: promptPill
                    radius: 10
                    color: promptArea.containsMouse ? luarTheme.surfaceHover : luarTheme.bgElevated
                    border.color: SdlGamepadKeyNavigation.connectedGamepadCount > 0 ? luarTheme.accent : luarTheme.borderStrong
                    border.width: 1
                    implicitWidth: promptRow.implicitWidth + 18
                    implicitHeight: 30

                    property string activeStyle: SdlGamepadKeyNavigation.promptStyle
                    property string styleTag: activeStyle === "playstation" ? "PS"
                                            : (activeStyle === "xbox" ? "XBOX"
                                            : (activeStyle === "steamdeck" ? "DECK"
                                            : (activeStyle === "nintendo" ? "SWITCH" : "PC")))
                    property string hintsText: activeStyle === "playstation" ? qsTr("✕ Abrir · ○ Voltar")
                                             : (activeStyle === "xbox" || activeStyle === "steamdeck" ? qsTr("A Abrir · B Voltar")
                                             : (activeStyle === "nintendo" ? qsTr("B Abrir · A Voltar")
                                             : qsTr("Enter Abrir")))

                    Row {
                        id: promptRow
                        anchors.centerIn: parent
                        spacing: 7

                        Rectangle {
                            radius: 5
                            color: luarTheme.accent
                            implicitWidth: styleTagLbl.implicitWidth + 8
                            implicitHeight: 17
                            anchors.verticalCenter: parent.verticalCenter

                            Label {
                                id: styleTagLbl
                                anchors.centerIn: parent
                                text: promptPill.styleTag + (SdlGamepadKeyNavigation.manualPromptStyle === "auto" ? " · AUTO" : "")
                                color: luarTheme.accentFg
                                font.pixelSize: 9
                                font.bold: true
                            }
                        }

                        Label {
                            text: promptPill.hintsText
                            color: luarTheme.fgMuted
                            font.pixelSize: 10
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    MouseArea {
                        id: promptArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: SdlGamepadKeyNavigation.cycleManualPromptStyle()
                    }

                    ToolTip.visible: promptArea.containsMouse
                    ToolTip.text: (SdlGamepadKeyNavigation.activeControllerName.length > 0
                                   ? SdlGamepadKeyNavigation.activeControllerName + " — "
                                   : "") + qsTr("Clique para alternar ícones (Auto / Xbox / PS / Deck / PC)")
                }
            }

            // Live hardware / stream specs row
            Row {
                Layout.fillWidth: true
                spacing: 12
                clip: true

                Label {
                    text: "● " + StreamingPreferences.width + "×" + StreamingPreferences.height + " · " + StreamingPreferences.fps + " FPS"
                    color: luarTheme.ok
                    font.pixelSize: 11
                    font.bold: true
                }
                Label {
                    text: "● " + (StreamingPreferences.bitrateKbps / 1000).toFixed(0) + " Mbps"
                    color: luarTheme.accent
                    font.pixelSize: 11
                }
                Label {
                    visible: SunshineHostManager.localIp.length > 0
                    text: "● LAN " + SunshineHostManager.localIp
                    color: luarTheme.fgMuted
                    font.pixelSize: 11
                }
                Label {
                    visible: SunshineHostManager.tailscaleIp.length > 0
                    text: "● Tailscale"
                    color: luarTheme.ok
                    font.pixelSize: 11
                }
                Label {
                    text: SunshineHostManager.running ? qsTr("● Host Ativo") : qsTr("● Host Parado")
                    color: SunshineHostManager.running ? luarTheme.ok : luarTheme.fgSubtle
                    font.pixelSize: 11
                }
            }

            // Compact Hero quick action buttons
            Row {
                Layout.topMargin: 2
                spacing: 8

                Rectangle {
                    implicitWidth: inviteQuickLbl.implicitWidth + 22
                    implicitHeight: 28
                    radius: 7
                    color: inviteQuickArea.containsMouse ? luarTheme.surfaceHover : luarTheme.bgElevated
                    border.color: luarTheme.borderStrong
                    border.width: 1
                    Label {
                        id: inviteQuickLbl
                        anchors.centerIn: parent
                        text: qsTr("Entrar por Convite")
                        color: luarTheme.fg
                        font.pixelSize: 11
                        font.bold: true
                    }
                    MouseArea {
                        id: inviteQuickArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: window.openJoinInviteDialog("")
                    }
                }

                Rectangle {
                    implicitWidth: addPcQuickLbl.implicitWidth + 22
                    implicitHeight: 28
                    radius: 7
                    color: addPcQuickArea.containsMouse ? luarTheme.surfaceHover : luarTheme.bgElevated
                    border.color: luarTheme.borderStrong
                    border.width: 1
                    Label {
                        id: addPcQuickLbl
                        anchors.centerIn: parent
                        text: qsTr("Adicionar PC")
                        color: luarTheme.fg
                        font.pixelSize: 11
                        font.bold: true
                    }
                    MouseArea {
                        id: addPcQuickArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: addPcDialog.open()
                    }
                }

                Rectangle {
                    implicitWidth: ovlQuickLbl.implicitWidth + 22
                    implicitHeight: 28
                    radius: 7
                    color: ovlQuickArea.containsMouse ? luarTheme.surfaceHover : luarTheme.bgElevated
                    border.color: LocalGameOverlay.visible ? luarTheme.accent : luarTheme.borderStrong
                    border.width: 1
                    Label {
                        id: ovlQuickLbl
                        anchors.centerIn: parent
                        text: LocalGameOverlay.visible ? qsTr("Overlay (ON)") : qsTr("Overlay Local")
                        color: LocalGameOverlay.visible ? luarTheme.accent : luarTheme.fg
                        font.pixelSize: 11
                        font.bold: true
                    }
                    MouseArea {
                        id: ovlQuickArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: LocalGameOverlay.toggle()
                    }
                }

                Rectangle {
                    implicitWidth: diagQuickLbl.implicitWidth + 22
                    implicitHeight: 28
                    radius: 7
                    color: diagQuickArea.containsMouse ? luarTheme.surfaceHover : luarTheme.bgElevated
                    border.color: luarTheme.borderStrong
                    border.width: 1
                    Label {
                        id: diagQuickLbl
                        anchors.centerIn: parent
                        text: window.diagCopied ? qsTr("Copiado!") : qsTr("Diagnóstico")
                        color: window.diagCopied ? luarTheme.ok : luarTheme.fgMuted
                        font.pixelSize: 11
                        font.bold: true
                    }
                    MouseArea {
                        id: diagQuickArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            SunshineHostManager.copyText(SunshineHostManager.buildDiagnosticsReport())
                            window.diagCopied = true
                            diagResetTimer.restart()
                        }
                    }
                }
            }
        }
    }

    // Launcher search (mockup): filters PcView/AppView delegates by name via
    // their `searchFilter` property.
    TextField {
        id: ultimateSearch
        anchors.top: parent.top
        anchors.topMargin: 12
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

    // Live client-side stream preferences.
    Rectangle {
        id: ultimateRightPanel
        width: 266
        anchors.top: parent.top
        anchors.topMargin: 62
        anchors.right: parent.right
        anchors.rightMargin: 16
        anchors.bottom: ultimateFooter.top
        anchors.bottomMargin: 10
        radius: 14
        color: luarTheme.bgElevated
        border.color: luarTheme.border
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
                color: luarTheme.accent
                font.pixelSize: 12
                font.bold: true
                font.letterSpacing: 0.8
            }

            Rectangle {
                id: streamFitCard
                width: parent.width
                implicitHeight: streamFitCol.implicitHeight + 16
                radius: 10
                color: luarTheme.surface
                border.color: luarTheme.borderStrong
                border.width: 1

                property real mbps: StreamingPreferences.bitrateKbps / 1000.0
                property string tierLabel: mbps <= 10 ? qsTr("Leve · 4G / Wi-Fi")
                                         : (mbps <= 30 ? qsTr("Equilibrado · LAN / Tailscale")
                                         : qsTr("Ultra · LAN Cabo"))
                property color tierColor: mbps <= 10 ? luarTheme.ok
                                        : (mbps <= 30 ? luarTheme.accent
                                        : luarTheme.warn)

                Column {
                    id: streamFitCol
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 6

                    Row {
                        width: parent.width
                        Label {
                            width: parent.width - 54
                            text: qsTr("STREAM FIT")
                            color: luarTheme.fgSubtle
                            font.pixelSize: 9
                            font.bold: true
                            font.letterSpacing: 1
                        }
                        Label {
                            text: streamFitCard.mbps.toFixed(0) + " Mbps"
                            color: streamFitCard.tierColor
                            font.pixelSize: 10
                            font.bold: true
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
                            width: Math.max(parent.width * 0.12, Math.min(parent.width, parent.width * (streamFitCard.mbps / 60.0)))
                            color: streamFitCard.tierColor
                        }
                    }

                    Label {
                        width: parent.width
                        text: streamFitCard.tierLabel
                        color: luarTheme.fg
                        font.pixelSize: 11
                        font.bold: true
                        elide: Text.ElideRight
                    }
                }
            }

            Rectangle { width: parent.width; height: 1; color: luarTheme.border }

            Label {
                text: qsTr("PRESETS RÁPIDOS")
                color: luarTheme.fgSubtle
                font.pixelSize: 9
                font.bold: true
                font.letterSpacing: 1
            }

            Grid {
                id: devicePresetsGrid
                width: parent.width
                columns: 2
                columnSpacing: 6
                rowSpacing: 6

                Repeater {
                    model: [
                        { id: "mobile", title: qsTr("Telemóvel"), spec: "720p · 60 · 10M", w: 1280, h: 720, fps: 60, kbps: 10000, hdr: false, vsync: true, pacing: true },
                        { id: "deck", title: qsTr("Portátil / Deck"), spec: "1080p · 60 · 20M", w: 1920, h: 1080, fps: 60, kbps: 20000, hdr: false, vsync: true, pacing: true },
                        { id: "tv4k", title: qsTr("TV 4K HDR"), spec: "2160p · 60 · 50M", w: 3840, h: 2160, fps: 60, kbps: 50000, hdr: true, vsync: true, pacing: true },
                        { id: "comp", title: qsTr("Competitivo"), spec: "1080p · 120 · 35M", w: 1920, h: 1080, fps: 120, kbps: 35000, hdr: false, vsync: false, pacing: false }
                    ]

                    delegate: Rectangle {
                        property bool isActive: StreamingPreferences.width === modelData.w &&
                                                StreamingPreferences.height === modelData.h &&
                                                StreamingPreferences.fps === modelData.fps &&
                                                StreamingPreferences.bitrateKbps === modelData.kbps &&
                                                StreamingPreferences.enableHdr === modelData.hdr
                        width: (devicePresetsGrid.width - 6) / 2
                        implicitHeight: presetCol.implicitHeight + 12
                        radius: 8
                        color: isActive ? luarTheme.surfaceHover : (presetArea.containsMouse ? luarTheme.surfaceHover : luarTheme.surface)
                        border.color: isActive ? luarTheme.accent : luarTheme.border
                        border.width: 1

                        Column {
                            id: presetCol
                            x: 8
                            y: 6
                            width: parent.width - 16
                            spacing: 2

                            Label {
                                width: parent.width
                                text: modelData.title
                                color: isActive ? luarTheme.accent : luarTheme.fg
                                font.pixelSize: 10
                                font.bold: true
                                elide: Text.ElideRight
                            }

                            Label {
                                width: parent.width
                                text: modelData.spec
                                color: luarTheme.fgMuted
                                font.pixelSize: 9
                                elide: Text.ElideRight
                            }
                        }

                        MouseArea {
                            id: presetArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                StreamingPreferences.width = modelData.w
                                StreamingPreferences.height = modelData.h
                                StreamingPreferences.fps = modelData.fps
                                StreamingPreferences.bitrateKbps = modelData.kbps
                                StreamingPreferences.enableHdr = modelData.hdr
                                StreamingPreferences.enableVsync = modelData.vsync
                                StreamingPreferences.framePacing = modelData.pacing
                                if (modelData.id === "tv4k") {
                                    StreamingPreferences.videoCodecConfig = StreamingPreferences.VCC_AUTO
                                }
                                StreamingPreferences.save()
                            }
                        }
                    }
                }
            }

            Rectangle { width: parent.width; height: 1; color: luarTheme.border }

            Label { text: "Resolução"; color: luarTheme.fgMuted; font.pixelSize: 11 }
            Label {
                text: StreamingPreferences.width + " × " + StreamingPreferences.height
                color: luarTheme.fg
                font.pixelSize: 16
                font.bold: true
            }

            Label { text: "Taxa de atualização"; color: luarTheme.fgMuted; font.pixelSize: 11 }
            Label {
                text: StreamingPreferences.fps + " FPS"
                color: luarTheme.fg
                font.pixelSize: 16
                font.bold: true
            }

            Label { text: "Codec de vídeo"; color: luarTheme.fgMuted; font.pixelSize: 11 }
            Label {
                text: StreamingPreferences.videoCodecConfig === StreamingPreferences.VCC_FORCE_H264 ? "H.264" :
                      (StreamingPreferences.videoCodecConfig === StreamingPreferences.VCC_FORCE_HEVC ? "HEVC (H.265)" :
                      (StreamingPreferences.videoCodecConfig === StreamingPreferences.VCC_FORCE_AV1 ? "AV1" : "Automático"))
                color: luarTheme.fg
                font.pixelSize: 15
                font.bold: true
            }

            Label { text: "Bitrate configurado"; color: luarTheme.fgMuted; font.pixelSize: 11 }
            Label {
                text: (StreamingPreferences.bitrateKbps / 1000).toFixed(1) + " Mbps"
                color: luarTheme.fg
                font.pixelSize: 16
                font.bold: true
            }

            Item { width: 1; height: 4 }

            Button {
                width: parent.width
                text: "Abrir definições"
                onClicked: navigateTo("qrc:/gui/SettingsView.qml", SettingsView)
            }

            Button {
                width: parent.width
                text: qsTr("Aparência / Tema")
                onClicked: window.openThemeDialog()
            }

            Button {
                width: parent.width
                text: StreamingPreferences.showPerformanceOverlay ? "Ocultar overlay FPS" : "Mostrar overlay FPS"
                onClicked: {
                    StreamingPreferences.showPerformanceOverlay = !StreamingPreferences.showPerformanceOverlay
                    StreamingPreferences.save()
                }
            }

            Row {
                width: parent.width
                spacing: 6

                Button {
                    width: (parent.width - 6) / 2
                    leftPadding: 4
                    rightPadding: 4
                    text: qsTr("Backup Perfil")
                    font.pixelSize: 10
                    onClicked: SunshineHostManager.exportProfileBackup()
                }

                Button {
                    width: (parent.width - 6) / 2
                    leftPadding: 4
                    rightPadding: 4
                    text: qsTr("Restaurar")
                    font.pixelSize: 10
                    onClicked: SunshineHostManager.importProfileBackup()
                }
            }

            Label {
                width: parent.width
                visible: SunshineHostManager.profileFeedback.length > 0
                wrapMode: Text.WordWrap
                text: SunshineHostManager.profileFeedback
                color: SunshineHostManager.profileFeedback.indexOf("guardado") >= 0 ||
                       SunshineHostManager.profileFeedback.indexOf("restaurado") >= 0
                       ? luarTheme.ok : luarTheme.warn
                font.pixelSize: 10
            }
            }
        }
    }

    // Fixed Clancy-style bottom action bar across main pages
    Rectangle {
        id: ultimateFooter
        height: 58
        anchors.left: ultimateSidebar.right
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        color: luarTheme.bgElevated
        visible: true
        z: 2

        Rectangle {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 1
            color: luarTheme.border
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 20
            anchors.rightMargin: 20
            spacing: 12

            Rectangle {
                width: 9
                height: 9
                radius: 5
                color: (stackView.currentItem instanceof HostView && !SunshineHostManager.running)
                       ? luarTheme.warn : luarTheme.ok
            }

            Label {
                Layout.fillWidth: true
                elide: Text.ElideRight
                text: (stackView.currentItem instanceof HostView)
                      ? SunshineHostManager.statusText
                      : (qsTr("Pronto a jogar · %1×%2 · %3 FPS · %4 Mbps")
                         .arg(StreamingPreferences.width)
                         .arg(StreamingPreferences.height)
                         .arg(StreamingPreferences.fps)
                         .arg((StreamingPreferences.bitrateKbps / 1000).toFixed(0)))
                color: luarTheme.fgMuted
                font.pixelSize: 12
            }

            Rectangle {
                radius: 6
                color: luarTheme.surface
                border.color: luarTheme.borderStrong
                border.width: 1
                implicitWidth: keyHintLbl.implicitWidth + 16
                implicitHeight: 26

                Label {
                    id: keyHintLbl
                    anchors.centerIn: parent
                    text: (stackView.currentItem instanceof SettingsView) ? "Esc" : "Enter"
                    color: luarTheme.fgMuted
                    font.pixelSize: 11
                    font.bold: true
                }
            }

            Rectangle {
                width: 184
                height: 38
                radius: 10
                color: ctaArea.containsMouse ? Qt.lighter(luarTheme.accent, 1.08) : luarTheme.accent
                opacity: ctaArea.enabled ? 1.0 : 0.5

                Label {
                    anchors.centerIn: parent
                    text: (stackView.currentItem instanceof HostView)
                          ? qsTr("▶ CRIAR CONVITE")
                          : ((stackView.currentItem instanceof SettingsView)
                             ? qsTr("✓ GUARDAR E VOLTAR")
                             : ((stackView.currentItem instanceof LocalGamesView)
                                ? qsTr("▶ VER PCS")
                                : qsTr("▶ JOGAR")))
                    color: luarTheme.accentFg
                    font.pixelSize: 13
                    font.bold: true
                    font.letterSpacing: 0.4
                }

                MouseArea {
                    id: ctaArea
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: !(stackView.currentItem instanceof HostView) || SunshineHostManager.running
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: {
                        if (stackView.currentItem instanceof HostView) {
                            SunshineHostManager.createInvite()
                        } else if (stackView.currentItem instanceof SettingsView) {
                            StreamingPreferences.save()
                            goBack()
                        } else if (stackView.currentItem instanceof LocalGamesView) {
                            navigateTo(initialView, PcView)
                        } else {
                            navigateTo("qrc:/gui/LocalGamesView.qml", LocalGamesView)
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
        anchors.topMargin: window.isDashboardPage ? 152 : 10
        anchors.rightMargin: (window.isDashboardPage && window.width > 1100) ? 298 : 16
        anchors.bottomMargin: 68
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
        height: 44
        anchors.topMargin: 2
        anchors.bottomMargin: 2
        Material.background: luarTheme.bgElevated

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
                color: luarTheme.fg
                font.pixelSize: 15
                font.bold: true
            }

            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                visible: SunshineHostManager.hasSavedCredentials
                text: qsTr("Clique em «Aceitar Ligação» para autorizar automaticamente sem digitar PIN.")
                color: luarTheme.fgMuted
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
                    color: luarTheme.fgMuted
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
                color: SunshineHostManager.pendingPairBusy ? luarTheme.accent : luarTheme.warn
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
                    Material.accent: luarTheme.ok
                    contentItem: Label {
                        text: parent.text
                        color: parent.enabled ? (luarTheme.isLight ? "#FFFFFF" : "#08141B") : luarTheme.fgSubtle
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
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
                color: luarTheme.fgMuted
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
                           ? luarTheme.ok
                           : (SunshineHostManager.joinBusy ? luarTheme.accent : luarTheme.warn)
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
                    Material.accent: luarTheme.accent
                    contentItem: Label {
                        text: parent.text
                        color: parent.enabled ? luarTheme.accentFg : luarTheme.fgSubtle
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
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
                color: luarTheme.fgMuted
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
                    color: updateButton.updateFound ? luarTheme.accent : luarTheme.fg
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
                    Material.accent: luarTheme.ok
                    contentItem: Label {
                        text: parent.text
                        color: parent.enabled ? (luarTheme.isLight ? "#FFFFFF" : "#08141B") : luarTheme.fgSubtle
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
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
                    Material.accent: luarTheme.accent
                    contentItem: Label {
                        text: parent.text
                        color: parent.enabled ? luarTheme.accentFg : luarTheme.fgSubtle
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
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
                    text: qsTr("Ver Novidades")
                    onClicked: {
                        updateDialog.close()
                        whatsNewDialog.open()
                    }
                }

                Button {
                    text: window.diagCopied ? qsTr("Diagnóstico Copiado!") : qsTr("Copiar Diagnóstico")
                    onClicked: {
                        SunshineHostManager.copyText(SunshineHostManager.buildDiagnosticsReport())
                        window.diagCopied = true
                        diagResetTimer.restart()
                    }
                }

                Button {
                    text: qsTr("Fechar")
                    onClicked: updateDialog.close()
                }
            }
        }
    }

    // Unified 4-theme Palette Studio (14 design tokens)
    NavigableDialog {
        id: themeDialog
        title: qsTr("Aparência e Temas — Luar Play")
        modal: true
        width: Math.min(window.width - 48, 460)
        standardButtons: Dialog.NoButton

        ColumnLayout {
            width: parent.width
            spacing: 10

            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("Escolha um tema. Os 14 tokens de cor são aplicados imediatamente a toda a interface e partilhados com o cliente Web.")
                color: luarTheme.fgMuted
                font.pixelSize: 12
            }

            Repeater {
                model: [
                    { id: "luar", name: "Luar Cyan", desc: "Azul-marinho profundo e ciano", bg: "#0B1118", surface: "#12202E", accent: "#35D6E8" },
                    { id: "obsidian", name: "Obsidian", desc: "Preto OLED de alto contraste", bg: "#0C0C0C", surface: "#1A1A1A", accent: "#E6EDF3" },
                    { id: "ember", name: "Ember", desc: "Roxo noturno com acento âmbar", bg: "#1B0D2A", surface: "#311847", accent: "#FFB64D" },
                    { id: "paper", name: "Paper (Claro)", desc: "Visual claro e limpo para o dia", bg: "#F2F5F8", surface: "#E6ECF2", accent: "#0086A8" }
                ]

                delegate: Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 54
                    radius: 10
                    color: SunshineHostManager.themeId === modelData.id ? luarTheme.surfaceHover : luarTheme.surface
                    border.width: SunshineHostManager.themeId === modelData.id ? 2 : 1
                    border.color: SunshineHostManager.themeId === modelData.id ? luarTheme.accent : luarTheme.border

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 12

                        Row {
                            spacing: 4
                            Rectangle { width: 14; height: 22; radius: 4; color: modelData.bg; border.width: 1; border.color: "#446" }
                            Rectangle { width: 14; height: 22; radius: 4; color: modelData.surface; border.width: 1; border.color: "#446" }
                            Rectangle { width: 14; height: 22; radius: 4; color: modelData.accent }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Label {
                                text: modelData.name
                                color: luarTheme.fg
                                font.pixelSize: 13
                                font.bold: true
                            }
                            Label {
                                text: modelData.desc
                                color: luarTheme.fgMuted
                                font.pixelSize: 10
                            }
                        }

                        Label {
                            visible: SunshineHostManager.themeId === modelData.id
                            text: qsTr("ATIVO")
                            color: luarTheme.accent
                            font.pixelSize: 10
                            font.bold: true
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: SunshineHostManager.themeId = modelData.id
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Button {
                    text: qsTr("Fechar")
                    highlighted: true
                    contentItem: Label {
                        text: parent.text
                        color: parent.enabled ? luarTheme.accentFg : luarTheme.fgSubtle
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: themeDialog.close()
                }
            }
        }
    }

    // What's New dialog shown once per version after install or auto-update
    NavigableDialog {
        id: whatsNewDialog
        title: qsTr("Novidades do Luar Play %1").arg(SystemProperties.versionString)
        modal: true
        width: Math.min(window.width - 48, 480)
        standardButtons: Dialog.NoButton

        ColumnLayout {
            width: parent.width
            spacing: 10

            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("• Novo visual do Launcher (estilo painel moderno): Sidebar limpa com barra vertical de acento, Hero Banner «PRONTO A JOGAR» com especificações ao vivo e barra fixa de ação «▶ JOGAR» no rodapé.\n• Novo painel de Perfil Rápido e Imagem no topo das Definições com botões segmentados de Perfil, Modo de Janela e FPS.\n• Inclui convites multi-endereço (LAN, Tailscale, VPN e IP da operadora/DDNS) e compatibilidade com o leitor de QR Code do Luar Play Android.")
                color: luarTheme.fg
                font.pixelSize: 12
                lineHeight: 1.35
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Button {
                    text: qsTr("Escolher Tema")
                    onClicked: {
                        SunshineHostManager.markWhatsNewSeen()
                        whatsNewDialog.close()
                        themeDialog.open()
                    }
                }

                Item { Layout.fillWidth: true }

                Button {
                    text: qsTr("Entendido")
                    highlighted: true
                    contentItem: Label {
                        text: parent.text
                        color: parent.enabled ? luarTheme.accentFg : luarTheme.fgSubtle
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: {
                        SunshineHostManager.markWhatsNewSeen()
                        whatsNewDialog.close()
                    }
                }
            }
        }
    }

    // Zero-injection click-through local overlay (Ctrl + Shift + O)
    LocalOverlayWindow {
        id: localOverlayWindow
    }
}
