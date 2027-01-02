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
    property bool updateBannerDismissed: false
    property bool diagCopied: false

    id: window
    title: qsTr("Luar Play")
    width: Math.min(1320, Math.max(640, Screen.desktopAvailableWidth - 40))
    height: Math.min(760, Math.max(480, Screen.desktopAvailableHeight - 40))
    minimumWidth: Math.min(960, Math.max(640, Screen.desktopAvailableWidth))
    minimumHeight: Math.min(620, Math.max(480, Screen.desktopAvailableHeight))
    color: luarTheme.bg
    flags: SystemProperties.hasDesktopEnvironment
           ? (Qt.Window | Qt.FramelessWindowHint | Qt.WindowMinimizeButtonHint | Qt.WindowMaximizeButtonHint)
           : Qt.Window

    // Unified 6-theme design system — Luar Sunset (Vodka/Leonida warm dark) default.
    // Tokens shared with Android LuarTheme.java.
    QtObject {
        id: luarTheme
        readonly property string currentId: SunshineHostManager.themeId
        readonly property bool isLight: currentId === "paper"

        readonly property color bg:
            currentId === "sunset"   ? "#120B0F" :
            currentId === "crimson"  ? "#0B0B0D" :
            currentId === "obsidian" ? "#0C0C0C" :
            currentId === "ember"    ? "#1B0D2A" :
            isLight                  ? "#F4F1EC" : "#0B1118"

        readonly property color bgElevated:
            currentId === "sunset"   ? "#1A1116" :
            currentId === "crimson"  ? "#111114" :
            currentId === "obsidian" ? "#121212" :
            currentId === "ember"    ? "#241236" :
            isLight                  ? "#FFFFFF" : "#0D1721"

        readonly property color surface:
            currentId === "sunset"   ? "#21161C" :
            currentId === "crimson"  ? "#16161B" :
            currentId === "obsidian" ? "#1A1A1A" :
            currentId === "ember"    ? "#311847" :
            isLight                  ? "#EAE5DE" : "#12202E"

        readonly property color surfaceHover:
            currentId === "sunset"   ? "#2E1F27" :
            currentId === "crimson"  ? "#222229" :
            currentId === "obsidian" ? "#242424" :
            currentId === "ember"    ? "#3F205A" :
            isLight                  ? "#DFD9D0" : "#173746"

        readonly property color border:
            currentId === "sunset"   ? "#34232C" :
            currentId === "crimson"  ? "#24242B" :
            currentId === "obsidian" ? "#2B2B2B" :
            currentId === "ember"    ? "#4E2A6E" :
            isLight                  ? "#CFC8BE" : "#1C3443"

        readonly property color borderStrong:
            currentId === "sunset"   ? "#4E3643" :
            currentId === "crimson"  ? "#34343E" :
            currentId === "obsidian" ? "#454545" :
            currentId === "ember"    ? "#7E4AA6" :
            isLight                  ? "#A89F92" : "#315365"

        readonly property color fg:
            currentId === "sunset"   ? "#FBF5EE" :
            currentId === "crimson"  ? "#F2F2F5" :
            currentId === "ember"    ? "#FFF4E8" :
            isLight                  ? "#1B1418" : "#EAF2F8"

        readonly property color fgMuted:
            currentId === "sunset"   ? "#BCA7B0" :
            currentId === "crimson"  ? "#9898A6" :
            currentId === "ember"    ? "#D6B6DD" :
            isLight                  ? "#5C4E55" : "#9FB2C2"

        readonly property color fgSubtle:
            currentId === "sunset"   ? "#86707A" :
            currentId === "crimson"  ? "#6A6A78" :
            currentId === "ember"    ? "#A686BA" :
            isLight                  ? "#7F6E76" : "#71899A"

        readonly property color accent:
            currentId === "sunset"   ? "#F5A64B" :
            currentId === "crimson"  ? "#E52535" :
            currentId === "obsidian" ? "#E6EDF3" :
            currentId === "ember"    ? "#FFB64D" :
            isLight                  ? "#C26D1F" : "#35D6E8"

        readonly property color accentFg:
            currentId === "sunset"   ? "#160D0B" :
            currentId === "crimson"  ? "#FFFFFF" :
            currentId === "obsidian" ? "#0C0C0C" :
            currentId === "ember"    ? "#1B0D2A" :
            isLight                  ? "#FFFFFF" : "#08141B"

        readonly property color ctaLight: isLight ? "#1B1418" : "#F7F1E8"
        readonly property color ctaLightFg: isLight ? "#FFFFFF" : "#160D0B"

        readonly property color ok:
            isLight ? "#15803D" : (currentId === "ember" ? "#6EE7B0" : "#4ADE80")
        readonly property color warn:
            isLight ? "#B45309" : (currentId === "ember" ? "#FFDF7A" : "#F5A64B")
        readonly property color danger:
            isLight ? "#BE123C" : "#FB7185"

        readonly property color topGradStart:
            currentId === "sunset"   ? "#441731" :
            currentId === "crimson"  ? "#2A1015" :
            currentId === "obsidian" ? "#1A1A1E" :
            currentId === "ember"    ? "#36184E" :
            isLight                  ? "#EFE7DC" : "#122938"
        readonly property color topGradEnd:
            currentId === "sunset"   ? "#1C0E17" :
            currentId === "crimson"  ? "#120C0E" :
            currentId === "obsidian" ? "#111113" :
            currentId === "ember"    ? "#200F30" :
            isLight                  ? "#E5DDD2" : "#0D1822"

        readonly property color heroSkyTop:
            currentId === "sunset"   ? "#3B1531" :
            currentId === "crimson"  ? "#250D14" :
            currentId === "obsidian" ? "#18181C" :
            currentId === "ember"    ? "#2D1247" :
            isLight                  ? "#3F2138" : "#0C2133"
        readonly property color heroSkyMid:
            currentId === "sunset"   ? "#A63A46" :
            currentId === "crimson"  ? "#7B1A26" :
            currentId === "obsidian" ? "#303038" :
            currentId === "ember"    ? "#7A2D66" :
            isLight                  ? "#9F4754" : "#1B4E6B"
        readonly property color heroSkyLow:
            currentId === "sunset"   ? "#EC8142" :
            currentId === "crimson"  ? "#B5302E" :
            currentId === "obsidian" ? "#4B4B55" :
            currentId === "ember"    ? "#D97F3A" :
            isLight                  ? "#E8934E" : "#35A4B8"
        readonly property color heroSun:
            currentId === "sunset"   ? "#FCE9AE" :
            currentId === "crimson"  ? "#FFD3B8" :
            currentId === "obsidian" ? "#E6EDF3" :
            currentId === "ember"    ? "#FFE79B" :
            isLight                  ? "#FCE9AE" : "#D4F7FC"
    }

    property bool isDashboardPage: !(stackView.currentItem instanceof SettingsView) &&
                                   !(stackView.currentItem instanceof HostView) &&
                                   !(stackView.currentItem instanceof LocalGamesView) &&
                                   !(stackView.currentItem instanceof OptimizerView) &&
                                   !(stackView.currentItem instanceof AppView)

    function openJoinInviteDialog(prefillCode) {
        if (prefillCode && prefillCode.length > 0) {
            inviteInput.text = prefillCode
        }
        joinInviteDialog.open()
    }

    function openThemeDialog() {
        themeDialog.open()
    }

    function openUpdateCheck() {
        updateButton.openUpdateCheck()
    }

    function triggerPrimaryPlayAction() {
        if (stackView.currentItem instanceof HostView) {
            SunshineHostManager.createInvite()
        } else if (stackView.currentItem instanceof SettingsView) {
            StreamingPreferences.save()
            goBack()
        } else if (stackView.currentItem instanceof LocalGamesView) {
            navigateTo(initialView, PcView)
        } else if (stackView.currentItem instanceof OptimizerView) {
            SystemOptimizer.setGameBoostActive(!SystemOptimizer.gameBoostActive)
        } else {
            navigateTo("qrc:/gui/LocalGamesView.qml", LocalGamesView)
        }
    }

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

    Material.theme: luarTheme.isLight ? Material.Light : Material.Dark
    Material.accent: luarTheme.accent
    Material.primary: luarTheme.surface
    Material.background: luarTheme.bg
    Material.foreground: luarTheme.fg

    function doEarlyInit() {
        SdlGamepadKeyNavigation.enable()
    }

    Component.onCompleted: {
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
            // Clamp restored window position so it never starts off-screen after monitor changes.
            var maxX = Screen.virtualX + Math.max(0, Screen.desktopAvailableWidth - window.width)
            var maxY = Screen.virtualY + Math.max(0, Screen.desktopAvailableHeight - window.height)
            if (window.x < Screen.virtualX || window.x > maxX) {
                window.x = Screen.virtualX + Math.max(0, Math.floor((Screen.desktopAvailableWidth - window.width) / 2))
            }
            if (window.y < Screen.virtualY || window.y > maxY) {
                window.y = Screen.virtualY + Math.max(0, Math.floor((Screen.desktopAvailableHeight - window.height) / 2))
            }
        } else {
            window.showFullScreen()
        }

        if (isGuiLaunch) {
            if (StreamingPreferences.configurationWarnings) {
                if (SystemProperties.isWow64) {
                    wow64Dialog.open()
                }
                SystemProperties.hasHardwareAccelerationChanged.connect(hasHardwareAccelerationChanged)
                SystemProperties.unmappedGamepadsChanged.connect(hasUnmappedGamepadsChanged)
            }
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

    Text {
        id: tooltipTextLayoutHelper
        visible: false
        font: ToolTip.toolTip.font
        text: ToolTip.toolTip.text
    }

    ToolTip.toolTip.contentWidth: Math.min(tooltipTextLayoutHelper.width, 400)

    function goBack() {
        if (stackView.busy) {
            return
        }
        if (clearOnBack) {
            stackView.pop(null)
            clearOnBack = false
        }
        else {
            stackView.pop()
        }
    }

    // =========================================================================
    // Vodka-style Integrated Top Bar (frameless — no separate OS title bar)
    // =========================================================================
    Rectangle {
        id: vodkaTopBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: toolBar.visible ? 64 : 0
        visible: toolBar.visible
        z: 10
        gradient: Gradient {
            GradientStop { position: 0.0; color: luarTheme.topGradStart }
            GradientStop { position: 1.0; color: luarTheme.topGradEnd }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: luarTheme.border
        }

        // Drag window & double-click maximize/restore on empty header area
        MouseArea {
            anchors.fill: parent
            enabled: SystemProperties.hasDesktopEnvironment
            onPressed: {
                if (typeof window.startSystemMove === "function") {
                    window.startSystemMove()
                }
            }
            onDoubleClicked: {
                if (window.visibility === Window.Maximized) {
                    window.showNormal()
                } else {
                    window.showMaximized()
                }
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 18
            anchors.rightMargin: 10
            spacing: 12

            // Left: Brand icon + wordmark
            Row {
                Layout.alignment: Qt.AlignVCenter
                spacing: 10

                Rectangle {
                    width: 34
                    height: 34
                    radius: 10
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: luarTheme.heroSkyMid }
                        GradientStop { position: 1.0; color: luarTheme.accent }
                    }
                    anchors.verticalCenter: parent.verticalCenter

                    Image {
                        width: 22
                        height: 22
                        anchors.centerIn: parent
                        source: "qrc:/res/moonlight.svg"
                        sourceSize.width: 44
                        sourceSize.height: 44
                        smooth: true
                    }
                }

                Label {
                    text: "Luar Play"
                    color: luarTheme.fg
                    font.pixelSize: 17
                    font.bold: true
                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            Item { Layout.fillWidth: true }

            // Center: Vodka pill navigation bar
            Rectangle {
                id: topNavPillContainer
                Layout.alignment: Qt.AlignVCenter
                radius: 22
                color: luarTheme.isLight ? "#DDD6CC" : "#0D070B"
                border.color: luarTheme.border
                border.width: 1
                implicitWidth: topNavRow.implicitWidth + 8
                implicitHeight: 42

                Row {
                    id: topNavRow
                    anchors.centerIn: parent
                    spacing: 2

                    Repeater {
                        model: [
                            { title: qsTr("Jogar"), page: "home" },
                            { title: qsTr("Configurações"), page: "settings" },
                            { title: qsTr("Jogos Locais"), page: "games" },
                            { title: qsTr("Partilhar PC"), page: "host" },
                            { title: qsTr("Sistema"), page: "optimizer" }
                        ]

                        delegate: Rectangle {
                            property bool active:
                                (modelData.page === "home" && (stackView.currentItem instanceof PcView || stackView.currentItem instanceof AppView)) ||
                                (modelData.page === "settings" && stackView.currentItem instanceof SettingsView) ||
                                (modelData.page === "games" && stackView.currentItem instanceof LocalGamesView) ||
                                (modelData.page === "host" && stackView.currentItem instanceof HostView) ||
                                (modelData.page === "optimizer" && stackView.currentItem instanceof OptimizerView)

                            implicitWidth: navTabLbl.implicitWidth + 28
                            implicitHeight: 34
                            radius: 17
                            color: active
                                   ? luarTheme.ctaLight
                                   : (navTabArea.containsMouse ? luarTheme.surfaceHover : "transparent")

                            Label {
                                id: navTabLbl
                                anchors.centerIn: parent
                                text: modelData.title
                                color: active ? luarTheme.ctaLightFg : luarTheme.fg
                                font.pixelSize: 13
                                font.bold: active
                            }

                            MouseArea {
                                id: navTabArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (modelData.page === "settings") {
                                        navigateTo("qrc:/gui/SettingsView.qml", SettingsView)
                                    } else if (modelData.page === "games") {
                                        navigateTo("qrc:/gui/LocalGamesView.qml", LocalGamesView)
                                    } else if (modelData.page === "host") {
                                        navigateTo("qrc:/gui/HostView.qml", HostView)
                                    } else if (modelData.page === "optimizer") {
                                        navigateTo("qrc:/gui/OptimizerView.qml", OptimizerView)
                                    } else {
                                        navigateTo(initialView, PcView)
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Item { Layout.fillWidth: true }

            // Right: Theme/Profile pill + GitHub Hub pill + integrated window controls
            Row {
                Layout.alignment: Qt.AlignVCenter
                spacing: 8

                Rectangle {
                    implicitWidth: themePillLbl.implicitWidth + 22
                    implicitHeight: 34
                    radius: 17
                    color: themePillArea.containsMouse ? luarTheme.surfaceHover : (luarTheme.isLight ? "#DDD6CC" : "#120A0F")
                    border.color: luarTheme.border
                    border.width: 1
                    anchors.verticalCenter: parent.verticalCenter

                    Label {
                        id: themePillLbl
                        anchors.centerIn: parent
                        text: qsTr("Tema / Perfil")
                        color: luarTheme.fg
                        font.pixelSize: 12
                        font.bold: true
                    }

                    MouseArea {
                        id: themePillArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: window.openThemeDialog()
                    }
                }

                Rectangle {
                    implicitWidth: hubPillLbl.implicitWidth + 22
                    implicitHeight: 34
                    radius: 17
                    color: hubPillArea.containsMouse ? luarTheme.surfaceHover : (luarTheme.isLight ? "#DDD6CC" : "#120A0F")
                    border.color: luarTheme.border
                    border.width: 1
                    anchors.verticalCenter: parent.verticalCenter

                    Label {
                        id: hubPillLbl
                        anchors.centerIn: parent
                        text: "GitHub ↗"
                        color: luarTheme.fg
                        font.pixelSize: 12
                        font.bold: true
                    }

                    MouseArea {
                        id: hubPillArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: SunshineHostManager.openSupportPage()
                    }
                }

                // Integrated frameless window controls (Minimize / Maximize / Close)
                Row {
                    visible: SystemProperties.hasDesktopEnvironment
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2

                    Rectangle {
                        width: 34
                        height: 30
                        radius: 8
                        color: minArea.containsMouse ? luarTheme.surfaceHover : "transparent"
                        Label {
                            anchors.centerIn: parent
                            text: "—"
                            color: luarTheme.fgMuted
                            font.pixelSize: 12
                        }
                        MouseArea {
                            id: minArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: window.showMinimized()
                        }
                    }

                    Rectangle {
                        width: 34
                        height: 30
                        radius: 8
                        color: maxArea.containsMouse ? luarTheme.surfaceHover : "transparent"
                        Label {
                            anchors.centerIn: parent
                            text: window.visibility === Window.Maximized ? "❐" : "□"
                            color: luarTheme.fgMuted
                            font.pixelSize: 13
                        }
                        MouseArea {
                            id: maxArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (window.visibility === Window.Maximized) {
                                    window.showNormal()
                                } else {
                                    window.showMaximized()
                                }
                            }
                        }
                    }

                    Rectangle {
                        width: 36
                        height: 30
                        radius: 8
                        color: closeArea.containsMouse ? "#D93848" : "transparent"
                        Label {
                            anchors.centerIn: parent
                            text: "✕"
                            color: closeArea.containsMouse ? "#FFFFFF" : luarTheme.fgMuted
                            font.pixelSize: 13
                        }
                        MouseArea {
                            id: closeArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: window.close()
                        }
                    }
                }
            }
        }
    }

    // Inline amber Update Banner (shown only when an update is available)
    Rectangle {
        id: inlineUpdateBanner
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: vodkaTopBar.bottom
        anchors.leftMargin: 22
        anchors.rightMargin: 22
        anchors.topMargin: visible ? 10 : 0
        height: visible ? 54 : 0
        radius: 12
        color: luarTheme.isLight ? "#FDF1DF" : "#241712"
        border.color: luarTheme.isLight ? "#E2B57B" : "#5B3B24"
        border.width: 1
        visible: toolBar.visible && updateButton.updateFound && !window.updateBannerDismissed
        z: 5

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 12
            spacing: 12

            Label {
                text: "↓"
                color: luarTheme.accent
                font.pixelSize: 18
                font.bold: true
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1
                Label {
                    text: qsTr("Luar Play %1 disponível").arg(updateButton.latestVersion)
                    color: luarTheme.fg
                    font.pixelSize: 13
                    font.bold: true
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Label {
                    text: updateButton.statusMessage
                    color: luarTheme.fgMuted
                    font.pixelSize: 11
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            Rectangle {
                implicitWidth: laterLbl.implicitWidth + 18
                implicitHeight: 30
                radius: 15
                color: laterArea.containsMouse ? luarTheme.surfaceHover : "transparent"
                Label {
                    id: laterLbl
                    anchors.centerIn: parent
                    text: qsTr("Mais tarde")
                    color: luarTheme.fgMuted
                    font.pixelSize: 12
                    font.bold: true
                }
                MouseArea {
                    id: laterArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: window.updateBannerDismissed = true
                }
            }

            Rectangle {
                implicitWidth: updNowLbl.implicitWidth + 28
                implicitHeight: 34
                radius: 17
                color: updNowArea.containsMouse ? Qt.lighter(luarTheme.accent, 1.08) : luarTheme.accent
                Label {
                    id: updNowLbl
                    anchors.centerIn: parent
                    text: qsTr("Atualizar")
                    color: luarTheme.accentFg
                    font.pixelSize: 12
                    font.bold: true
                }
                MouseArea {
                    id: updNowArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: updateDialog.open()
                }
            }
        }
    }

    // Main Content Area (full width — no left sidebar)
    Item {
        id: mainPanelCard
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: inlineUpdateBanner.visible ? inlineUpdateBanner.bottom : vodkaTopBar.bottom
        anchors.topMargin: inlineUpdateBanner.visible ? 10 : 0
        anchors.bottom: toolBar.visible ? ultimateFooter.top : parent.bottom
        clip: true
        z: 1

        // Full-bleed Vodka-style Sunset / Moonlight Skyline Hero
        Rectangle {
            id: ultimateHeader
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 248
            clip: true
            visible: window.isDashboardPage && toolBar.visible
            gradient: Gradient {
                GradientStop { position: 0.0; color: luarTheme.heroSkyTop }
                GradientStop { position: 0.56; color: luarTheme.heroSkyMid }
                GradientStop { position: 1.0; color: luarTheme.heroSkyLow }
            }

            // Soft horizon clouds
            Rectangle {
                width: 220; height: 14; radius: 7
                color: luarTheme.heroSun; opacity: 0.16
                x: parent.width * 0.09; y: 36
            }
            Rectangle {
                width: 170; height: 10; radius: 5
                color: luarTheme.heroSun; opacity: 0.14
                x: parent.width * 0.69; y: 26
            }
            Rectangle {
                width: 190; height: 12; radius: 6
                color: luarTheme.heroSun; opacity: 0.12
                x: parent.width * 0.16; y: 68
            }

            // Glowing Sun / Moon disc behind skyline
            Rectangle {
                id: heroSunGlow
                width: 276; height: 276; radius: 138
                color: luarTheme.heroSun; opacity: 0.16
                anchors.horizontalCenter: parent.horizontalCenter
                y: 26
            }
            Rectangle {
                id: heroSunDisc
                width: 226; height: 226; radius: 113
                color: luarTheme.heroSun; opacity: 0.94
                anchors.horizontalCenter: parent.horizontalCenter
                y: 50
            }

            // Horizon hills
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                y: 162
                height: 36
                color: luarTheme.heroSkyTop
                opacity: 0.72
            }

            // Stylized city skyline silhouette centered over sun
            Item {
                width: 440
                height: 140
                anchors.horizontalCenter: parent.horizontalCenter
                y: 72

                Rectangle { x: 18;  y: 66; width: 48; height: 74; color: "#220E19" }
                Rectangle { x: 74;  y: 28; width: 46; height: 112; color: "#1C0B15"
                    Grid { x: 8; y: 12; columns: 2; spacing: 8
                        Repeater { model: 6; Rectangle { width: 5; height: 7; color: luarTheme.heroSun; opacity: 0.78 } } } }
                Rectangle { x: 128; y: 50; width: 58; height: 90; color: "#240F1B"
                    Grid { x: 10; y: 12; columns: 3; spacing: 7
                        Repeater { model: 6; Rectangle { width: 5; height: 7; color: luarTheme.heroSun; opacity: 0.7 } } } }
                Rectangle { x: 194; y: 10; width: 52; height: 130; color: "#190913"
                    Grid { x: 10; y: 12; columns: 2; spacing: 10
                        Repeater { model: 8; Rectangle { width: 5; height: 8; color: luarTheme.heroSun; opacity: 0.85 } } } }
                Rectangle { x: 254; y: 38; width: 54; height: 102; color: "#210D18"
                    Grid { x: 10; y: 14; columns: 3; spacing: 8
                        Repeater { model: 6; Rectangle { width: 5; height: 7; color: luarTheme.heroSun; opacity: 0.72 } } } }
                Rectangle { x: 316; y: 54; width: 44; height: 86; color: "#1D0B16"
                    Grid { x: 8; y: 14; columns: 2; spacing: 8
                        Repeater { model: 4; Rectangle { width: 5; height: 7; color: luarTheme.heroSun; opacity: 0.75 } } } }
                Rectangle { x: 368; y: 78; width: 56; height: 62; color: "#240E1A" }
            }

            // Water surface base & reflection shimmer bars
            Rectangle {
                id: waterBase
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 68
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#321426" }
                    GradientStop { position: 1.0; color: luarTheme.bg }
                }
            }

            Column {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 188
                spacing: 5
                Repeater {
                    model: [200, 168, 136, 110, 82, 54]
                    delegate: Rectangle {
                        width: modelData
                        height: 3
                        radius: 2
                        anchors.horizontalCenter: parent.horizontalCenter
                        color: luarTheme.heroSun
                        opacity: 0.28 - (index * 0.03)
                    }
                }
            }

            // Bottom subtle dark vignette for razor-sharp white typography
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 120
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#00000000" }
                    GradientStop { position: 1.0; color: luarTheme.bg }
                }
            }

            // Left: Hero Headline + live hardware summary
            Column {
                anchors.left: parent.left
                anchors.leftMargin: 36
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 22
                spacing: 4

                Label {
                    text: qsTr("Pronto para jogar")
                    color: "#FBF5EE"
                    font.pixelSize: 38
                    font.bold: true
                }

                Label {
                    text: (SystemOptimizer.gpuName.length > 0 ? SystemOptimizer.gpuName : qsTr("Cliente & Host")) +
                          " · " + SystemOptimizer.ramTotalGb.toFixed(0) + " GB RAM · " +
                          (SunshineHostManager.running ? qsTr("Host Ativo") : qsTr("Host Parado"))
                    color: "#EADCE2"
                    font.pixelSize: 13
                    font.bold: true
                }
            }

            // Right: Signature Vodka cream-white split Play CTA pill
            Rectangle {
                id: heroSplitCta
                anchors.right: parent.right
                anchors.rightMargin: 36
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 22
                width: 178
                height: 50
                radius: 25
                color: "#F7F1E8"

                RowLayout {
                    anchors.fill: parent
                    spacing: 0

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: 25
                        color: heroPlayArea.containsMouse ? "#FFFFFF" : "transparent"

                        Label {
                            anchors.centerIn: parent
                            text: qsTr("▶  Jogar")
                            color: "#160D0B"
                            font.pixelSize: 15
                            font.bold: true
                        }

                        MouseArea {
                            id: heroPlayArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: window.triggerPrimaryPlayAction()
                        }
                    }

                    Rectangle {
                        width: 1
                        height: 28
                        color: "#33160D0B"
                    }

                    Rectangle {
                        width: 48
                        Layout.fillHeight: true
                        radius: 24
                        color: heroMoreArea.containsMouse ? "#E8DFD3" : "transparent"

                        Label {
                            anchors.centerIn: parent
                            text: "^"
                            color: "#160D0B"
                            font.pixelSize: 15
                            font.bold: true
                        }

                        MouseArea {
                            id: heroMoreArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: quickActionsMenu.open()
                        }
                    }
                }

                Menu {
                    id: quickActionsMenu
                    y: heroSplitCta.height + 6
                    x: heroSplitCta.width - 210
                    width: 210

                    MenuItem {
                        text: qsTr("Entrar por Convite / QR…")
                        onTriggered: window.openJoinInviteDialog("")
                    }
                    MenuItem {
                        text: qsTr("Adicionar PC manualmente…")
                        onTriggered: addPcDialog.open()
                    }
                    MenuItem {
                        text: LocalGameOverlay.visible ? qsTr("Ocultar Overlay Local") : qsTr("Mostrar Overlay Local")
                        onTriggered: LocalGameOverlay.toggle()
                    }
                    MenuItem {
                        text: qsTr("Backup do Perfil…")
                        onTriggered: SunshineHostManager.exportProfileBackup()
                    }
                    MenuItem {
                        text: qsTr("Copiar Diagnóstico")
                        onTriggered: {
                            SunshineHostManager.copyText(SunshineHostManager.buildDiagnosticsReport())
                            window.diagCopied = true
                            diagResetTimer.restart()
                        }
                    }
                    MenuItem {
                        text: qsTr("Ícones comando (%1)").arg(SdlGamepadKeyNavigation.promptStyle.toUpperCase())
                        onTriggered: SdlGamepadKeyNavigation.cycleManualPromptStyle()
                    }
                }
            }
        }

        // 4-Column Telemetry Strip right beneath the Hero (matches Vodka screenshot 1)
        Rectangle {
            id: heroSpecsStrip
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: ultimateHeader.bottom
            height: 74
            color: luarTheme.bg
            visible: window.isDashboardPage && toolBar.visible

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: luarTheme.border
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 36
                anchors.rightMargin: 36
                spacing: 24

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Label { text: qsTr("Streaming"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                    Label {
                        text: (StreamingPreferences.bitrateKbps / 1000).toFixed(0) + " Mbps · " + StreamingPreferences.fps + " FPS"
                        color: luarTheme.fg; font.pixelSize: 14; font.bold: true
                        elide: Text.ElideRight; Layout.fillWidth: true
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Label { text: qsTr("Ecrã"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                    Label {
                        text: StreamingPreferences.width + "×" + StreamingPreferences.height + (StreamingPreferences.enableHdr ? " HDR" : "")
                        color: luarTheme.fg; font.pixelSize: 14; font.bold: true
                        elide: Text.ElideRight; Layout.fillWidth: true
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Label { text: qsTr("Host & Rede"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                    Label {
                        text: SunshineHostManager.running
                              ? (SunshineHostManager.localIp.length > 0 ? "LAN " + SunshineHostManager.localIp : qsTr("Online"))
                              : qsTr("Host parado")
                        color: SunshineHostManager.running ? luarTheme.ok : luarTheme.fg
                        font.pixelSize: 14; font.bold: true
                        elide: Text.ElideRight; Layout.fillWidth: true
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Label { text: qsTr("Saúde do PC"); color: luarTheme.fgMuted; font.pixelSize: 11 }
                    Label {
                        text: SystemOptimizer.healthScore + "/100 · " + (SystemOptimizer.recommendedEncoder.length > 0 ? SystemOptimizer.recommendedEncoder : qsTr("Auto"))
                        color: luarTheme.accent
                        font.pixelSize: 14; font.bold: true
                        elide: Text.ElideRight; Layout.fillWidth: true
                    }
                }
            }
        }

        // Section strip below Telemetry: COMPUTADORES + quick actions + search
        RowLayout {
            id: dashboardSectionRow
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: heroSpecsStrip.bottom
            anchors.leftMargin: 36
            anchors.rightMargin: 36
            anchors.topMargin: 14
            height: 36
            spacing: 10
            visible: window.isDashboardPage && toolBar.visible

            Rectangle { width: 3; height: 14; radius: 2; color: luarTheme.accent }

            Label {
                text: qsTr("COMPUTADORES")
                color: luarTheme.fgMuted
                font.pixelSize: 11
                font.bold: true
                font.letterSpacing: 1.4
            }

            Item { Layout.fillWidth: true }

            Rectangle {
                implicitWidth: invLbl.implicitWidth + 20
                implicitHeight: 30
                radius: 15
                color: invArea.containsMouse ? luarTheme.surfaceHover : luarTheme.surface
                border.color: luarTheme.border
                border.width: 1
                Label {
                    id: invLbl
                    anchors.centerIn: parent
                    text: qsTr("Entrar por Convite")
                    color: luarTheme.fg
                    font.pixelSize: 11
                    font.bold: true
                }
                MouseArea {
                    id: invArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                    onClicked: window.openJoinInviteDialog("")
                }
            }

            Rectangle {
                implicitWidth: addLbl.implicitWidth + 20
                implicitHeight: 30
                radius: 15
                color: addArea.containsMouse ? luarTheme.surfaceHover : luarTheme.surface
                border.color: luarTheme.border
                border.width: 1
                Label {
                    id: addLbl
                    anchors.centerIn: parent
                    text: qsTr("+ Adicionar PC")
                    color: luarTheme.accent
                    font.pixelSize: 11
                    font.bold: true
                }
                MouseArea {
                    id: addArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                    onClicked: addPcDialog.open()
                }
            }

            TextField {
                id: ultimateSearch
                Layout.preferredWidth: 190
                Layout.preferredHeight: 32
                placeholderText: qsTr("Pesquisar PC…")
                font.pixelSize: 12
                onTextChanged: {
                    var current = stackView.currentItem
                    if (current && "searchFilter" in current) {
                        current.searchFilter = text
                    }
                }
            }
        }

        // Slim contextual back bar for nested AppView pages
        RowLayout {
            id: nestedBackBar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 18
            height: 34
            spacing: 12
            visible: toolBar.visible && stackView.depth > 1 && (stackView.currentItem instanceof AppView)
            z: 2

            Rectangle {
                implicitWidth: backLbl.implicitWidth + 24
                implicitHeight: 32
                radius: 16
                color: backArea.containsMouse ? luarTheme.surfaceHover : luarTheme.surface
                border.color: luarTheme.borderStrong
                border.width: 1
                Label {
                    id: backLbl
                    anchors.centerIn: parent
                    text: qsTr("← Voltar")
                    color: luarTheme.fg
                    font.pixelSize: 12
                    font.bold: true
                }
                MouseArea {
                    id: backArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                    onClicked: goBack()
                }
            }

            Label {
                Layout.fillWidth: true
                text: stackView.currentItem ? stackView.currentItem.objectName : ""
                color: luarTheme.fg
                font.pixelSize: 16
                font.bold: true
                elide: Text.ElideRight
            }
        }

        StackView {
            id: stackView
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: (window.isDashboardPage && toolBar.visible)
                         ? dashboardSectionRow.bottom
                         : (nestedBackBar.visible ? nestedBackBar.bottom : parent.top)
            anchors.topMargin: (window.isDashboardPage && toolBar.visible) ? 6 : 0
            anchors.bottom: parent.bottom
            clip: true
            focus: true

            Component.onCompleted: {
                doEarlyInit()
                push(initialView)
            }

            onCurrentItemChanged: {
                if (currentItem) {
                    currentItem.forceActiveFocus()
                }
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
                } else {
                    quitConfirmationDialog.open()
                }
            }

            Keys.onBackPressed: {
                if (!toolBar.visible || stackView.busy) {
                    return
                }
                if (depth > 1) {
                    goBack()
                } else {
                    quitConfirmationDialog.open()
                }
            }

            Keys.onMenuPressed: {
                settingsButton.activate()
            }

            Keys.onHangupPressed: {
                settingsButton.activate()
            }
        }
    }

    // =========================================================================
    // Vodka-style Full-Width Bottom Footer Bar
    // =========================================================================
    Rectangle {
        id: ultimateFooter
        height: 62
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        color: luarTheme.bg
        visible: toolBar.visible
        z: 5

        Rectangle {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 1
            color: luarTheme.border
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 28
            anchors.rightMargin: 28
            spacing: 16

            // Version / Update pill
            Rectangle {
                implicitWidth: verPillCol.implicitWidth + 28
                implicitHeight: 40
                radius: 20
                color: updateButton.updateFound
                       ? luarTheme.accent
                       : (verArea.containsMouse ? luarTheme.surfaceHover : luarTheme.surface)
                border.color: updateButton.updateFound ? luarTheme.accent : luarTheme.border
                border.width: 1

                Column {
                    id: verPillCol
                    anchors.centerIn: parent
                    spacing: 0
                    Label {
                        text: "v" + SystemProperties.versionString
                        color: updateButton.updateFound ? luarTheme.accentFg : luarTheme.fg
                        font.pixelSize: 11
                        font.bold: true
                    }
                    Label {
                        text: updateButton.updateFound
                              ? qsTr("Atualização v%1").arg(updateButton.latestVersion)
                              : qsTr("Verificar atualizações")
                        color: updateButton.updateFound ? luarTheme.accentFg : luarTheme.fgMuted
                        font.pixelSize: 10
                    }
                }

                MouseArea {
                    id: verArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: updateButton.openUpdateCheck()
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1
                Label {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    text: (stackView.currentItem instanceof HostView)
                          ? SunshineHostManager.statusText
                          : qsTr("Pronto para jogar")
                    color: luarTheme.fg
                    font.pixelSize: 13
                    font.bold: true
                }
                Label {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    text: StreamingPreferences.width + "×" + StreamingPreferences.height +
                          " · " + StreamingPreferences.fps + " FPS · " +
                          (StreamingPreferences.bitrateKbps / 1000).toFixed(0) + " Mbps · " +
                          qsTr("Ctrl+Shift+O abre o overlay local")
                    color: luarTheme.fgMuted
                    font.pixelSize: 11
                }
            }

            // Warm Amber Primary Action Pill
            Rectangle {
                width: 184
                height: 42
                radius: 21
                color: ctaArea.containsMouse ? Qt.lighter(luarTheme.accent, 1.08) : luarTheme.accent
                opacity: ctaArea.enabled ? 1.0 : 0.5

                Label {
                    anchors.centerIn: parent
                    text: (stackView.currentItem instanceof HostView)
                          ? qsTr("▶ Criar Convite")
                          : ((stackView.currentItem instanceof SettingsView)
                             ? qsTr("✓ Guardar")
                             : ((stackView.currentItem instanceof LocalGamesView)
                                ? qsTr("▶ Ver PCs")
                                : ((stackView.currentItem instanceof OptimizerView)
                                   ? (SystemOptimizer.gameBoostActive ? qsTr("● Modo Jogo ON") : qsTr("⚡ Modo Jogo"))
                                   : qsTr("▶ Jogar"))))
                    color: luarTheme.accentFg
                    font.pixelSize: 14
                    font.bold: true
                }

                MouseArea {
                    id: ctaArea
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: !(stackView.currentItem instanceof HostView) || SunshineHostManager.running
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: window.triggerPrimaryPlayAction()
                }
            }
        }
    }

    // Subtle frameless edge/corner resize handles (active only when windowed on desktop)
    MouseArea {
        visible: SystemProperties.hasDesktopEnvironment && window.visibility === Window.Windowed
        anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 5; z: 50
        cursorShape: Qt.SizeHorCursor
        onPressed: if (typeof window.startSystemResize === "function") window.startSystemResize(Qt.LeftEdge)
    }
    MouseArea {
        visible: SystemProperties.hasDesktopEnvironment && window.visibility === Window.Windowed
        anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; width: 5; z: 50
        cursorShape: Qt.SizeHorCursor
        onPressed: if (typeof window.startSystemResize === "function") window.startSystemResize(Qt.RightEdge)
    }
    MouseArea {
        visible: SystemProperties.hasDesktopEnvironment && window.visibility === Window.Windowed
        anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 5; z: 50
        cursorShape: Qt.SizeVerCursor
        onPressed: if (typeof window.startSystemResize === "function") window.startSystemResize(Qt.TopEdge)
    }
    MouseArea {
        visible: SystemProperties.hasDesktopEnvironment && window.visibility === Window.Windowed
        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 5; z: 50
        cursorShape: Qt.SizeVerCursor
        onPressed: if (typeof window.startSystemResize === "function") window.startSystemResize(Qt.BottomEdge)
    }
    MouseArea {
        visible: SystemProperties.hasDesktopEnvironment && window.visibility === Window.Windowed
        anchors.right: parent.right; anchors.bottom: parent.bottom; width: 12; height: 12; z: 51
        cursorShape: Qt.SizeFDiagCursor
        onPressed: if (typeof window.startSystemResize === "function") window.startSystemResize(Qt.RightEdge | Qt.BottomEdge)
    }
    MouseArea {
        visible: SystemProperties.hasDesktopEnvironment && window.visibility === Window.Windowed
        anchors.left: parent.left; anchors.bottom: parent.bottom; width: 12; height: 12; z: 51
        cursorShape: Qt.SizeBDiagCursor
        onPressed: if (typeof window.startSystemResize === "function") window.startSystemResize(Qt.LeftEdge | Qt.BottomEdge)
    }

    // Polling lifecycle timers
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
        if (isGuiLaunch) {
            if (!visible) {
                inactivityTimer.stop()
                if (pollingActive) {
                    ComputerManager.stopPollingAsync()
                    pollingActive = false
                }
            }
            else if (active) {
                inactivityTimer.stop()
                if (!pollingActive) {
                    ComputerManager.startPolling()
                    pollingActive = true
                }
            }
        }
        SdlGamepadKeyNavigation.notifyWindowFocus(visible && active)
    }

    onActiveChanged: {
        if (isGuiLaunch) {
            if (active) {
                inactivityTimer.stop()
                if (!pollingActive) {
                    ComputerManager.startPolling()
                    pollingActive = true
                }
            }
            else {
                inactivityTimer.restart()
            }
        }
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
            stackView.pop(existingItem)
        }
        else {
            stackView.push(url)
        }
    }

    // Hidden compatibility header (StreamSegue toggles toolBar.visible!)
    header: Item {
        id: toolBar
        height: 0
        implicitHeight: 0
        clip: true
        visible: true

        NavigableToolButton {
            id: updateButton
            visible: false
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

            function openUpdateCheck() {
                if (!updateButton.downloadInProgress) {
                    updateButton.checkInProgress = true
                    updateButton.statusMessage = qsTr("A verificar atualizações no GitHub…")
                    AutoUpdateChecker.start()
                }
                updateDialog.open()
            }

            function updateAvailable(version, url) {
                updateButton.latestVersion = version
                updateButton.browserUrl = url
                updateButton.updateFound = true
                updateButton.statusMessage = qsTr("Nova versão do Luar Play disponível: %1").arg(version)
                window.updateBannerDismissed = false
            }

            function updatePackageAvailable(version, assetName, url, sha256) {
                updateButton.latestVersion = version
                updateButton.packageName = assetName
                updateButton.packageUrl = url
                updateButton.packageSha256 = sha256
                updateButton.packageReady = true
                updateButton.statusMessage = qsTr("Atualização %1 pronta para transferir e verificar (SHA-256).").arg(version)
            }

            function updateDownloadFinished(success, packagePath, error) {
                updateButton.downloadInProgress = false
                if (success) {
                    updateButton.downloadedPackagePath = packagePath
                    updateButton.statusMessage = qsTr("Pacote verificado com SHA-256! Clique em «Instalar e Reiniciar».")
                } else {
                    updateButton.statusMessage = qsTr("Falha ao transferir atualização: %1").arg(error)
                }
            }

            function updateCheckFinished(available, version, url, error) {
                updateButton.checkInProgress = false
                if (available) {
                    updateAvailable(version, url)
                } else if (error.length > 0) {
                    updateButton.statusMessage = qsTr("Falha ao verificar atualizações: %1").arg(error)
                } else {
                    updateButton.updateFound = false
                    updateButton.statusMessage = qsTr("O Luar Play já está atualizado (versão %1).").arg(SystemProperties.versionString)
                }
            }

            function updateInstallStarted() {
                updateButton.statusMessage = qsTr("A instalar atualização. O Luar Play vai reiniciar…")
            }

            function updateInstallFailed(error) {
                updateButton.statusMessage = qsTr("Falha ao instalar atualização: %1").arg(error)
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
        }

        NavigableToolButton {
            id: settingsButton
            visible: false
            onClicked: navigateTo("qrc:/gui/SettingsView.qml", SettingsView)
            Shortcut {
                enabled: toolBar.visible
                sequence: StandardKey.Preferences
                onActivated: settingsButton.activate()
            }
        }

        Shortcut {
            enabled: toolBar.visible && (stackView.currentItem instanceof PcView)
            sequence: StandardKey.New
            onActivated: addPcDialog.open()
        }
        Shortcut {
            enabled: toolBar.visible
            sequence: StandardKey.HelpContents
            onActivated: Qt.openUrlExternally("https://github.com/moonlight-stream/moonlight-docs/wiki/Setup-Guide")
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
        onAccepted: Qt.openUrlExternally("https://github.com/moonlight-stream/moonlight-qt/releases")
    }

    ErrorMessageDialog {
        id: unmappedGamepadDialog
        property string unmappedGamepads : ""
        text: qsTr("Moonlight detected gamepads without a mapping:") + "\n" + unmappedGamepads
        helpTextSeparator: "\n\n"
        helpText: qsTr("Click the Help button for information on how to map your gamepads.")
        helpUrl: "https://github.com/moonlight-stream/moonlight-docs/wiki/Gamepad-Mapping"
    }

    NavigableMessageDialog {
        id: quitConfirmationDialog
        standardButtons: Dialog.Yes | Dialog.No
        text: qsTr("Are you sure you want to quit?")
        onAccepted: Qt.quit()
    }

    ErrorMessageDialog {
        id: streamSegueErrorDialog
        property bool quitAfter: false
        onClosed: {
            if (quitAfter) {
                Qt.quit()
            }
            text = ""
        }
    }

    NavigableDialog {
        id: addPcDialog
        property string label: qsTr("Enter the IP address of your host PC:")
        standardButtons: Dialog.Ok | Dialog.Cancel
        onOpened: editText.forceActiveFocus()
        onClosed: editText.clear()
        onAccepted: {
            var trimmed = editText.text ? editText.text.trim() : ""
            if (trimmed.indexOf("luar://") === 0) {
                window.openJoinInviteDialog(trimmed)
            } else if (trimmed.length > 0) {
                ComputerManager.addNewHostManually(trimmed)
            }
        }
        ColumnLayout {
            Label { text: addPcDialog.label; font.bold: true; color: luarTheme.fg }
            TextField {
                id: editText
                Layout.fillWidth: true
                focus: true
                Keys.onReturnPressed: addPcDialog.accept()
                Keys.onEnterPressed: addPcDialog.accept()
            }
        }
    }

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
                Layout.fillWidth: true; wrapMode: Text.WordWrap
                text: qsTr("«%1» quer parear e ligar-se a este PC.").arg(SunshineHostManager.pendingPairClientName)
                color: luarTheme.fg; font.pixelSize: 15; font.bold: true
            }

            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap
                visible: SunshineHostManager.hasSavedCredentials
                text: qsTr("Clique em «Aceitar Ligação» para autorizar automaticamente sem digitar PIN.")
                color: luarTheme.fgMuted; font.pixelSize: 12
            }

            ColumnLayout {
                Layout.fillWidth: true
                visible: !SunshineHostManager.hasSavedCredentials
                spacing: 8
                Label {
                    Layout.fillWidth: true; wrapMode: Text.WordWrap
                    text: qsTr("Introduza as credenciais locais do Sunshine para aceitar este pedido:")
                    color: luarTheme.fgMuted; font.pixelSize: 12
                }
                TextField { id: pairUserField; Layout.fillWidth: true; placeholderText: qsTr("Utilizador do Sunshine"); selectByMouse: true }
                TextField { id: pairPassField; Layout.fillWidth: true; placeholderText: qsTr("Palavra-passe do Sunshine"); echoMode: TextInput.Password; selectByMouse: true }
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
                        color: parent.enabled ? "#111A14" : luarTheme.fgSubtle
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: SunshineHostManager.approvePendingPair(pairUserField.text, pairPassField.text, rememberCredsCheck.checked)
                }
            }
        }
    }

    NavigableDialog {
        id: joinInviteDialog
        title: qsTr("Entrar por Convite (Luar Play)")
        modal: true
        width: Math.min(window.width - 48, 480)
        standardButtons: Dialog.NoButton
        onOpened: inviteInput.forceActiveFocus()

        ColumnLayout {
            width: parent.width
            spacing: 12
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap
                text: qsTr("Cole o código de convite (luar://pair?…) recebido do PC Host. O pareamento é feito automaticamente — sem digitar PIN.")
                color: luarTheme.fgMuted; font.pixelSize: 12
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
                BusyIndicator { running: SunshineHostManager.joinBusy; visible: running; implicitWidth: 28; implicitHeight: 28 }
                Label {
                    Layout.fillWidth: true; wrapMode: Text.WordWrap
                    text: SunshineHostManager.joinStatusText
                    color: SunshineHostManager.joinSucceeded ? luarTheme.ok : (SunshineHostManager.joinBusy ? luarTheme.accent : luarTheme.warn)
                    font.pixelSize: 12
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Button {
                    text: SunshineHostManager.joinBusy ? qsTr("Cancelar") : qsTr("Fechar")
                    onClicked: {
                        if (SunshineHostManager.joinBusy) SunshineHostManager.cancelJoin()
                        else joinInviteDialog.close()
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
                color: luarTheme.fgMuted; font.pixelSize: 12
            }
            RowLayout {
                Layout.fillWidth: true; spacing: 10
                BusyIndicator { running: updateButton.checkInProgress || updateButton.downloadInProgress; visible: running; implicitWidth: 28; implicitHeight: 28 }
                Label {
                    Layout.fillWidth: true; wrapMode: Text.WordWrap
                    text: updateButton.statusMessage
                    color: updateButton.updateFound ? luarTheme.accent : luarTheme.fg
                    font.pixelSize: 13
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                visible: Qt.platform.os === "windows" && (updateButton.packageReady || updateButton.downloadedPackagePath.length > 0)

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Opcional ao atualizar (sempre última versão oficial):")
                    color: luarTheme.fgMuted
                    font.pixelSize: 11
                }
                CheckBox {
                    id: updInstallSunshineBox
                    text: qsTr("Instalar / atualizar Sunshine")
                    checked: false
                }
                CheckBox {
                    id: updAutoConfigSunshineBox
                    text: qsTr("Auto-configurar Sunshine (encoder GPU + firewall privada)")
                    checked: false
                }
                CheckBox {
                    id: updInstallTailscaleBox
                    text: qsTr("Instalar / atualizar Tailscale")
                    checked: false
                }
            }
            Flow {
                Layout.fillWidth: true; spacing: 10
                Button {
                    text: qsTr("Instalar e Reiniciar")
                    visible: updateButton.downloadedPackagePath.length > 0
                    highlighted: true; Material.accent: luarTheme.ok
                    contentItem: Label { text: parent.text; color: parent.enabled ? "#111A14" : luarTheme.fgSubtle; font.bold: true; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    onClicked: AutoUpdateChecker.installDownloadedPackage(
                                   updateButton.downloadedPackagePath,
                                   updateButton.packageSha256,
                                   updInstallSunshineBox.checked,
                                   updAutoConfigSunshineBox.checked,
                                   updInstallTailscaleBox.checked)
                }
                Button {
                    text: qsTr("Baixar e Instalar")
                    visible: updateButton.packageReady && updateButton.downloadedPackagePath.length === 0 && !updateButton.downloadInProgress
                    highlighted: true; Material.accent: luarTheme.accent
                    contentItem: Label { text: parent.text; color: parent.enabled ? luarTheme.accentFg : luarTheme.fgSubtle; font.bold: true; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    onClicked: {
                        updateButton.downloadInProgress = true
                        updateButton.statusMessage = qsTr("A transferir e verificar SHA-256…")
                        AutoUpdateChecker.downloadPackage(updateButton.packageUrl, updateButton.packageSha256, updateButton.packageName)
                    }
                }
                Button { text: qsTr("Abrir no GitHub"); visible: SystemProperties.hasBrowser && updateButton.browserUrl.length > 0; onClicked: Qt.openUrlExternally(updateButton.browserUrl) }
                Button { text: qsTr("Verificar Novamente"); enabled: !updateButton.checkInProgress && !updateButton.downloadInProgress; onClicked: { updateButton.checkInProgress = true; updateButton.statusMessage = qsTr("A verificar atualizações no GitHub…"); AutoUpdateChecker.start() } }
                Button { text: qsTr("Ver Novidades"); onClicked: { updateDialog.close(); whatsNewDialog.open() } }
                Button { text: window.diagCopied ? qsTr("Copiado!") : qsTr("Copiar Diagnóstico"); onClicked: { SunshineHostManager.copyText(SunshineHostManager.buildDiagnosticsReport()); window.diagCopied = true; diagResetTimer.restart() } }
                Button { text: qsTr("Fechar"); onClicked: updateDialog.close() }
            }
        }
    }

    NavigableDialog {
        id: themeDialog
        title: qsTr("Aparência e Temas — Luar Play")
        modal: true
        width: Math.min(window.width - 48, 480)
        standardButtons: Dialog.NoButton

        ColumnLayout {
            width: parent.width
            spacing: 10
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap
                text: qsTr("Escolha um tema. Aplicado imediatamente em toda a interface Desktop.")
                color: luarTheme.fgMuted; font.pixelSize: 12
            }
            Repeater {
                model: [
                    { id: "sunset",   name: "Luar Sunset (Leonida)", desc: "Ameixa escuro quente com acento âmbar e creme", bg: "#120B0F", accent: "#F5A64B" },
                    { id: "crimson",  name: "Crimson (Clancy)",      desc: "Preto carbono mate e vermelho carmesim",        bg: "#0B0B0D", accent: "#E52535" },
                    { id: "luar",     name: "Luar Cyan",             desc: "Azul-marinho profundo e ciano",                 bg: "#0B1118", accent: "#35D6E8" },
                    { id: "obsidian", name: "Obsidian",              desc: "Preto OLED de alto contraste",                  bg: "#0C0C0C", accent: "#E6EDF3" },
                    { id: "ember",    name: "Ember",                 desc: "Roxo noturno com acento âmbar",                 bg: "#1B0D2A", accent: "#FFB64D" },
                    { id: "paper",    name: "Paper (Claro)",         desc: "Visual claro e limpo para o dia",               bg: "#F4F1EC", accent: "#C26D1F" }
                ]

                delegate: Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 50
                    radius: 12
                    color: SunshineHostManager.themeId === modelData.id ? luarTheme.surfaceHover : luarTheme.surface
                    border.width: SunshineHostManager.themeId === modelData.id ? 2 : 1
                    border.color: SunshineHostManager.themeId === modelData.id ? luarTheme.accent : luarTheme.border

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 12

                        // Split-circle bicolor swatch (matches Vodka Launcher reference)
                        Rectangle {
                            width: 28; height: 28; radius: 14
                            clip: true
                            color: modelData.bg
                            border.width: SunshineHostManager.themeId === modelData.id ? 2 : 1
                            border.color: SunshineHostManager.themeId === modelData.id ? "#FFFFFF" : luarTheme.borderStrong

                            Rectangle {
                                x: 14; y: 0; width: 14; height: 28
                                color: modelData.accent
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Label { text: modelData.name; color: luarTheme.fg; font.pixelSize: 13; font.bold: true }
                            Label { text: modelData.desc; color: luarTheme.fgMuted; font.pixelSize: 10 }
                        }

                        Label {
                            visible: SunshineHostManager.themeId === modelData.id
                            text: qsTr("ATIVO")
                            color: luarTheme.accent
                            font.pixelSize: 10; font.bold: true
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: SunshineHostManager.themeId = modelData.id
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Button { text: qsTr("Backup Perfil"); onClicked: SunshineHostManager.exportProfileBackup() }
                Button { text: qsTr("Restaurar"); onClicked: SunshineHostManager.importProfileBackup() }
                Item { Layout.fillWidth: true }
                Button {
                    text: qsTr("Fechar")
                    highlighted: true
                    contentItem: Label { text: parent.text; color: parent.enabled ? luarTheme.accentFg : luarTheme.fgSubtle; font.bold: true; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    onClicked: themeDialog.close()
                }
            }
        }
    }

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
                Layout.fillWidth: true; wrapMode: Text.WordWrap
                text: qsTr("• Nova sub-aba Desempenho & Rede em Sistema, Overlay e cartão Telemetria em Tempo Real em Configurações ligados às métricas reais da sessão (FPS, Bitrate atual/pico, RTT, Jitter, Packet Loss e Descodificação — mostra «Indisponível» quando sem amostra).\n• Novos perfis rápidos (Baixa Latência, Equilibrado, Alta Qualidade, Telemóvel e Personalizado) com recomendação consultiva de bitrate via LuarStreamAdvisor.\n• Segurança reforçada: IDE Companion v2 com TLS fail-closed (14 IDEs), firewall Windows privado, WebRTC Bridge autenticado fora de localhost e design frameless Luar Sunset (6 temas + modo automático).")
                color: luarTheme.fg; font.pixelSize: 12; lineHeight: 1.35
            }
            RowLayout {
                Layout.fillWidth: true; spacing: 10
                Button {
                    text: qsTr("Escolher Tema")
                    onClicked: { SunshineHostManager.markWhatsNewSeen(); whatsNewDialog.close(); themeDialog.open() }
                }
                Item { Layout.fillWidth: true }
                Button {
                    text: qsTr("Entendido")
                    highlighted: true
                    contentItem: Label { text: parent.text; color: parent.enabled ? luarTheme.accentFg : luarTheme.fgSubtle; font.bold: true; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    onClicked: { SunshineHostManager.markWhatsNewSeen(); whatsNewDialog.close() }
                }
            }
        }
    }

    LocalOverlayWindow {
        id: localOverlayWindow
    }
}
